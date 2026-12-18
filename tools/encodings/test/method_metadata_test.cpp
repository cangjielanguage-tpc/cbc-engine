#include <gtest/gtest.h>
#include <initializer_list>
#include <string>
#include "cbc_segment.h"
#include "cbc_validate.h"
#include "expr_validate.h"
#include "cbc_print.h"

class MethodMetadataTest : public testing::Test {
protected:
    Arena arena{};
    CbcEncoder encoder{};
    CbcSegment segment{};
    Entity empty;
    void SetUp() override {
        cbc_encoder_init(&encoder, &arena);
        cbc_segment_init(&segment, &encoder);
        empty = List({});
        for (char const* name : {"start", "state", "end", "handler"}) {
            cbc_emit_bind(&segment, name);
            if (std::string(name) == "state") cbc_emit_bind(&segment, "alias");
            cbc_emit_movi(&segment, CBC_WIDTH_64, 1, 0);
        }
    }
    void TearDown() override { arena_free(&arena); }
    Entity List(std::initializer_list<Entity> values) {
        return cbc_encode_list(&encoder, values.begin(), values.size());
    }
    Entity Number(uint64_t value) { return cbc_encode_intern_inum(&encoder, value); }
    Entity Code(Entity exceptions, Entity gc, Entity stack, uint64_t slots = 2) {
        Entity zero = Number(0);
        return cbc_encode_cons_method_code_with_maps(&encoder, cbc_segment_finish(&segment),
            Number(slots), zero, zero, zero, zero, empty, empty, exceptions, gc, stack);
    }
    Entity Region(char const* start, char const* end, char const* target) {
        return cbc_encode_exception_region(&encoder, start, end, target);
    }
    Entity Gc(char const* position, uint16_t mask, Entity roots, Entity pairs) {
        return cbc_encode_gc_map(&encoder, position, mask, roots, pairs);
    }
    Entity Stack(char const* position, Entity resources) {
        return cbc_encode_stack_map(&encoder, position, resources);
    }
    CbcValidationStatus Validate(Entity entity) {
        EXPECT_EQ(EXPR_VALID, expr_validate(&encoder.exprs_universe, entity, nullptr, nullptr, nullptr));
        return cbc_validate(&encoder.exprs_universe, entity, nullptr, nullptr);
    }
    std::string Print(Entity entity) {
        char const* text = nullptr;
        size_t size = 0;
        EXPECT_EQ(EXPR_OK, cbc_print_string(&encoder.exprs_universe, entity, nullptr, &arena, &text, &size));
        return std::string(text, size);
    }
};

TEST_F(MethodMetadataTest, OldConstructorDefaultsToEmptyTables) {
    Entity zero = Number(0);
    Entity code = cbc_encode_cons_method_code(&encoder, cbc_segment_finish(&segment),
        zero, zero, zero, zero, zero, empty, empty);
    EXPECT_EQ(Code(empty, empty, empty, 0), code);
    EXPECT_EQ(CBC_VALID, Validate(code));
}

TEST_F(MethodMetadataTest, CompleteMetadataValidatesAndPrints) {
    Entity pair = cbc_encode_derived_pointer(&encoder, 1, 15);
    Entity code = Code(List({Region("start", "end", "handler")}),
        List({Gc("state", 2, List({Number(0)}), List({pair}))}),
        List({Stack("state", List({Number(13), Number(14)}))}));
    EXPECT_EQ(CBC_VALID, Validate(code));
    std::string text = Print(code);
    for (char const* field : {"exception.region", "gc.map", "derived.pointer", "stack.map",
         "prop.position state", "prop.register.mask 2", "prop.reference.slots (0)", "prop.resources (13 14)"}) {
        EXPECT_NE(std::string::npos, text.find(field)) << field;
    }
}

TEST_F(MethodMetadataTest, UnboundMetadataLabelsAreMethodLocal) {
    EXPECT_EQ(CBC_UNBOUND_LABEL, Validate(Code(List({Region("missing", "end", "handler")}), empty, empty)));
    EXPECT_EQ(CBC_UNBOUND_LABEL, Validate(Code(empty, List({Gc("missing", 0, empty, empty)}), empty)));
    EXPECT_EQ(CBC_UNBOUND_LABEL, Validate(Code(empty, empty, List({Stack("missing", empty)}))));
    cbc_segment_clear(&segment);
    EXPECT_EQ(CBC_UNBOUND_LABEL, Validate(Code(empty, List({Gc("state", 0, empty, empty)}), empty)));
}

TEST_F(MethodMetadataTest, ExceptionOrderingIdentityAndAliasedPositions) {
    for (Entity region : {Region("end", "start", "handler"), Region("start", "start", "handler"),
         Region("start", "end", "start"), Region("state", "end", "alias")}) {
        EXPECT_EQ(CBC_INVALID_COMBINATION, Validate(Code(List({region}), empty, empty)));
    }
    EXPECT_EQ(CBC_VALID, Validate(Code(List({Region("state", "alias", "handler")}), empty, empty)));
    EXPECT_EQ(CBC_VALID, Validate(Code(List({Region("start", "state", "alias")}), empty, empty)));
}

TEST_F(MethodMetadataTest, ExceptionOverlapRulesMatchCompiler) {
    cbc_emit_bind(&segment, "later");
    cbc_emit_movi(&segment, CBC_WIDTH_64, 1, 0);
    cbc_emit_bind(&segment, "other");
    Entity outer = Region("start", "handler", "later");
    EXPECT_EQ(CBC_VALID, Validate(Code(List({outer, Region("state", "end", "other")}), empty, empty)));
    EXPECT_EQ(CBC_INVALID_COMBINATION,
        Validate(Code(List({outer, Region("state", "later", "other")}), empty, empty)));
    EXPECT_EQ(CBC_VALID, Validate(Code(List({Region("start", "end", "other"),
        Region("state", "later", "other")}), empty, empty)));
}

TEST_F(MethodMetadataTest, MapPositionsRejectDuplicateAndAliasLabels) {
    for (char const* name : {"state", "alias"}) {
        EXPECT_EQ(CBC_INVALID_COMBINATION, Validate(Code(empty,
            List({Gc("state", 0, empty, empty), Gc(name, 0, empty, empty)}), empty)));
        EXPECT_EQ(CBC_INVALID_COMBINATION, Validate(Code(empty, empty,
            List({Stack("state", empty), Stack(name, empty)}))));
    }
    EXPECT_EQ(CBC_VALID, Validate(Code(empty,
        List({Gc("state", 0, empty, empty), Gc("end", 0, empty, empty)}), List({Stack("state", empty)}))));
}

TEST_F(MethodMetadataTest, RegisterMasksExcludeZeroRegisterAndAccumulator) {
    for (uint16_t mask : {1, 0x4000, 0xffff}) {
        EXPECT_EQ(CBC_INVALID_VALUE, Validate(Gc("state", mask, empty, empty)));
    }
    EXPECT_EQ(CBC_VALID, Validate(Code(empty, List({Gc("state", 0x2000, empty, empty)}), empty)));
}

TEST_F(MethodMetadataTest, RootAndHolderSlotBoundsUseDifferentNamespaces) {
    EXPECT_EQ(CBC_VALID, Validate(Code(empty, List({Gc("state", 0, List({Number(0)}), empty)}),
        List({Stack("state", List({Number(14)}))}), 1)));
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(Code(empty, List({Gc("state", 0, List({Number(1)}), empty)}), empty, 1)));
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(Code(empty, empty, List({Stack("state", List({Number(15)}))}), 1)));
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(Code(empty, empty, List({Stack("state", List({Number(14)}))}), 0)));
    EXPECT_EQ(CBC_VALID, Validate(Code(empty, empty, List({Stack("state", List({Number(13)}))}), 0)));
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(Stack("state", List({Number(0)}))));
}

TEST_F(MethodMetadataTest, DuplicateAndNonNumericRootsAndHoldersAreRejected) {
    Entity text = cbc_encode_intern_string(&encoder, "bad", 3);
    EXPECT_EQ(CBC_INVALID_COMBINATION, Validate(Gc("state", 0, List({Number(0), Number(0)}), empty)));
    EXPECT_EQ(CBC_INVALID_COMBINATION, Validate(Stack("state", List({Number(1), Number(1)}))));
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(Gc("state", 0, List({text}), empty)));
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(Stack("state", List({text}))));
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(Gc("state", 0, List({Number(65536)}), empty)));
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(Stack("state", List({Number(65550)}))));
}

TEST_F(MethodMetadataTest, DerivedPointersRequireUniqueNonRootDestinationAndRootBase) {
    for (auto endpoints : {std::pair<uint32_t, uint32_t>{1, 1}, {2, 3}, {1, 14}}) {
        Entity pair = cbc_encode_derived_pointer(&encoder, endpoints.first, endpoints.second);
        EXPECT_EQ(CBC_INVALID_COMBINATION,
            Validate(Code(empty, List({Gc("state", 2, List({Number(0)}), List({pair}))}), empty)));
    }
    Entity pair = cbc_encode_derived_pointer(&encoder, 1, 15);
    EXPECT_EQ(CBC_INVALID_COMBINATION,
        Validate(Code(empty, List({Gc("state", 2, empty, List({pair, pair}))}), empty)));
    EXPECT_EQ(CBC_VALID, Validate(Code(empty, List({Gc("state", 0, List({Number(0)}),
        List({cbc_encode_derived_pointer(&encoder, 14, 1)}))}), empty)));
}

TEST_F(MethodMetadataTest, DerivedResourceBoundsAndZeroRegisterAreRejected) {
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(cbc_encode_derived_pointer(&encoder, 0, 1)));
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(cbc_encode_derived_pointer(&encoder, 1, 0)));
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(cbc_encode_derived_pointer(&encoder, 1, 65550)));
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(Code(empty, List({Gc("state", 2, empty,
        List({cbc_encode_derived_pointer(&encoder, 1, 16)}))}), empty)));
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(Code(empty, List({Gc("state", 0, empty,
        List({cbc_encode_derived_pointer(&encoder, 16, 1)}))}), empty)));
}

TEST_F(MethodMetadataTest, MalformedSubtreesSkipContextualReadsSafely) {
    EXPECT_EQ(CBC_INVALID_RECORD, Validate(Code(List({Number(1)}), empty, empty)));
    EXPECT_EQ(CBC_INVALID_RECORD, Validate(Code(empty, List({Stack("state", empty)}), empty)));
    EXPECT_EQ(CBC_INVALID_RECORD, Validate(Code(empty, List({Gc("state", 0, empty, List({Number(1)}))}), empty)));
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(Code(empty, List({Gc("", 0, empty, empty)}), empty)));
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(Code(empty, List({Gc("state", 0, Number(1), empty)}), empty)));
}

TEST_F(MethodMetadataTest, PrintingDoesNotValidateMetadata) {
    Entity code = Code(empty, List({Gc("unbound", 0x4000, empty, empty)}), empty);
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(code));
    EXPECT_NE(std::string::npos, Print(code).find("prop.position unbound"));
}
