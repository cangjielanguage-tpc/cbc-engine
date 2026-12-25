#pragma once

#include "engine/engine.h"
#include "engine/identifiers.h"
#include "engine/terms.h"
#include "utils/logger.h"
#include "utils/span.h"
#include <cstdint>
#include <optional>
#include <sys/types.h>
#include <unordered_map>

namespace Engine {

struct MethodTableEntry {
    Identifier<Image::MethodDefinition> method;
    Term genericContext;
    int methodNum;
    int subTableNum;
    int flatMethodNum;
};

class MethodTable {
public:
    enum class SlotState : uint8_t {
        ABSTRACT,
        CONCRETE,
        COLLISION
    };

    struct Entry {
        Identifier<Image::MethodDefinition> method;
        Term genericContext;
        Identifier<Image::MethodDefinition> contract;
        Term contractContext;
        SlotState state;
        bool inheritedWrapper = false;
    };

    struct Section {
        Term declaringType;
        Utils::Span<Entry> methods;
        bool isNominal;
        int start;
        int ordinal;

        int StartPos() const { return start; }

        int EndPos() const { return start + methods.Size(); }

        int Size() const { return methods.Size(); }

        int Num() const { return ordinal; }

        Term DeclaringType() const { return declaringType; }
    };

    struct Reference {
        std::string_view name;
        Term signature;
    };

    Utils::Span<Section const> Sections() const { return sections; }

    Utils::Span<Entry const> Entries() const { return entries; }

    int ClassCount() const { return classCount; }

    int InterfaceCount() const { return sections.Size() - classCount; }

    int EntryCount() const { return entries.Size(); }

    std::optional<MethodTableEntry> Resolve(Session& session, Reference const& reference) const;

private:
    friend struct MethodTableBuilder;
    Utils::Span<Section const> sections;
    Utils::Span<Entry> entries;
    int classCount = 0;
};

class TypeEnvironment {
public:
    explicit TypeEnvironment(Session& session) : session(session) {}

    TypeEnvironment(TypeEnvironment const&)            = delete;
    TypeEnvironment& operator=(TypeEnvironment const&) = delete;

    static TypeEnvironment& Of(Session& session);
    MethodTable const* GetMethodTable(Term type);
    bool IsSubtype(Term subject, Term supertype);

private:
    friend struct MethodTableBuilder;
    friend struct TypeEnvironmentTestAccess;

    enum class EdgeKind : uint8_t {
        SUPERCLASS,
        SUPERINTERFACE,
        EXTEND_INTERFACE
    };

    struct Bound {
        Term subject;
        Term supertype;
    };

    struct Extension {
        Identifier<Image::Extension> definition;
        Term context;
        Utils::Span<Term const> interfaces;
        Utils::Span<Bound const> bounds;
        bool active;
    };

    struct Node;

    struct Edge {
        struct Node* supertype;
        EdgeKind kind;
        Extension const* extension;
        Edge const* next;
    };

    struct Node {
        enum class BuildState : uint8_t { UNBUILT, BUILDING, FINISHED };

        enum : uint8_t {
            CYCLE_UNKNOWN  = 0,
            CYCLE_PENDING  = 1,
            CYCLE_DETECTED = 2,
            CYCLE_SAFE = 3,
        };

        Term type;
        Edge const* edges = nullptr;
        Utils::Span<Extension> extensions;
        MethodTable const* table = nullptr;
        BuildState buildState    = BuildState::UNBUILT;

        uint8_t cycleState = CYCLE_UNKNOWN;

        /// Link for constrained nodes list.
        struct Node* clink = nullptr;
    };

    static_assert(std::is_trivially_destructible_v<Node>);
    static_assert(std::is_trivially_destructible_v<Edge>);
    static_assert(std::is_trivially_destructible_v<Extension>);

    Node* Intern(Term type);
    bool CycleCheck(Node* node) const;
    void Discover(Node* node);
    Node* Complete(Term type);
    bool Reachable(Node* subject, Node* supertype) const;
    void AddEdge(Node* node, Term supertype, EdgeKind kind, Extension const* extension);
    void AddEdge(Node* node, Node* supertype, EdgeKind kind, Extension const* extension);
    MethodTable const* Build(Node* node);

    Session& session;
    Arena arena;
    std::unordered_map<Term, Node*, Term::Hasher> nodes;
    bool changed         = false;

    /// The set of all constrained nodes.
    Node* cnodes = nullptr;
};

static_assert(std::is_trivially_destructible_v<MethodTable>);
static_assert(std::is_trivially_destructible_v<MethodTable::Section>);
static_assert(std::is_trivially_destructible_v<MethodTable::Entry>);

/// Iterates over `s.nominal == true` sections first, and over the rest after
template <typename F, typename Sections>
inline void IteratePartitioned(Sections const& sections, F&& f)
{
    int idx = 0;
    for (bool nominal : { true, false }) {
        for (auto const& s : sections) {
            if (nominal == s.isNominal) {
                f(s, idx++);
            }
        }
    }
}

namespace Log {
extern Logging::Logger mt;
}
} // namespace Engine
