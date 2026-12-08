#include "resolution.h"
#include "engine/aot_units.h"
#include "engine/decode/decoder.h"
#include "engine/engine.h"
#include "engine/field_layout.h"
#include "engine/identifiers.h"
#include "engine/image/flags.h"
#include "engine/method_table.h"
#include "engine/resolving_output.h"
#include "engine/statics_manager.h"
#include "engine/terms.h"
#include "engine/typeinfo_manager.h"
#include "interpreter/function_handle.h"
#include "runtimesupport/adapters.h"
#include "runtimesupport/runtime.h"
#include "utils/assertion.h"
#include "utils/logger.h"
#include "utils/ostream.h"
#include "utils/rt_logger.h"
#include "utils/span.h"
#include "utils/vector.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string_view>
#include <type_traits>

/// The implementation of resolver consist of:
/// - cache of id -> handle;
/// - handles, which are represented as lazy evaluated storage of properties;

namespace Resolution {

Stream::Descripted logStream(Stream::cerr, "[resolution] ");
Logging::Logger log(&logStream, Logging::Level::ERROR);

using namespace Engine;
using Cbc::CbcTypeKind;

std::optional<RTSupport::TypeInfo> Type::GetTypeInfo() const { return resolver->GetTypeInfo(*this); }

void Type::FillReferenceOffsets(Utils::Vector<uint32_t>& refOffsets, uint32_t disp) const
{
    this->resolver->fieldManager->FillRefOffsets(this->term, refOffsets, disp);
}

std::optional<uint32_t> Type::GetFlatSize() const { return resolver->GetFlatSize(*this); }

CbcTypeKind Type::GetKind() const { return resolver->GetKind(*this); }

CbcTypeKind Resolver::GetKind(Type type)
{
    if (type.term.IsReference()) {
        return CbcTypeKind::REF;
    } else if (type.term.IsRecord()) {
        return CbcTypeKind::REC;
    }
    using TK  = TermKind;
    auto term = type.term;
    switch (term.GetKind()) {
        case TK::NIL:            return CbcTypeKind::INVALID;
        case TK::VOID:           return CbcTypeKind::VOID;
        case TK::NOTHING:        return CbcTypeKind::INVALID;
        case TK::BOOLEAN:        return CbcTypeKind::BOOL;
        case TK::I8:             return CbcTypeKind::I8;
        case TK::U8:             return CbcTypeKind::U8;
        case TK::I16:            return CbcTypeKind::I16;
        case TK::U16:            return CbcTypeKind::U16;
        case TK::I32:            return CbcTypeKind::I32;
        case TK::U32:            return CbcTypeKind::U32;
        case TK::UCHAR32:        return CbcTypeKind::U32;
        case TK::I64:            return CbcTypeKind::I64;
        case TK::U64:            return CbcTypeKind::U64;
        case TK::IADDR:          return CbcTypeKind::I64;
        case TK::UADDR:          return CbcTypeKind::U64;
        case TK::BSTRING:        return CbcTypeKind::U64;
        case TK::F16:            return CbcTypeKind::F16;
        case TK::F32:            return CbcTypeKind::F32;
        case TK::F64:            return CbcTypeKind::F64;
        case TK::VARARGLABEL:
        case TK::UNDEFINED:      return CbcTypeKind::INVALID;
        case TK::C_POINTER:      return CbcTypeKind::U64;
        case TK::PRIMITIVE_ENUM: {
            auto id             = PrimitiveEnumId(term.GetId());
            auto definition     = Decode::Read(session, id.GetIdentifier());
            auto underlyingType = TermManager::Resolve(session, definition.GetEnumType());
            ClassSubstitution substitution(session, term);
            return GetKind(Wrap(substitution.Substitute(underlyingType)));
        }
        case TK::LAST: return CbcTypeKind::INVALID;

        default: FATAL("Unexpected %d", term.GetKind());
    }
}

std::optional<uint32_t> Resolver::GetFlatSize(Type type) { return fieldManager->GetFlatSize(type.term); }

Resolver::Resolver(Session& session, Identifier<Image::MethodDefinition> method)
    : session(session),
      tiManager(TypeInfoManager::Of(session)),
      fieldManager(FieldLayoutManager::New(session, tiManager)),
      termManager(TermManager::Of(session)),
      method(method),
      regionId(0)
{}

struct ResolvedMethodReference {
    Term refType;
    std::string_view name;
    Term signature;
    RefIdentifier<Image::MethodReference> identifier;
    Term tvars;
    Image::MethodRefFlags flags;
    Image::MethodAbiKind abiKind;
    bool isResolved;
};

/// @brief Resolved Single or ConstIndex field.
struct ResolvedSimpleFieldRef {
    Term refType;
    std::variant<std::string_view, uint32_t> nameOrIdx;
    Term fieldType;
    RefIdentifier<Image::FieldReference> ident;
    bool isRecord;

    uint32_t GetRawIndex() { return ident.GetIndex().GetValue(); }
};

struct ResolverProxy {
    /// Routine that substitutes type variables with `stub`.
    class StubSubstitution : public Substitution {
    public:
        StubSubstitution(Session& session, Term term) : Substitution(session), stub(term) {}

    protected:
        Term SubstituteClassTv(uint8_t typeVar) override { return stub; }

        Term SubstituteFuncTv(uint8_t typeVar) override { return stub; }

    private:
        Term stub;
    };

    static std::optional<InstanceField::Content> ResolveAotInstanceField(
        Resolver& resolver, ResolvedSimpleFieldRef& ref
    )
    {
        auto refType     = resolver.Wrap(ref.refType);
        auto fieldType   = resolver.Wrap(ref.fieldType);
        auto [file, raf] = resolver.session.File(resolver.method.GetFileId());
        auto data        = Decode::GetAotData<Image::InstanceFieldAotData>(resolver, ref.ident);

        auto refTypeFlags                     = refType.term.Flags();
        std::optional<uint32_t> offset        = std::nullopt;
        std::optional<RTSupport::TypeInfo> ti = std::nullopt;

        if (refTypeFlags.isGeneric && refTypeFlags.isFixedSize) {
            // We can not query TypeInfo for generic type to access its field.
            // Since refType is fixed size type, we can query TI of any instantiation
            // of given type which will have the exact same field layout generic one.
            StubSubstitution sub(resolver, Term::Predefined(TermKind::I64));
            auto concrete = sub.Substitute(refType.term);
            ti            = resolver.tiManager.AcquireTypeInfo(resolver, concrete);
        } else if (!refTypeFlags.isGeneric) {
            ti = refType.GetTypeInfo();
        }

        if (ti) { // for generic instance fields
            offset = RTSupport::Execution::GetFieldOffset(*ti, data.ordinal, ref.refType.IsReference());
        }
        auto name = std::get<std::string_view>(ref.nameOrIdx);
        return InstanceField::Content { refType, fieldType, data.ordinal, offset, name };
    }

    static std::optional<StaticField::Content> ResolveAotStaticField(Resolver& resolver, ResolvedSimpleFieldRef& ref)
    {
        auto fileId      = resolver.method.GetFileId();
        auto refType     = resolver.Wrap(ref.refType);
        auto fieldType   = resolver.Wrap(ref.fieldType);
        auto data        = Decode::GetAotData<Image::StaticFieldAotData>(resolver, ref.ident);
        auto linkageName = Decode::Read(resolver, data.linkangeName);
        auto location    = resolver.session.GetEngine().Dependencies().At(fileId).FindSymbol(linkageName);
        if (!location) {
            log.Log(Logging::Level::FATAL, [linkageName](Stream::Output& stream) {
                stream << "not found location of static field: " << linkageName << Stream::endl;
            });
            return std::nullopt;
        }
        auto name = std::get<std::string_view>(ref.nameOrIdx);
        return StaticField::Content { refType, fieldType, reinterpret_cast<uintptr_t>(location), name };
    }

    template <typename Field>
    using UnpackFunction = std::function<
        std::optional<typename Field::Content>(Term refTypeTerm, ResolvedSimpleFieldRef ref, Resolver& resolver)>;

    template <typename Field>
    static std::optional<typename Field::Content> UnpackFieldReference(
        Resolver& resolver, ResolvedSimpleFieldRef ref, UnpackFunction<Field>&& onUnpack
    )
    {
        if (ref.refType.GetKind() == TermKind::UNDEFINED || ref.fieldType.GetKind() == TermKind::UNDEFINED) {
            // undef terms would be reported separately
            LOG_ERROR(log, "Failed to parse field reference {}", ref.GetRawIndex());
            return std::nullopt;
        }

        auto refTypeTerm = ref.refType;
        int offsAddend   = 0;

        // static fields can not be started from "box", so handle only instance fields here and below.
        if constexpr (std::is_same_v<Field, InstanceField>) {
            if (refTypeTerm.GetKind() == TermKind::BOX) {
                offsAddend  = RTSupport::MetaInfo::ObjectHeaderSize();
                refTypeTerm = refTypeTerm.Subterm(0); // get underlying type of box.
            }
        }

        auto result = onUnpack(refTypeTerm, ref, resolver);

        if constexpr (std::is_same_v<Field, InstanceField>) {
            if (result && result->offset) {
                result->offset = *result->offset + offsAddend;
            }
        }
        return result;
    }

    template <typename Field>
    static std::optional<typename Field::Content> ResolveSingleFieldRef(Resolver& resolver, ResolvedSimpleFieldRef ref)
    {
        return UnpackFieldReference<Field>(
            resolver,
            ref,
            [](Term refTypeTerm, ResolvedSimpleFieldRef ref, Resolver& resolver
            ) -> std::optional<typename Field::Content> {
                auto refType   = resolver.Wrap(ref.refType);
                auto fieldType = resolver.Wrap(ref.fieldType);
                auto name      = std::get<std::string_view>(ref.nameOrIdx);
                switch (refTypeTerm.GetKind()) {
                    case TermKind::AOT_TYPE: {
                        if constexpr (std::is_same_v<Field, InstanceField>) {
                            return ResolveAotInstanceField(resolver, ref);
                        } else {
                            static_assert(std::is_same_v<Field, StaticField>);
                            return ResolveAotStaticField(resolver, ref);
                        }
                    }
                    case TermKind::TYPE: {
                        if constexpr (std::is_same_v<Field, InstanceField>) {
                            if (ref.refType.IsAotPromoted()) {
                                return ResolveAotInstanceField(resolver, ref);
                            }
                            auto optlayout = resolver.fieldManager->GetLayout(ref.refType);
                            if (!optlayout.has_value()) {
                                return std::nullopt;
                            }
                            auto layout = *optlayout;

                            uint32_t ordinal = 0;
                            auto optoffset   = [&]() {
                                std::optional<uint32_t> offset {};
                                for (auto& field : layout->fields) {
                                    if (!field.definition)
                                        continue;
                                    auto def       = Decode::Read(resolver, *field.definition);
                                    auto nameInDef = Decode::Read(resolver, def.GetName());
                                    if (field.fieldType == ref.fieldType && nameInDef.compare(name) == 0) {
                                        offset = field.offset;
                                        break;
                                    }
                                    ordinal++;
                                }
                                return offset;
                            }();
                            if (optoffset.has_value()) {
                                auto offset = *optoffset;
                                offset    += (ref.refType.IsReference() ? RTSupport::MetaInfo::ObjectHeaderSize() : 0);
                                optoffset  = offset;
                            }
                            return InstanceField::Content { refType, fieldType, ordinal, optoffset, name };
                        } else {
                            if (ref.refType.IsAotPromoted()) {
                                return ResolveAotStaticField(resolver, ref);
                            }
                            static_assert(std::is_same_v<Field, StaticField>);

                            auto typeDefIdent = TypeTermId(ref.refType).GetIdentifier();
                            auto typeDef      = Decode::Read(resolver, typeDefIdent);

                            auto fieldDefIdentOpt = Decode::Find(resolver, typeDef.GetFields(), name);
                            if (!fieldDefIdentOpt.has_value()) {
                                log.Stream(Logging::Level::ERROR)
                                    << "Field definition search failed " << ref.GetRawIndex() << Stream::endl;
                                return std::nullopt;
                            }

                            auto fieldDef        = Decode::Read(resolver, fieldDefIdentOpt.value());
                            auto actualFieldType = TermManager::Resolve(resolver, fieldDef.FieldType());
                            if (ref.fieldType != actualFieldType) {
                                log.Stream(Logging::Level::ERROR)
                                    << "Field type mismatch expected:  " << ref.fieldType.GetName(resolver.session)
                                    << ", actual: " << actualFieldType.GetName(resolver.session) << Stream::endl;
                                return std::nullopt;
                            }

                            uintptr_t location = StaticsManager::Of(resolver.session)
                                                     .GetLocation(resolver, typeDefIdent, fieldDefIdentOpt.value());

                            return StaticField::Content { refType, fieldType, location, name };
                        }
                    }
                    default: {
                        FATAL("Not supported yet %d", ref.refType.GetKind());
                        return std::nullopt;
                    }
                }
            }
        );
    }

    template <typename Field>
    static std::optional<typename Field::Content> ResolveConstIndexFieldRef(
        Resolver& resolver, ResolvedSimpleFieldRef ref
    );

    template <>
    std::optional<InstanceField::Content> ResolveConstIndexFieldRef<InstanceField>(
        Resolver& resolver, ResolvedSimpleFieldRef ref
    )
    {
        return UnpackFieldReference<InstanceField>(
            resolver,
            ref,
            [](Term refTypeTerm, ResolvedSimpleFieldRef ref, Resolver& resolver
            ) -> std::optional<InstanceField::Content> {
                auto fieldIdx = std::get<uint32_t>(ref.nameOrIdx);
                TermKind kind = refTypeTerm.GetKind();
                switch (kind) {
                    case TermKind::CANGJIE_ARRAY:
                    case TermKind::VARRAY:
                    case TermKind::TUPLE:
                    case TermKind::PACKED_TUPLE_HACK: {
                        return ResolveIndexedElement(resolver, resolver.Wrap(refTypeTerm), resolver.Wrap(ref.refType), fieldIdx);
                    }
                    default: {
                        LOG_ERROR(log, "Invalid kind in const index reference: {}", (uint8_t)kind);
                        return std::nullopt;
                    }
                }
            }
        );
    }

    template <>
    std::optional<StaticField::Content> ResolveConstIndexFieldRef<StaticField>(
        Resolver& resolver, ResolvedSimpleFieldRef ref
    )
    {
        LOG_ERROR(log, "ConstIndex reference cannot be resolved as static {}", ref.GetRawIndex());
        return std::nullopt;
    }

    template <typename Field>
    static std::optional<typename Field::Content> ResolveMultiFieldRef(Resolver& resolver, Image::FieldReference ref);

    template <>
    std::optional<StaticField::Content> ResolveMultiFieldRef<StaticField>(Resolver& resolver, Image::FieldReference ref)
    {
        ASSERT(ref.multi.length >= 1);

        Utils::Vector<std::variant<StaticField::Content, InstanceField::Content>> fields;
        fields.Reserve(ref.multi.length);

        for (uint32_t i = 0; i < ref.multi.length; i++) {
            if (i == 0) {
                auto id    = Index<StaticField>(ref.multi.indices[i].GetValue());
                auto field = ResolveField<StaticField>(resolver, id).value();
                fields.PushBack(field);
            } else {
                auto id    = Index<InstanceField>(ref.multi.indices[i].GetValue());
                auto field = ResolveField<InstanceField>(resolver, id).value();
                fields.PushBack(field);
            }
        }

        auto staticField = std::get<StaticField::Content>(fields.Front());

        auto refType = staticField.refType;
        auto fieldType =
            fields.Size() > 1 ? std::get<InstanceField::Content>(fields.Back()).fieldType : staticField.fieldType;

        std::optional<uintptr_t> location = staticField.location;

        for (size_t i = 1; i < fields.Size(); i++) {
            auto field = std::get<InstanceField::Content>(fields[i]);
            if (!field.offset.has_value()) {
                location = std::nullopt;
                break;
            }
            location = location.value() + field.offset.value();
        }

        return StaticField::Content { refType, fieldType, location, "<multi>" };
    }

    template <>
    std::optional<InstanceField::Content> ResolveMultiFieldRef<InstanceField>(
        Resolver& resolver, Image::FieldReference ref
    )
    {
        ASSERT(ref.multi.length >= 1);

        Utils::Vector<InstanceField::Content> fields;
        fields.Reserve(ref.multi.length);

        for (uint32_t i = 0; i < ref.multi.length; i++) {
            auto id    = Index<InstanceField>(ref.multi.indices[i].GetValue());
            auto field = ResolveField<InstanceField>(resolver, id);
            fields.PushBack(field.value());
        }

        auto refType   = fields.Front().refType;
        auto fieldType = fields.Back().fieldType;

        std::optional<uint32_t> optOffset = 0;
        for (const auto& f : fields) {
            if (!f.offset.has_value()) {
                optOffset = std::nullopt;
                break;
            }
            optOffset = optOffset.value() + f.offset.value();
        }

        return InstanceField::Content { refType, fieldType, std::nullopt, optOffset, "<multi>" };
    }

    template <typename Field>
    static std::optional<typename Field::Content> ResolveNoneFieldRef(Resolver& resolver, Image::FieldReference ref)
    {
        auto resolvedSig = resolver.termManager.Resolve(resolver.session, ref.none.sig);
        auto sig         = resolver.Wrap(resolvedSig);
        if constexpr (std::is_same_v<Field, InstanceField>) {
            return InstanceField::Content { sig, sig, std::nullopt, 0, "<none>" };
        } else {
            return StaticField::Content { sig, sig, std::nullopt, "<none>" };
        }
    }

    template <typename Field>
    static std::optional<typename Field::Content> ResolveField(Resolver& resolver, Index<Field> id)
    {
        auto refId = Image::RefId<Image::FieldReference>(id.GetValue());
        auto ident = RefIdentifier<Image::FieldReference>(refId, resolver.method.GetFileId());

        Image::FieldReference parsedRef = Image::Reader::Read(resolver.session, ident);
        switch (parsedRef.tag) {
            case Image::SINGLE: {
                auto ref = SingleReference(resolver, parsedRef, ident);
                return ResolveSingleFieldRef<Field>(resolver, ref);
            }
            case Image::CONST_INDEX: {
                auto ref = ConstIndexReference(resolver, parsedRef, ident);
                return ResolveConstIndexFieldRef<Field>(resolver, ref);
            }
            case Image::MULTI: {
                return ResolveMultiFieldRef<Field>(resolver, parsedRef);
            }
            case Image::NONE: {
                return ResolveNoneFieldRef<Field>(resolver, parsedRef);
            }
        }
    }

    template <typename T> static std::optional<typename T::Content*> ProbeCache(Index<T> id, Resolver::Cache<T>& cache)
    {
        auto it = cache.find(id.GetValue());
        if (it != cache.end()) {
            return it->second;
        }
        return std::nullopt;
    }

    static ResolvedMethodReference ResolveReference(
        Session& session, TermManager& manager, RefIdentifier<Image::MethodReference> identifier
    )
    {
        auto parsedRef = Decode::Read(session, identifier);
        auto refType   = manager.Resolve(session, parsedRef.refType);
        auto tvars     = manager.Resolve(session, parsedRef.tvars);
        auto name      = Decode::Read(session, parsedRef.name);
        auto signature = manager.Resolve(session, parsedRef.methodSig);
        auto flags     = parsedRef.flags;

        bool isResolved = true;
        if (refType.GetKind() == TermKind::UNDEFINED || signature.GetKind() == TermKind::UNDEFINED ||
            tvars.GetKind() == TermKind::UNDEFINED) {
            // undef terms would be reported separately
            LOGS_ERROR(log, session, "Failed to parse method reference {}", identifier);
            isResolved = false;
        }

        return ResolvedMethodReference { .refType    = refType,
                                         .name       = name,
                                         .signature  = signature,
                                         .identifier = identifier,
                                         .tvars      = tvars,
                                         .flags      = flags,
                                         .abiKind    = parsedRef.abiKind,
                                         .isResolved = isResolved };
    }

    template <typename Call> static ResolvedMethodReference ResolveReference(Resolver& resolver, Index<Call> index)
    {
        auto ident = RefIdentifier<Image::MethodReference>(index, resolver.method.GetFileId());
        auto ref   = ResolveReference(resolver, resolver.termManager, ident);

        log.Log(Logging::Level::INFO, [&](Stream::Output& stream) {
            Stream::ResolvingOutput out(resolver, stream);
            out << "Resolving method: " << ref.refType << "." << ref.name << ref.signature << Stream::endl;
        });

        return ref;
    }

    static ResolvedSimpleFieldRef SingleReference(
        Resolver& resolver, Image::FieldReference fr, RefIdentifier<Image::FieldReference> ident
    )
    {
        auto refType   = resolver.termManager.Resolve(resolver.session, fr.single.refType);
        auto name      = Image::Reader::Read(resolver.session, fr.single.name);
        auto fieldType = resolver.termManager.Resolve(resolver.session, fr.single.fieldType);
        return { refType, name, fieldType, ident };
    }

    static ResolvedSimpleFieldRef ConstIndexReference(
        Resolver& resolver, Image::FieldReference fr, RefIdentifier<Image::FieldReference> ident
    )
    {
        auto refType   = resolver.termManager.Resolve(resolver.session, fr.constIndex.refType);
        auto idx       = fr.constIndex.idx;
        auto fieldType = resolver.termManager.Resolve(resolver.session, fr.constIndex.fieldType);
        return { refType, idx, fieldType, ident };
    }

    static MethodSignature ConstructSignature(Resolver& resolver, ResolvedMethodReference& ref)
    {
        auto signature = ref.signature;
        ASSERTION(signature.GetLength() > 0, "method signature encoding was incorrect");

        auto paramLength = signature.GetLength() - 1;

        bool isVarArg = false;
        Utils::Vector<Type> params;
        params.Reserve(paramLength);
        for (uint32_t i = 0; i < paramLength; i++) {
            if (signature.Subterm(i).GetKind() == TermKind::VARARGLABEL) {
                isVarArg = true;
            }
            params.PushBack(Type(signature.Subterm(i), resolver));
        }
        return {
            .resolver = &resolver,
            .term     = signature,
            .tvars    = ref.tvars,
            .isVarArg = isVarArg,
        };
    }

    static std::optional<VirtualCall::Content> ResolveCbcCall(Resolver& resolver, ResolvedMethodReference& ref)
    {
        auto* mt     = TypeEnvironment::Of(resolver.session).GetMethodTable(ref.refType);
        auto refType  = Type(ref.refType, resolver);
        auto sret     = ref.flags.Is(Image::MethodRefFlag::SRET);

        if (!mt) {
            return std::nullopt;
        }

        MethodTable::Reference mtRef = {
            .name      = ref.name,
            .signature = ref.signature,
        };
        auto resolved = mt->Resolve(resolver, mtRef);

        if (!resolved.has_value()) {
            LOGS_ERROR(log, resolver, "Failed to resolve method {}.{}{}", ref.refType, ref.name, ref.signature);
            return std::nullopt;
        }

        auto method      = Decode::Read(resolver, resolved->method);
        auto actualFlags = method.GetABIFlags();
        if (actualFlags != ref.flags) {
            LOGS_ERROR(
                log, resolver, "Resolved method is abi incompatible {}.{}{}", ref.refType, ref.name, ref.signature
            );
            return std::nullopt;
        }

        auto sig = ConstructSignature(resolver, ref);
        return VirtualCall::Content { refType, ref.name, std::move(sig), resolved->methodNum, resolved->subTableNum,
                                      sret };
    }

    static std::optional<InterfaceCall::Content> ResolveCall(Resolver& resolver, Index<InterfaceCall> id)
    {
        auto ref = ResolveReference(resolver, id);
        if (!ref.isResolved) {
            return std::nullopt;
        }
        auto refType = resolver.Wrap(ref.refType);

        if (ref.flags.Is(Image::MethodRefFlag::CJN_AOT)) {
            auto data = Decode::GetAotData<Image::InterfaceCallAotData>(resolver, ref.identifier);
            auto sig  = ConstructSignature(resolver, ref);
            return InterfaceCall::Content { refType, ref.name, std::move(sig), data.inum, ref.flags };
        } else {
            auto call = ResolveCbcCall(resolver, ref);
            if (call.has_value()) {
                auto* table        = TypeEnvironment::Of(resolver.session).GetMethodTable(ref.refType);
                auto declaringType = table->Sections()[call->extDefNum].declaringType;
                return InterfaceCall::Content {
                    resolver.Wrap(declaringType), call->name, std::move(call->signature), call->methodNum, ref.flags
                };
            }
            return std::nullopt;
        }
    }

    static std::optional<VirtualCall::Content> ResolveCall(Resolver& resolver, Index<VirtualCall> id)
    {
        auto ref = ResolveReference(resolver, id);
        if (!ref.isResolved) {
            return std::nullopt;
        }
        auto refType = resolver.Wrap(ref.refType);
        auto sret    = ref.flags.Is(Image::MethodRefFlag::SRET);

        if (ref.flags.Is(Image::MethodRefFlag::CJN_AOT)) {
            auto data = Decode::GetAotData<Image::VirtualCallAotData>(resolver, ref.identifier);
            auto sig  = ConstructSignature(resolver, ref);
            return VirtualCall::Content { refType, ref.name, std::move(sig), data.methodNum, data.extDefNum, sret };
        } else {
            return ResolveCbcCall(resolver, ref);
        }
    }

    // Foreign definition contains only fixed parameters but in call site of vararg function
    // there can be also additional arguments.
    // Definition signature: <named_0>, ..., <named_n>
    // Reference  signature: <named_0>, ..., <named_n>, <vastart>, <varg_0>, ..., <varg_m>
    //
    // Note: frontend doesn't put attribute [vararg] for methods in CHIR, so it's problematic to add
    // vararg label to the end of method definition signature for checks here.
    static bool IsVarArgSigCompatible(Term defSig, Term refSig)
    {
        if (defSig.Subterm(defSig.GetLength() - 1) != refSig.Subterm(refSig.GetLength() - 1)) {
            // Different return types
            return false;
        }
        int idx = 0;
        while (refSig.Subterm(idx).GetKind() != TermKind::VARARGLABEL) {
            ASSERT(idx < defSig.GetLength() - 1);
            ASSERT(idx < refSig.GetLength() - 1);
            if (defSig.Subterm(idx) != refSig.Subterm(idx)) {
                return false;
            }
            idx++;
        }
        return true;
    }
    /// The definition a method reference names: looked up among the type's own
    /// methods, then among the methods it inherits.
    ///
    /// FIXME: search in hierarchy.
    static std::optional<Image::Identifier<Image::MethodDefinition>> FindTargetMethod(
        Resolver& resolver, ResolvedMethodReference& ref, MethodSignature const& methodSig
    )
    {
        auto type = Decode::Read(resolver, ExtractTypeDefIdentifier(ref.refType));

        for (auto m : Decode::FindBucket(resolver, type.GetMethods(), ref.name)) {
            auto def = Decode::Read(resolver, m);
            auto sig = InstantiateABISignature(resolver, TermManager::Resolve(resolver, def.Signature()), ref.refType);

            if (sig == ref.signature) {
                return m;
            }
            if (methodSig.isVarArg && IsVarArgSigCompatible(sig, ref.signature)) {
                return m;
            }
        }

        for (auto m : Decode::Resolve(resolver, type.GetVirtualMethods())) {
            auto def  = Decode::Read(resolver, m);
            auto name = Decode::Read(resolver, def.Name());
            auto sig  = InstantiateABISignature(resolver, TermManager::Resolve(resolver, def.Signature()), ref.refType);
            if (name == ref.name && sig == ref.signature) {
                return m;
            }
        }

        LOGS_ERROR(log, resolver, "Failed to resolve method {}.{}{}", ref.refType, ref.name, ref.signature);
        return std::nullopt;
    }

    /// Turns one entry of a machine-code method's reference list into the method
    /// it denotes.
    ///
    /// A machine-code method has no body, so its references are not reachable by
    /// walking the unit: they are listed in its `AotCode` metadata, and this is
    /// how one of them is read back.
    static std::optional<Image::Identifier<Image::MethodDefinition>> ResolveAotTarget(
        Resolver& resolver, Image::FileId fileId, uint32_t refIndex
    )
    {
        auto ident = RefIdentifier<Image::MethodReference>(Image::RefId<Image::MethodReference>(refIndex), fileId);
        auto ref   = ResolveReference(resolver.session, resolver.termManager, ident);
        if (!ref.isResolved) {
            return std::nullopt;
        }

        auto method = FindTargetMethod(resolver, ref, ConstructSignature(resolver, ref));
        if (!method.has_value()) {
            LOGS_ERROR(log, resolver, "Failed to resolve method {}.{}{}", ref.refType, ref.name, ref.signature);
        }
        return method;
    }

    /// Writes the slots one machine-code method reads, and returns its body.
    ///
    /// A method is resolved the first time one of its slots is entered, and its
    /// body starts right after that, so the slots its own code reaches through
    /// have to be ready by then. Only those are filled: the numbering is shared
    /// by the whole unit, but a method that calls into another one relies on
    /// that callee resolving its own references in turn -- every call goes back
    /// through the engine, which is what makes this safe.
    ///
    /// Slots are claimed against zero, so a method whose slots are already
    /// filled, or being filled, does not repeat the work.
    static char const* FillAotMethod(Resolver& resolver, Image::Identifier<Image::MethodDefinition> methodId)
    {
        auto& session = resolver.session;
        auto fileId   = methodId.GetFileId();
        auto unit     = Aot::FindUnit(fileId);
        if (unit == nullptr || unit->file == nullptr) {
            return nullptr;
        }

        auto aot = Decode::Read(session, methodId).GetAotCode();
        if (!aot.has_value()) {
            return nullptr;
        }

        auto body = Aot::BodyAddress(*unit, aot->defIndex);
        auto& fuhs = Interpretation::FunctionHandleManager::Of(session);

        for (auto& entry : aot->funcs) {
            auto target = ResolveAotTarget(resolver, fileId, entry.refIndex);
            if (!target.has_value()) {
                continue;
            }

            auto fuh = fuhs.AcquireTagged(session, *target);
            auto base = std::visit([](auto* handle) -> void* { return &handle->base; }, fuh);
            if (!Aot::BeginFill(*unit, entry.nativeIndex, base)) {
                continue;
            }

            // TODO: give the unit its own trampolines, so that the slot index
            // identifies the callee and no process-wide pool is needed.
            auto trampoline = fuhs.GetFunctionPtrForDirectCall(fuh);
            reinterpret_cast<std::atomic<void*>*>(Aot::FuncSlot(*unit, entry.nativeIndex))
                ->store(trampoline, std::memory_order_release);
            LOG_TRACE(
                RTSupport::Log::rt,
                "aot: unit \"{}\" slot {} -> reference {}",
                unit->packageName,
                entry.nativeIndex,
                entry.refIndex
            );
        }

        return body;
    }

    static std::optional<DirectCall::Content> ResolveAotDirectCall(Resolver& resolver, ResolvedMethodReference& ref)
    {
        auto fileId = resolver.method.GetFileId();
        auto data   = Decode::GetAotData<Image::DirectCallAotData>(resolver, ref.identifier);

        auto linkageName = Decode::Read(resolver, data.linkangeName);
        auto funcPtr     = resolver.session.GetEngine().Dependencies().At(fileId).FindSymbol(linkageName);

        if (!funcPtr) {
            log.Log(Logging::Level::FATAL, [linkageName](Stream::Output& stream) {
                stream << "not found function: " << linkageName << Stream::endl;
            });
            return std::nullopt;
        }

        auto sig = ConstructSignature(resolver, ref);

        /// FIXME: choose proper adapter based on signature (abi)
        DirectCall::CallData callData = DirectCall::Compiled {
            .funcPtr    = reinterpret_cast<uintptr_t>(funcPtr),
            .isForeign  = false,
        };

        auto refType = resolver.Wrap(ref.refType);
        return DirectCall::Content { refType, ref.name, std::move(sig), callData };
    }

    static std::optional<DirectCall::Content> ResolveCall(Resolver& resolver, Index<DirectCall> id)
    {
        auto ref = ResolveReference(resolver, id);
        if (!ref.isResolved) {
            return std::nullopt;
        }

        if (ref.flags.Is(Image::MethodRefFlag::CJN_AOT)) {
            return ResolveAotDirectCall(resolver, ref);
        }

        auto methodSig = ConstructSignature(resolver, ref);
        auto method = FindTargetMethod(resolver, ref, methodSig);

        if (!method.has_value()) {
            return std::nullopt;
        }

        auto defFlags = Decode::Read(resolver, method.value()).GetFlags();
        auto refType  = resolver.Wrap(ref.refType);

        // A self-AOT method has no bytecode to interpret: its slots are filled
        // here, at the one point that knows the call site, and the body is
        // entered directly. Calls the body itself makes go through the
        // trampolines, so they resolve on their own.
        if (defFlags.Is(Image::MethodFlag::AOT)) {
            auto body = FillAotMethod(resolver, method.value());
            if (body == nullptr) {
                LOGS_ERROR(log, resolver, "failed to locate machine code of {}", method.value());
                return std::nullopt;
            }
            DirectCall::CallData data = DirectCall::Compiled {
                .funcPtr   = reinterpret_cast<uintptr_t>(body),
                .isForeign = false,
            };
            return DirectCall::Content { refType, ref.name, std::move(methodSig), data };
        }

        auto fuh = Interpretation::FunctionHandleManager::Of(resolver.session).AcquireTagged(resolver, method.value());
        // TODO: simplify
        if (auto* staticFuh = std::get_if<Interpretation::StaticFunctionHandle*>(&fuh)) {
            auto fuh                  = *staticFuh;
            DirectCall::CallData data = DirectCall::Compiled {
                .funcPtr    = reinterpret_cast<uintptr_t>(fuh->function),
                .isForeign  = defFlags.Is(Image::MethodFlag::FOREIGN),
            };
            return DirectCall::Content { refType, ref.name, std::move(methodSig), data };
        } else {
            auto dynFuh               = std::get<Interpretation::DynamicFunctionHandle*>(fuh);
            DirectCall::CallData data = dynFuh;
            return DirectCall::Content { refType, ref.name, std::move(methodSig), data };
        }
    }

    static std::optional<InstanceField::Content> ResolveIndexedElement(Resolver& resolver, Type refType, Type origRefType, uint32_t idx)
    {
        auto term = refType.term;
        switch (term.GetKind()) {
            case TermKind::CANGJIE_ARRAY: {
                auto elemTerm = term.Subterm(0);
                auto elemSize = resolver.fieldManager->GetAlignedFlatSize(elemTerm);
                if (!elemSize.has_value()) {
                    return std::nullopt;
                }
                auto offset = RTSupport::MetaInfo::ArrayBodyOffset() + (idx) * elemSize.value();
                auto fieldType = Type(elemTerm, resolver);
                return InstanceField::Content {
                    .refType   = refType,
                    .fieldType = fieldType,
                    .ordinal   = idx,
                    .offset    = offset,
                    .name      = "<array>",
                };
            }
            case TermKind::TUPLE:
            case TermKind::PACKED_TUPLE_HACK: {
                ASSERT(idx < term.GetLength());
                auto optLayout = resolver.fieldManager->GetLayout(term);
                if (!optLayout) {
                    return std::nullopt;
                }
                auto layout    = *optLayout;
                auto offset    = layout->fields[idx].offset;
                auto fieldType = Type(term.Subterm(idx), resolver);
                return InstanceField::Content {
                    .refType   = origRefType,
                    .fieldType = fieldType,
                    .ordinal   = idx,
                    .offset    = offset,
                    .name      = "<tuple>",
                };
            }
            case TermKind::VARRAY: {
                if (idx >= VArrayTermId(term).GetNum())
                    return std::nullopt;
                auto elemSize = resolver.fieldManager->GetAlignedFlatSize(term.Subterm(0));
                if (!elemSize.has_value()) {
                    return std::nullopt;
                }
                auto offset    = idx * elemSize.value();
                auto fieldType = Type(term.Subterm(0), resolver);
                return InstanceField::Content {
                    .refType   = origRefType,
                    .fieldType = fieldType,
                    .ordinal   = idx,
                    .offset    = offset,
                    .name      = "<varray>",
                };
            }
            default: FATAL("Unexpected kind %d", term.GetKind());
        }
    }
};

char const* PrepareAotBody(Resolver& resolver, Image::Identifier<Image::MethodDefinition> method)
{
    return ResolverProxy::FillAotMethod(resolver, method);
}

std::optional<VirtualCall> Resolver::Query(Index<VirtualCall> id)
{
    if (auto opt = ResolverProxy::ProbeCache(id, dynamicCalls); opt.has_value()) {
        return VirtualCall { opt.value() };
    }
    if (auto opt = ResolverProxy::ResolveCall(*this, id); opt.has_value()) {
        auto res = session.Allocator().New<VirtualCall::Content>(opt.value());
        dynamicCalls.insert({ id.GetValue(), res });
        return VirtualCall { res };
    }
    return std::nullopt;
}

std::optional<InterfaceCall> Resolver::Query(Index<InterfaceCall> id)
{
    if (auto opt = ResolverProxy::ProbeCache(id, interfaceCalls); opt.has_value()) {
        return InterfaceCall { opt.value() };
    }
    if (auto opt = ResolverProxy::ResolveCall(*this, id); opt.has_value()) {
        auto res = session.Allocator().New<InterfaceCall::Content>(opt.value());
        interfaceCalls.insert({ id.GetValue(), res });
        return InterfaceCall { res };
    }
    return std::nullopt;
}

std::optional<DirectCall> Resolver::Query(Index<DirectCall> id)
{
    if (auto opt = ResolverProxy::ProbeCache(id, directCalls); opt.has_value()) {
        return DirectCall { opt.value() };
    }
    if (auto opt = ResolverProxy::ResolveCall(*this, id); opt.has_value()) {
        auto res = session.Allocator().New<DirectCall::Content>(opt.value());
        directCalls.insert({ id.GetValue(), res });
        return DirectCall { res };
    }
    return std::nullopt;
}

std::optional<InstanceField> Resolver::Query(Index<InstanceField> id)
{
    if (auto opt = ResolverProxy::ProbeCache(id, instanceFields); opt.has_value()) {
        return InstanceField { opt.value() };
    }
    if (auto opt = ResolverProxy::ResolveField(*this, id); opt.has_value()) {
        auto res = session.Allocator().New<InstanceField::Content>(opt.value());
        instanceFields.insert({ id.GetValue(), res });
        return InstanceField { res };
    }
    return std::nullopt;
}

std::optional<StaticField> Resolver::Query(Index<StaticField> id)
{
    if (auto opt = ResolverProxy::ProbeCache(id, staticFields); opt.has_value()) {
        return StaticField { opt.value() };
    }
    if (auto opt = ResolverProxy::ResolveField(*this, id); opt.has_value()) {
        auto res = session.Allocator().New<StaticField::Content>(opt.value());
        staticFields.insert({ id.GetValue(), res });
        return StaticField { res };
    }
    return std::nullopt;
}

std::optional<Type> Resolver::QueryElement(Type refType)
{
    auto term = refType.term;
    switch (term.GetKind())
    {
    case TermKind::VARRAY:
    case TermKind::CANGJIE_ARRAY: {
        return Type(term.Subterm(0), this);
    }
    default:
        FATAL("Unexpected kind %d", term.GetKind());
    }
    return std::nullopt;
}

std::optional<Type> Resolver::QueryFutureByFunctional(Index<Type> id)
{
    auto optFunctional = Query(id);
    if (!optFunctional.has_value()) {
        return std::nullopt;
    }
    auto term = optFunctional->term;
    ASSERT(term.GetKind() == TermKind::FUNCTIONAL);
    ASSERT(term.GetLength() > 0);
    auto retType = term.Subterm(term.GetLength() - 1);

    Utils::Vector<Term> subterms;
    subterms.PushBack(retType);
    auto futureType = termManager.NewAotTerm(session, "std.core:Future", subterms, true);
    return Type(futureType, this);
}

Type Resolver::Wrap(Term term) { return Type(term, this); }

std::optional<Type> Resolver::Query(Index<Type> id)
{
    // terms are being cached on different level
    auto ident = RefIdentifier<Term>(id, method.GetFileId());
    auto term  = termManager.Resolve(session, ident);
    if (term.GetKind() == TermKind::UNDEFINED) {
        return std::nullopt;
    }
    return Type(term, this);
}

std::string_view Resolver::QueryString(uint32_t stringOffs)
{
    using namespace Image;
    return Reader::Read(session, Image::Identifier(Offset<String>(stringOffs), method.GetFileId()));
}

std::optional<RTSupport::TypeInfo> Resolver::GetTypeInfo(Type type)
{
    return tiManager.AcquireTypeInfo(session, type.term);
}

Stream::Output& operator<<(Stream::Output& stream, Type const& type)
{
    type.term.GetName(type.resolver->session, stream);
    return stream;
}

Stream::Output& operator<<(Stream::Output& out, MethodSignature const& sig)
{
    Stream::ResolvingOutput stream(sig.resolver->session, out);
    stream << "(";
    auto sep = " ";
    for (auto t : sig.Params()) {
        stream << sep << t;
        sep = ", ";
    }
    stream << ")";
    stream << sig.ResType();
    return out;
}

Stream::Output& operator<<(Stream::Output& stream, DirectCall const& call)
{
    stream << call->refType << '.' << call->name << call->signature;
    return stream;
}

Stream::Output& operator<<(Stream::Output& stream, VirtualCall const& call)
{
    stream << call->refType << '.' << call->name << call->signature;
    return stream;
}

Stream::Output& operator<<(Stream::Output& stream, InterfaceCall const& call)
{
    stream << call->refType << '.' << call->name << call->signature;
    return stream;
}

Stream::Output& operator<<(Stream::Output& stream, InstanceField const& field)
{
    stream << field->refType << '.' << field->name << '.' << field->fieldType;
    return stream;
}

Stream::Output& operator<<(Stream::Output& stream, StaticField const& field)
{
    stream << field->refType << '.' << field->name << '.' << field->fieldType;
    return stream;
}

Type MethodSignature::ResType() const { return Type(term.Subterm(term.GetLength() - 1), resolver); }

Utils::Span<Term> MethodSignature::Params() const
{
    auto subterms = term.SubTerms();
    return Utils::Span(subterms.Data(), subterms.Size() - 1);
}

uint32_t MethodSignature::ParamCount() const { return term.GetLength() - 1; }

} // namespace Resolution
