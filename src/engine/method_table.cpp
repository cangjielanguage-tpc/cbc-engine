#include "method_table.h"
#include "engine/decode/reader.h"
#include "engine/image/cbc_file.h"
#include "engine/image/flags.h"
#include "engine/options.h"
#include "engine/resolving_output.h"
#include "engine/terms.h"
#include "utils/assertion.h"
#include "utils/ostream.h"
#include "utils/span.h"
#include "utils/vector.h"

namespace Engine {
using namespace Image;

static MethodTable::Reference ReferenceOf(Session& session, Identifier<MethodDefinition> method, Term context)
{
    auto definition = Decode::Read(session, method);
    auto signature = TermManager::Resolve(session, definition.Signature());
    return { Decode::Read(session, definition.Name()), InstantiateABISignature(session, signature, context) };
}

static bool Matches(MethodTable::Reference left, MethodTable::Reference right)
{
    return left.name == right.name && left.signature == right.signature;
}

std::optional<MethodTableEntry> MethodTable::Resolve(Session& session, Reference const& reference) const
{
    for (bool nominal : { true, false }) {
        for (auto const& section : sections) {
            if (section.isNominal != nominal) {
                continue;
            }
            for (size_t index = 0; index < section.methods.Size(); ++index) {
                auto const& entry = section.methods[index];
                if (Matches(reference, ReferenceOf(session, entry.contract, entry.contractContext))) {
                    return MethodTableEntry { entry.method,
                                              entry.genericContext,
                                              static_cast<int>(index),
                                              section.ordinal,
                                              section.start + static_cast<int>(index) };
                }
            }
        }
    }
    return std::nullopt;
}

/// Reachability calls this after recursive discovery has linked declared supertypes.
/// A pending node is on the current DFS path, so reaching it again closes a cycle.
/// A failure propagates to each predecessor on that path. A node is safe only
/// after all its supertypes have been proved safe.
/// Later extension edges go from non-interface types to interfaces. If declared
/// interface inheritance is acyclic and stays within interfaces, those edges
/// preserve the cached cycle results.
bool TypeEnvironment::CycleCheck(Node* node) const
{
    if (node->cycleState == TypeEnvironment::Node::CYCLE_SAFE) {
        return true;
    }
    if (node->cycleState != Node::CYCLE_UNKNOWN) {
        return node->cycleState == Node::CYCLE_SAFE;
    }
    node->cycleState = Node::CYCLE_PENDING;
    for (auto* edge = node->edges; edge; edge = edge->next) {
        if (!CycleCheck(edge->supertype)) {
            node->cycleState = Node::CYCLE_DETECTED;
            return false;
        }
    }
    node->cycleState = Node::CYCLE_SAFE;
    return true;
}

TypeEnvironment::Node* TypeEnvironment::Intern(Term type)
{
    auto found = nodes.find(type);
    if (found != nodes.end()) {
        return found->second;
    }
    auto* node = arena.New<Node>();
    node->type = type;
    nodes.emplace(type, node);

    Discover(node);

    changed = true;
    return node;
}

void TypeEnvironment::AddEdge(Node* node, Node* supertype, EdgeKind kind, Extension const* extension)
{
    for (auto* edge = node->edges; edge; edge = edge->next) {
        if (edge->supertype == supertype && edge->kind == kind && edge->extension == extension) {
            return;
        }
    }
    node->edges = arena.New<Edge>(Edge { supertype, kind, extension, node->edges });
    changed = true;
}
void TypeEnvironment::AddEdge(Node* node, Term supertype, EdgeKind kind, Extension const* extension)
{
    if (supertype.GetKind() == TermKind::NIL) {
        return;
    }
    AddEdge(node, Intern(supertype), kind, extension);
}

static bool HasTypeDefinition(Term type)
{
    switch (type.GetKind()) {
        case TermKind::TYPE:
        case TermKind::OPTION:
        case TermKind::UNION_ENUM:
        case TermKind::PRIMITIVE_ENUM: return true;
        default:                       return false;
    }
}

void TypeEnvironment::Discover(Node* node)
{
    auto type = node->type;
    bool isInterface = false;
    if (HasTypeDefinition(type)) {
        auto definition = Decode::Read(session, ExtractTypeDefIdentifier(type));
        auto flags      = definition.GetFlags();
        ClassSubstitution substitute(session, type);
        isInterface = flags.Is(TypeKind::INTERFACE);
        if (flags.Is(TypeKind::CLASS)) {
            auto superClass = Intern(substitute(TermManager::Resolve(session, definition.GetSuperType())));
            AddEdge(node, superClass, EdgeKind::SUPERCLASS, nullptr);
        }
        for (auto interface : Decode::Resolve(session, definition.GetInterfaces())) {
            auto superInterface = Intern(substitute(TermManager::Resolve(session, interface)));
            AddEdge(node, superInterface, EdgeKind::SUPERINTERFACE, nullptr);
        }
    }

    // Extensions are allowed for .
    // Extensions are allowed to add new `C <: I` relationship, where:
    // - `I` is interface;
    // - `C` is primitive type (or value), class or struct;
    //
    // This implies that: "extension can not add any cycle to the existing graph".

    if (isInterface) {
        // Skip extension discovery for interfaces.
        return;
    }

    Utils::Vector<Extension> extensions;
    bool hasBounds = false;
    for (auto file : session.GetEngine().Files()) {
        for (auto identifier : Decode::Resolve(session, file.extensions)) {
            auto extension = Decode::Read(session, identifier);
            TermMatcher matcher;
            if (!matcher.IsPrefix(TermManager::Resolve(session, extension.GetExtendedType()), type) ||
                matcher.HasErrors()) {
                continue;
            }
            if (matcher.vars.Size() != extension->arity) {
                continue;
            }
            ClassSubstitution substitution(session, matcher.vars);
            Utils::Vector<Term> interfaces;
            for (auto interface : Decode::Resolve(session, extension.GetInterfaces())) {
                interfaces.PushBack(substitution(TermManager::Resolve(session, interface)));
            }
            // The constraint sequence is either empty or has one slot per type parameter.
            auto constraints = extension.GetGenericConstraints();
            Utils::Vector<Bound> bounds;
            if (constraints.startPos != constraints.endPos && extension->arity != 0) {
                size_t index = 0;
                for (auto reference : Decode::Resolve(session, constraints)) {
                    // A valid sequence cannot exceed arity; guard against malformed input.
                    if (index >= extension->arity) {
                        break;
                    }
                    auto bound = TermManager::Resolve(session, reference);
                    if (bound.GetKind() == TermKind::TUPLE) {
                        // A tuple in a constraint slot groups all bounds for that parameter.
                        for (auto supertype : bound.SubTerms()) {
                            bounds.PushBack(Bound { matcher.vars[index], substitution(supertype) });
                        }
                    } else if (bound.GetKind() != TermKind::NIL) {
                        bounds.PushBack(Bound { matcher.vars[index], substitution(bound) });
                    }
                    ++index;
                }
            }
            hasBounds = hasBounds || !bounds.Empty();
            auto context =
                TermManager::NewTermWithId(session, TagTermId(TermKind::GENERIC_CONTEXT), true, matcher.vars);
            extensions.PushBack(
                Extension { .definition = identifier,
                            .context    = context,
                            .interfaces = arena.Copy(Utils::Span<Term>(interfaces.Data(), interfaces.Size())),
                            .bounds     = arena.Copy(Utils::Span<Bound const>(bounds)),
                            .active     = false }
            );
        }
    }
    if (hasBounds) {
        node->clink = cnodes;
        cnodes = node;
    }
    node->extensions = arena.Copy(Utils::Span<Extension>(extensions.Data(), extensions.Size()));

    // Bounded extensions would be handled separately during `Complete` step.
    for (auto& extension : node->extensions) {
        if (!extension.bounds.Empty()) {
            continue;
        }
        ASSERT(!extension.active);
        extension.active = true;
        for (auto interface : extension.interfaces) {
            AddEdge(node, interface, EdgeKind::EXTEND_INTERFACE, &extension);
        }
    }
}

bool TypeEnvironment::Reachable(Node* subject, Node* supertype) const
{
    if (!CycleCheck(subject)) {
        return false;
    }
    Utils::Vector<Node*> pending { subject };
    while (!pending.Empty()) {
        auto current = pending.Back();
        pending.PopBack();
        if (current == supertype) {
            return true;
        }
        for (auto* edge = current->edges; edge; edge = edge->next) {
            pending.PushBack(edge->supertype);
        }
    }
    return false;
}

TypeEnvironment::Node* TypeEnvironment::Complete(Term type)
{
    auto result = Intern(type);

    do {
        // FIXME: reduce the observed set of fixed-point iteration here (it should only iterate over types somehow related to the current type).
        changed = false;

        // Iterate over nodes that have constraints (only they can be changed).
        // Addition of new node doesn't change the existing tail of the list.
        for (auto* node = cnodes; node; node = node->clink) {
            for (auto& extension : node->extensions) {
                if (extension.active) {
                    continue;
                }
                bool applicable = true;
                for (auto bound : extension.bounds) {
                    applicable = applicable && Reachable(Intern(bound.subject), Intern(bound.supertype));
                }
                if (!applicable) {
                    continue;
                }
                extension.active = true;
                for (auto interface : extension.interfaces) {
                    AddEdge(node, interface, EdgeKind::EXTEND_INTERFACE, &extension);
                }
            }
        }
    } while (changed);
    return result;
}

bool TypeEnvironment::IsSubtype(Term subject, Term supertype)
{
    return Reachable(Complete(subject), Intern(supertype));
}

/// Discover declared supertypes and activate extensions whose bounds hold until
/// no further subtype relationships can be established. Then build tables in
/// dependency order, merging inherited slots by their original contract and
/// applying extension bodies within the interfaces contributed by that extension.
/// Local declarations may resolve inherited collisions before they are diagnosed.
/// Concrete class and other non-interface methods then take precedence over
/// matching interface defaults. Finally, a unique matching default can fill an
/// abstract slot. Separate concrete interface contracts keep their own bodies
/// when no overriding implementation applies.
struct MethodTableBuilder {
    using Entry = MethodTable::Entry;
    using State = MethodTable::SlotState;

    struct Section {
        Term type;
        bool isNominal;
        Utils::Span<Entry> methods;
    };

    TypeEnvironment& environment;
    Session& session;
    Utils::Vector<Section> sections;

    Arena& arena;

    bool SameBody(Entry const& left, Entry const& right)
    {
        return left.method == right.method && left.genericContext == right.genericContext;
    }

    enum class ProviderPriority { INTERFACE_DEFAULT, AOT_IMPORT, INHERITED_WRAPPER, IMPLEMENTATION };

    ProviderPriority ImplementationPriority(Entry const& entry)
    {
        if (HasTypeDefinition(entry.genericContext) &&
            Decode::Read(session, ExtractTypeDefIdentifier(entry.genericContext)).GetFlags().Is(TypeKind::INTERFACE)) {
            return ProviderPriority::INTERFACE_DEFAULT;
        }
        // In CBC-only mode the same slot can have both an AOT import and a
        // CBC implementation. Only the latter supplies the executable body.
        if (useCbcOnlyTypeInfo && Decode::Read(session, entry.method).GetFlags().Is(MethodFlag::CJN_AOT)) {
            return ProviderPriority::AOT_IMPORT;
        }
        return entry.inheritedWrapper ? ProviderPriority::INHERITED_WRAPPER : ProviderPriority::IMPLEMENTATION;
    }

    Entry MakeEntry(Identifier<MethodDefinition> identifier, Term context, bool inheritedPrimitiveSlot = false)
    {
        auto method = Decode::Read(session, identifier);
        // A primitive extension for a derived interface may repeat the boxing
        // wrapper for its parent. Prefer the original implementation, but keep
        // diagnosing collisions between independently declared methods.
        bool wrapper = inheritedPrimitiveSlot && method->abiKind == MethodAbiKind::REF_RECEIVER &&
                       !method.SourceFullName() && method.MethodCode();
        return { identifier,
                 context,
                 identifier,
                 context,
                 method.GetFlags().Is(MethodFlag::ABSTRACT) ? State::ABSTRACT : State::CONCRETE,
                 wrapper };
    }

    bool Match(Entry const& left, Entry const& right)
    {
        return Matches(
            ReferenceOf(session, left.contract, left.contractContext),
            ReferenceOf(session, right.contract, right.contractContext)
        );
    }

    static void Bind(Entry& target, Entry const& provider)
    {
        target.method           = provider.method;
        target.genericContext   = provider.genericContext;
        target.state            = provider.state;
        target.inheritedWrapper = provider.inheritedWrapper;
    }

    void Merge(MethodTable const& parent, TypeEnvironment::Edge const& edge, bool primitive)
    {
        auto* extension = edge.extension;
        Decode::OffsetSequence<MethodDefinition> extensionMethods;
        if (extension) {
            auto definition = Decode::Read(session, extension->definition);
            extensionMethods = Decode::Resolve(session, definition.GetVirtualMethods());
        }
        for (auto const& source : parent.Sections()) {
            bool inheritedPrimitiveSlot = primitive && source.declaringType != edge.supertype->type;
            Section* targetSection = [this, source]() -> Section* {
                for (auto& s : sections) {
                    if (s.type == source.declaringType) {
                        return &s;
                    }
                }
                return nullptr;
            }();
            if (targetSection == nullptr) {
                auto size = source.methods.Size();
                Utils::Span<Entry> methods = arena.Copy(source.methods);
                sections.PushBack({ source.declaringType, source.isNominal, methods });

                for (auto identifier : extensionMethods) {
                    auto provider = MakeEntry(identifier, extension->context, inheritedPrimitiveSlot);
                    for (auto& target : methods) {
                        if (Match(target, provider)) {
                            Bind(target, provider);
                        }
                    }
                }
            } else {
                ASSERT(targetSection->methods.Size() == source.methods.Size());
                for (size_t index = 0; index < source.methods.Size(); ++index) {
                    auto incoming  = source.methods[index];
                    auto& target   = targetSection->methods[index];
                    for (auto identifier : extensionMethods) {
                        auto provider = MakeEntry(identifier, extension->context, inheritedPrimitiveSlot);
                        if (Match(incoming, provider)) {
                            Bind(incoming, provider);
                        }
                    }
                    if (target.state == State::ABSTRACT) {
                        Bind(target, incoming);
                    } else if (incoming.state != State::ABSTRACT &&
                               (incoming.state == State::COLLISION || !SameBody(target, incoming))) {
                        auto currentPriority  = ImplementationPriority(target);
                        auto incomingPriority = ImplementationPriority(incoming);
                        if (incomingPriority > currentPriority) {
                            Bind(target, incoming);
                        } else if (incomingPriority == currentPriority) {
                            target.state = State::COLLISION;
                        }
                    }
                }
            }
        }
    }

    void AddOwnMethods(Term type)
    {
        auto definition = Decode::Read(session, ExtractTypeDefIdentifier(type));
        bool nominal = !definition.GetFlags().Is(TypeKind::INTERFACE);
        Utils::Vector<Entry> ownMethods;
        for (auto identifier : Decode::Resolve(session, definition.GetVirtualMethods())) {
            auto provider   = MakeEntry(identifier, type);
            bool overridden = false;
            for (auto& section : sections) {
                for (auto& target : section.methods) {
                    if (Match(target, provider)) {
                        Bind(target, provider);
                        overridden |= (section.isNominal == nominal);
                    }
                }
            }
            if (!overridden) {
                ownMethods.PushBack(provider);
            }
        }
        Section own { type, nominal, arena.Copy(Utils::Span<Entry const>(ownMethods)) };
        sections.PushBack(std::move(own));
    }

    MethodTable const* Finish(Term type)
    {
        // Primitive types have no definition, but Merge may have populated
        // their interface sections from extensions.
        if (HasTypeDefinition(type)) {
            AddOwnMethods(type);
        }
        for (auto const& section : sections) {
            for (auto const& entry : section.methods) {
                if (entry.state == State::COLLISION) {
                    auto contract = ReferenceOf(session, entry.contract, entry.contractContext);
                    LOGS_ERROR(
                        Log::mt, session, "Unresolved inherited contract collision for {}.{}{} in {}",
                        section.type, contract.name, contract.signature, type
                    );
                    return nullptr;
                }
            }
        }
        for (auto const& nominal : sections) {
            if (!nominal.isNominal) {
                continue;
            }
            for (auto const& provider : nominal.methods) {
                if (provider.state != State::CONCRETE) {
                    continue;
                }
                for (auto& section : sections) {
                    if (section.isNominal) {
                        continue;
                    }
                    for (auto& target : section.methods) {
                        if (Match(target, provider)) {
                            Bind(target, provider);
                        }
                    }
                }
            }
        }
        Utils::Vector<Entry> defaults;
        for (auto const& section : sections) {
            if (section.isNominal) {
                continue;
            }
            for (auto const& entry : section.methods) {
                if (entry.state == State::CONCRETE) {
                    defaults.PushBack(entry);
                }
            }
        }
        for (auto& section : sections) {
            for (auto& target : section.methods) {
                if (target.state != State::ABSTRACT) {
                    continue;
                }
                Entry const* selected = nullptr;
                for (auto const& provider : defaults) {
                    if (!Match(target, provider)) {
                        continue;
                    }
                    if (selected && !SameBody(*selected, provider)) {
                        auto contract = ReferenceOf(session, target.contract, target.contractContext);
                        LOGS_ERROR(
                            Log::mt, session,
                            "Conflicting interface implementations for {}.{}{} in {} (method {} in {} and method {} in {})",
                            section.type, contract.name, contract.signature, type,
                            selected->method, selected->genericContext, provider.method, provider.genericContext
                        );
                        return nullptr;
                    }
                    selected = &provider;
                }
                if (selected) {
                    Bind(target, *selected);
                }
            }
        }

        size_t entryCount = 0;
        size_t sectionCount = 0;
        for (auto& s : sections) {
            sectionCount += 1;
            entryCount += s.methods.Size();
        }

        Utils::Span<Entry> entries = { (Entry*) arena.Allocate(entryCount * sizeof(Entry), alignof(Entry)), entryCount };
        Utils::Span<MethodTable::Section> built = { (MethodTable::Section*) arena.Allocate(sectionCount * sizeof(MethodTable::Section), alignof(MethodTable::Section)), sectionCount };

        int entryIdx = 0;
        int nominalCount = 0;

        IteratePartitioned(sections, [&](Section const& section, int builtIdx) {
            int start = entryIdx;
            for (auto entry : section.methods) {
                entries[entryIdx++] = entry;
            }

            Utils::Span<Entry> methods = { entries.Data() + start, section.methods.Size() };
            built[builtIdx] = { section.type, methods, section.isNominal, start, static_cast<int>(builtIdx) };

            if (section.isNominal) {
                ++nominalCount;
            }
        });
        auto* table    = environment.arena.New<MethodTable>();
        table->entries = entries;
        table->sections   = built;
        table->classCount = nominalCount;
        return table;
    }
};

MethodTable const* TypeEnvironment::Build(Node* node)
{
    using BuildState = Node::BuildState;
    if (node->buildState == BuildState::FINISHED) {
        return node->table;
    }
    if (node->buildState == BuildState::BUILDING) {
        LOGS_ERROR(Log::mt, session, "Cyclic method table dependency at {}", node->type);
        return nullptr;
    }
    node->buildState = BuildState::BUILDING;
    MethodTableBuilder builder { *this, session, {}, session.Allocator() };
    bool primitive = static_cast<uint16_t>(node->type.GetKind()) < FIRST_NON_PRIMITIVE;

    for (auto kind : { EdgeKind::SUPERCLASS, EdgeKind::SUPERINTERFACE, EdgeKind::EXTEND_INTERFACE }) {
        for (auto* edge = node->edges; edge; edge = edge->next) {
            if (edge->kind != kind) {
                continue;
            }
            auto* parent = Build(edge->supertype);
            if (!parent) {
                node->buildState = BuildState::FINISHED;
                return nullptr;
            }
            builder.Merge(*parent, *edge, primitive);
        }
    }
    if (node->type.GetKind() == TermKind::NIL) {
        node->table = arena.New<MethodTable>();
    } else if (HasTypeDefinition(node->type) || primitive) {
        node->table = builder.Finish(node->type);
    }
    node->buildState = BuildState::FINISHED;
    return node->table;
}

MethodTable const* TypeEnvironment::GetMethodTable(Term type)
{
    if (type.GetKind() == TermKind::UNDEFINED) {
        return nullptr;
    }
    Complete(type);
    return Build(Intern(type));
}

static Stream::Descripted stream(Stream::cerr, "[MT] ");
Logging::Logger Log::mt(&stream, Logging::Level::ERROR);
} // namespace Engine
