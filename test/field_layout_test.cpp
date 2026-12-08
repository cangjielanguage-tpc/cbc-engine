#include <gtest/gtest.h>

#include <cstdint>
#include <optional>

#include "engine/engine.h"
#include "engine/field_layout.h"
#include "engine/terms.h"
#include "engine/typeinfo_manager.h"
#include "mock/interpreter.h"
#include "utils/vector.h"

namespace {

class FixedTypeInfoManager final : public Engine::TypeInfoManager {
public:
    explicit FixedTypeInfoManager(RTSupport::TypeInfo tupleTypeInfo) : tupleTypeInfo(tupleTypeInfo) {}

    Engine::GlobalTerm AcquireTerm(Engine::Session&, RTSupport::TypeInfo) override
    {
        return Engine::Term::Predefined(Engine::TermKind::NIL);
    }

    std::optional<RTSupport::TypeInfo> AcquireTypeInfo(Engine::Session&, Engine::GlobalTerm term) override
    {
        if (term.GetKind() == Engine::TermKind::TUPLE) {
            return tupleTypeInfo;
        }
        return std::nullopt;
    }

private:
    RTSupport::TypeInfo tupleTypeInfo;
};

Engine::Term MakeTuple(Engine::Session& session)
{
    auto& terms    = Engine::TermManager::Of(session);
    auto reference = terms.NewAotTerm(session, "test.Reference", {}, true);
    Utils::Vector<Engine::Term> subterms;
    subterms.PushBack(Engine::Term::Predefined(Engine::TermKind::I32));
    subterms.PushBack(reference);
    return terms.NewTermWithId(
        session,
        Engine::TagTermId(Engine::TermKind::TUPLE),
        false,
        subterms
    );
}

TEST(FieldLayoutTest, TupleUsesTypeInfoAlignment)
{
    Engine::Loader loader;
    Engine::Session session(loader.Build());
    TestTypeInfo tupleTypeInfo(16, 8, { 8 });
    FixedTypeInfoManager typeInfoManager { RTSupport::TypeInfo(&tupleTypeInfo) };
    auto layouts = Engine::FieldLayoutManager::New(session, typeInfoManager);
    auto tuple   = MakeTuple(session);

    EXPECT_EQ(layouts->GetFlatSize(tuple), 16u);
    EXPECT_EQ(layouts->GetFlatAlignment(tuple), 8u);

    auto layout = layouts->GetLayout(tuple);
    ASSERT_NE(layout, nullptr);
    auto content = layout;
    ASSERT_TRUE(content->desc.size.has_value());
    EXPECT_EQ(content->desc.size.value(), 16u);
    EXPECT_EQ(content->desc.alignment, 8u);
    ASSERT_EQ(content->fields.Size(), 2u);
    EXPECT_EQ(content->fields[0].offset, 0u);
    EXPECT_EQ(content->fields[1].offset, 8u);
}

TEST(FieldLayoutTest, TupleReferenceOffsetsIncludeContainingDisplacement)
{
    Engine::Loader loader;
    Engine::Session session(loader.Build());
    TestTypeInfo tupleTypeInfo(16, 8, { 8 });
    FixedTypeInfoManager typeInfoManager { RTSupport::TypeInfo(&tupleTypeInfo) };
    auto layouts = Engine::FieldLayoutManager::New(session, typeInfoManager);
    auto tuple   = MakeTuple(session);

    Utils::Vector<uint32_t> referenceOffsets;
    layouts->FillRefOffsets(tuple, referenceOffsets, 8);

    ASSERT_EQ(referenceOffsets.Size(), 1u);
    EXPECT_EQ(referenceOffsets[0], 16u);
}

TEST(FieldLayoutTest, InheritedFieldsKeepBaseOrderAndShareStorage)
{
    using Layout = Engine::FieldLayout;
    Engine::Arena arena;
    Layout::Entry baseEntries[] = { { std::nullopt, Engine::Term::Predefined(Engine::TermKind::I32), 0u },
                                    { std::nullopt, Engine::Term::Predefined(Engine::TermKind::I64), 8u } };
    Layout::Entry childEntry { std::nullopt, Engine::Term::Predefined(Engine::TermKind::I8), 16u };
    Layout base { .fields     = arena.Copy(Utils::Span<Layout::Entry const>(baseEntries, 2)),
                  .desc       = { 16u, 8 },
                  .fieldCount = 2 };
    Layout middle { .desc = base.desc, .fieldCount = 2 };
    Layout child { .fields     = arena.Copy(Utils::Span<Layout::Entry const>(&childEntry, 1)),
                   .desc       = { 24u, 8 },
                   .fieldCount = 3 };
    Layout const* hierarchy[] = { &base, &middle, &child };
    base.hierarchy            = { hierarchy, 1 };
    middle.hierarchy          = { hierarchy, 2 };
    child.hierarchy           = { hierarchy, 3 };
    ASSERT_EQ(child.Fields().Size(), 3u);
    EXPECT_EQ(child.fields.Size(), 1u);
    size_t ordinal                        = 0;
    uint32_t expectedOffsets[]            = { 0, 8, 16 };
    Layout::Entry const* expectedFields[] = { &base.fields[0], &base.fields[1], &child.fields[0] };
    for (auto const& field : child.Fields()) {
        ASSERT_LT(ordinal, 3u);
        EXPECT_EQ(&field, expectedFields[ordinal]);
        EXPECT_EQ(field.offset, expectedOffsets[ordinal++]);
    }
    EXPECT_EQ(ordinal, 3u);
    Layout empty;
    EXPECT_FALSE(empty.Fields().begin() != empty.Fields().end());
}

TEST(FieldLayoutTest, IterationVisitsEveryPopulatedAncestor)
{
    using Layout            = Engine::FieldLayout;
    Layout::Entry entries[] = { { std::nullopt, Engine::Term::Predefined(Engine::TermKind::I32), 0u },
                                { std::nullopt, Engine::Term::Predefined(Engine::TermKind::I32), 4u },
                                { std::nullopt, Engine::Term::Predefined(Engine::TermKind::I32), 8u },
                                { std::nullopt, Engine::Term::Predefined(Engine::TermKind::I32), 12u },
                                { std::nullopt, Engine::Term::Predefined(Engine::TermKind::I32), 16u } };
    Layout base { .fields = { entries, 2 }, .fieldCount = 2 };
    Layout middle { .fields = { entries + 2, 2 }, .fieldCount = 4 };
    Layout child { .fields = { entries + 4, 1 }, .fieldCount = 5 };
    Layout emptyChild { .fieldCount = 5 };
    Layout emptyRoot;
    Layout const* hierarchy[] = { &emptyRoot, &base, &middle, &child, &emptyChild };
    emptyRoot.hierarchy       = { hierarchy, 1 };
    base.hierarchy            = { hierarchy, 2 };
    middle.hierarchy          = { hierarchy, 3 };
    child.hierarchy           = { hierarchy, 4 };
    emptyChild.hierarchy      = { hierarchy, 5 };
    for (auto* content : { &base, &middle, &child, &emptyChild }) {
        size_t ordinal = 0;
        for (auto const& field : content->Fields()) {
            ASSERT_LT(ordinal, content->fieldCount);
            EXPECT_EQ(&field, &entries[ordinal]);
            ++ordinal;
        }
        EXPECT_EQ(ordinal, content->fieldCount);
    }
}

} // namespace
