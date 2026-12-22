#include "cbc_print.h"
#include "cbc_segment.h"
#include "cbc_validate.h"
#include "expr_validate.h"
#include <gtest/gtest.h>
#include <initializer_list>
#include <string>

class MethodMetadataTest : public testing::Test {
protected:
    Arena arena {};
    CbcEncoder encoder {};
    CbcSegment segment {};
    Entity empty;
    static constexpr Entity absent = ILLEGAL_ENTITY;

    void SetUp() override
    {
        cbc_encoder_init(&encoder, &arena);
        cbc_segment_init(&segment, &encoder);
        empty = List({});
        for (char const* name : { "start", "state", "end", "handler" }) {
            cbc_emit_bind(&segment, name);
            if (std::string(name) == "state") {
                cbc_emit_bind(&segment, "alias");
            }
            cbc_emit_movi(&segment, CBC_WIDTH_64, 1, 0);
        }
    }

    void TearDown() override
    {
        arena_free(&arena);
    }

    Entity List(std::initializer_list<Entity> values)
    {
        return cbc_encode_list(&encoder, values.begin(), values.size());
    }

    Entity Number(uint64_t value)
    {
        return cbc_encode_intern_inum(&encoder, value);
    }

    Entity Code(Entity exceptions, Entity metadata, uint64_t slots = 2)
    {
        Entity zero = Number(0);
        return cbc_encode_cons_method_code_with_metadata(
            &encoder,
            cbc_segment_finish(&segment),
            Number(slots),
            zero,
            zero,
            zero,
            zero,
            empty,
            empty,
            exceptions,
            metadata
        );
    }

    Entity Region(char const* start, char const* end, char const* target)
    {
        return cbc_encode_exception_region(&encoder, start, end, target);
    }

    Entity Metadata(
        char const* position,
        Entity refsMask   = absent,
        Entity refsSlots  = absent,
        Entity stackMask  = absent,
        Entity stackSlots = absent,
        Entity pairs      = absent,
        Entity line       = absent
    )
    {
        return cbc_encode_code_metadata(&encoder, position, refsMask, refsSlots, stackMask, stackSlots, pairs, line);
    }

    Entity Gc(char const* position, uint16_t mask, Entity roots, Entity pairs)
    {
        return Metadata(position, Number(mask), roots, absent, absent, pairs);
    }

    Entity Stack(char const* position, uint16_t mask, Entity slots)
    {
        return Metadata(position, absent, absent, Number(mask), slots);
    }

    CbcValidationStatus Validate(Entity entity)
    {
        EXPECT_EQ(EXPR_VALID, expr_validate(&encoder.exprs_universe, entity, nullptr, nullptr, nullptr));
        return cbc_validate(&encoder.exprs_universe, entity, nullptr, nullptr);
    }

    std::string Print(Entity entity)
    {
        char const* text = nullptr;
        size_t size      = 0;
        EXPECT_EQ(EXPR_OK, cbc_print_string(&encoder.exprs_universe, entity, nullptr, &arena, &text, &size));
        return std::string(text, size);
    }
};

TEST_F(MethodMetadataTest, DefaultConstructorUsesEmptyMetadata)
{
    Entity zero = Number(0);
    Entity code =
        cbc_encode_cons_method_code(&encoder, cbc_segment_finish(&segment), zero, zero, zero, zero, zero, empty, empty);
    EXPECT_EQ(Code(empty, empty, 0), code);
    EXPECT_EQ(CBC_VALID, Validate(code));
}

TEST_F(MethodMetadataTest, CompleteMetadataValidatesAndPrints)
{
    Entity pair  = cbc_encode_derived_pointer(&encoder, 1, 15);
    Entity entry = Metadata(
        "state", Number(2), List({ Number(0) }), Number(8192), List({ Number(0) }), List({ pair }), Number(42)
    );
    Entity code = Code(List({ Region("start", "end", "handler") }), List({ entry }));
    EXPECT_EQ(CBC_VALID, Validate(code));
    std::string text = Print(code);
    for (char const* field : { "exception.region",
                               "code.metadata",
                               "derived.pointer",
                               "prop.position state",
                               "prop.live.refs.mask 2",
                               "prop.live.refs.slots (0)",
                               "prop.live.stack.mask 8192",
                               "prop.live.stack.slots (0)",
                               "prop.source.line 42" }) {
        EXPECT_NE(std::string::npos, text.find(field)) << field;
    }
    EXPECT_EQ(std::string::npos, text.find("gc.maps"));
    EXPECT_EQ(std::string::npos, text.find("stack.maps"));
}

TEST_F(MethodMetadataTest, AllSixFieldsAreIndependentlyOptional)
{
    for (unsigned field = 0; field < 6; field++) {
        Entity values[] = { absent, absent, absent, absent, absent, absent };
        values[field]   = field == 1 || field == 3 || field == 4 ? empty : Number(0);
        Entity entry    = Metadata("state", values[0], values[1], values[2], values[3], values[4], values[5]);
        EXPECT_EQ(CBC_VALID, Validate(Code(empty, List({ entry }))));
    }
    Entity entry = Metadata("state");
    EXPECT_EQ(CBC_VALID, Validate(Code(empty, List({ entry }))));
    EXPECT_EQ(std::string::npos, Print(entry).find("prop.live."));
    EXPECT_EQ(std::string::npos, Print(entry).find("prop.source.line"));
    EXPECT_NE(entry, Metadata("state", Number(0), empty));
}

TEST_F(MethodMetadataTest, SourceLinesPreserveZeroAndCheckRangeAndType)
{
    for (uint64_t line : { UINT64_C(0), UINT64_C(42), UINT64_C(4294967295) }) {
        EXPECT_EQ(
            CBC_VALID,
            Validate(Code(empty, List({ Metadata("state", absent, absent, absent, absent, absent, Number(line)) })))
        );
    }
    EXPECT_EQ(
        CBC_INVALID_VALUE,
        Validate(Metadata("state", absent, absent, absent, absent, absent, Number(UINT64_C(4294967296))))
    );
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(Metadata("state", absent, absent, absent, absent, absent, empty)));
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(Metadata("state", encoder.tags[CBC_NONE])));
}

TEST_F(MethodMetadataTest, UnboundMetadataLabelsAreMethodLocal)
{
    EXPECT_EQ(CBC_UNBOUND_LABEL, Validate(Code(List({ Region("missing", "end", "handler") }), empty)));
    EXPECT_EQ(CBC_UNBOUND_LABEL, Validate(Code(empty, List({ Metadata("missing") }))));
    cbc_segment_clear(&segment);
    EXPECT_EQ(CBC_UNBOUND_LABEL, Validate(Code(empty, List({ Metadata("state") }))));
}

TEST_F(MethodMetadataTest, ExceptionOrderingIdentityAndAliasedPositions)
{
    for (Entity region :
         { Region("end", "start", "handler"), Region("start", "end", "start"), Region("state", "end", "alias") }) {
        EXPECT_EQ(CBC_INVALID_COMBINATION, Validate(Code(List({ region }), empty)));
    }
    EXPECT_EQ(CBC_VALID, Validate(Code(List({ Region("start", "start", "handler") }), empty)));
    EXPECT_EQ(CBC_VALID, Validate(Code(List({ Region("start", "end", "end") }), empty)));
    EXPECT_EQ(CBC_VALID, Validate(Code(List({ Region("state", "alias", "handler") }), empty)));
    EXPECT_EQ(CBC_VALID, Validate(Code(List({ Region("start", "state", "alias") }), empty)));
}

TEST_F(MethodMetadataTest, ExceptionOverlapRulesMatchCompiler)
{
    cbc_emit_bind(&segment, "later");
    cbc_emit_movi(&segment, CBC_WIDTH_64, 1, 0);
    cbc_emit_bind(&segment, "other");
    Entity outer = Region("start", "handler", "later");
    EXPECT_EQ(CBC_VALID, Validate(Code(List({ outer, Region("state", "end", "other") }), empty)));
    EXPECT_EQ(CBC_INVALID_COMBINATION, Validate(Code(List({ outer, Region("state", "later", "other") }), empty)));
    EXPECT_EQ(
        CBC_VALID, Validate(Code(List({ Region("start", "end", "other"), Region("state", "later", "other") }), empty))
    );
}

TEST_F(MethodMetadataTest, PositionsRejectDuplicateAndAliasLabelsAcrossComponents)
{
    for (char const* name : { "state", "alias" }) {
        EXPECT_EQ(
            CBC_INVALID_COMBINATION,
            Validate(Code(empty, List({ Gc("state", 0, empty, empty), Stack(name, 0, empty) })))
        );
    }
    EXPECT_EQ(CBC_VALID, Validate(Code(empty, List({ Gc("state", 0, empty, empty), Stack("end", 0, empty) }))));
}

TEST_F(MethodMetadataTest, RegisterMasksExcludeZeroRegisterAndAccumulator)
{
    for (uint16_t mask : { 1, 0x4000, 0xffff }) {
        EXPECT_EQ(CBC_INVALID_VALUE, Validate(Gc("state", mask, empty, empty)));
        EXPECT_EQ(CBC_INVALID_VALUE, Validate(Stack("state", mask, empty)));
    }
    EXPECT_EQ(CBC_VALID, Validate(Code(empty, List({ Stack("state", 0x2000, empty) }))));
}

TEST_F(MethodMetadataTest, BothSlotListsUseRawSlotIndicesAndMethodBounds)
{
    EXPECT_EQ(
        CBC_VALID,
        Validate(
            Code(empty, List({ Metadata("state", Number(0), List({ Number(0) }), Number(0), List({ Number(0) })) }), 1)
        )
    );
    for (bool stack : { false, true }) {
        Entity entry = stack ? Stack("state", 0, List({ Number(1) })) : Gc("state", 0, List({ Number(1) }), empty);
        EXPECT_EQ(CBC_INVALID_VALUE, Validate(Code(empty, List({ entry }), 1)));
    }
    EXPECT_EQ(CBC_VALID, Validate(Code(empty, List({ Stack("state", 8192, empty) }), 0)));
}

TEST_F(MethodMetadataTest, DuplicateAndNonNumericSlotsAreRejected)
{
    Entity text = cbc_encode_intern_string(&encoder, "bad", 3);
    for (bool stack : { false, true }) {
        for (auto slots : { List({ Number(0), Number(0) }), List({ text }), List({ Number(65536) }) }) {
            Entity entry = stack ? Stack("state", 0, slots) : Gc("state", 0, slots, empty);
            EXPECT_NE(CBC_VALID, Validate(entry));
        }
    }
}

TEST_F(MethodMetadataTest, DerivedPointersRequireUniqueNonRootDestinationAndRootBase)
{
    for (auto endpoints : { std::pair<uint32_t, uint32_t> { 1, 1 }, { 2, 3 }, { 1, 14 } }) {
        Entity pair = cbc_encode_derived_pointer(&encoder, endpoints.first, endpoints.second);
        EXPECT_EQ(
            CBC_INVALID_COMBINATION,
            Validate(Code(empty, List({ Gc("state", 2, List({ Number(0) }), List({ pair })) })))
        );
    }
    Entity pair = cbc_encode_derived_pointer(&encoder, 1, 15);
    EXPECT_EQ(CBC_INVALID_COMBINATION, Validate(Code(empty, List({ Gc("state", 2, empty, List({ pair, pair })) }))));
    EXPECT_EQ(
        CBC_VALID,
        Validate(Code(
            empty, List({ Gc("state", 0, List({ Number(0) }), List({ cbc_encode_derived_pointer(&encoder, 14, 1) })) })
        ))
    );
    EXPECT_EQ(
        CBC_INVALID_COMBINATION,
        Validate(Code(empty, List({ Metadata("state", absent, absent, absent, absent, List({ pair })) })))
    );
}

TEST_F(MethodMetadataTest, DerivedResourceBoundsAndZeroRegisterAreRejected)
{
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(cbc_encode_derived_pointer(&encoder, 0, 1)));
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(cbc_encode_derived_pointer(&encoder, 1, 0)));
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(cbc_encode_derived_pointer(&encoder, 1, 65550)));
    EXPECT_EQ(
        CBC_INVALID_VALUE,
        Validate(Code(empty, List({ Gc("state", 2, empty, List({ cbc_encode_derived_pointer(&encoder, 1, 16) })) })))
    );
    EXPECT_EQ(
        CBC_INVALID_VALUE,
        Validate(Code(empty, List({ Gc("state", 0, empty, List({ cbc_encode_derived_pointer(&encoder, 16, 1) })) })))
    );
}

TEST_F(MethodMetadataTest, MalformedSubtreesSkipContextualReadsSafely)
{
    EXPECT_EQ(CBC_INVALID_RECORD, Validate(Code(List({ Number(1) }), empty)));
    EXPECT_EQ(CBC_INVALID_RECORD, Validate(Code(empty, List({ Number(1) }))));
    EXPECT_EQ(CBC_INVALID_RECORD, Validate(Code(empty, List({ Gc("state", 0, empty, List({ Number(1) })) }))));
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(Code(empty, List({ Metadata("") }))));
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(Code(empty, List({ Gc("state", 0, Number(1), empty) }))));
}

TEST_F(MethodMetadataTest, PrintingDoesNotValidateMetadata)
{
    Entity code = Code(empty, List({ Gc("unbound", 0x4000, empty, empty) }));
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(code));
    EXPECT_NE(std::string::npos, Print(code).find("prop.position unbound"));
}
