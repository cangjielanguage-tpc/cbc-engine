#include "cbc_test_support.h"
extern "C" {
#include "expr_encodings.h"
}
#include "expr_print.h"
#include <limits>
#include <vector>

extern "C" int cbc_public_c_smoke(void);

TEST_F(CbcApiTest, CompleteFileValidatesSerializesAndOwnsItsOutput) {
    auto code = cbc_code_create(file);
    cbc_code_emit_movi(code, CBC_WIDTH_32, 1, 42);
    cbc_code_emit_return_ireg(code, CBC_RETURN_RET32, 1);
    auto root = Program(code);
    CbcValidationError error{};
    ASSERT_EQ(CBC_SUCCESS, cbc_file_validate(file, root, &error));
    EXPECT_EQ(CBC_VALID, error.code);
    EXPECT_EQ(CBC_INVALID_VALUE_HANDLE, error.entity);
    CbcBuffer first{}, second{};
    ASSERT_EQ(CBC_SUCCESS, cbc_generate(file, root, &first));
    ASSERT_EQ(CBC_SUCCESS, cbc_generate(file, root, &second));
    ASSERT_GE(first.size, 16u);
    EXPECT_EQ(0, std::memcmp("EFMT:CBC", first.data, 8));
    ASSERT_EQ(first.size, second.size);
    EXPECT_EQ(0, std::memcmp(first.data, second.data, first.size));
    cbc_file_destroy(file);
    file = nullptr;
    EXPECT_EQ(0, std::memcmp("EFMT:CBC", first.data, 8));
    cbc_buffer_release(&first);
    cbc_buffer_release(&second);
    cbc_buffer_release(&first);
    EXPECT_EQ(nullptr, first.data);
    EXPECT_EQ(0u, first.size);
}

TEST_F(CbcApiTest, ValidationRequiresAWholeFileAndReportsTheOffendingEntity) {
    auto scalar = Number(42);
    CbcValidationError error{};
    EXPECT_EQ(CBC_SEMANTIC_ERROR, cbc_file_validate(file, scalar, &error));
    EXPECT_EQ(CBC_INVALID_RECORD, error.code);
    EXPECT_EQ(scalar, error.entity);
    EXPECT_EQ(CBC_INVALID_VALUE_HANDLE, error.property);
    EXPECT_EQ(CBC_SEMANTIC_ERROR, cbc_file_validate(nullptr, scalar, &error));
    EXPECT_EQ(CBC_INVALID_ARGUMENT, error.code);
    EXPECT_EQ(CBC_SEMANTIC_ERROR, cbc_file_validate(file, CBC_INVALID_VALUE_HANDLE, &error));
    EXPECT_EQ(CBC_INVALID_VALUE, error.code);
}

TEST_F(CbcApiTest, WrongFieldKindReportsItsValueAndProperty) {
    cbc_file_add_type_def(file, Number(7), none, empty, empty, empty, zero, Symbol(CBC_SYMBOL_ENUM_NOT_ENUM), empty,
                          empty);
    CbcValidationError error{};
    EXPECT_EQ(CBC_SEMANTIC_ERROR, cbc_file_validate(file, cbc_file_root(file), &error));
    EXPECT_EQ(CBC_INVALID_VALUE, error.code);
    EXPECT_EQ(Number(7), error.entity);
    EXPECT_EQ(Text("prop.name"), error.property);
}

TEST_F(CbcApiTest, TypeArityOverflowIsRejectedAtTheFileBoundary) {
    cbc_file_add_type_def(file, Text("Generic"), none, empty, empty, empty, Number(256),
                          Symbol(CBC_SYMBOL_ENUM_NOT_ENUM), empty, empty);
    Reject(cbc_file_root(file), CBC_INVALID_VALUE);
}

TEST_F(CbcApiTest, ConflictingAccessFlagsAreRejected) {
    auto field = cbc_make_field_def(file, Text("field"), integer,
                                    List({Symbol(CBC_SYMBOL_FLAG_PUBLIC), Symbol(CBC_SYMBOL_FLAG_PRIVATE)}), none);
    Reject(File(empty, List({field})), CBC_INVALID_COMBINATION);
}

TEST_F(CbcApiTest, SnapshotSurvivesBuilderClearAndLaterEmission) {
    auto code = cbc_code_create(file);
    cbc_code_emit_movi(code, CBC_WIDTH_32, 1, 42);
    auto oldBody = Body(code);
    cbc_code_clear(code);
    EXPECT_EQ(0u, cbc_code_instruction_count(code));
    cbc_code_emit_movi(code, CBC_WIDTH_32, 1, 99);
    auto root = File(List({Method(oldBody), Method(Body(code))}));
    ASSERT_EQ(CBC_SUCCESS, cbc_file_validate(file, root, nullptr));
    auto text = Print(root);
    auto first = text.find("(operand.int.immediate 42)");
    auto second = text.find("(operand.int.immediate 99)");
    EXPECT_NE(std::string::npos, first);
    EXPECT_NE(std::string::npos, second);
    EXPECT_LT(first, second);
}

TEST_F(CbcApiTest, FixedPrinterHasSortedMapKeysAndEscapesCountedStrings) {
    cbc_file_set_main_type_name(file, "a\"b");
    auto root = cbc_file_root(file);
    ASSERT_EQ(CBC_SUCCESS, cbc_file_validate(file, root, nullptr));
    auto text = Print(root);
    EXPECT_EQ("{:prop.aot.deps", text.substr(0, 15));
    EXPECT_NE(std::string::npos, text.find(":prop.etag cbc.file"));
    EXPECT_NE(std::string::npos, text.find(":prop.main.type \"a\\\"b\""));
    EXPECT_LT(text.find("prop.file.version"), text.find("prop.main.type"));
    EXPECT_EQ(text, Print(root));
}

TEST_F(CbcApiTest, InstructionPrintingUsesSignedImmediatesAndSymbolicSelectors) {
    auto code = cbc_code_create(file);
    cbc_code_emit_movi(code, CBC_WIDTH_64, 1, -42);
    cbc_code_emit_return_ireg(code, CBC_RETURN_RET64, 1);
    auto root = Program(code);
    ASSERT_EQ(CBC_SUCCESS, cbc_file_validate(file, root, nullptr));
    auto text = Print(root);
    EXPECT_NE(std::string::npos, text.find("(operand.int.immediate -42)"));
    EXPECT_NE(std::string::npos, text.find("(instr.movi "));
    EXPECT_NE(std::string::npos, text.find("(operand.ireg 1)"));
}

TEST_F(CbcApiTest, GenericExpressionCodecPreservesBytesNumbersAndRepeatedValues) {
    char const bytes[] = {'a', '\0', '\xff', '"', '\\'};
    auto binary = cbc_value_string(file, bytes, sizeof(bytes));
    auto values = List({binary, Number(UINT64_MAX), cbc_value_float(file, -0.0), binary, empty});
    CbcBuffer output{};
    ASSERT_EQ(CBC_SUCCESS, cbc_generate(file, values, &output));
    Arena arena{};
    ExprUniverse universe{};
    expr_universe_init(&universe, &arena);
    Entity root = ILLEGAL_ENTITY;
    ASSERT_EQ(DECODE_OK, decode_expressions(reinterpret_cast<char const*>(output.data), output.size, &universe, &root));
    std::string printed;
    expr_print(&universe, root, Append, &printed);
    EXPECT_EQ("(\"a\\x00\\xff\\\"\\\\\" 18446744073709551615 -0 \"a\\x00\\xff\\\"\\\\\" ())", printed);
    cbc_buffer_release(&output);
    arena_free(&arena);
}

TEST_F(CbcApiTest, ExpressionDecoderRejectsTruncationBadReferencesAndCycles) {
    auto values = List({Text("x"), Number(42)});
    CbcBuffer output{};
    ASSERT_EQ(CBC_SUCCESS, cbc_generate(file, values, &output));
    for (uint32_t size : {0u, 8u, 15u, output.size - 1}) {
        SCOPED_TRACE(size);
        Arena arena{};
        ExprUniverse universe{};
        expr_universe_init(&universe, &arena);
        Entity root = ILLEGAL_ENTITY;
        EXPECT_NE(DECODE_OK, decode_expressions(reinterpret_cast<char const*>(output.data), size, &universe, &root));
        arena_free(&arena);
    }
    uint32_t rootId;
    std::memcpy(&rootId, output.data + 8, 4);
    uint32_t count;
    std::memcpy(&count, output.data + 12, 4);
    uint32_t offset;
    std::memcpy(&offset, output.data + 16 + 4 * rootId, 4);
    for (uint32_t reference : {count, rootId}) {
        SCOPED_TRACE(reference);
        auto malformed = std::vector<unsigned char>(output.data, output.data + output.size);
        std::memcpy(malformed.data() + 16 + 4 * count + offset + 5, &reference, 4);
        Arena arena{};
        ExprUniverse universe{};
        expr_universe_init(&universe, &arena);
        Entity root = ILLEGAL_ENTITY;
        EXPECT_NE(DECODE_OK, decode_expressions(reinterpret_cast<char const*>(malformed.data()), malformed.size(),
                                                &universe, &root));
        arena_free(&arena);
    }
    cbc_buffer_release(&output);
}

TEST_F(CbcApiTest, WholeListsRemainCanonicalAcrossGrowthAndBorrowedInputReuse) {
    std::vector<CbcValue> values = {Number(31), Number(17), Number(31)};
    auto original = cbc_value_list(file, values.data(), values.size());
    values[0] = Number(99);
    EXPECT_NE(original, cbc_value_list(file, values.data(), values.size()));
    EXPECT_NE(original, List({Number(31), Number(17)}));
    EXPECT_NE(original, List({Number(17), Number(31), Number(31)}));
    for (uint32_t index = 0; index < 4096; index++) {
        List({Number(index), Number(index + 1), original});
    }
    EXPECT_EQ(original, List({Number(31), Number(17), Number(31)}));
    auto nested = List({original, empty, original});
    EXPECT_EQ(nested, List({List({Number(31), Number(17), Number(31)}), List({}), original}));
    CbcBuffer output{};
    ASSERT_EQ(CBC_SUCCESS, cbc_generate(file, nested, &output));
    Arena arena{};
    ExprUniverse universe{};
    expr_universe_init(&universe, &arena);
    Entity root = ILLEGAL_ENTITY;
    ASSERT_EQ(DECODE_OK, decode_expressions(reinterpret_cast<char const*>(output.data), output.size, &universe, &root));
    cbc_buffer_release(&output);
    std::string printed;
    expr_print(&universe, root, Append, &printed);
    EXPECT_EQ("((31 17 31) ()\n  (31 17 31))", printed);
    arena_free(&arena);
}

TEST_F(CbcApiTest, MapsSortStringKeysIndependentlyOfEntityIdsAndRoundTrip) {
    auto last = Text("z");
    auto first = Text("a");
    auto prefix = cbc_value_string(file, "a\0", 2);
    auto nested = Map({});
    CbcValue entries[] = {last, Number(3), prefix, Number(2), first, nested};
    auto original = cbc_value_map(file, entries, 6);
    entries[1] = zero;
    EXPECT_EQ(original, Map({first, nested, last, Number(3), prefix, Number(2)}));
    EXPECT_NE(original, List({first, nested, prefix, Number(2), last, Number(3)}));
    EXPECT_NE(nested, empty);
    CbcBuffer output{};
    ASSERT_EQ(CBC_SUCCESS, cbc_generate(file, original, &output));
    Arena arena{};
    ExprUniverse universe{};
    expr_universe_init(&universe, &arena);
    auto unrelated = expr_intern_string(&universe, "z", 1);
    Entity root = ILLEGAL_ENTITY;
    ASSERT_EQ(DECODE_OK, decode_expressions(reinterpret_cast<char const*>(output.data), output.size, &universe, &root));
    ASSERT_EQ(EXPR_MAP, universe.tags[root]);
    auto array = universe.expressions[root].entities;
    EXPECT_EQ(6u, array->count);
    EXPECT_LT(expr_compare_keys(&universe, array->items[0], array->items[2]), 0);
    EXPECT_LT(expr_compare_keys(&universe, array->items[2], array->items[4]), 0);
    EXPECT_EQ(3u, universe.expressions[expr_map_find(&universe, root, unrelated)].inum);
    EXPECT_EQ(ILLEGAL_ENTITY, expr_map_find(&universe, root, expr_intern_string(&universe, "missing", 7)));
    std::string text;
    expr_print(&universe, root, Append, &text);
    EXPECT_EQ("{:a {}\n :\"a\\x00\" 2\n :z 3}", text);
    cbc_buffer_release(&output);
    arena_free(&arena);
}

TEST_F(CbcApiTest, PrintersAlignNestedMapPropertiesWithTheirFirstKey) {
    auto nested = Map({Text("a"), Number(1), Text("b"), Number(2)});
    auto original = Map({Text("outer"), nested, Text("tail"), zero});
    EXPECT_EQ("{:outer {:a 1\n         :b 2}\n :tail 0}", Print(original));
    CbcBuffer output{};
    ASSERT_EQ(CBC_SUCCESS, cbc_generate(file, original, &output));
    Arena arena{};
    ExprUniverse universe{};
    expr_universe_init(&universe, &arena);
    Entity root = ILLEGAL_ENTITY;
    ASSERT_EQ(DECODE_OK, decode_expressions(reinterpret_cast<char const*>(output.data), output.size, &universe, &root));
    std::string text;
    expr_print(&universe, root, Append, &text);
    EXPECT_EQ("{:outer {:a 1\n         :b 2}\n :tail 0}", text);
    cbc_buffer_release(&output);
    arena_free(&arena);
}

TEST_F(CbcApiTest, MapSortingHandlesStackAndHeapBufferBoundaries) {
    for (uint32_t count : {63u, 64u, 65u, 256u}) {
        std::vector<CbcValue> entries;
        for (uint32_t index = count; index > 0; index--) {
            auto key = std::to_string(index);
            entries.push_back(cbc_value_string(file, key.data(), key.size()));
            entries.push_back(Number(index));
        }
        auto original = cbc_value_map(file, entries.data(), entries.size());
        CbcBuffer output{};
        ASSERT_EQ(CBC_SUCCESS, cbc_generate(file, original, &output));
        uint32_t rootId, expressionCount, offset, pairs;
        std::memcpy(&rootId, output.data + 8, 4);
        std::memcpy(&expressionCount, output.data + 12, 4);
        std::memcpy(&offset, output.data + 16 + rootId * 4, 4);
        std::memcpy(&pairs, output.data + 16 + expressionCount * 4 + offset + 1, 4);
        EXPECT_EQ(count, pairs);
        Arena arena{};
        ExprUniverse universe{};
        expr_universe_init(&universe, &arena);
        Entity root = ILLEGAL_ENTITY;
        ASSERT_EQ(DECODE_OK, decode_expressions(reinterpret_cast<char const*>(output.data), output.size, &universe, &root));
        EXPECT_EQ(count * 2, universe.expressions[root].entities->count);
        arena_free(&arena);
        cbc_buffer_release(&output);
    }
}

TEST_F(CbcApiTest, MapConstructionRejectsOddEntriesAndNonStringKeys) {
    EXPECT_DEATH(Map({Text("a")}), "invalid map entries");
    EXPECT_DEATH(Map({Number(1), zero}), "invalid map key");
}

TEST_F(CbcApiTest, MapDecoderRejectsUnsortedDuplicateNonStringAndOddKeys) {
    auto root = Map({Text("b"), Number(2), Text("a"), Number(1)});
    CbcBuffer output{};
    ASSERT_EQ(CBC_SUCCESS, cbc_generate(file, root, &output));
    auto read = [&](size_t offset) {
        uint32_t value;
        std::memcpy(&value, output.data + offset, 4);
        return value;
    };
    uint32_t count = read(12);
    size_t payload = 16 + 4 * count;
    size_t start = payload + read(16 + 4 * read(8));
    ASSERT_EQ(EXPR_MAP, output.data[start]);
    for (unsigned mutation = 0; mutation < 6; mutation++) {
        auto malformed = std::vector<unsigned char>(output.data, output.data + output.size);
        auto put = [&](size_t offset, uint32_t value) { std::memcpy(malformed.data() + offset, &value, 4); };
        if (mutation == 0) {
            put(start + 5, read(start + 13));
            put(start + 13, read(start + 5));
        } else if (mutation == 1) {
            put(start + 13, read(start + 5));
        } else if (mutation == 2) {
            put(start + 5, read(start + 9));
        } else if (mutation == 3) {
            put(start + 1, 3);
        } else if (mutation == 4) {
            put(start + 9, read(8));
        } else {
            put(start + 9, count);
        }
        Arena arena{};
        ExprUniverse universe{};
        expr_universe_init(&universe, &arena);
        Entity decoded = ILLEGAL_ENTITY;
        EXPECT_NE(DECODE_OK, decode_expressions(reinterpret_cast<char const*>(malformed.data()), malformed.size(),
                                               &universe, &decoded));
        arena_free(&arena);
    }
    cbc_buffer_release(&output);
}

TEST_F(CbcApiTest, CHeaderOnlyConsumerLinks) { EXPECT_EQ(0, cbc_public_c_smoke()); }
