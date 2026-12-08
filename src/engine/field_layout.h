#pragma once

#include "engine/engine.h"
#include "engine/identifiers.h"
#include "engine/terms.h"
#include "engine/typeinfo_manager.h"
#include "utils/logger.h"
#include <cstdint>
#include <memory>

namespace Engine {

/// Full layout of fields for some type.
/// The layout could be partially built for some cases.
class FieldLayout {
public:
    struct Entry {
        std::optional<Identifier<Image::FieldDefinition>> definition;
        Term fieldType;
        std::optional<uint32_t> offset;
    };

    struct SizeDesc {
        std::optional<uint32_t> size{0};
        uint8_t alignment{1}; // required for records, for references - always 8.
    };

    Utils::Span<Entry const> fields;
    Utils::Span<FieldLayout const* const> hierarchy;
    SizeDesc desc {};
    size_t fieldCount = 0;

    class FieldsView {
    public:
        struct Sentinel {};

        class Iterator {
        public:
            explicit Iterator(FieldLayout const* content);

            Entry const& operator*() const { return content->hierarchy[level]->fields[index]; }

            Iterator& operator++();

            bool operator!=(Sentinel) const { return level < content->hierarchy.Size(); }

        private:
            FieldLayout const* content;
            int level = 0;
            int index = 0;
        };

        explicit FieldsView(FieldLayout const* content) : content(content) {}

        size_t Size() const { return content->fieldCount; }

        Iterator begin() const { return Iterator(content); }

        Sentinel end() const { return {}; }

    private:
        FieldLayout const* content;
    };

    FieldsView Fields() const { return FieldsView(this); }
};

static_assert(sizeof(FieldLayout::FieldsView::Iterator) <= 16);
static_assert(std::is_trivially_destructible_v<FieldLayout>);
static_assert(std::is_trivially_destructible_v<FieldLayout::Entry>);

class FieldLayoutManager {
public:
    static FieldLayoutManager& Of(Session& session);
    static std::unique_ptr<FieldLayoutManager> New(Session& session);
    static std::unique_ptr<FieldLayoutManager> New(Session& session, TypeInfoManager& typeInfoManager);

    /// Computes the layout of fields of the type provided by term.
    /// Expects only terms which are backed by TypeDefinition (classes and structs).
    ///
    /// Returns nullptr if the layout cannot be built (e.g. resolution failure).
    virtual FieldLayout const* GetLayout(Term term) = 0;

    /// The size of a field of given type and its alignment.
    virtual std::optional<uint32_t> GetFlatSize(Term term) = 0;

    /// The alignment of a field of given type and its alignment.
    virtual uint8_t GetFlatAlignment(Term term) = 0;

    /// The aligned size of a field of given type.
    virtual std::optional<uint32_t> GetAlignedFlatSize(Term term) = 0;

    /// Fills out the `offsets` vector with all reference offsets of a value of type `Term`.
    virtual void FillRefOffsets(Term term, Utils::Vector<uint32_t>& offsets, uint32_t disp) = 0;

    virtual ~FieldLayoutManager();
};

namespace Log {
/// Logger for field layout building and querying.
/// DEBUG - log field layout structure
/// INFO  - log queries of field layout
/// ERROR - log errors
extern Logging::Logger fields;
} // namespace Log

} // namespace Engine
