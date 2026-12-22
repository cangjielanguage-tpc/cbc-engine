#include <cstring>
#include <gtest/gtest.h>
#include <initializer_list>
#include <string>
#include <vector>

#include "cbc_encode.h"
#include "cbc_instruction_schema.h"
#include "cbc_print.h"
#include "cbc_schema.h"

class CbcPrintTest : public testing::Test {
protected:
    Arena arena {};
    Arena output {};
    CbcEncoder encoder {};

    void SetUp() override
    {
        cbc_encoder_init(&encoder, &arena);
    }

    void TearDown() override
    {
        arena_free(&output);
        arena_free(&arena);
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

    Entity List(std::initializer_list<Entity> values)
    {
        return cbc_encode_list(&encoder, values.begin(), values.size());
    }

    Entity Pair(Tag tag, Entity value)
    {
        return List({ cbc_encode_tag(&encoder, tag), value });
    }

    std::string Print(Entity root, ExprPrintOptions const* options = nullptr, bool generic = false)
    {
        char const* text = nullptr;
        size_t size      = 0;
        auto print       = generic ? expr_print_string : cbc_print_string;
        EXPECT_EQ(EXPR_OK, print(&encoder.exprs_universe, root, options, &output, &text, &size));
        return text ? std::string(text, size) : std::string();
    }

    ExprStatus Status(Entity root, ExprPrintOptions const* options)
    {
        char const* text  = reinterpret_cast<char const*>(1);
        size_t size       = 99;
        ExprStatus status = cbc_print_string(&encoder.exprs_universe, root, options, &output, &text, &size);
        return status;
    }
};

TEST_F(CbcPrintTest, FullFileBuilderToWholeString)
{
    Entity empty            = List({});
    Entity none             = cbc_none(&encoder);
    Entity zero             = Number(0);
    Entity integer          = cbc_encode_cons_typesig(&encoder, CBC_TYPE_I32, empty);
    Entity signature        = cbc_encode_cons_functional_typesig(&encoder, empty, integer);
    Entity returnOperands[] = { cbc_encode_return_op(&encoder, CBC_RETURN_RET32), cbc_encode_ireg(&encoder, 1) };
    Entity instructions     = List({ cbc_encode_instruction(&encoder, CBC_INSTR_RETURN_IREG, returnOperands, 2) });
    Entity segment          = cbc_encode_cons_segment(&encoder, instructions);
    Entity code   = cbc_encode_cons_method_code(&encoder, segment, zero, zero, zero, zero, zero, empty, empty);
    Entity method = cbc_encode_cons_method_def(
        &encoder,
        String("main"),
        String("Demo"),
        signature,
        code,
        empty,
        String("demo.main"),
        String("demo.cj"),
        none,
        zero
    );
    Entity field = cbc_encode_cons_field_def(
        &encoder,
        String("answer"),
        integer,
        empty,
        cbc_encode_cons_constant(&encoder, CBC_CONST_SIGNED, static_cast<uint64_t>(-42))
    );
    cbc_encode_new_type_def(
        &encoder,
        String("Demo"),
        none,
        List({ method }),
        List({ field }),
        empty,
        zero,
        cbc_encode_tag(&encoder, CBC_ENUM_NOT_ENUM),
        empty,
        empty
    );
    cbc_encode_new_extension(&encoder, integer, empty, empty, zero, empty);
    cbc_encode_file_version(&encoder, 1);
    cbc_encode_main_type_name(&encoder, "Demo");
    cbc_encode_deps(&encoder, "std");
    ExprPrintOptions options {};
    options.indented     = 1;
    std::string expected = std::string(R"(
(cbc.file
  (prop.file.version 1)
  (prop.main.type "Demo")
  (prop.aot.deps none)
  (prop.foreign.libs none)
  (prop.deps "std")
  (prop.types
    ((type.def
        (prop.name "Demo")
        (prop.super none)
        (prop.methods
          ((method.def
              (prop.name "main")
              (prop.type.name "Demo")
              (prop.signature
                (type.sig
                  (prop.type type.functional)
                  (prop.type.args ())
                  (prop.result
                    (type.sig
                      (prop.type TYPE_I32)))))
              (prop.code
                (method.code
                  (prop.segment
                    (segment
                      (prop.instructions
                        ((instr.return.ireg (operand.return.op RET32) (operand.ireg 1))))))
                  (prop.untyped.stack.slots 0)
                  (prop.nonvol.i.regs 0)
                  (prop.nonvol.f.regs 0)
                  (prop.max.callee.stack.args 0)
                  (prop.native.calls 0)
                  (prop.stack.allocated.types ())
                  (prop.variable.size.types ())
                  (prop.exceptions ())
                  (prop.code.metadata ())))
              (prop.flags ())
              (prop.source.full.name "demo.main")
              (prop.source.file.name "demo.cj")
              (prop.linkage.name none)
              (prop.arity 0))))
        (prop.fields
          ((field.def
              (prop.name "answer")
              (prop.type
                (type.sig
                  (prop.type TYPE_I32)))
              (prop.flags ())
              (prop.value
                (constant
                  (prop.kind constant.signed)
                  (prop.value -42))))))
        (prop.interfaces ())
        (prop.arity 0)
        (prop.flags ())
        (prop.enum.kind enum.none)
        (prop.union.fields ()))))
  (prop.extensions
    ((extension
        (prop.extended.type
          (type.sig
            (prop.type TYPE_I32)))
        (prop.methods ())
        (prop.interfaces ())
        (prop.arity 0)
        (prop.constraints ()))))))")
                               .substr(1);
    EXPECT_EQ(expected, Print(cbc_encode_file(&encoder), &options));
}

TEST_F(CbcPrintTest, SignedAndUnsignedConstants)
{
    EXPECT_EQ(
        "(constant (prop.kind constant.signed) (prop.value -9223372036854775808))",
        Print(cbc_encode_cons_constant(&encoder, CBC_CONST_SIGNED, UINT64_C(1) << 63))
    );
    EXPECT_EQ(
        "(constant (prop.kind constant.signed) (prop.value -1))",
        Print(cbc_encode_cons_constant(&encoder, CBC_CONST_SIGNED, UINT64_MAX))
    );
    EXPECT_EQ(
        "(constant (prop.kind constant.unsigned) (prop.value 18446744073709551615))",
        Print(cbc_encode_cons_constant(&encoder, CBC_CONST_UNSIGNED, UINT64_MAX))
    );
}

TEST_F(CbcPrintTest, SchemaOrderAndUnknownBytewiseNames)
{
    Entity root = List(
        { List({ String("z"), Number(1) }),
          Pair(CBC_PROP_VALUE, String("none")),
          List({ String("a"), Number(2) }),
          Pair(CBC_PROP_ETAG, cbc_encode_tag(&encoder, CBC_ETAG_STRING_LITERAL)),
          List({ String("a\001"), Number(3) }) }
    );
    EXPECT_EQ("(string.literal (prop.value \"none\") (a 2) (\"a\\x01\" 3) (z 1))", Print(root));
    Entity reordered = List(
        { List({ String("a\001"), Number(3) }),
          Pair(CBC_PROP_ETAG, cbc_encode_tag(&encoder, CBC_ETAG_STRING_LITERAL)),
          List({ String("a"), Number(2) }),
          Pair(CBC_PROP_VALUE, String("none")),
          List({ String("z"), Number(1) }) }
    );
    EXPECT_EQ(Print(root), Print(reordered));
}

TEST_F(CbcPrintTest, RecordFormattingDoesNotValidateFields)
{
    Entity etag = Pair(CBC_PROP_ETAG, cbc_encode_tag(&encoder, CBC_ETAG_STRING_LITERAL));
    EXPECT_EQ("(string.literal)", Print(List({ etag })));
    EXPECT_EQ("(string.literal (prop.value 1))", Print(List({ etag, Pair(CBC_PROP_VALUE, Number(1)) })));
    EXPECT_EQ(
        "(string.literal (prop.value \"a\") (prop.value \"b\"))",
        Print(List({ etag, Pair(CBC_PROP_VALUE, String("a")), Pair(CBC_PROP_VALUE, String("b")) }))
    );
    EXPECT_EQ(
        "(constant (prop.kind constant.signed))",
        Print(List(
            { Pair(CBC_PROP_ETAG, cbc_encode_tag(&encoder, CBC_ETAG_CONSTANT)),
              Pair(CBC_PROP_KIND, cbc_encode_tag(&encoder, CBC_CONST_SIGNED)) }
        ))
    );
    EXPECT_EQ(
        "(constant (prop.kind constant.signed) (prop.value \"text\"))",
        Print(List(
            { Pair(CBC_PROP_ETAG, cbc_encode_tag(&encoder, CBC_ETAG_CONSTANT)),
              Pair(CBC_PROP_KIND, cbc_encode_tag(&encoder, CBC_CONST_SIGNED)),
              Pair(CBC_PROP_VALUE, String("text")) }
        ))
    );
    EXPECT_EQ(
        "(constant (prop.kind constant.signed) (prop.kind \"unsafe symbol\") (prop.value -1))",
        Print(List(
            { Pair(CBC_PROP_ETAG, cbc_encode_tag(&encoder, CBC_ETAG_CONSTANT)),
              Pair(CBC_PROP_KIND, cbc_encode_tag(&encoder, CBC_CONST_SIGNED)),
              Pair(CBC_PROP_KIND, String("unsafe symbol")),
              Pair(CBC_PROP_VALUE, Number(UINT64_MAX)) }
        ))
    );
}

TEST_F(CbcPrintTest, MalformedRecordsCanBePrintedExplicitlyAsGeneric)
{
    Entity etag                   = Pair(CBC_PROP_ETAG, cbc_encode_tag(&encoder, CBC_ETAG_STRING_LITERAL));
    std::vector<Entity> malformed = {
        List({ Pair(CBC_PROP_ETAG, String("future.record")), Pair(CBC_PROP_VALUE, Number(1)) }),
        List(
            { Pair(CBC_PROP_ETAG, cbc_encode_tag(&encoder, CBC_ETAG_TYPESIG)),
              Pair(CBC_PROP_TYPE, String("future.type")),
              Pair(CBC_PROP_TYPEARGS, List({})) }
        ),
        List({ etag, List({ String("value"), Number(1), Number(2) }) })
    };
    for (Entity root : malformed) {
        EXPECT_FALSE(Print(root, nullptr, true).empty());
    }
}

TEST_F(CbcPrintTest, UnknownInstructionsKeepNestedFormatting)
{
    Entity instruction =
        List({ String("instr.future"), cbc_encode_cons_constant(&encoder, CBC_CONST_SIGNED, UINT64_MAX) });
    EXPECT_EQ("(instr.future (constant (prop.kind constant.signed) (prop.value -1)))", Print(instruction));
}

TEST_F(CbcPrintTest, UnknownRecordHeadsAndOperandArityStillFormat)
{
    Entity nested = cbc_encode_cons_constant(&encoder, CBC_CONST_SIGNED, UINT64_MAX);
    Entity record = List({ Pair(CBC_PROP_ETAG, String("future.record")), Pair(CBC_PROP_VALUE, nested) });
    EXPECT_EQ("(future.record (prop.value (constant (prop.kind constant.signed) (prop.value -1))))", Print(record));
    EXPECT_EQ(
        "(operand.int.immediate -1 -2)",
        Print(List({ String("operand.int.immediate"), Number(UINT64_MAX), Number(UINT64_MAX - 1) }))
    );
    EXPECT_EQ("(instr.return.ireg)", Print(cbc_encode_instruction(&encoder, CBC_INSTR_RETURN_IREG, nullptr, 0)));
}

TEST_F(CbcPrintTest, BinaryStringsShareGenericEscaping)
{
    uint8_t bytes[] = { 0, 255, '"', '\\' };
    EXPECT_EQ(
        "(raw.data (prop.value \"\\x00\\xff\\\"\\\\\"))",
        Print(cbc_encode_cons_raw_data(&encoder, bytes, sizeof(bytes)))
    );
}

TEST_F(CbcPrintTest, AllSchemaVariantsHavePrintableShapes)
{
    size_t count                   = cbc_schemas_count;
    CbcRecordSchema const* schemas = cbc_schemas;
    EXPECT_GE(count, 36u);
    for (size_t index = 0; index < count; index++) {
        CbcRecordSchema const& schema = schemas[index];
        std::vector<Entity> properties { Pair(CBC_PROP_ETAG, cbc_encode_tag(&encoder, schema.etag)) };
        for (size_t field = 0; field < schema.field_count; field++) {
            CbcFieldSchema const& descriptor = schema.fields[field];
            Entity value                     = Number(1);
            switch (descriptor.kind) {
                case CBC_VALUE_STRING:   value = String("text"); break;
                case CBC_VALUE_SYMBOL:   value = cbc_encode_tag(&encoder, CBC_ENUM_NOT_ENUM); break;
                case CBC_VALUE_RECORD:
                case CBC_VALUE_SEQUENCE: value = List({}); break;
                default:                 break;
            }
            if (descriptor.property == schema.discriminator_property) {
                value = cbc_encode_tag(&encoder, schema.discriminator_value);
            }
            if (schema.etag == CBC_ETAG_TYPESIG && schema.discriminator_property < 0 &&
                descriptor.property == CBC_PROP_TYPE) {
                value = cbc_encode_tag(&encoder, CBC_TYPE_I32);
            }
            properties.push_back(Pair(descriptor.property, value));
        }
        Entity root = cbc_encode_list(&encoder, properties.data(), properties.size());
        EXPECT_EQ(
            "(" + std::string(cbc_tag_name(schema.etag)),
            Print(root).substr(0, std::strlen(cbc_tag_name(schema.etag)) + 1)
        ) << index;
    }
}

TEST_F(CbcPrintTest, BuilderVariantsAreRecognized)
{
    Entity empty                = List({});
    Entity none                 = cbc_none(&encoder);
    Entity number               = Number(3);
    Entity name                 = String("name");
    Entity sig                  = cbc_encode_cons_typesig(&encoder, CBC_TYPE_UNIT, empty);
    Entity aot                  = cbc_encode_aot_direct_call(&encoder, name);
    std::vector<Entity> records = { cbc_encode_cons_named_typesig(&encoder, CBC_TYPE_NAMED, name, empty),
                                    cbc_encode_cons_unary_typesig(&encoder, CBC_TYPE_ARRAY, sig),
                                    cbc_encode_cons_varray_typesig(&encoder, sig, number),
                                    cbc_encode_cons_type_variable(&encoder, CBC_TYPE_FUNC_VARIABLE, number),
                                    cbc_encode_cons_method_ref(&encoder, sig, name, sig, empty, none, empty),
                                    cbc_encode_cons_field_ref_single(&encoder, sig, name, sig, none),
                                    cbc_encode_cons_field_ref_const_index(&encoder, sig, number, sig),
                                    cbc_encode_cons_field_ref_multi(&encoder, empty),
                                    cbc_encode_cons_field_ref_none(&encoder, sig),
                                    aot,
                                    cbc_encode_aot_virtual_call(&encoder, number, number),
                                    cbc_encode_aot_interface_call(&encoder, number),
                                    cbc_encode_aot_static_field(&encoder, name),
                                    cbc_encode_aot_instance_field_aot(&encoder, number),
                                    cbc_encode_cons_indexed_aot_data(&encoder, number, aot) };
    for (Entity record : records) {
        EXPECT_NE("((", Print(record).substr(0, 2));
    }
}

TEST_F(CbcPrintTest, DepthLimits)
{
    Entity root = cbc_encode_file(&encoder);
    ExprPrintOptions options {};
    options.traversal.max_depth = 1;
    EXPECT_EQ(EXPR_ERR_LIMIT, Status(root, &options));
    EXPECT_EQ(EXPR_ERR_ENTITY, Status(ILLEGAL_ENTITY, nullptr));
    EXPECT_EQ(EXPR_ERR_ARGUMENT, cbc_print_string(&encoder.exprs_universe, root, nullptr, nullptr, nullptr, nullptr));
}

TEST_F(CbcPrintTest, GenericPrintingIsExplicitAndDuplicatesKeepNestedFormatting)
{
    Entity nested = cbc_encode_cons_constant(&encoder, CBC_CONST_SIGNED, UINT64_MAX);
    Entity root   = List(
        { List({ String("broken") }),
            Pair(CBC_PROP_ETAG, cbc_encode_tag(&encoder, CBC_ETAG_STRING_LITERAL)),
            Pair(CBC_PROP_VALUE, nested) }
    );
    EXPECT_NE(std::string::npos, Print(root, nullptr, true).find("broken"));
    Entity duplicate = List(
        { Pair(CBC_PROP_ETAG, cbc_encode_tag(&encoder, CBC_ETAG_STRING_LITERAL)),
          Pair(CBC_PROP_VALUE, String("ok")),
          List({ String("extra"), nested }),
          List({ String("extra"), nested }) }
    );
    EXPECT_EQ(
        "(string.literal (prop.value \"ok\") (extra (constant (prop.kind constant.signed) (prop.value -1)))"
        " (extra (constant (prop.kind constant.signed) (prop.value -1))))",
        Print(duplicate)
    );
}

TEST_F(CbcPrintTest, RecognitionDoesNotDependOnEncoderTagIds)
{
    ExprUniverse universe {};
    expr_universe_init(&universe, &arena);
    expr_intern_string(&universe, "padding", 7);
    auto string = [&](char const* text) { return expr_intern_string(&universe, text, std::strlen(text)); };
    auto list   = [&](std::initializer_list<Entity> values) {
        EntityBuffer buffer {};
        entity_buffer_init(&buffer, &arena);
        for (Entity value : values) {
            entity_buffer_pushback(&buffer, value);
        }
        return expr_intern_list(&universe, entity_intern(&universe.entity_list_table, &buffer));
    };
    Entity root = list(
        { list({ string("prop.value"), string("hello") }), list({ string("prop.etag"), string("string.literal") }) }
    );
    char const* text = nullptr;
    size_t size      = 0;
    ASSERT_EQ(EXPR_OK, cbc_print_string(&universe, root, nullptr, &output, &text, &size));
    EXPECT_EQ("(string.literal (prop.value \"hello\"))", std::string(text, size));
}

TEST_F(CbcPrintTest, PrinterSymbolsAreIndependentAndDoNotMutateInput)
{
    ExprUniverse universe {};
    expr_universe_init(&universe, &arena);
    for (unsigned index = 0; index < 200; index++) {
        std::string text = "padding" + std::to_string(index);
        expr_intern_string(&universe, text.data(), text.size());
    }
    auto string = [&](char const* text) { return expr_intern_string(&universe, text, std::strlen(text)); };
    auto list   = [&](std::initializer_list<Entity> values) {
        EntityBuffer buffer {};
        entity_buffer_init(&buffer, &arena);
        for (Entity value : values) {
            entity_buffer_pushback(&buffer, value);
        }
        return expr_intern_list(&universe, entity_intern(&universe.entity_list_table, &buffer));
    };
    Entity root = list(
        { string("instr.return.ireg"),
          list({ string("operand.return.op"), string("RET32") }),
          list({ string("operand.ireg"), expr_intern_inum(&universe, 1) }) }
    );
    ExprUniverse before = universe;
    for (unsigned iteration = 0; iteration < 3; iteration++) {
        char const* text = nullptr;
        size_t size      = 0;
        ASSERT_EQ(EXPR_OK, cbc_print_string(&universe, root, nullptr, &output, &text, &size));
        EXPECT_EQ("(instr.return.ireg (operand.return.op RET32) (operand.ireg 1))", std::string(text, size));
        EXPECT_EQ(before.expr_count, universe.expr_count);
        EXPECT_EQ(before.intern_capacity, universe.intern_capacity);
        EXPECT_EQ(before.intern_entries, universe.intern_entries);
        EXPECT_EQ(before.expressions, universe.expressions);
        EXPECT_EQ(before.tags, universe.tags);
    }
    Entity nested = cbc_encode_instruction(&encoder, CBC_INSTR_NOP, nullptr, 0);
    for (std::string name : { std::string("instr.nop\0suffix", 16),
                              std::string("operand.ireg\0suffix", 19),
                              std::string("instr.unknown"),
                              std::string("operand.unknown") }) {
        Entity symbol  = cbc_encode_intern_string(&encoder, name.data(), name.size());
        Entity unknown = List({ symbol, nested });
        EXPECT_NE(std::string::npos, Print(unknown, nullptr, true).find("instr.nop"));
    }
}

TEST_F(CbcPrintTest, PreparedStateStoresInputEntitiesAndMissingSentinels)
{
    ExprUniverse universe {};
    expr_universe_init(&universe, &arena);
    CbcPrintState state;
    cbc_print_state_init(&state, &universe);
    for (Entity entity : state.instructions) {
        EXPECT_EQ(ILLEGAL_ENTITY, entity);
    }
    for (Entity entity : state.operands) {
        EXPECT_EQ(ILLEGAL_ENTITY, entity);
    }
    for (Entity entity : state.tags) {
        EXPECT_EQ(ILLEGAL_ENTITY, entity);
    }
    EXPECT_FALSE(cbc_print_is_tag(&state, ILLEGAL_ENTITY, CBC_NONE));
    EXPECT_EQ(CBC_SYMBOL_OTHER, cbc_print_symbol(&state, ILLEGAL_ENTITY).family);
    Entity instruction = expr_intern_string(&universe, "instr.nop", 9);
    ASSERT_EQ(0u, instruction);
    Entity operand    = expr_intern_string(&universe, "operand.ireg", 12);
    char const* alias = cbc_tag_name(CBC_ETAG_SEGMENT);
    Entity segment    = expr_intern_string(&universe, alias, std::strlen(alias));
    uint32_t count    = universe.expr_count;
    cbc_print_state_init(&state, &universe);
    EXPECT_EQ(count, universe.expr_count);
    EXPECT_EQ(instruction, state.instructions[CBC_INSTR_NOP]);
    EXPECT_EQ(ILLEGAL_ENTITY, state.instructions[CBC_INSTR_RETURN_IREG]);
    EXPECT_EQ(operand, state.operands[CBC_OPERAND_IREG]);
    EXPECT_EQ(segment, state.tags[CBC_ETAG_SEGMENT]);
    EXPECT_EQ(CBC_INSTR_NOP, cbc_print_symbol(&state, instruction).instruction);
    EXPECT_EQ(CBC_OPERAND_IREG, cbc_print_symbol(&state, operand).operand);
    EXPECT_TRUE(cbc_print_is_tag(&state, segment, CBC_ETAG_SEGMENT));
    EXPECT_FALSE(cbc_print_is_tag(&state, ILLEGAL_ENTITY, CBC_NONE));
}

TEST_F(CbcPrintTest, ReadOnlyStringLookupHandlesMissingAndBinaryNames)
{
    ExprUniverse universe {};
    expr_universe_init(&universe, &arena);
    EXPECT_EQ(ILLEGAL_ENTITY, expr_find_string(&universe, "missing", 7));
    char const bytes[] = { 'a', '\0', static_cast<char>(0xff) };
    Entity binary      = expr_intern_string(&universe, bytes, sizeof(bytes));
    Entity empty       = expr_intern_string(&universe, nullptr, 0);
    for (unsigned index = 0; index < 200; index++) {
        std::string name = "symbol" + std::to_string(index);
        Entity entity    = expr_intern_string(&universe, name.data(), name.size());
        EXPECT_EQ(entity, expr_find_string(&universe, name.data(), name.size()));
    }
    ExprUniverse before = universe;
    EXPECT_EQ(binary, expr_find_string(&universe, bytes, sizeof(bytes)));
    EXPECT_EQ(empty, expr_find_string(&universe, nullptr, 0));
    EXPECT_EQ(ILLEGAL_ENTITY, expr_find_string(&universe, bytes, 1));
    EXPECT_EQ(ILLEGAL_ENTITY, expr_find_string(&universe, "missing", 7));
    EXPECT_EQ(before.expr_count, universe.expr_count);
    EXPECT_EQ(before.intern_entries, universe.intern_entries);
}

TEST_F(CbcPrintTest, StreamOwnsWriteFailures)
{
    Entity root = cbc_encode_file(&encoder);
    bool failed = false;
    auto write  = [](void* context, char const*, size_t) { *static_cast<bool*>(context) = true; };
    EXPECT_EQ(EXPR_OK, cbc_print(&encoder.exprs_universe, root, nullptr, write, &failed));
    EXPECT_TRUE(failed);
}

TEST_F(CbcPrintTest, InstructionSegmentMatchesWholeString)
{
    Entity move[]   = { cbc_encode_integer_width(&encoder, CBC_WIDTH_64),
                        cbc_encode_ireg(&encoder, 1),
                        cbc_encode_int_immediate(&encoder, -42) };
    Entity branch[] = { cbc_encode_branch_op(&encoder, CBC_BRANCH_EQ),
                        cbc_encode_ireg(&encoder, 1),
                        cbc_encode_int_immediate(&encoder, 0),
                        cbc_encode_label(&encoder, "done") };
    Entity result[] = { cbc_encode_return_op(&encoder, CBC_RETURN_RET64), cbc_encode_ireg(&encoder, 1) };
    Entity root     = cbc_encode_cons_segment(
        &encoder,
        List(
            { cbc_encode_instruction(&encoder, CBC_INSTR_MOVI, move, 3),
                  cbc_encode_instruction(&encoder, CBC_INSTR_BCC64I, branch, 4),
                  cbc_encode_instruction(&encoder, CBC_INSTR_NOP, nullptr, 0),
                  cbc_encode_instruction(&encoder, CBC_INSTR_RETURN_IREG, result, 2) }
        )
    );
    ExprPrintOptions options {};
    options.indented     = 1;
    std::string expected = std::string(R"(
(segment
  (prop.instructions
    ((instr.movi (operand.integer.width 64) (operand.ireg 1) (operand.int.immediate -42))
      (instr.bcc64i (operand.branch.op EQ) (operand.ireg 1) (operand.int.immediate 0) (operand.label done))
      (instr.nop)
      (instr.return.ireg (operand.return.op RET64) (operand.ireg 1))))))")
                               .substr(1);
    EXPECT_EQ(expected, Print(root, &options));
}

TEST_F(CbcPrintTest, FlatInstructionsIncludeNestedOperandsAndRestoreIndentation)
{
    Entity empty     = List({});
    Entity signature = cbc_encode_cons_typesig(&encoder, CBC_TYPE_I32, empty);
    Entity method =
        cbc_encode_cons_method_ref(&encoder, signature, String("method"), signature, empty, cbc_none(&encoder), empty);
    Entity arguments[] = { cbc_encode_ireg(&encoder, 1), cbc_encode_freg(&encoder, 2) };
    Entity operands[]  = { cbc_encode_operand(&encoder, CBC_OPERAND_METHOD, method),
                           cbc_encode_operand_group(&encoder, CBC_OPERAND_ARGUMENTS, arguments, 2) };
    Entity instruction = cbc_encode_instruction(&encoder, CBC_INSTR_CALL_DIRECT, operands, 2);
    Entity following   = cbc_encode_cons_string_literal(&encoder, String("after"));
    ExprPrintOptions options {};
    options.indented     = 1;
    options.indent_width = 3;
    std::string compact  = Print(instruction);
    EXPECT_EQ(std::string::npos, compact.find('\n'));
    EXPECT_EQ(compact, Print(instruction, &options));
    EXPECT_EQ(
        "(" + compact + "\n   (string.literal\n      (prop.value \"after\")))",
        Print(List({ instruction, following }), &options)
    );
    options.traversal.max_depth = 2;
    char const* text            = nullptr;
    size_t size                 = 0;
    EXPECT_EQ(
        EXPR_ERR_LIMIT,
        cbc_print_string(&encoder.exprs_universe, List({ instruction, following }), &options, &output, &text, &size)
    );
    EXPECT_NE(std::string::npos, std::string(text, size).find("\n   (string.literal\n"));
}

TEST_F(CbcPrintTest, InstructionOperandsDoNotValidateConstraints)
{
    auto operand = [&](CbcOperandKind kind, uint64_t value) {
        return cbc_encode_operand(&encoder, kind, Number(value));
    };
    EXPECT_EQ("(operand.ireg 14)", Print(cbc_encode_ireg(&encoder, 14)));
    EXPECT_EQ("(operand.freg 15)", Print(cbc_encode_freg(&encoder, 15)));
    EXPECT_EQ("(operand.untyped.slot 65535)", Print(operand(CBC_OPERAND_UNTYPED_SLOT, 65535)));
    EXPECT_EQ(
        "(operand.int.immediate -9223372036854775808)", Print(operand(CBC_OPERAND_INT_IMMEDIATE, UINT64_C(1) << 63))
    );
    EXPECT_EQ("(operand.float.immediate -0)", Print(cbc_encode_float_immediate(&encoder, -0.0)));
    Entity bad[] = { cbc_encode_ireg(&encoder, 15),
                     cbc_encode_freg(&encoder, 16),
                     operand(CBC_OPERAND_TYPED_SLOT, 65536),
                     operand(CBC_OPERAND_LABEL, UINT64_C(1) << 32),
                     RawSelector(&encoder, CBC_COMMON_OP, "ADD8"),
                     RawSelector(&encoder, CBC_FUNARY_OP, "SIN8"),
                     cbc_encode_operand(&encoder, CBC_OPERAND_IREG, String("one")) };
    for (Entity value : bad) {
        EXPECT_NE(Print(value, nullptr, true), Print(value));
    }
    EXPECT_EQ("(operand.funary.op LOG1032)", Print(RawSelector(&encoder, CBC_FUNARY_OP, "LOG1032")));
    Entity bitfields[] = { cbc_encode_int_immediate(&encoder, 32),
                           cbc_encode_int_immediate(&encoder, 64),
                           cbc_encode_int_immediate(&encoder, 1),
                           cbc_encode_int_immediate(&encoder, 63),
                           cbc_encode_int_immediate(&encoder, 127) };
    Entity group       = cbc_encode_operand_group(&encoder, CBC_OPERAND_BITFIELD, bitfields, 5);
    EXPECT_NE("(\"", Print(group).substr(0, 2));
    bitfields[4] = cbc_encode_int_immediate(&encoder, 128);
    group        = cbc_encode_operand_group(&encoder, CBC_OPERAND_BITFIELD, bitfields, 5);
    EXPECT_NE(Print(group, nullptr, true), Print(group));
    Entity arguments[] = { cbc_encode_ireg(&encoder, 1),
                           cbc_encode_freg(&encoder, 2),
                           operand(CBC_OPERAND_UNTYPED_SLOT, 3) };
    group              = cbc_encode_operand_group(&encoder, CBC_OPERAND_ARGUMENTS, arguments, 3);
    EXPECT_EQ("(operand.arguments ((operand.ireg 1) (operand.freg 2) (operand.untyped.slot 3)))", Print(group));
}

TEST_F(CbcPrintTest, InstructionFormattingDoesNotValidateArityOrSemantics)
{
    auto instruction = [&](CbcInstruction kind, std::initializer_list<Entity> values) {
        return cbc_encode_instruction(&encoder, kind, values.begin(), values.size());
    };
    auto selector    = [&](CbcOperandKind kind, char const* name) { return RawSelector(&encoder, kind, name); };
    Entity integer   = cbc_encode_ireg(&encoder, 1);
    Entity floating  = cbc_encode_freg(&encoder, 1);
    Entity immediate = cbc_encode_int_immediate(&encoder, -1);
    Entity bad[]     = {
        instruction(CBC_INSTR_NOP, { integer }),
        instruction(CBC_INSTR_RETURN_IREG, {}),
        instruction(CBC_INSTR_MOVI, { selector(CBC_INTEGER_WIDTH, "FMOV32"), integer, floating }),
        instruction(CBC_INSTR_COMMONI, { selector(CBC_COMMON_OP, "ADD32"), integer, integer, immediate }),
        instruction(CBC_INSTR_COMMON, { selector(CBC_COMMON_OP, "ADD32I"), integer, integer, integer }),
        instruction(
            CBC_INSTR_BCC16, { selector(CBC_BRANCH_OP, "EQ"), floating, floating, cbc_encode_label(&encoder, "done") }
        ),
        instruction(CBC_INSTR_CAST_FREG_IREG, { selector(CBC_CAST_FROM, "I8_TO_F64"), floating, integer }),
        instruction(CBC_INSTR_RETURN_IREG, { selector(CBC_RETURN_OP, "FRET64"), integer }),
        instruction(CBC_INSTR_LOAD_ARRAY_IREG, { selector(CBC_LOAD_ACCESS_KIND, "LD_F32"), integer, integer, integer }),
        List({ String("instr.future"), integer }),
        List({ String("operand.future"), Number(3) })
    };
    for (Entity value : bad) {
        EXPECT_NE(Print(value, nullptr, true), Print(value));
    }
    Entity cast = instruction(CBC_INSTR_CAST_FREG_IREG, { selector(CBC_CAST_FROM, "I32_TO_F64"), floating, integer });
    EXPECT_EQ("(instr.cast.freg.ireg (operand.cast.from I32_TO_F64) (operand.freg 1) (operand.ireg 1))", Print(cast));
}

TEST_F(CbcPrintTest, InstructionCatalogAndOperandDescriptorsAreComplete)
{
    for (unsigned kind = 0; kind < CBC_OPERAND_COUNT; kind++) {
        ASSERT_NE(nullptr, cbc_operand_schema(kind));
        EXPECT_EQ(kind, cbc_operand_schema(kind)->kind);
        EXPECT_NE(nullptr, cbc_operand_name(kind));
    }
    for (unsigned kind = 0; kind < CBC_INSTR_COUNT; kind++) {
        ASSERT_NE(nullptr, cbc_instruction_schema(kind));
        EXPECT_EQ(cbc_instruction_name(kind), cbc_instruction_schema(kind)->name);
        EXPECT_LE(cbc_instruction_arity(kind), CBC_MAX_INSTRUCTION_OPERANDS);
        for (unsigned index = 0; index < cbc_instruction_arity(kind); index++) {
            EXPECT_NE(nullptr, cbc_operand_schema(cbc_instruction_operand_kind(kind, index)));
        }
    }
    EXPECT_EQ(nullptr, cbc_instruction_schema(CBC_INSTR_COUNT));
    EXPECT_EQ(nullptr, cbc_operand_schema(CBC_OPERAND_COUNT));
}

TEST_F(CbcPrintTest, EveryInstructionPrintsThroughBuilderApis)
{
    Entity empty     = List({});
    Entity none      = cbc_none(&encoder);
    Entity sig       = cbc_encode_cons_typesig(&encoder, CBC_TYPE_I32, empty);
    Entity field     = cbc_encode_cons_field_ref_single(&encoder, sig, String("field"), sig, none);
    Entity method    = cbc_encode_cons_method_ref(&encoder, sig, String("method"), sig, empty, none, empty);
    auto makeOperand = [&](CbcOperandKind kind, CbcInstruction instruction) -> Entity {
        switch (kind) {
            case CBC_OPERAND_IREG:            return cbc_encode_ireg(&encoder, 1);
            case CBC_OPERAND_FREG:            return cbc_encode_freg(&encoder, 1);
            case CBC_OPERAND_LABEL:           return cbc_encode_label(&encoder, "done");
            case CBC_OPERAND_FLOAT_IMMEDIATE: return cbc_encode_float_immediate(&encoder, 1.5);
            case CBC_OPERAND_INT_IMMEDIATE:   return cbc_encode_int_immediate(&encoder, -1);
            case CBC_OPERAND_FIELD:           return cbc_encode_operand(&encoder, kind, field);
            case CBC_OPERAND_METHOD:          return cbc_encode_operand(&encoder, kind, method);
            case CBC_OPERAND_SIGNATURE:       return cbc_encode_operand(&encoder, kind, sig);
            case CBC_OPERAND_STRING:
                return cbc_encode_operand(&encoder, kind, cbc_encode_cons_string_literal(&encoder, String("text")));
            case CBC_OPERAND_ARGUMENTS:  return cbc_encode_operand_group(&encoder, kind, nullptr, 0);
            case CBC_OPERAND_LOCATION:
            case CBC_OPERAND_TYPE_INFOS: {
                Entity members[] = { cbc_encode_ireg(&encoder, 1), cbc_encode_ireg(&encoder, 2) };
                return cbc_encode_operand_group(&encoder, kind, members, 2);
            }
            case CBC_OPERAND_BITFIELD: {
                Entity members[] = { cbc_encode_int_immediate(&encoder, 32),
                                     cbc_encode_int_immediate(&encoder, 64),
                                     cbc_encode_int_immediate(&encoder, 1),
                                     cbc_encode_int_immediate(&encoder, 0),
                                     cbc_encode_int_immediate(&encoder, 8) };
                return cbc_encode_operand_group(&encoder, kind, members, 5);
            }
            case CBC_INTEGER_WIDTH:    return cbc_encode_integer_width(&encoder, CBC_WIDTH_32);
            case CBC_FLOAT_WIDTH:      return cbc_encode_float_width(&encoder, CBC_WIDTH_32);
            case CBC_ARITHMETIC_WIDTH: return cbc_encode_arithmetic_width(&encoder, CBC_WIDTH_32);
            case CBC_FUNARY_OP:        return cbc_encode_funary_op(&encoder, CBC_FUNARY_NEG);
            case CBC_FBIN_OP:          return cbc_encode_fbin_op(&encoder, CBC_FBIN_ADD);
            case CBC_COMMON_OP:        return cbc_encode_common_op(&encoder, CBC_COMMON_ADD);
            case CBC_CHECKED_OP:       return cbc_encode_checked_op(&encoder, CBC_CHECKED_ADD);
            case CBC_SATURATING_OP:    return cbc_encode_saturating_op(&encoder, CBC_SATURATING_ADD);
            case CBC_CAST_FROM:        return cbc_encode_cast_from(&encoder, CBC_CAST_I32);
            case CBC_CAST_TO:          return cbc_encode_cast_to(&encoder, CBC_CAST_F64);
            case CBC_BRANCH_OP:
                return cbc_encode_branch_op(
                    &encoder,
                    std::strstr(cbc_instruction_name(instruction), ".freg") || instruction == CBC_INSTR_BCC16 ||
                            instruction == CBC_INSTR_SCC16
                        ? CBC_BRANCH_FEQ
                        : CBC_BRANCH_EQ
                );
            case CBC_LOAD_ACCESS_KIND:
                return cbc_encode_load_access_kind(
                    &encoder,
                    cbc_instruction_schema(instruction)->operands[1] == CBC_OPERAND_FREG ? CBC_LOAD_F32 : CBC_LOAD_32
                );
            case CBC_STORE_ACCESS_KIND:
                return cbc_encode_store_access_kind(
                    &encoder,
                    cbc_instruction_schema(instruction)->operands[1] == CBC_OPERAND_FREG ? CBC_STORE_F32 : CBC_STORE_32
                );
            case CBC_RETURN_OP:
                return cbc_encode_return_op(
                    &encoder,
                    cbc_instruction_schema(instruction)->operands[1] == CBC_OPERAND_FREG ? CBC_RETURN_FRET32
                                                                                         : CBC_RETURN_RET32
                );
            default: return cbc_encode_operand(&encoder, kind, Number(1));
        }
    };
    for (unsigned kind = 0; kind < CBC_INSTR_COUNT; kind++) {
        std::vector<Entity> values;
        for (unsigned index = 0; index < cbc_instruction_arity(kind); index++) {
            values.push_back(makeOperand(cbc_instruction_operand_kind(kind, index), kind));
        }
        Entity root = cbc_encode_instruction(&encoder, kind, values.data(), values.size());
        EXPECT_EQ(
            "(" + std::string(cbc_instruction_name(kind)),
            Print(root).substr(0, std::strlen(cbc_instruction_name(kind)) + 1)
        ) << kind;
        for (unsigned index = 0; index < values.size(); index++) {
            CbcOperandKind operandKind = cbc_instruction_operand_kind(kind, index);
            if (operandKind != CBC_OPERAND_IREG && operandKind != CBC_OPERAND_FREG) {
                continue;
            }
            Entity saved = values[index];
            values[index] =
                operandKind == CBC_OPERAND_IREG ? cbc_encode_freg(&encoder, 1) : cbc_encode_ireg(&encoder, 1);
            Entity malformed = cbc_encode_instruction(&encoder, kind, values.data(), values.size());
            EXPECT_NE(Print(malformed, nullptr, true), Print(malformed)) << kind << ":" << index;
            values[index] = saved;
        }
    }
}

TEST_F(CbcPrintTest, SelectorFormattingDoesNotValidateNamesOrWidths)
{
    struct Case {
        CbcOperandKind kind;
        char const* text;
        bool valid;
    };

    Case cases[] = { { CBC_FUNARY_OP, "LOG1032", true },     { CBC_FUNARY_OP, "LOG264", true },
                     { CBC_FUNARY_OP, "LOG1032I", false },   { CBC_FBIN_OP, "ADD16", true },
                     { CBC_FBIN_OP, "ADD32I", false },       { CBC_CHECKED_OP, "NEG8I", true },
                     { CBC_COMMON_OP, "ADD8", false },       { CBC_COMMON_OP, "ADD032", false },
                     { CBC_SATURATING_OP, "ULSL64I", true }, { CBC_FLOAT_WIDTH, "16", false } };
    for (auto const& item : cases) {
        Entity root = RawSelector(&encoder, item.kind, item.text);
        EXPECT_NE(Print(root, nullptr, true), Print(root)) << item.text;
    }
    for (std::string text : { std::string("MOV32\0extra", 11), std::string("MOV32") + std::string(256, 'I') }) {
        Entity payload = cbc_encode_intern_string(&encoder, text.data(), text.size());
        Entity root    = cbc_encode_operand(&encoder, CBC_INTEGER_WIDTH, payload);
        EXPECT_NE(Print(root, nullptr, true), Print(root));
    }
}

TEST_F(CbcPrintTest, CastFormattingDoesNotValidateConversionsOrBanks)
{
    Entity values[] = { cbc_encode_cast_from(&encoder, CBC_CAST_I8),
                        cbc_encode_cast_to(&encoder, CBC_CAST_F64),
                        cbc_encode_freg(&encoder, 1),
                        cbc_encode_ireg(&encoder, 2) };
    Entity root     = cbc_encode_instruction(&encoder, CBC_INSTR_CAST_FREG_IREG, values, 4);
    EXPECT_EQ(
        "(instr.cast.freg.ireg (operand.cast.from I8) (operand.cast.to F64) (operand.freg 1) (operand.ireg 2))",
        Print(root)
    );
}

TEST_F(CbcPrintTest, IndependentOperationsAndWidthsPrintCompactly)
{
    Entity values[] = { cbc_encode_funary_op(&encoder, CBC_FUNARY_SQRT),
                        cbc_encode_float_width(&encoder, CBC_WIDTH_32),
                        cbc_encode_freg(&encoder, 1),
                        cbc_encode_freg(&encoder, 2) };
    EXPECT_EQ(
        "(instr.funary (operand.funary.op SQRT) (operand.float.width 32) (operand.freg 1) (operand.freg 2))",
        Print(cbc_encode_instruction(&encoder, CBC_INSTR_FUNARY, values, 4))
    );
    Entity binary[] = { cbc_encode_common_op(&encoder, CBC_COMMON_ADD),
                        cbc_encode_integer_width(&encoder, CBC_WIDTH_64),
                        cbc_encode_ireg(&encoder, 1),
                        cbc_encode_ireg(&encoder, 2),
                        cbc_encode_int_immediate(&encoder, 3) };
    EXPECT_EQ(
        "(instr.commoni (operand.common.op ADD) (operand.integer.width 64) (operand.ireg 1) (operand.ireg 2) "
        "(operand.int.immediate 3))",
        Print(cbc_encode_instruction(&encoder, CBC_INSTR_COMMONI, binary, 5))
    );
}

TEST_F(CbcPrintTest, GroupsPreserveChildrenWithoutValidation)
{
    Entity none    = cbc_encode_operand(&encoder, CBC_OPERAND_NONE, cbc_none(&encoder));
    Entity integer = cbc_encode_ireg(&encoder, 1);
    Entity bad[]   = {
        cbc_encode_operand_group(&encoder, CBC_OPERAND_ARGUMENTS, &none, 1),
        cbc_encode_operand_group(&encoder, CBC_OPERAND_LOCATION, &integer, 1),
        cbc_encode_operand(&encoder, CBC_OPERAND_LOCATION, List({ integer, none })),
        cbc_encode_operand(&encoder, CBC_OPERAND_TYPE_INFOS, List({ integer, cbc_encode_freg(&encoder, 1) }))
    };
    for (Entity root : bad) {
        EXPECT_NE(Print(root, nullptr, true), Print(root));
    }
    Entity empty     = List({});
    Entity signature = cbc_encode_cons_typesig(&encoder, CBC_TYPE_I32, empty);
    Entity field =
        cbc_encode_cons_field_ref_single(&encoder, signature, String("field"), signature, cbc_none(&encoder));
    Entity location = cbc_encode_operand(
        &encoder, CBC_OPERAND_LOCATION, List({ integer, cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, field) })
    );
    EXPECT_NE(Print(location, nullptr, true), Print(location));
    Entity oversized = cbc_encode_operand(&encoder, CBC_OPERAND_LOCATION, List({ integer, integer, integer }));
    EXPECT_NE(Print(oversized, nullptr, true), Print(oversized));
    std::vector<Entity> arguments(128, integer);
    Entity root = cbc_encode_operand_group(&encoder, CBC_OPERAND_ARGUMENTS, arguments.data(), arguments.size());
    std::string expected = "(operand.arguments (";
    for (size_t index = 0; index < arguments.size(); index++) {
        if (index) {
            expected += " ";
        }
        expected += "(operand.ireg 1)";
    }
    expected += "))";
    EXPECT_EQ(expected, Print(root));
}

TEST_F(CbcPrintTest, BranchFormattingDoesNotValidateComparisons)
{
    Entity integer  = cbc_encode_ireg(&encoder, 1);
    Entity floating = cbc_encode_freg(&encoder, 1);
    for (CbcInstruction kind : { CBC_INSTR_BCC32I, CBC_INSTR_BCC64I, CBC_INSTR_SCC32I, CBC_INSTR_SCC64I }) {
        bool branch = kind == CBC_INSTR_BCC32I || kind == CBC_INSTR_BCC64I;
        for (char const* selector : { "EQ", "REQ", "RNE", "FEQ" }) {
            for (int immediate : { 0, 1 }) {
                Entity comparison = RawSelector(&encoder, CBC_BRANCH_OP, selector);
                Entity value      = cbc_encode_int_immediate(&encoder, immediate);
                Entity values[]   = {
                    comparison, integer, branch ? value : integer, branch ? cbc_encode_label(&encoder, "done") : value
                };
                Entity root = cbc_encode_instruction(&encoder, kind, values, 4);
                EXPECT_NE(Print(root), Print(root, nullptr, true)) << kind << selector << immediate;
            }
        }
    }
    for (CbcInstruction kind :
         { CBC_INSTR_BCC32_FREG, CBC_INSTR_BCC64_FREG, CBC_INSTR_SCC32_FREG, CBC_INSTR_SCC64_FREG }) {
        bool branch = kind == CBC_INSTR_BCC32_FREG || kind == CBC_INSTR_BCC64_FREG;
        for (char const* selector : { "FEQ", "EQ" }) {
            Entity values[] = { RawSelector(&encoder, CBC_BRANCH_OP, selector),
                                branch ? floating : integer,
                                floating,
                                branch ? cbc_encode_label(&encoder, "done") : floating };
            Entity root     = cbc_encode_instruction(&encoder, kind, values, 4);
            EXPECT_NE(Print(root), Print(root, nullptr, true)) << kind;
        }
    }
}

TEST_F(CbcPrintTest, InstructionsUseSharedDepthLimit)
{
    Entity values[] = { cbc_encode_integer_width(&encoder, CBC_WIDTH_64),
                        cbc_encode_ireg(&encoder, 1),
                        cbc_encode_int_immediate(&encoder, -1) };
    Entity root     = cbc_encode_instruction(&encoder, CBC_INSTR_MOVI, values, 3);
    ExprPrintOptions options {};
    options.traversal.max_depth = 2;
    EXPECT_EQ(EXPR_ERR_LIMIT, Status(root, &options));
    Entity cyclic    = cbc_encode_operand_group(&encoder, CBC_OPERAND_ARGUMENTS, values, 1);
    Entity group     = encoder.exprs_universe.expressions[cyclic].entities->link->entity;
    EntityList* link = encoder.exprs_universe.expressions[group].entities;
    Entity saved     = link->entity;
    link->entity     = cyclic;
    EXPECT_EQ(EXPR_ERR_LIMIT, Status(cyclic, nullptr));
    link->entity = saved;
}

TEST_F(CbcPrintTest, LimitsBoundLoopsAndBrokenListLinksAreReported)
{
    Entity root      = List({ Number(4) });
    EntityList* link = encoder.exprs_universe.expressions[root].entities;
    Entity saved     = link->entity;
    link->entity     = root;
    EXPECT_EQ(EXPR_ERR_LIMIT, Status(root, nullptr));
    link->entity     = saved;
    EntityList* next = link->link;
    link->link       = nullptr;
    EXPECT_EQ(EXPR_ERR_LIST, Status(root, nullptr));
    link->link = next;
}
