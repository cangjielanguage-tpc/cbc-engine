#include <cstring>
#include <gtest/gtest.h>
#include <initializer_list>
#include <vector>

#include "cbc_instruction_schema.h"
#include "cbc_instructions.h"
#include "cbc_validate.h"
#include "expr_validate.h"

class ValidationTest : public testing::Test {
protected:
    Arena arena {};
    CbcEncoder encoder {};
    ExprUniverse* universe = &encoder.exprs_universe;

    void SetUp() override
    {
        cbc_encoder_init(&encoder, &arena);
    }

    void TearDown() override
    {
        arena_free(&arena);
    }

    Entity List(std::initializer_list<Entity> values)
    {
        return cbc_encode_list(&encoder, values.begin(), values.size());
    }

    Entity String(char const* text)
    {
        return cbc_encode_intern_string(&encoder, text, std::strlen(text));
    }

    Entity RawSelector(CbcEncoder* target, CbcOperandKind kind, char const* text)
    {
        return cbc_encode_operand(target, kind, cbc_encode_intern_string(target, text, std::strlen(text)));
    }

    Entity Number(uint64_t value)
    {
        return cbc_encode_intern_inum(&encoder, value);
    }

    Entity Pair(Tag tag, Entity value)
    {
        return List({ cbc_encode_tag(&encoder, tag), value });
    }

    CbcValidationStatus Validate(Entity entity)
    {
        EXPECT_EQ(EXPR_VALID, expr_validate(universe, entity, nullptr, nullptr, nullptr));
        return cbc_validate(universe, entity, nullptr, nullptr);
    }
};

TEST_F(ValidationTest, ExpressionsVisitEveryOccurrenceAndReportSiblingErrors)
{
    Entity root = List({ ILLEGAL_ENTITY, Number(1), ILLEGAL_ENTITY });

    struct State {
        unsigned visits = 0;
        std::vector<ExprValidationLocation> errors;
    } state;

    ExprValidationVisitor visitor {};
    visitor.visit = [](void* context, ExprValidationLocation const*, Tag, Expression const*) {
        static_cast<State*>(context)->visits++;
    };
    visitor.error = [](void* context, ExprValidationLocation const* location, ExprValidationStatus status) {
        EXPECT_EQ(EXPR_INVALID_ENTITY, status);
        static_cast<State*>(context)->errors.push_back(*location);
    };
    EXPECT_EQ(EXPR_INVALID_ENTITY, expr_validate(universe, root, nullptr, &visitor, &state));
    EXPECT_EQ(2u, state.visits);
    ASSERT_EQ(2u, state.errors.size());
    EXPECT_EQ(root, state.errors[0].parent);
    EXPECT_EQ(0u, state.errors[0].index);
    EXPECT_EQ(2u, state.errors[1].index);
}

TEST_F(ValidationTest, ExpressionsRejectTagsStringsAndBrokenOrCyclicLinks)
{
    Entity entity          = String("value");
    Tag savedTag           = universe->tags[entity];
    universe->tags[entity] = EXPR_ILLEGAL;
    EXPECT_EQ(EXPR_INVALID_TAG, expr_validate(universe, entity, nullptr, nullptr, nullptr));
    universe->tags[entity]               = savedTag;
    Expression savedValue                = universe->expressions[entity];
    universe->expressions[entity].string = nullptr;
    EXPECT_EQ(EXPR_INVALID_STRING, expr_validate(universe, entity, nullptr, nullptr, nullptr));
    universe->expressions[entity] = savedValue;
    Entity root                   = List({ entity });
    EntityList* link              = universe->expressions[root].entities;
    EntityList* savedLink         = link->link;
    link->link                    = nullptr;
    EXPECT_EQ(EXPR_INVALID_LIST, expr_validate(universe, root, nullptr, nullptr, nullptr));
    link->link = link;
    EXPECT_EQ(EXPR_INVALID_LIST, expr_validate(universe, root, nullptr, nullptr, nullptr));
    link->link = savedLink;
    EXPECT_EQ(EXPR_VALID, expr_validate(universe, root, nullptr, nullptr, nullptr));
}

TEST_F(ValidationTest, ExpressionDepthAndSharing)
{
    Entity scalar = Number(1);
    Entity shared = List({ scalar });
    Entity root   = List({ shared, shared });
    ExprValidationOptions options { 2 };
    EXPECT_EQ(EXPR_VALIDATION_DEPTH, expr_validate(universe, root, &options, nullptr, nullptr));
    options.max_depth = 3;
    EXPECT_EQ(EXPR_VALID, expr_validate(universe, root, &options, nullptr, nullptr));
    EntityList* link = universe->expressions[shared].entities;
    link->entity     = shared;
    EXPECT_EQ(EXPR_VALIDATION_DEPTH, expr_validate(universe, root, nullptr, nullptr, nullptr));
    link->entity = scalar;
    EXPECT_EQ(EXPR_INVALID_ARGUMENT, expr_validate(nullptr, root, nullptr, nullptr, nullptr));
}

TEST_F(ValidationTest, CompleteFileUsesTwoIndependentPasses)
{
    Entity empty       = List({});
    Entity none        = cbc_none(&encoder);
    Entity zero        = Number(0);
    Entity signature   = cbc_encode_cons_typesig(&encoder, CBC_TYPE_I32, empty);
    Entity values[]    = { cbc_encode_return_op(&encoder, CBC_RETURN_RET32), cbc_encode_ireg(&encoder, 1) };
    Entity instruction = cbc_encode_instruction(&encoder, CBC_INSTR_RETURN_IREG, values, 2);
    Entity segment     = cbc_encode_cons_segment(&encoder, List({ instruction }));
    Entity code        = cbc_encode_cons_method_code(&encoder, segment, zero, zero, zero, zero, zero, empty, empty);
    Entity method      = cbc_encode_cons_method_def(
        &encoder, String("method"), String("Type"), signature, code, empty, none, none, none, zero
    );
    cbc_encode_new_type_def(
        &encoder,
        String("Type"),
        none,
        List({ method }),
        empty,
        empty,
        zero,
        cbc_encode_tag(&encoder, CBC_ENUM_NOT_ENUM),
        empty,
        empty
    );
    cbc_encode_file_version(&encoder, 1);
    Entity file = cbc_encode_file(&encoder);
    EXPECT_EQ(EXPR_VALID, expr_validate(universe, file, nullptr, nullptr, nullptr));
    EXPECT_EQ(CBC_VALID, cbc_validate_file(universe, file, nullptr, nullptr));
    EXPECT_EQ(CBC_INVALID_RECORD, cbc_validate_file(universe, signature, nullptr, nullptr));
    EXPECT_EQ(CBC_VALID, Validate(signature));
}

TEST_F(ValidationTest, RecordPairsDuplicatesMissingUnknownAndWrongValues)
{
    Entity etag = Pair(CBC_PROP_ETAG, cbc_encode_tag(&encoder, CBC_ETAG_STRING_LITERAL));
    EXPECT_EQ(CBC_MISSING_PROPERTY, Validate(List({ etag })));
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(List({ etag, Pair(CBC_PROP_VALUE, Number(1)) })));
    EXPECT_EQ(
        CBC_DUPLICATE_PROPERTY,
        Validate(List({ etag, Pair(CBC_PROP_VALUE, String("a")), Pair(CBC_PROP_VALUE, String("b")) }))
    );
    EXPECT_EQ(
        CBC_UNKNOWN_PROPERTY,
        Validate(List({ etag, Pair(CBC_PROP_VALUE, String("a")), List({ String("unknown"), Number(1) }) }))
    );
    EXPECT_EQ(CBC_INVALID_PAIR, Validate(List({ Number(2), etag, Pair(CBC_PROP_VALUE, String("a")) })));
    EXPECT_EQ(CBC_INVALID_PAIR, Validate(List({ etag, List({ String("prop.value") }) })));
    EXPECT_EQ(CBC_INVALID_PAIR, Validate(List({ etag, List({ Number(1), Number(2) }) })));
    EXPECT_EQ(CBC_INVALID_RECORD, Validate(List({ Pair(CBC_PROP_ETAG, String("future.record")) })));
}

TEST_F(ValidationTest, DiagnosticsLocateFieldsAndContinueAfterErrors)
{
    Entity value = Number(3);
    Entity name  = String("prop.value");
    Entity root  = List(
        { Pair(CBC_PROP_ETAG, cbc_encode_tag(&encoder, CBC_ETAG_STRING_LITERAL)),
           List({ name, value }),
           List({ String("extra"), value }) }
    );
    std::vector<CbcValidationLocation> errors;
    CbcValidationVisitor visitor {};
    visitor.error = [](void* context, CbcValidationLocation const* location, CbcValidationStatus) {
        static_cast<std::vector<CbcValidationLocation>*>(context)->push_back(*location);
    };
    EXPECT_EQ(CBC_INVALID_VALUE, cbc_validate(universe, root, &visitor, &errors));
    ASSERT_EQ(2u, errors.size());
    EXPECT_EQ(value, errors[0].entity);
    EXPECT_EQ(root, errors[0].parent);
    EXPECT_EQ(name, errors[0].property);
}

TEST_F(ValidationTest, NestedRecordsAndSequencesUseContextualKinds)
{
    Entity empty     = List({});
    Entity signature = cbc_encode_cons_typesig(&encoder, CBC_TYPE_UNIT, empty);
    Entity bad       = cbc_encode_cons_string_literal(&encoder, String("not a type"));
    EXPECT_EQ(CBC_INVALID_RECORD, Validate(cbc_encode_cons_unary_typesig(&encoder, CBC_TYPE_ARRAY, bad)));
    EXPECT_EQ(CBC_VALID, Validate(cbc_encode_cons_functional_typesig(&encoder, List({ signature }), signature)));
    EXPECT_EQ(CBC_INVALID_RECORD, Validate(cbc_encode_cons_functional_typesig(&encoder, List({ bad }), signature)));
    EXPECT_EQ(
        CBC_VALID,
        Validate(cbc_encode_cons_field_ref_single(&encoder, signature, String("field"), signature, cbc_none(&encoder)))
    );
    EXPECT_EQ(
        CBC_INVALID_RECORD,
        Validate(cbc_encode_cons_field_ref_single(&encoder, signature, String("field"), signature, bad))
    );
}

TEST_F(ValidationTest, OperandBoundsGroupsSelectorsAndReferences)
{
    EXPECT_EQ(CBC_VALID, Validate(cbc_encode_ireg(&encoder, 14)));
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(cbc_encode_ireg(&encoder, 15)));
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(cbc_encode_freg(&encoder, 16)));
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(cbc_encode_operand(&encoder, CBC_OPERAND_TYPED_SLOT, Number(65536))));
    EXPECT_EQ(CBC_INVALID_SELECTOR, Validate(RawSelector(&encoder, CBC_COMMON_OP, "ADD8")));
    EXPECT_EQ(CBC_VALID, Validate(cbc_encode_common_op(&encoder, CBC_COMMON_ADD)));
    EXPECT_EQ(
        CBC_INVALID_RECORD,
        Validate(cbc_encode_operand(
            &encoder, CBC_OPERAND_SIGNATURE, cbc_encode_cons_string_literal(&encoder, String("wrong"))
        ))
    );
    Entity members[] = { cbc_encode_ireg(&encoder, 1), cbc_encode_freg(&encoder, 2) };
    EXPECT_EQ(CBC_VALID, Validate(cbc_encode_operand_group(&encoder, CBC_OPERAND_ARGUMENTS, members, 2)));
    EXPECT_EQ(CBC_INVALID_OPERAND, Validate(cbc_encode_operand_group(&encoder, CBC_OPERAND_TYPE_INFOS, members, 2)));
    EXPECT_EQ(CBC_INVALID_ARITY, Validate(cbc_encode_operand_group(&encoder, CBC_OPERAND_LOCATION, members, 1)));
    Entity bits[] = { cbc_encode_int_immediate(&encoder, 32),
                      cbc_encode_int_immediate(&encoder, 64),
                      cbc_encode_int_immediate(&encoder, 1),
                      cbc_encode_int_immediate(&encoder, 63),
                      cbc_encode_int_immediate(&encoder, 127) };
    EXPECT_EQ(CBC_VALID, Validate(cbc_encode_operand_group(&encoder, CBC_OPERAND_BITFIELD, bits, 5)));
    bits[4] = cbc_encode_int_immediate(&encoder, 128);
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(cbc_encode_operand_group(&encoder, CBC_OPERAND_BITFIELD, bits, 5)));
}

TEST_F(ValidationTest, InstructionArityKindsAndSemanticDependencies)
{
    EXPECT_EQ(CBC_VALID, Validate(cbc_encode_instruction(&encoder, CBC_INSTR_NOP, nullptr, 0)));
    EXPECT_EQ(CBC_INVALID_ARITY, Validate(cbc_encode_instruction(&encoder, CBC_INSTR_RETURN_IREG, nullptr, 0)));
    Entity values[] = { cbc_encode_integer_width(&encoder, CBC_WIDTH_32),
                        cbc_encode_ireg(&encoder, 1),
                        cbc_encode_int_immediate(&encoder, -1) };
    EXPECT_EQ(CBC_VALID, Validate(cbc_encode_instruction(&encoder, CBC_INSTR_MOVI, values, 3)));
    values[0] = RawSelector(&encoder, CBC_INTEGER_WIDTH, "16");
    EXPECT_EQ(CBC_INVALID_SELECTOR, Validate(cbc_encode_instruction(&encoder, CBC_INSTR_MOVI, values, 3)));
    values[0] = cbc_encode_integer_width(&encoder, CBC_WIDTH_32);
    values[1] = cbc_encode_freg(&encoder, 1);
    EXPECT_EQ(CBC_INVALID_OPERAND, Validate(cbc_encode_instruction(&encoder, CBC_INSTR_MOVI, values, 3)));
    Entity cast[] = { cbc_encode_cast_from(&encoder, CBC_CAST_I8),
                      cbc_encode_cast_to(&encoder, CBC_CAST_F64),
                      cbc_encode_freg(&encoder, 1),
                      cbc_encode_ireg(&encoder, 1) };
    EXPECT_EQ(CBC_INVALID_COMBINATION, Validate(cbc_encode_instruction(&encoder, CBC_INSTR_CAST_FREG_IREG, cast, 4)));
    cast[0] = cbc_encode_cast_from(&encoder, CBC_CAST_I32);
    EXPECT_EQ(CBC_VALID, Validate(cbc_encode_instruction(&encoder, CBC_INSTR_CAST_FREG_IREG, cast, 4)));
}

TEST_F(ValidationTest, CbcVisitorObservesSharedOperandPayloads)
{
    Entity integer  = cbc_encode_ireg(&encoder, 1);
    Entity values[] = { integer, integer };
    Entity root     = cbc_encode_operand_group(&encoder, CBC_OPERAND_ARGUMENTS, values, 2);
    std::vector<Entity> visited;
    CbcValidationVisitor visitor {};
    visitor.visit = [](void* context, CbcValidationLocation const* location) {
        static_cast<std::vector<Entity>*>(context)->push_back(location->entity);
    };
    EXPECT_EQ(CBC_VALID, cbc_validate(universe, root, &visitor, &visited));
    ASSERT_EQ(6u, visited.size());
    EXPECT_EQ(root, visited[0]);
    EXPECT_EQ(integer, visited[2]);
    EXPECT_EQ(Number(1), visited[3]);
    EXPECT_EQ(integer, visited[4]);
    EXPECT_EQ(Number(1), visited[5]);
}

TEST_F(ValidationTest, MissingPropertyDiagnosticsDoNotRequireInternTables)
{
    Entity root = List({ Pair(CBC_PROP_ETAG, cbc_encode_tag(&encoder, CBC_ETAG_STRING_LITERAL)) });
    ExprUniverse plain {};
    plain.tags        = universe->tags;
    plain.expressions = universe->expressions;
    plain.expr_count  = universe->expr_count;
    EXPECT_EQ(EXPR_VALID, expr_validate(&plain, root, nullptr, nullptr, nullptr));
    CbcValidationLocation error {};
    CbcValidationVisitor visitor {};
    visitor.error = [](void* context, CbcValidationLocation const* location, CbcValidationStatus) {
        *static_cast<CbcValidationLocation*>(context) = *location;
    };
    EXPECT_EQ(CBC_MISSING_PROPERTY, cbc_validate(&plain, root, &visitor, &error));
    EXPECT_EQ(CBC_PROP_VALUE, error.expected_property);
    EXPECT_EQ(ILLEGAL_ENTITY, error.property);
}

TEST_F(ValidationTest, BadPairsDoNotSuppressOtherFieldErrors)
{
    Entity root = List(
        { Number(2),
          Pair(CBC_PROP_ETAG, cbc_encode_tag(&encoder, CBC_ETAG_STRING_LITERAL)),
          Pair(CBC_PROP_VALUE, Number(3)) }
    );
    std::vector<CbcValidationStatus> errors;
    CbcValidationVisitor visitor {};
    visitor.error = [](void* context, CbcValidationLocation const*, CbcValidationStatus status) {
        static_cast<std::vector<CbcValidationStatus>*>(context)->push_back(status);
    };
    EXPECT_EQ(CBC_INVALID_PAIR, cbc_validate(universe, root, &visitor, &errors));
    EXPECT_EQ((std::vector<CbcValidationStatus> { CBC_INVALID_PAIR, CBC_INVALID_VALUE }), errors);
}

TEST_F(ValidationTest, FlagDomainsAndBooleanFieldsAreValidated)
{
    Entity empty      = List({});
    Entity signature  = cbc_encode_cons_typesig(&encoder, CBC_TYPE_I32, empty);
    Entity wrongFlags = List({ cbc_encode_tag(&encoder, CBC_FLAG_VIRTUAL) });
    Entity field      = cbc_encode_cons_field_def(&encoder, String("field"), signature, wrongFlags, cbc_none(&encoder));
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(field));
    Entity segment = cbc_encode_cons_segment(&encoder, empty);
    Entity zero    = Number(0);
    Entity code    = cbc_encode_cons_method_code(&encoder, segment, zero, zero, zero, zero, Number(2), empty, empty);
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(code));
}

TEST_F(ValidationTest, BranchReferenceImmediateMustBeZero)
{
    Entity values[] = { cbc_encode_branch_op(&encoder, CBC_BRANCH_REQ),
                        cbc_encode_ireg(&encoder, 1),
                        cbc_encode_int_immediate(&encoder, 0),
                        cbc_encode_label(&encoder, "done") };
    EXPECT_EQ(CBC_VALID, Validate(cbc_encode_instruction(&encoder, CBC_INSTR_BCC32I, values, 4)));
    values[2] = cbc_encode_int_immediate(&encoder, 1);
    EXPECT_EQ(CBC_INVALID_COMBINATION, Validate(cbc_encode_instruction(&encoder, CBC_INSTR_BCC32I, values, 4)));
    values[0] = cbc_encode_branch_op(&encoder, CBC_BRANCH_FEQ);
    EXPECT_EQ(CBC_INVALID_COMBINATION, Validate(cbc_encode_instruction(&encoder, CBC_INSTR_BCC32I, values, 4)));
}

TEST_F(ValidationTest, ExplicitEnumDescriptorsEnumerateEveryAcceptedName)
{
    struct Expected {
        CbcOperandKind kind;
        CbcOperandPayload payload;
        size_t count;
    };

    Expected expected[] = { { CBC_INTEGER_WIDTH, CBC_PAYLOAD_INTEGER_WIDTH, 2 },
                            { CBC_FLOAT_WIDTH, CBC_PAYLOAD_FLOAT_WIDTH, 3 },
                            { CBC_ARITHMETIC_WIDTH, CBC_PAYLOAD_ARITHMETIC_WIDTH, 4 },
                            { CBC_FUNARY_OP, CBC_PAYLOAD_FUNARY_OP, 13 },
                            { CBC_FBIN_OP, CBC_PAYLOAD_FBIN_OP, 5 },
                            { CBC_COMMON_OP, CBC_PAYLOAD_COMMON_OP, 14 },
                            { CBC_CHECKED_OP, CBC_PAYLOAD_CHECKED_OP, 12 },
                            { CBC_SATURATING_OP, CBC_PAYLOAD_SATURATING_OP, 15 },
                            { CBC_CAST_FROM, CBC_PAYLOAD_CAST_FROM, 11 },
                            { CBC_CAST_TO, CBC_PAYLOAD_CAST_TO, 11 },
                            { CBC_BRANCH_OP, CBC_PAYLOAD_BRANCH_OP, 26 },
                            { CBC_LOAD_ACCESS_KIND, CBC_PAYLOAD_LOAD_ACCESS_KIND, 16 },
                            { CBC_STORE_ACCESS_KIND, CBC_PAYLOAD_STORE_ACCESS_KIND, 9 },
                            { CBC_RETURN_OP, CBC_PAYLOAD_RETURN_OP, 6 } };
    for (auto item : expected) {
        CbcOperandSchema const* descriptor = cbc_operand_schema(item.kind);
        ASSERT_NE(nullptr, descriptor);
        ASSERT_NE(nullptr, descriptor->enumeration);
        EXPECT_EQ(item.payload, descriptor->payload);
        EXPECT_EQ(item.count, descriptor->enumeration->count);
        for (auto other : expected) {
            if (item.kind != other.kind) {
                EXPECT_NE(item.payload, other.payload);
            }
        }
        for (size_t index = 0; index < descriptor->enumeration->count; index++) {
            CbcSelector const& value = descriptor->enumeration->values[index];
            ASSERT_NE(nullptr, value.name);
            EXPECT_EQ(CBC_VALID, Validate(RawSelector(&encoder, item.kind, value.name))) << value.name;
            for (size_t previous = 0; previous < index; previous++) {
                EXPECT_STRNE(value.name, descriptor->enumeration->values[previous].name);
            }
            Entity name = String(value.name);
            CbcSelector found {};
            ASSERT_TRUE(cbc_selector_find(item.kind, universe->expressions[name].string, &found));
            EXPECT_STREQ(value.name, found.name);
            EXPECT_EQ(value.immediate, found.immediate);
        }
        EXPECT_EQ(CBC_INVALID_SELECTOR, Validate(RawSelector(&encoder, item.kind, "not.a.value")));
    }
}

TEST_F(ValidationTest, GroupDescriptorsExposeMembersAndDiscreteBounds)
{
    CbcOperandSchema const* arguments = cbc_operand_schema(CBC_OPERAND_ARGUMENTS);
    ASSERT_NE(nullptr, arguments->members);
    EXPECT_TRUE(arguments->repeated);
    EXPECT_EQ(2u, arguments->member_count);
    EXPECT_EQ(1u, arguments->members[0].kind_count);
    EXPECT_EQ(13u, arguments->members[0].maximum);
    EXPECT_EQ(2u, arguments->members[1].kind_count);
    EXPECT_EQ(UINT32_MAX, arguments->maximum_count);
    CbcOperandSchema const* location = cbc_operand_schema(CBC_OPERAND_LOCATION);
    EXPECT_EQ(2u, location->member_count);
    EXPECT_EQ(CBC_OPERAND_FIELD, location->members[1].kinds[1]);
    CbcOperandSchema const* bitfield = cbc_operand_schema(CBC_OPERAND_BITFIELD);
    EXPECT_EQ(5u, bitfield->minimum_count);
    EXPECT_EQ(2u, bitfield->members[0].value_count);
    EXPECT_EQ(32u, bitfield->members[0].values[0]);
    EXPECT_EQ(64u, bitfield->members[0].values[1]);
    EXPECT_EQ(127u, bitfield->members[4].maximum);
    EXPECT_EQ(14u, cbc_operand_schema(CBC_OPERAND_IREG)->maximum);
    EXPECT_EQ(CBC_ETAG_TYPESIG, cbc_operand_schema(CBC_OPERAND_SIGNATURE)->record_tag);
}

TEST_F(ValidationTest, ArgumentSchemaRestrictsIntegerRegistersOnly)
{
    Entity integer = cbc_encode_ireg(&encoder, 14);
    EXPECT_EQ(CBC_VALID, Validate(integer));
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(cbc_encode_operand_group(&encoder, CBC_OPERAND_ARGUMENTS, &integer, 1)));
    Entity members[] = { cbc_encode_ireg(&encoder, 13), cbc_encode_freg(&encoder, 15),
                         cbc_encode_operand(&encoder, CBC_OPERAND_UNTYPED_SLOT, Number(UINT16_MAX)) };
    EXPECT_EQ(CBC_VALID, Validate(cbc_encode_operand_group(&encoder, CBC_OPERAND_ARGUMENTS, members, 3)));
}

TEST_F(ValidationTest, RecordSchemaEnforcesScalarBoundaries)
{
    auto variable = [&](uint64_t value) {
        return List({ Pair(CBC_PROP_ETAG, cbc_encode_tag(&encoder, CBC_ETAG_TYPESIG)),
                      Pair(CBC_PROP_TYPE, cbc_encode_tag(&encoder, CBC_TYPE_FUNC_VARIABLE)),
                      Pair(CBC_PROP_ID, Number(value)) });
    };
    EXPECT_EQ(CBC_VALID, Validate(variable(UINT8_MAX)));
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(variable(UINT64_C(1) + UINT8_MAX)));
    auto virtualAot = [&](uint64_t value) {
        return List({ Pair(CBC_PROP_ETAG, cbc_encode_tag(&encoder, CBC_ETAG_AOT_DATA)),
                      Pair(CBC_PROP_KIND, cbc_encode_tag(&encoder, CBC_AOT_VIRTUAL_CALL)),
                      Pair(CBC_PROP_VIRTUAL_NUMBER, Number(value)),
                      Pair(CBC_PROP_EXTENSION_NUMBER, Number(value)) });
    };
    EXPECT_EQ(CBC_VALID, Validate(virtualAot(UINT16_MAX)));
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(virtualAot(UINT64_C(1) + UINT16_MAX)));
}

TEST_F(ValidationTest, SignatureSchemaKeepsTupleCountsUnbounded)
{
    Entity empty = List({});
    Entity item = cbc_encode_cons_typesig(&encoder, CBC_TYPE_I32, empty);
    std::vector<Entity> members(256, item);
    auto signature = [&](Tag kind, size_t count) {
        return cbc_encode_cons_typesig(&encoder, kind, cbc_encode_list(&encoder, members.data(), count));
    };
    EXPECT_EQ(CBC_VALID, Validate(signature(CBC_TYPE_I32, 255)));
    EXPECT_EQ(CBC_INVALID_VALUE, Validate(signature(CBC_TYPE_I32, 256)));
    EXPECT_EQ(CBC_VALID, Validate(signature(CBC_TYPE_TUPLE, 256)));
    EXPECT_EQ(CBC_VALID, Validate(signature(CBC_TYPE_PACKED_TUPLE, 256)));
}

TEST_F(ValidationTest, ArithmeticRegisterAndImmediateFormsRemainDistinct)
{
    Entity values[] = { cbc_encode_common_op(&encoder, CBC_COMMON_ADD),
                        cbc_encode_integer_width(&encoder, CBC_WIDTH_64),
                        cbc_encode_ireg(&encoder, 1),
                        cbc_encode_ireg(&encoder, 2),
                        cbc_encode_ireg(&encoder, 3) };
    EXPECT_EQ(CBC_VALID, Validate(cbc_encode_instruction(&encoder, CBC_INSTR_COMMON, values, 5)));
    EXPECT_EQ(CBC_INVALID_OPERAND, Validate(cbc_encode_instruction(&encoder, CBC_INSTR_COMMONI, values, 5)));
    values[4] = cbc_encode_int_immediate(&encoder, 7);
    EXPECT_EQ(CBC_VALID, Validate(cbc_encode_instruction(&encoder, CBC_INSTR_COMMONI, values, 5)));
    EXPECT_EQ(CBC_INVALID_OPERAND, Validate(cbc_encode_instruction(&encoder, CBC_INSTR_COMMON, values, 5)));
    values[0] = RawSelector(&encoder, CBC_COMMON_OP, "ADD64I");
    EXPECT_EQ(CBC_INVALID_SELECTOR, Validate(cbc_encode_instruction(&encoder, CBC_INSTR_COMMONI, values, 5)));
}

TEST_F(ValidationTest, MovesHaveIndependentFixedOperandForms)
{
    struct Form {
        CbcInstruction kind;
        CbcOperandKind width;
        bool destinationFloat;
        CbcOperandKind source;
    };

    Form forms[] = { { CBC_INSTR_MOV, CBC_INTEGER_WIDTH, false, CBC_OPERAND_IREG },
                     { CBC_INSTR_FMOV, CBC_FLOAT_WIDTH, true, CBC_OPERAND_FREG },
                     { CBC_INSTR_I2F, CBC_FLOAT_WIDTH, true, CBC_OPERAND_IREG },
                     { CBC_INSTR_F2I, CBC_FLOAT_WIDTH, false, CBC_OPERAND_FREG },
                     { CBC_INSTR_MOVI, CBC_INTEGER_WIDTH, false, CBC_OPERAND_INT_IMMEDIATE },
                     { CBC_INSTR_FMOVI, CBC_FLOAT_WIDTH, true, CBC_OPERAND_FLOAT_IMMEDIATE } };
    for (auto form : forms) {
        Entity source   = form.source == CBC_OPERAND_FREG            ? cbc_encode_freg(&encoder, 2)
                          : form.source == CBC_OPERAND_IREG          ? cbc_encode_ireg(&encoder, 2)
                          : form.source == CBC_OPERAND_INT_IMMEDIATE ? cbc_encode_int_immediate(&encoder, 2)
                                                                     : cbc_encode_float_immediate(&encoder, 2.0);
        Entity values[] = { RawSelector(&encoder, form.width, "32"),
                            form.destinationFloat ? cbc_encode_freg(&encoder, 1) : cbc_encode_ireg(&encoder, 1),
                            source };
        EXPECT_EQ(CBC_VALID, Validate(cbc_encode_instruction(&encoder, form.kind, values, 3))) << form.kind;
        values[1] = form.destinationFloat ? cbc_encode_ireg(&encoder, 1) : cbc_encode_freg(&encoder, 1);
        EXPECT_EQ(CBC_INVALID_OPERAND, Validate(cbc_encode_instruction(&encoder, form.kind, values, 3))) << form.kind;
    }
}

TEST_F(ValidationTest, FloatingUnaryBinaryAndIntegerExponentHaveDistinctShapes)
{
    Entity unary[] = { cbc_encode_funary_op(&encoder, CBC_FUNARY_SQRT),
                       cbc_encode_float_width(&encoder, CBC_WIDTH_16),
                       cbc_encode_freg(&encoder, 1),
                       cbc_encode_freg(&encoder, 2) };
    EXPECT_EQ(CBC_VALID, Validate(cbc_encode_instruction(&encoder, CBC_INSTR_FUNARY, unary, 4)));
    unary[0] = RawSelector(&encoder, CBC_FUNARY_OP, "ADD");
    EXPECT_EQ(CBC_INVALID_SELECTOR, Validate(cbc_encode_instruction(&encoder, CBC_INSTR_FUNARY, unary, 4)));
    Entity binary[] = { cbc_encode_fbin_op(&encoder, CBC_FBIN_ADD),
                        cbc_encode_float_width(&encoder, CBC_WIDTH_32),
                        cbc_encode_freg(&encoder, 1),
                        cbc_encode_freg(&encoder, 2),
                        cbc_encode_freg(&encoder, 3) };
    EXPECT_EQ(CBC_VALID, Validate(cbc_encode_instruction(&encoder, CBC_INSTR_FBIN, binary, 5)));
    EXPECT_EQ(CBC_INVALID_ARITY, Validate(cbc_encode_instruction(&encoder, CBC_INSTR_FBIN, binary, 4)));
    binary[0] = RawSelector(&encoder, CBC_FBIN_OP, "NEG");
    EXPECT_EQ(CBC_INVALID_SELECTOR, Validate(cbc_encode_instruction(&encoder, CBC_INSTR_FBIN, binary, 5)));
    Entity powi[] = { cbc_encode_float_width(&encoder, CBC_WIDTH_32),
                      cbc_encode_freg(&encoder, 1),
                      cbc_encode_freg(&encoder, 2),
                      cbc_encode_ireg(&encoder, 3) };
    EXPECT_EQ(CBC_VALID, Validate(cbc_encode_instruction(&encoder, CBC_INSTR_FPOWI, powi, 4)));
    powi[0] = cbc_encode_float_width(&encoder, CBC_WIDTH_16);
    EXPECT_EQ(CBC_INVALID_COMBINATION, Validate(cbc_encode_instruction(&encoder, CBC_INSTR_FPOWI, powi, 4)));
    powi[0] = cbc_encode_float_width(&encoder, CBC_WIDTH_64);
    powi[3] = cbc_encode_freg(&encoder, 3);
    EXPECT_EQ(CBC_INVALID_OPERAND, Validate(cbc_encode_instruction(&encoder, CBC_INSTR_FPOWI, powi, 4)));
}

TEST_F(ValidationTest, CastPairsAreVerifiedSeparatelyFromTypeMembership)
{
    struct Case {
        char const* from;
        char const* to;
        bool checked;
        bool valid;
    };

    Case cases[] = { { "I8", "U8", false, false },  { "I8", "U8", true, true },     { "I32", "I64", false, true },
                     { "I32", "I64", true, false }, { "I32", "I32", false, false }, { "U64", "U32", true, true } };
    for (auto item : cases) {
        Entity values[] = { RawSelector(&encoder, CBC_CAST_FROM, item.from),
                            RawSelector(&encoder, CBC_CAST_TO, item.to),
                            cbc_encode_ireg(&encoder, 1),
                            cbc_encode_ireg(&encoder, 2) };
        EXPECT_EQ(
            item.valid ? CBC_VALID : CBC_INVALID_COMBINATION,
            Validate(cbc_encode_instruction(
                &encoder, item.checked ? CBC_INSTR_CHECKED_CAST_IREG_IREG : CBC_INSTR_CAST_IREG_IREG, values, 4
            ))
        );
    }
}

TEST_F(ValidationTest, TypedSelectorsPreserveEverySymbolicValue)
{
    {
        struct Case {
            CbcWidth value;
            char const* name;
        };

        Case cases[] = {
            { CBC_WIDTH_32, "32" },
            { CBC_WIDTH_64, "64" },
        };
        EXPECT_EQ(2u, sizeof(cases) / sizeof(*cases));
        for (auto item : cases) {
            Entity encoded = cbc_encode_integer_width(&encoder, item.value);
            EXPECT_EQ(RawSelector(&encoder, CBC_INTEGER_WIDTH, item.name), encoded) << item.name;
            EXPECT_EQ(CBC_VALID, Validate(encoded));
        }
    }
    {
        struct Case {
            CbcWidth value;
            char const* name;
        };

        Case cases[] = {
            { CBC_WIDTH_16, "16" },
            { CBC_WIDTH_32, "32" },
            { CBC_WIDTH_64, "64" },
        };
        EXPECT_EQ(3u, sizeof(cases) / sizeof(*cases));
        for (auto item : cases) {
            Entity encoded = cbc_encode_float_width(&encoder, item.value);
            EXPECT_EQ(RawSelector(&encoder, CBC_FLOAT_WIDTH, item.name), encoded) << item.name;
            EXPECT_EQ(CBC_VALID, Validate(encoded));
        }
    }
    {
        struct Case {
            CbcWidth value;
            char const* name;
        };

        Case cases[] = {
            { CBC_WIDTH_8, "8" },
            { CBC_WIDTH_16, "16" },
            { CBC_WIDTH_32, "32" },
            { CBC_WIDTH_64, "64" },
        };
        EXPECT_EQ(static_cast<size_t>(CBC_WIDTH_COUNT), sizeof(cases) / sizeof(*cases));
        for (auto item : cases) {
            Entity encoded = cbc_encode_arithmetic_width(&encoder, item.value);
            EXPECT_EQ(RawSelector(&encoder, CBC_ARITHMETIC_WIDTH, item.name), encoded) << item.name;
            EXPECT_EQ(CBC_VALID, Validate(encoded));
        }
    }
    {
        struct Case {
            CbcCastType value;
            char const* name;
        };

        Case cases[] = {
            { CBC_CAST_I8, "I8" },   { CBC_CAST_U8, "U8" },   { CBC_CAST_I16, "I16" }, { CBC_CAST_U16, "U16" },
            { CBC_CAST_I32, "I32" }, { CBC_CAST_U32, "U32" }, { CBC_CAST_I64, "I64" }, { CBC_CAST_U64, "U64" },
            { CBC_CAST_F16, "F16" }, { CBC_CAST_F32, "F32" }, { CBC_CAST_F64, "F64" },
        };
        EXPECT_EQ(static_cast<size_t>(CBC_CAST_TYPE_COUNT), sizeof(cases) / sizeof(*cases));
        for (auto item : cases) {
            Entity encoded = cbc_encode_cast_from(&encoder, item.value);
            EXPECT_EQ(RawSelector(&encoder, CBC_CAST_FROM, item.name), encoded) << item.name;
            EXPECT_EQ(CBC_VALID, Validate(encoded));
        }
    }
    {
        struct Case {
            CbcCastType value;
            char const* name;
        };

        Case cases[] = {
            { CBC_CAST_I8, "I8" },   { CBC_CAST_U8, "U8" },   { CBC_CAST_I16, "I16" }, { CBC_CAST_U16, "U16" },
            { CBC_CAST_I32, "I32" }, { CBC_CAST_U32, "U32" }, { CBC_CAST_I64, "I64" }, { CBC_CAST_U64, "U64" },
            { CBC_CAST_F16, "F16" }, { CBC_CAST_F32, "F32" }, { CBC_CAST_F64, "F64" },
        };
        EXPECT_EQ(static_cast<size_t>(CBC_CAST_TYPE_COUNT), sizeof(cases) / sizeof(*cases));
        for (auto item : cases) {
            Entity encoded = cbc_encode_cast_to(&encoder, item.value);
            EXPECT_EQ(RawSelector(&encoder, CBC_CAST_TO, item.name), encoded) << item.name;
            EXPECT_EQ(CBC_VALID, Validate(encoded));
        }
    }
    {
        struct Case {
            CbcFunaryOp value;
            char const* name;
        };

        Case cases[] = {
            { CBC_FUNARY_NEG, "NEG" },     { CBC_FUNARY_ABS, "ABS" },     { CBC_FUNARY_SQRT, "SQRT" },
            { CBC_FUNARY_SIN, "SIN" },     { CBC_FUNARY_COS, "COS" },     { CBC_FUNARY_LOG, "LOG" },
            { CBC_FUNARY_CEIL, "CEIL" },   { CBC_FUNARY_FLOOR, "FLOOR" }, { CBC_FUNARY_LOG10, "LOG10" },
            { CBC_FUNARY_LOG2, "LOG2" },   { CBC_FUNARY_EXP, "EXP" },     { CBC_FUNARY_EXP2, "EXP2" },
            { CBC_FUNARY_TRUNC, "TRUNC" },
        };
        EXPECT_EQ(static_cast<size_t>(CBC_FUNARY_COUNT), sizeof(cases) / sizeof(*cases));
        for (auto item : cases) {
            Entity encoded = cbc_encode_funary_op(&encoder, item.value);
            EXPECT_EQ(RawSelector(&encoder, CBC_FUNARY_OP, item.name), encoded) << item.name;
            EXPECT_EQ(CBC_VALID, Validate(encoded));
        }
    }
    {
        struct Case {
            CbcFbinOp value;
            char const* name;
        };

        Case cases[] = {
            { CBC_FBIN_ADD, "ADD" }, { CBC_FBIN_SUB, "SUB" }, { CBC_FBIN_MUL, "MUL" },
            { CBC_FBIN_DIV, "DIV" }, { CBC_FBIN_POW, "POW" },
        };
        EXPECT_EQ(static_cast<size_t>(CBC_FBIN_COUNT), sizeof(cases) / sizeof(*cases));
        for (auto item : cases) {
            Entity encoded = cbc_encode_fbin_op(&encoder, item.value);
            EXPECT_EQ(RawSelector(&encoder, CBC_FBIN_OP, item.name), encoded) << item.name;
            EXPECT_EQ(CBC_VALID, Validate(encoded));
        }
    }
    {
        struct Case {
            CbcCommonOp value;
            char const* name;
        };

        Case cases[] = {
            { CBC_COMMON_ADD, "ADD" },   { CBC_COMMON_SUB, "SUB" },   { CBC_COMMON_MUL, "MUL" },
            { CBC_COMMON_AND, "AND" },   { CBC_COMMON_OR, "OR" },     { CBC_COMMON_XOR, "XOR" },
            { CBC_COMMON_SDIV, "SDIV" }, { CBC_COMMON_SREM, "SREM" }, { CBC_COMMON_UDIV, "UDIV" },
            { CBC_COMMON_UREM, "UREM" }, { CBC_COMMON_LSR, "LSR" },   { CBC_COMMON_ASR, "ASR" },
            { CBC_COMMON_LSL, "LSL" },   { CBC_COMMON_POW, "POW" },
        };
        EXPECT_EQ(static_cast<size_t>(CBC_COMMON_COUNT), sizeof(cases) / sizeof(*cases));
        for (auto item : cases) {
            Entity encoded = cbc_encode_common_op(&encoder, item.value);
            EXPECT_EQ(RawSelector(&encoder, CBC_COMMON_OP, item.name), encoded) << item.name;
            EXPECT_EQ(CBC_VALID, Validate(encoded));
        }
    }
    {
        struct Case {
            CbcCheckedOp value;
            char const* name;
        };

        Case cases[] = {
            { CBC_CHECKED_ADD, "ADD" },   { CBC_CHECKED_SUB, "SUB" },   { CBC_CHECKED_MUL, "MUL" },
            { CBC_CHECKED_DIV, "DIV" },   { CBC_CHECKED_UADD, "UADD" }, { CBC_CHECKED_USUB, "USUB" },
            { CBC_CHECKED_UMUL, "UMUL" }, { CBC_CHECKED_POW, "POW" },   { CBC_CHECKED_LSL, "LSL" },
            { CBC_CHECKED_LSR, "LSR" },   { CBC_CHECKED_ASR, "ASR" },   { CBC_CHECKED_NEG, "NEG" },
        };
        EXPECT_EQ(static_cast<size_t>(CBC_CHECKED_COUNT), sizeof(cases) / sizeof(*cases));
        for (auto item : cases) {
            Entity encoded = cbc_encode_checked_op(&encoder, item.value);
            EXPECT_EQ(RawSelector(&encoder, CBC_CHECKED_OP, item.name), encoded) << item.name;
            EXPECT_EQ(CBC_VALID, Validate(encoded));
        }
    }
    {
        struct Case {
            CbcSaturatingOp value;
            char const* name;
        };

        Case cases[] = {
            { CBC_SATURATING_ADD, "ADD" },   { CBC_SATURATING_SUB, "SUB" },   { CBC_SATURATING_MUL, "MUL" },
            { CBC_SATURATING_DIV, "DIV" },   { CBC_SATURATING_MOD, "MOD" },   { CBC_SATURATING_POW, "POW" },
            { CBC_SATURATING_LSL, "LSL" },   { CBC_SATURATING_ASR, "ASR" },   { CBC_SATURATING_UADD, "UADD" },
            { CBC_SATURATING_USUB, "USUB" }, { CBC_SATURATING_UMUL, "UMUL" }, { CBC_SATURATING_UDIV, "UDIV" },
            { CBC_SATURATING_UMOD, "UMOD" }, { CBC_SATURATING_ULSL, "ULSL" }, { CBC_SATURATING_LSR, "LSR" },
        };
        EXPECT_EQ(static_cast<size_t>(CBC_SATURATING_COUNT), sizeof(cases) / sizeof(*cases));
        for (auto item : cases) {
            Entity encoded = cbc_encode_saturating_op(&encoder, item.value);
            EXPECT_EQ(RawSelector(&encoder, CBC_SATURATING_OP, item.name), encoded) << item.name;
            EXPECT_EQ(CBC_VALID, Validate(encoded));
        }
    }
    {
        struct Case {
            CbcBranchOp value;
            char const* name;
        };

        Case cases[] = {
            { CBC_BRANCH_EQ, "EQ" },           { CBC_BRANCH_NE, "NE" },
            { CBC_BRANCH_GE, "GE" },           { CBC_BRANCH_GT, "GT" },
            { CBC_BRANCH_LT, "LT" },           { CBC_BRANCH_LE, "LE" },
            { CBC_BRANCH_UGE, "UGE" },         { CBC_BRANCH_UGT, "UGT" },
            { CBC_BRANCH_ULT, "ULT" },         { CBC_BRANCH_ULE, "ULE" },
            { CBC_BRANCH_TESTZ, "TESTZ" },     { CBC_BRANCH_TESTNZ, "TESTNZ" },
            { CBC_BRANCH_TESTBIT, "TESTBIT" }, { CBC_BRANCH_TESTNBIT, "TESTNBIT" },
            { CBC_BRANCH_REQ, "REQ" },         { CBC_BRANCH_RNE, "RNE" },
            { CBC_BRANCH_FEQ, "FEQ" },         { CBC_BRANCH_FNE, "FNE" },
            { CBC_BRANCH_FLT, "FLT" },         { CBC_BRANCH_FNLT, "FNLT" },
            { CBC_BRANCH_FGT, "FGT" },         { CBC_BRANCH_FNGT, "FNGT" },
            { CBC_BRANCH_FGE, "FGE" },         { CBC_BRANCH_FNGE, "FNGE" },
            { CBC_BRANCH_FLE, "FLE" },         { CBC_BRANCH_FNLE, "FNLE" },
        };
        EXPECT_EQ(static_cast<size_t>(CBC_BRANCH_COUNT), sizeof(cases) / sizeof(*cases));
        for (auto item : cases) {
            Entity encoded = cbc_encode_branch_op(&encoder, item.value);
            EXPECT_EQ(RawSelector(&encoder, CBC_BRANCH_OP, item.name), encoded) << item.name;
            EXPECT_EQ(CBC_VALID, Validate(encoded));
        }
    }
    {
        struct Case {
            CbcLoadAccessKind value;
            char const* name;
        };

        Case cases[] = {
            { CBC_LOAD_U8, "LD_U8" },         { CBC_LOAD_U16, "LD_U16" },         { CBC_LOAD_32, "LD_32" },
            { CBC_LOAD_LEA, "LD_LEA" },       { CBC_LOAD_S8, "LD_S8" },           { CBC_LOAD_S16, "LD_S16" },
            { CBC_LOAD_F32, "LD_F32" },       { CBC_LOAD_F64, "LD_F64" },         { CBC_LOAD_U8TO64, "LD_U8TO64" },
            { CBC_LOAD_F16, "LD_F16" },       { CBC_LOAD_U32TO64, "LD_U32TO64" }, { CBC_LOAD_64, "LD_64" },
            { CBC_LOAD_S8TO64, "LD_S8TO64" }, { CBC_LOAD_S16TO64, "LD_S16TO64" }, { CBC_LOAD_S32TO64, "LD_S32TO64" },
            { CBC_LOAD_REF, "LD_REF" },
        };
        EXPECT_EQ(static_cast<size_t>(CBC_LOAD_COUNT), sizeof(cases) / sizeof(*cases));
        for (auto item : cases) {
            Entity encoded = cbc_encode_load_access_kind(&encoder, item.value);
            EXPECT_EQ(RawSelector(&encoder, CBC_LOAD_ACCESS_KIND, item.name), encoded) << item.name;
            EXPECT_EQ(CBC_VALID, Validate(encoded));
        }
    }
    {
        struct Case {
            CbcStoreAccessKind value;
            char const* name;
        };

        Case cases[] = {
            { CBC_STORE_8, "ST_8" },     { CBC_STORE_16, "ST_16" },   { CBC_STORE_32, "ST_32" },
            { CBC_STORE_64, "ST_64" },   { CBC_STORE_REF, "ST_REF" }, { CBC_STORE_SPECIAL, "SPECIAL" },
            { CBC_STORE_F32, "ST_F32" }, { CBC_STORE_F64, "ST_F64" }, { CBC_STORE_F16, "ST_F16" },
        };
        EXPECT_EQ(static_cast<size_t>(CBC_STORE_COUNT), sizeof(cases) / sizeof(*cases));
        for (auto item : cases) {
            Entity encoded = cbc_encode_store_access_kind(&encoder, item.value);
            EXPECT_EQ(RawSelector(&encoder, CBC_STORE_ACCESS_KIND, item.name), encoded) << item.name;
            EXPECT_EQ(CBC_VALID, Validate(encoded));
        }
    }
    {
        struct Case {
            CbcReturnOp value;
            char const* name;
        };

        Case cases[] = {
            { CBC_RETURN_RET32, "RET32" },   { CBC_RETURN_RET64, "RET64" },   { CBC_RETURN_RET_REF, "RET_REF" },
            { CBC_RETURN_FRET16, "FRET16" }, { CBC_RETURN_FRET32, "FRET32" }, { CBC_RETURN_FRET64, "FRET64" },
        };
        EXPECT_EQ(static_cast<size_t>(CBC_RETURN_COUNT), sizeof(cases) / sizeof(*cases));
        for (auto item : cases) {
            Entity encoded = cbc_encode_return_op(&encoder, item.value);
            EXPECT_EQ(RawSelector(&encoder, CBC_RETURN_OP, item.name), encoded) << item.name;
            EXPECT_EQ(CBC_VALID, Validate(encoded));
        }
    }
}

TEST_F(ValidationTest, SharedWidthsPreserveSymbolsAndContextualRestrictions)
{
    struct Case {
        CbcWidth width;
        char const* name;
        bool integer;
        bool floating;
    };

    Case cases[] = { { CBC_WIDTH_8, "8", false, false },
                     { CBC_WIDTH_16, "16", false, true },
                     { CBC_WIDTH_32, "32", true, true },
                     { CBC_WIDTH_64, "64", true, true } };
    EXPECT_EQ(static_cast<size_t>(CBC_WIDTH_COUNT), sizeof(cases) / sizeof(*cases));
    for (auto item : cases) {
        Entity integer    = cbc_encode_integer_width(&encoder, item.width);
        Entity floating   = cbc_encode_float_width(&encoder, item.width);
        Entity arithmetic = cbc_encode_arithmetic_width(&encoder, item.width);
        EXPECT_EQ(RawSelector(&encoder, CBC_INTEGER_WIDTH, item.name), integer);
        EXPECT_EQ(RawSelector(&encoder, CBC_FLOAT_WIDTH, item.name), floating);
        EXPECT_EQ(RawSelector(&encoder, CBC_ARITHMETIC_WIDTH, item.name), arithmetic);
        EXPECT_EQ(item.integer ? CBC_VALID : CBC_INVALID_SELECTOR, Validate(integer));
        EXPECT_EQ(item.floating ? CBC_VALID : CBC_INVALID_SELECTOR, Validate(floating));
        EXPECT_EQ(CBC_VALID, Validate(arithmetic));
    }
}

TEST_F(ValidationTest, TypedSelectorsRejectOutOfRangeValues)
{
    EXPECT_DEATH(cbc_encode_integer_width(&encoder, static_cast<CbcWidth>(-1)), "invalid enum operand value");
    EXPECT_DEATH(cbc_encode_float_width(&encoder, static_cast<CbcWidth>(-1)), "invalid enum operand value");
    EXPECT_DEATH(cbc_encode_arithmetic_width(&encoder, static_cast<CbcWidth>(-1)), "invalid enum operand value");
    EXPECT_DEATH(cbc_encode_integer_width(&encoder, CBC_WIDTH_COUNT), "invalid enum operand value");
    EXPECT_DEATH(cbc_encode_integer_width(&encoder, static_cast<CbcWidth>(255)), "invalid enum operand value");
    EXPECT_DEATH(cbc_encode_float_width(&encoder, CBC_WIDTH_COUNT), "invalid enum operand value");
    EXPECT_DEATH(cbc_encode_float_width(&encoder, static_cast<CbcWidth>(255)), "invalid enum operand value");
    EXPECT_DEATH(cbc_encode_arithmetic_width(&encoder, CBC_WIDTH_COUNT), "invalid enum operand value");
    EXPECT_DEATH(cbc_encode_arithmetic_width(&encoder, static_cast<CbcWidth>(255)), "invalid enum operand value");
    EXPECT_DEATH(cbc_encode_cast_from(&encoder, CBC_CAST_TYPE_COUNT), "invalid enum operand value");
    EXPECT_DEATH(cbc_encode_cast_from(&encoder, static_cast<CbcCastType>(255)), "invalid enum operand value");
    EXPECT_DEATH(cbc_encode_cast_to(&encoder, CBC_CAST_TYPE_COUNT), "invalid enum operand value");
    EXPECT_DEATH(cbc_encode_cast_to(&encoder, static_cast<CbcCastType>(255)), "invalid enum operand value");
    EXPECT_DEATH(cbc_encode_funary_op(&encoder, CBC_FUNARY_COUNT), "invalid enum operand value");
    EXPECT_DEATH(cbc_encode_funary_op(&encoder, static_cast<CbcFunaryOp>(255)), "invalid enum operand value");
    EXPECT_DEATH(cbc_encode_fbin_op(&encoder, CBC_FBIN_COUNT), "invalid enum operand value");
    EXPECT_DEATH(cbc_encode_fbin_op(&encoder, static_cast<CbcFbinOp>(255)), "invalid enum operand value");
    EXPECT_DEATH(cbc_encode_common_op(&encoder, CBC_COMMON_COUNT), "invalid enum operand value");
    EXPECT_DEATH(cbc_encode_common_op(&encoder, static_cast<CbcCommonOp>(255)), "invalid enum operand value");
    EXPECT_DEATH(cbc_encode_checked_op(&encoder, CBC_CHECKED_COUNT), "invalid enum operand value");
    EXPECT_DEATH(cbc_encode_checked_op(&encoder, static_cast<CbcCheckedOp>(255)), "invalid enum operand value");
    EXPECT_DEATH(cbc_encode_saturating_op(&encoder, CBC_SATURATING_COUNT), "invalid enum operand value");
    EXPECT_DEATH(cbc_encode_saturating_op(&encoder, static_cast<CbcSaturatingOp>(255)), "invalid enum operand value");
    EXPECT_DEATH(cbc_encode_branch_op(&encoder, CBC_BRANCH_COUNT), "invalid enum operand value");
    EXPECT_DEATH(cbc_encode_branch_op(&encoder, static_cast<CbcBranchOp>(255)), "invalid enum operand value");
    EXPECT_DEATH(cbc_encode_load_access_kind(&encoder, CBC_LOAD_COUNT), "invalid enum operand value");
    EXPECT_DEATH(
        cbc_encode_load_access_kind(&encoder, static_cast<CbcLoadAccessKind>(255)), "invalid enum operand value"
    );
    EXPECT_DEATH(cbc_encode_store_access_kind(&encoder, CBC_STORE_COUNT), "invalid enum operand value");
    EXPECT_DEATH(
        cbc_encode_store_access_kind(&encoder, static_cast<CbcStoreAccessKind>(255)), "invalid enum operand value"
    );
    EXPECT_DEATH(cbc_encode_return_op(&encoder, CBC_RETURN_COUNT), "invalid enum operand value");
    EXPECT_DEATH(cbc_encode_return_op(&encoder, static_cast<CbcReturnOp>(255)), "invalid enum operand value");
}
