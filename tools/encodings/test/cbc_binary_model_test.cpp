#include "../../../src/cbc/opcode_values.h"
#include "cbc_binary.h"
#include "cbc_binary_internal.h"
#include "cbc_encode.h"
#include "cbc_segment.h"
#include <cstring>
#include <gtest/gtest.h>
#include <memory>
#include <set>
#include <string>
#include <vector>

TEST(CbcBinaryModelTest, ClassificationCatalogsHaveDisjointNames) {
    std::set<std::string> names;
    for (unsigned tag = 0; tag < TAG_COUNT; ++tag) {
        auto name = cbc_tag_name((Tag)tag);
        EXPECT_TRUE(names.insert(name).second) << name;
    }
    for (unsigned instruction = 0; instruction < CBC_INSTR_COUNT; ++instruction) {
        auto name = cbc_instruction_name((CbcInstruction)instruction);
        EXPECT_TRUE(names.insert(name).second) << name;
    }
    for (unsigned operand = 0; operand < CBC_OPERAND_COUNT; ++operand) {
        auto name = cbc_operand_name((CbcOperandKind)operand);
        EXPECT_TRUE(names.insert(name).second) << name;
    }
}

TEST(CbcBinaryModelTest, UnifiedClassificationsPreserveCategoryBoundaries) {
    std::unique_ptr<CbcFile, decltype(&cbc_file_destroy)> file(cbc_file_create(), cbc_file_destroy);
    std::vector<CbcValue> entities;
    std::vector<unsigned> expected;
    auto add = [&](char const* name, unsigned classification) {
        entities.push_back(cbc_value_string(file.get(), name, std::strlen(name)));
        expected.push_back(classification);
    };
    for (unsigned tag = 0; tag < TAG_COUNT; ++tag) {
        add(cbc_tag_name((Tag)tag), tag + 1);
    }
    for (unsigned instruction = 0; instruction < CBC_INSTR_COUNT; ++instruction) {
        add(cbc_instruction_name((CbcInstruction)instruction), CBC_BINARY_INSTRUCTION_BASE + instruction);
    }
    for (unsigned operand = 0; operand < CBC_OPERAND_COUNT; ++operand) {
        add(cbc_operand_name((CbcOperandKind)operand), CBC_BINARY_OPERAND_BASE + operand);
    }
    add("unclassified", 0);
    auto root = cbc_value_list(file.get(), entities.data(), entities.size());
    CbcBinaryLayout layout{};
    std::unique_ptr<Arena, decltype(&arena_free)> cleanup(&layout.arena, arena_free);
    ASSERT_TRUE(cbc_binary_view_build(&layout.model, cbc_file_universe(file.get()), root, &layout.arena));
    for (size_t index = 0; index < entities.size(); ++index) {
        unsigned classification = expected[index];
        EXPECT_EQ(index < TAG_COUNT ? index : TAG_COUNT, cbc_binary_model_symbol(&layout.model, entities[index]));
        EXPECT_EQ(classification >= CBC_BINARY_INSTRUCTION_BASE && classification < CBC_BINARY_OPERAND_BASE
                      ? classification - CBC_BINARY_INSTRUCTION_BASE
                      : CBC_INSTR_COUNT,
                  cbc_binary_model_instruction(&layout.model, entities[index]));
        EXPECT_EQ(classification >= CBC_BINARY_OPERAND_BASE ? classification - CBC_BINARY_OPERAND_BASE
                                                            : CBC_OPERAND_COUNT,
                  cbc_binary_model_operand(&layout.model, entities[index]));
        EXPECT_EQ(index < TAG_COUNT ? index : TAG_COUNT, cbc_binary_symbol(&layout, entities[index]));
    }
    for (Entity entity : {ILLEGAL_ENTITY, layout.model.entity_count}) {
        EXPECT_EQ(TAG_COUNT, cbc_binary_model_symbol(&layout.model, entity));
        EXPECT_EQ(CBC_INSTR_COUNT, cbc_binary_model_instruction(&layout.model, entity));
        EXPECT_EQ(CBC_OPERAND_COUNT, cbc_binary_model_operand(&layout.model, entity));
    }
    CbcBinaryModel empty{};
    EXPECT_EQ(TAG_COUNT, cbc_binary_model_symbol(&empty, 0));
    EXPECT_EQ(CBC_INSTR_COUNT, cbc_binary_model_instruction(&empty, 0));
    EXPECT_EQ(CBC_OPERAND_COUNT, cbc_binary_model_operand(&empty, 0));
    for (size_t index : {size_t(0), size_t(TAG_COUNT + CBC_INSTR_COUNT), entities.size() - 1}) {
        CbcValue children[] = {entities[index]};
        auto instruction = cbc_value_list(file.get(), children, 1);
        ASSERT_TRUE(cbc_binary_view_build(&layout.model, cbc_file_universe(file.get()), instruction, &layout.arena));
        EXPECT_NE(CBC_SUCCESS, cbc_value_validate(file.get(), instruction, nullptr, nullptr));
    }
}

TEST(CbcBinaryModelTest, BorrowsUniverseAndCachesReachableNodes) {
    std::unique_ptr<CbcFile, decltype(&cbc_file_destroy)> file(cbc_file_create(), cbc_file_destroy);
    CbcValue empty = cbc_value_list(file.get(), nullptr, 0);
    CbcValue none = cbc_value_none(file.get());
    CbcValue zero = cbc_value_integer(file.get(), 0);
    CbcValue name = cbc_value_string(file.get(), "Demo", 4);
    CbcValue unused = cbc_make_typesig(file.get(), CBC_SYMBOL_TYPE_U64, empty);
    cbc_file_add_type_def(file.get(), name, none, empty, empty, empty, zero,
                          cbc_value_symbol(file.get(), CBC_SYMBOL_ENUM_NOT_ENUM), empty, empty);
    CbcValue root = cbc_file_root(file.get());
    ASSERT_EQ(CBC_SUCCESS, cbc_file_validate(file.get(), root, nullptr, nullptr));
    Arena arena{};
    std::unique_ptr<Arena, decltype(&arena_free)> cleanup(&arena, arena_free);
    CbcBinaryModel model{};
    auto universe = cbc_file_universe(file.get());
    uint32_t original_count = universe->expr_count;
    ASSERT_TRUE(cbc_binary_model_build(&model, universe, root, &arena)) << model.error;
    EXPECT_EQ(universe, model.universe);
    EXPECT_EQ(original_count, universe->expr_count);
    EXPECT_EQ(nullptr, cbc_binary_tagged_node(&model, unused));
    auto const& definitions = model.tables[CBC_BINARY_TYPE_DEFS].entities;
    ASSERT_EQ(1u, definitions.size);
    auto entry = cbc_binary_tagged_node(&model, definitions.arr[0]);
    ASSERT_NE(nullptr, entry);
    EXPECT_EQ(name, cbc_binary_property(entry, CBC_PROP_NAME));
    EXPECT_EQ(none, cbc_binary_property(entry, CBC_PROP_SUPER));
    EXPECT_EQ(ILLEGAL_ENTITY, cbc_binary_property(entry, CBC_PROP_CODE));
    EXPECT_EQ(0u, cbc_binary_id(&model, CBC_BINARY_TYPE_DEFS, entry->source));
    EXPECT_EQ(0u, cbc_binary_id(&model, CBC_BINARY_STRINGS, name));
    EXPECT_EQ(CBC_BINARY_NO_ID, cbc_binary_id(&model, CBC_BINARY_STRINGS, none));
    auto appended = cbc_value_string(file.get(), "after-planning", 14);
    EXPECT_EQ(nullptr, cbc_binary_tagged_node(&model, appended));
    EXPECT_EQ(CBC_BINARY_NO_ID, cbc_binary_id(&model, CBC_BINARY_STRINGS, appended));
    EXPECT_EQ(CBC_BINARY_NO_ID, cbc_binary_id(&model, CBC_BINARY_METHOD_DEFS, entry->source));
}

TEST(CbcBinaryStringsTest, CountedBytesAndRequiredNoneRemainStrings) {
    std::unique_ptr<CbcFile, decltype(&cbc_file_destroy)> file(cbc_file_create(), cbc_file_destroy);
    auto empty = cbc_value_list(file.get(), nullptr, 0);
    auto none = cbc_value_none(file.get());
    auto zero = cbc_value_integer(file.get(), 0);
    char const bytes[] = {'a', '\0', 'b'};
    auto name = cbc_value_string(file.get(), bytes, sizeof(bytes));
    for (auto value : {name, none}) {
        cbc_file_add_type_def(file.get(), value, none, empty, empty, empty, zero,
                              cbc_value_symbol(file.get(), CBC_SYMBOL_ENUM_NOT_ENUM), empty, empty);
    }
    auto root = cbc_file_root(file.get());
    ASSERT_EQ(CBC_SUCCESS, cbc_file_validate(file.get(), root, nullptr, nullptr));
    Arena arena{};
    std::unique_ptr<Arena, decltype(&arena_free)> cleanup(&arena, arena_free);
    CbcBinaryModel model{};
    ASSERT_TRUE(cbc_binary_model_build(&model, cbc_file_universe(file.get()), root, &arena));
    CbcBinaryStrings strings{};
    ASSERT_TRUE(cbc_binary_strings_plan(&model, &strings, &arena));
    ASSERT_EQ(2u, strings.count);
    unsigned char output[32]{};
    CbcBinaryCursor cursor{};
    cbc_binary_cursor_init(&cursor, output, sizeof(output));
    ASSERT_TRUE(cbc_binary_strings_emit(&model, &strings, &cursor));
    EXPECT_EQ(strings.size, cursor.position);
    uint32_t offset;
    ASSERT_TRUE(cbc_binary_string_offset(&model, &strings, name, &offset));
    EXPECT_EQ(3, output[offset]);
    EXPECT_EQ(0, std::memcmp(bytes, output + offset + 1, sizeof(bytes)));
    ASSERT_TRUE(cbc_binary_string_offset(&model, &strings, none, &offset));
    EXPECT_EQ(4, output[offset]);
    EXPECT_EQ(0, std::memcmp("none", output + offset + 1, 4));
}

TEST(CbcBinaryTypesTest, MapsPrimitiveIdsAndMeasuresNamedSignatures) {
    std::unique_ptr<CbcFile, decltype(&cbc_file_destroy)> file(cbc_file_create(), cbc_file_destroy);
    auto empty = cbc_value_list(file.get(), nullptr, 0);
    auto none = cbc_value_none(file.get());
    auto zero = cbc_value_integer(file.get(), 0);
    auto integer = cbc_make_typesig(file.get(), CBC_SYMBOL_TYPE_I32, empty);
    auto name = cbc_value_string(file.get(), "Demo", 4);
    auto named = cbc_make_named_typesig(file.get(), CBC_SYMBOL_TYPE_NAMED, name, empty);
    CbcValue interfaces[] = {integer};
    cbc_file_add_type_def(file.get(), name, named, empty, empty, cbc_value_list(file.get(), interfaces, 1), zero,
                          cbc_value_symbol(file.get(), CBC_SYMBOL_ENUM_NOT_ENUM), empty, empty);
    auto root = cbc_file_root(file.get());
    ASSERT_EQ(CBC_SUCCESS, cbc_file_validate(file.get(), root, nullptr, nullptr));
    Arena arena{};
    std::unique_ptr<Arena, decltype(&arena_free)> cleanup(&arena, arena_free);
    CbcBinaryModel model{};
    ASSERT_TRUE(cbc_binary_model_build(&model, cbc_file_universe(file.get()), root, &arena));
    CbcBinaryStrings strings{};
    CbcBinaryTypes types{};
    ASSERT_TRUE(cbc_binary_strings_plan(&model, &strings, &arena));
    ASSERT_TRUE(cbc_binary_types_assign(&model, &types, &arena));
    uint32_t id;
    ASSERT_TRUE(cbc_binary_type_id(&model, &types, integer, &id));
    EXPECT_EQ(9u, id);
    ASSERT_TRUE(cbc_binary_type_id(&model, &types, named, &id));
    EXPECT_EQ(21u, id);
    ASSERT_TRUE(cbc_binary_types_plan(&model, &strings, &types, strings.size));
    EXPECT_EQ(1u, types.signature_count);
    EXPECT_EQ(2u, types.size);
    unsigned char output[8]{};
    CbcBinaryCursor cursor{};
    cbc_binary_cursor_init(&cursor, output, sizeof(output));
    ASSERT_TRUE(cbc_binary_types_emit(&model, &strings, &types, &cursor));
    EXPECT_EQ(1u, output[0]);
    EXPECT_EQ(0u, output[1]);
}

TEST(CbcBinaryModelTest, RejectsNonFileRoot) {
    std::unique_ptr<CbcFile, decltype(&cbc_file_destroy)> file(cbc_file_create(), cbc_file_destroy);
    CbcValue root = cbc_value_integer(file.get(), 12);
    Arena arena{};
    std::unique_ptr<Arena, decltype(&arena_free)> cleanup(&arena, arena_free);
    CbcBinaryModel model{};
    EXPECT_FALSE(cbc_binary_model_build(&model, cbc_file_universe(file.get()), root, &arena));
    EXPECT_STREQ("expected file entry", model.error);
    EXPECT_EQ(root, model.error_entity);
}

TEST(CbcBinaryOperationTest, NormalizesPhysicalSelectors) {
    Arena arena{};
    std::unique_ptr<Arena, decltype(&arena_free)> cleanup(&arena, arena_free);
    CbcEncoder encoder{};
    cbc_encoder_init(&encoder, &arena);
    CbcSegment segment{};
    cbc_segment_init(&segment, &encoder);
    cbc_emit_mov(&segment, CBC_WIDTH_32, 2, 3);
    cbc_emit_fmov(&segment, CBC_WIDTH_16, 2, 3);
    cbc_emit_bcc32_ireg(&segment, CBC_BRANCH_LT, 2, 3, "end");
    cbc_emit_bcc32_ireg(&segment, CBC_BRANCH_GE, 2, 3, "end");
    cbc_emit_return_ireg(&segment, CBC_RETURN_RET_REF, 2);
    cbc_emit_return_freg(&segment, CBC_RETURN_FRET16, 2);
    cbc_emit_return_freg(&segment, CBC_RETURN_FRET32, 2);
    cbc_emit_return_freg(&segment, CBC_RETURN_FRET64, 2);
    Entity instructions = cbc_segment_finish(&segment);
    CbcBinaryLayout layout{};
    ASSERT_TRUE(cbc_binary_model_build(&layout.model, &encoder.exprs_universe, cbc_encode_file(&encoder), &arena));
    unsigned const expected[] = {32, 16, 2, 3, 7, 9, 2, 3};
    auto entry = encoder.exprs_universe.expressions[instructions].entities;
    Entity sequence = ILLEGAL_ENTITY;
    for (; entry != &entity_list_dummy; entry = entry->link) {
        auto pair = encoder.exprs_universe.expressions[entry->entity].entities;
        if (pair->entity == encoder.tags[CBC_PROP_INSTRUCTIONS]) {
            sequence = pair->link->entity;
        }
    }
    ASSERT_NE(ILLEGAL_ENTITY, sequence);
    ASSERT_TRUE(cbc_binary_view_build(&layout.model, &encoder.exprs_universe, sequence, &arena));
    auto link = encoder.exprs_universe.expressions[sequence].entities;
    for (unsigned value : expected) {
        ASSERT_NE(&entity_list_dummy, link);
        CbcBinaryOperation operation{};
        cbc_binary_operation(&layout, link->entity, &operation);
        EXPECT_EQ(value, operation.numbers[0]);
        link = link->link;
    }
}

TEST(CbcBinaryInstructionTest, PreservesAllHalfPrecisionBitPatterns) {
    Arena arena{};
    std::unique_ptr<Arena, decltype(&arena_free)> cleanup(&arena, arena_free);
    CbcEncoder encoder{};
    cbc_encoder_init(&encoder, &arena);
    CbcBinaryLayout layout{};
    EntityBuffer values;
    entity_buffer_init(&values, &arena);
    for (uint32_t half = 0; half <= UINT16_MAX; ++half) {
        uint64_t sign = (uint64_t)(half & 0x8000) << 48;
        unsigned exponent = (half >> 10) & 31;
        uint64_t fraction = half & 1023;
        uint64_t raw;
        if (exponent == 31) {
            raw = sign | UINT64_C(0x7ff0000000000000) | (fraction << 42);
        } else if (exponent) {
            raw = sign | ((uint64_t)(exponent + 1008) << 52) | (fraction << 42);
        } else if (!fraction) {
            raw = sign;
        } else {
            unsigned shift = 0;
            while (!(fraction & 1024)) {
                fraction <<= 1;
                ++shift;
            }
            raw = sign | ((uint64_t)(1009 - shift) << 52) | ((fraction & 1023) << 42);
        }
        double value;
        std::memcpy(&value, &raw, sizeof(value));
        entity_buffer_pushback(&values, cbc_encode_intern_fnum(&encoder, value));
    }
    Entity sequence =
        expr_intern_list(&encoder.exprs_universe, entity_intern(&encoder.exprs_universe.entity_list_table, &values));
    ASSERT_TRUE(cbc_binary_view_build(&layout.model, &encoder.exprs_universe, sequence, &arena));
    for (uint32_t half = 0; half <= UINT16_MAX; ++half) {
        CbcBinaryOperation operation{};
        operation.kind = CBC_INSTR_FMOVI;
        operation.numbers[0] = 16;
        operation.numbers[1] = 2;
        operation.operands[2] = values.arr[half];
        unsigned char bytes[4]{};
        CbcBinaryCursor cursor{};
        cbc_binary_cursor_init(&cursor, bytes, sizeof(bytes));
        cbc_binary_instruction_write(&layout, &cursor, &operation, 0);
        ASSERT_FALSE(cursor.failed) << half;
        ASSERT_EQ(half, (unsigned)bytes[2] | ((unsigned)bytes[3] << 8)) << half;
    }
}

TEST(CbcBinaryInstructionTest, SharedEncodingFamiliesPreserveBytes) {
    struct Example {
        CbcInstruction kind;
        std::vector<uint64_t> numbers;
        int64_t displacement;
        std::vector<unsigned char> bytes;
    };
    Example const examples[] = {
        {CBC_INSTR_MOV, {32, 2, 3}, 0, {CBC_OPCODE_Mov32, 0x23}},
        {CBC_INSTR_FMOV, {16, 2, 3}, 0, {CBC_OPCODE_FMov16, 0x23}},
        {CBC_INSTR_COMMON, {1, 32, 2, 3, 4}, 0, {CBC_OPCODE_Binary32, 0x12, 0x34}},
        {CBC_INSTR_CHECKEDI, {1, 8, 2, 3, 31}, 0, {CBC_OPCODE_CBinaryImm8, 0x12, 0x3f, 1}},
        {CBC_INSTR_SATURATINGI, {1, 16, 2, 3, 31}, 0, {CBC_OPCODE_SBinImm8 + 1, 0x12, 0x3f, 1}},
        {CBC_INSTR_NULL_CHECK, {2}, 0, {CBC_OPCODE_RegGroup, CBC_REG_OPCODE_NullCheck * 16 + 2}},
        {CBC_INSTR_ARRAY_LENGTH, {2, 3}, 0, {CBC_OPCODE_ArrayLength, 0x23}},
        {CBC_INSTR_BOX_GENERIC, {2, 3, 4}, 0, {CBC_OPCODE_BoxGeneric, 0x23, 0x40}},
        {CBC_INSTR_BCC32_IREG,
         {1, 2, 3},
         -16,
         {CBC_OPCODE_WidePrefix, CBC_OPCODE_Bcc32, 0x12, 0x30, 255, 255, 255, 255}},
        {CBC_INSTR_SCC64I, {1, 2, 3, 31}, 0, {CBC_OPCODE_SccImm64, 0x12, 0x3f, 1}},
        {CBC_INSTR_LOAD_ARRAY_IREG, {1, 2, 3, 4}, 0, {CBC_OPCODE_LoadArray, 0x21, 0x34}},
        {CBC_INSTR_STORE_RAW_MEMORY_FREG, {1, 2, 3, 31}, 0, {CBC_OPCODE_StoreRawMemory, 0x23, 0x1f, 1}},
        {CBC_INSTR_LOAD_TAIL_PARAM_IREG, {1, 2, 3, 31}, 0, {CBC_OPCODE_LoadTailParam, 0x23, 0x10, 31}},
        {CBC_INSTR_STORE_UNTYPED_IREG, {1, 2, 31}, 0, {CBC_OPCODE_StoreUntyped, 0x21, 31}},
        {CBC_INSTR_COPY_LOCAL_GENERIC, {1, 2, 3}, 0, {CBC_OPCODE_CopyLocalGeneric, 0x12, 0x30}},
        {CBC_INSTR_COPY_TYPE_SLOT_GENERIC, {1, 2, 3}, 0, {CBC_OPCODE_CopyTypeSlotGeneric, 1, 2, 0x30}},
    };
    for (auto const& example : examples) {
        SCOPED_TRACE(cbc_instruction_name(example.kind));
        CbcBinaryLayout layout{};
        CbcBinaryOperation operation{};
        operation.kind = example.kind;
        for (size_t index = 0; index < example.numbers.size(); ++index) {
            operation.numbers[index] = example.numbers[index];
        }
        unsigned char bytes[32]{};
        CbcBinaryCursor cursor{}, measuring{};
        cbc_binary_cursor_init(&cursor, bytes, sizeof(bytes));
        cbc_binary_cursor_init(&measuring, nullptr, UINT32_MAX);
        cbc_binary_instruction_write(&layout, &cursor, &operation, example.displacement);
        cbc_binary_instruction_write(&layout, &measuring, &operation, example.displacement);
        ASSERT_FALSE(cursor.failed);
        ASSERT_FALSE(measuring.failed);
        EXPECT_EQ(example.bytes, std::vector<unsigned char>(bytes, bytes + cursor.position));
        EXPECT_EQ(cursor.position, measuring.position);
        for (uint32_t capacity = 0; capacity < example.bytes.size(); ++capacity) {
            std::vector<unsigned char> bounded(capacity + 1, 0x7f);
            cbc_binary_cursor_init(&cursor, bounded.data(), capacity);
            cbc_binary_instruction_write(&layout, &cursor, &operation, example.displacement);
            EXPECT_TRUE(cursor.failed);
            EXPECT_LE(cursor.position, capacity);
            EXPECT_EQ(0x7f, bounded[capacity]);
            auto position = cursor.position;
            cbc_binary_instruction_write(&layout, &cursor, &operation, example.displacement);
            EXPECT_TRUE(cursor.failed);
            EXPECT_EQ(position, cursor.position);
            EXPECT_EQ(0x7f, bounded[capacity]);
        }
    }
}

TEST(CbcBinaryInstructionTest, RejectsWideJumpOverflow) {
    CbcBinaryLayout layout{};
    CbcBinaryCursor cursor{};
    CbcBinaryOperation operation{};
    operation.kind = CBC_INSTR_JUMP;
    cbc_binary_cursor_init(&cursor, nullptr, UINT32_MAX);
    cbc_binary_instruction_write(&layout, &cursor, &operation, INT64_C(2147483648));
    EXPECT_TRUE(cursor.failed);
    EXPECT_EQ(0u, cursor.position);
}

TEST(CbcBinaryApiTest, EmptyFileIsDeterministicAndFailuresClearOutput) {
    std::unique_ptr<CbcFile, decltype(&cbc_file_destroy)> file(cbc_file_create(), cbc_file_destroy);
    CbcBuffer first{}, second{};
    char const* error = nullptr;
    cbc_file_set_file_version(file.get(), 1);
    auto root = cbc_file_root(file.get());
    ASSERT_TRUE(cbc_encode_binary(file.get(), root, &first, &error)) << (error ? error : "");
    std::unique_ptr<CbcBuffer, decltype(&cbc_buffer_release)> owner(&first, cbc_buffer_release);
    ASSERT_TRUE(cbc_encode_binary(file.get(), root, &second, &error));
    EXPECT_EQ(first.size, second.size);
    EXPECT_EQ(0, std::memcmp(first.data, second.data, first.size));
    EXPECT_EQ(0, std::memcmp(first.data, "CBC\1", 4));
    cbc_buffer_release(&second);
    EXPECT_FALSE(cbc_encode_binary(nullptr, root, &second, &error));
    EXPECT_EQ(nullptr, second.data);
    EXPECT_EQ(0u, second.size);
    EXPECT_NE(nullptr, error);
}

TEST(CbcBinaryApiTest, UnsupportedVersionRemainsRecoverable) {
    std::unique_ptr<CbcFile, decltype(&cbc_file_destroy)> file(cbc_file_create(), cbc_file_destroy);
    cbc_file_set_file_version(file.get(), 2);
    auto root = cbc_file_root(file.get());
    ASSERT_EQ(CBC_SUCCESS, cbc_file_validate(file.get(), root, nullptr, nullptr));
    CbcBuffer output{};
    char const* error = nullptr;
    EXPECT_FALSE(cbc_encode_binary(file.get(), root, &output, &error));
    EXPECT_EQ(nullptr, output.data);
    EXPECT_EQ(0u, output.size);
    ASSERT_NE(nullptr, error);
    EXPECT_NE(nullptr, std::strstr(error, "version 1"));
    cbc_file_set_file_version(file.get(), 1);
    ASSERT_TRUE(cbc_encode_binary(file.get(), cbc_file_root(file.get()), &output, &error));
    cbc_buffer_release(&output);
}

TEST(CbcBinaryApiTest, FieldConstantCompatibilityIsCheckedBeforeWriting) {
    std::unique_ptr<CbcFile, decltype(&cbc_file_destroy)> file(cbc_file_create(), cbc_file_destroy);
    auto empty = cbc_value_list(file.get(), nullptr, 0);
    auto none = cbc_value_none(file.get());
    auto name = cbc_value_string(file.get(), "Constant", 8);
    auto integer = cbc_make_typesig(file.get(), CBC_SYMBOL_TYPE_I32, empty);
    auto constant = cbc_make_constant(file.get(), CBC_SYMBOL_CONST_SIGNED, 37);
    auto field = cbc_make_field_def(file.get(), name, integer, empty, constant);
    cbc_file_add_type_def(file.get(), name, none, empty, cbc_value_list(file.get(), &field, 1), empty,
                          cbc_value_integer(file.get(), 0), cbc_value_symbol(file.get(), CBC_SYMBOL_ENUM_NOT_ENUM),
                          empty, empty);
    cbc_file_set_file_version(file.get(), 1);
    auto root = cbc_file_root(file.get());
    ASSERT_EQ(CBC_SUCCESS, cbc_file_validate(file.get(), root, nullptr, nullptr));
    CbcBuffer output{};
    char const* error = nullptr;
    EXPECT_FALSE(cbc_encode_binary(file.get(), root, &output, &error));
    EXPECT_EQ(nullptr, output.data);
    EXPECT_EQ(0u, output.size);
    ASSERT_NE(nullptr, error);
    EXPECT_NE(nullptr, std::strstr(error, "field constants"));
}

TEST(CbcBinaryCursorTest, CountingAndWritingAgree) {
    unsigned char bytes[32]{};
    CbcBinaryCursor measuring{}, writing{};
    cbc_binary_cursor_init(&measuring, nullptr, UINT32_MAX);
    cbc_binary_cursor_init(&writing, bytes, sizeof(bytes));
    for (auto cursor : {&measuring, &writing}) {
        ASSERT_TRUE(cbc_binary_fixed(cursor, 0x1234, 2));
        ASSERT_TRUE(cbc_binary_uleb(cursor, 624485));
        ASSERT_TRUE(cbc_binary_sleb(cursor, -624485));
        ASSERT_TRUE(cbc_binary_nibbles(cursor, 10, 5));
    }
    unsigned char const expected[] = {0x34, 0x12, 0xe5, 0x8e, 0x26, 0x9b, 0xf1, 0x59, 0xa5};
    EXPECT_EQ(sizeof(expected), measuring.position);
    EXPECT_EQ(measuring.position, writing.position);
    EXPECT_EQ(0, std::memcmp(bytes, expected, sizeof(expected)));
}

TEST(CbcBinaryCursorTest, BoundsFailuresAreStickyAndDoNotWritePastEnd) {
    unsigned char bytes[] = {0, 0, 0x7f};
    CbcBinaryCursor cursor{};
    cbc_binary_cursor_init(&cursor, bytes, 2);
    ASSERT_TRUE(cbc_binary_fixed(&cursor, 0x1234, 2));
    EXPECT_FALSE(cbc_binary_uleb(&cursor, 1));
    EXPECT_FALSE(cbc_binary_fixed(&cursor, 0, 0));
    EXPECT_EQ(2u, cursor.position);
    EXPECT_EQ(0x7f, bytes[2]);
    cbc_binary_cursor_init(&cursor, nullptr, UINT32_MAX);
    cursor.position = UINT32_MAX;
    EXPECT_FALSE(cbc_binary_fixed(&cursor, 1, 1));
    cbc_binary_cursor_init(&cursor, nullptr, UINT32_MAX);
    EXPECT_FALSE(cbc_binary_nibbles(&cursor, 16, 0));
    EXPECT_EQ(0u, cursor.position);
}

TEST(CbcBinaryViewTest, SharesWrappersAndPreservesOrderedOccurrences) {
    Arena arena{};
    std::unique_ptr<Arena, decltype(&arena_free)> cleanup(&arena, arena_free);
    ExprUniverse universe{};
    expr_universe_init(&universe, &arena);
    Entity scalar = expr_intern_inum(&universe, 42);
    Entity empty = expr_intern_list(&universe, &entity_list_dummy);
    Entity values[] = {scalar, empty, scalar};
    EntityBuffer children = BUF_FIXED(values);
    children.size = 3;
    Entity root = expr_intern_list(&universe, entity_intern(&universe.entity_list_table, &children));
    CbcBinaryModel model{};
    ASSERT_TRUE(cbc_binary_view_build(&model, &universe, root, &arena));
    auto node = cbc_binary_node(&model, root);
    ASSERT_NE(nullptr, node);
    ASSERT_EQ(3u, node->child_count);
    EXPECT_EQ(node->children[0].node, node->children[2].node);
    EXPECT_EQ(scalar, node->children[0].node->source);
    EXPECT_EQ(42u, node->children[0].node->value.inum);
    EXPECT_EQ(0u, node->children[1].node->child_count);
    EXPECT_EQ(EXPR_LIST, node->children[1].node->kind);
    EXPECT_EQ(nullptr, model.identities);
    EXPECT_EQ(ILLEGAL_ENTITY, cbc_binary_child(&model, root, 3));
}

TEST(CbcBinaryLayoutTest, TranslatesSectionLocationsAndChecksLimits) {
    CbcBinaryLayout layout{};
    auto& section = layout.sections[CBC_BINARY_METHOD_DEFS];
    section.file_position = 200;
    section.size = 50;
    CbcBinaryLocation location{CBC_BINARY_METHOD_DEFS, 7};
    uint32_t offset;
    ASSERT_TRUE(cbc_binary_location_offset(&layout, location, CBC_BINARY_FILE_RELATIVE, &offset));
    EXPECT_EQ(207u, offset);
    ASSERT_TRUE(cbc_binary_location_offset(&layout, location, CBC_BINARY_POOL_RELATIVE, &offset));
    EXPECT_EQ(207u - CBC_BINARY_HEADER_SIZE, offset);
    ASSERT_TRUE(cbc_binary_location_offset(&layout, location, CBC_BINARY_SECTION_RELATIVE, &offset));
    EXPECT_EQ(7u, offset);
    location.offset = 51;
    EXPECT_FALSE(cbc_binary_location_offset(&layout, location, CBC_BINARY_FILE_RELATIVE, &offset));
    location.offset = 7;
    section.file_position = UINT32_MAX;
    EXPECT_FALSE(cbc_binary_location_offset(&layout, location, CBC_BINARY_FILE_RELATIVE, &offset));
}

TEST(CbcBinaryCursorTest, CheckedWritesRejectTruncation) {
    unsigned char bytes[8]{};
    CbcBinaryCursor output{};
    cbc_binary_cursor_init(&output, bytes, sizeof(bytes));
    put_w8(&output, 256);
    EXPECT_TRUE(output.failed);
    EXPECT_EQ(0u, output.position);
    put_w8(&output, 1);
    EXPECT_EQ(0u, output.position);
    cbc_binary_cursor_init(&output, bytes, sizeof(bytes));
    put_w16(&output, 65536);
    EXPECT_TRUE(output.failed);
    EXPECT_EQ(0u, output.position);
    cbc_binary_cursor_init(&output, bytes, sizeof(bytes));
    put_w32(&output, UINT64_C(4294967296));
    EXPECT_TRUE(output.failed);
    EXPECT_EQ(0u, output.position);
}

TEST(CbcBinaryEntryTest, MethodArityUsesOneByte) {
    std::unique_ptr<CbcFile, decltype(&cbc_file_destroy)> file(cbc_file_create(), cbc_file_destroy);
    auto empty = cbc_value_list(file.get(), nullptr, 0);
    auto none = cbc_value_none(file.get());
    auto name = cbc_value_string(file.get(), "method", 6);
    auto signature = cbc_make_typesig(file.get(), CBC_SYMBOL_TYPE_UNIT, empty);
    auto method = cbc_make_method_def(file.get(), name, name, signature, none, empty, none, none, none,
                                      cbc_value_integer(file.get(), 127));
    cbc_file_add_type_def(file.get(), name, none, cbc_value_list(file.get(), &method, 1), empty, empty,
                          cbc_value_integer(file.get(), 0), cbc_value_symbol(file.get(), CBC_SYMBOL_ENUM_NOT_ENUM),
                          empty, empty);
    cbc_file_set_file_version(file.get(), 1);
    CbcBuffer output{};
    char const* error = nullptr;
    ASSERT_TRUE(cbc_encode_binary(file.get(), cbc_file_root(file.get()), &output, &error)) << (error ? error : "");
    EXPECT_GT(output.size, 37u);
    cbc_buffer_release(&output);
}

TEST(CbcBinaryViewTest, WrapsOriginalPropertyPairsAndRejectsDuplicateTags) {
    Arena arena{};
    std::unique_ptr<Arena, decltype(&arena_free)> cleanup(&arena, arena_free);
    CbcEncoder encoder{};
    cbc_encoder_init(&encoder, &arena);
    Entity root = cbc_encode_file(&encoder);
    CbcBinaryModel model{};
    ASSERT_TRUE(cbc_binary_view_build(&model, &encoder.exprs_universe, root, &arena));
    for (auto pair = encoder.exprs_universe.expressions[root].entities; pair != &entity_list_dummy; pair = pair->link) {
        auto wrapped = cbc_binary_node(&model, pair->entity);
        ASSERT_NE(nullptr, wrapped);
        EXPECT_EQ(2u, wrapped->child_count);
    }
    auto properties = encoder.exprs_universe.expressions[root].entities;
    Entity duplicate =
        expr_intern_list(&encoder.exprs_universe,
                         entity_cons_intern(&encoder.exprs_universe.entity_list_table, properties->entity, properties));
    EXPECT_FALSE(cbc_binary_view_build(&model, &encoder.exprs_universe, duplicate, &arena));
    EXPECT_STREQ("invalid or duplicate entry property", model.error);
}

TEST(CbcBinaryOperationTest, ValidationRejectsMissingAndMalformedInstructions) {
    std::unique_ptr<CbcFile, decltype(&cbc_file_destroy)> file(cbc_file_create(), cbc_file_destroy);
    auto scalar = cbc_value_integer(file.get(), 0);
    EXPECT_NE(CBC_SUCCESS, cbc_value_validate(file.get(), ILLEGAL_ENTITY, nullptr, nullptr));
    EXPECT_NE(CBC_SUCCESS, cbc_value_validate(file.get(), scalar, nullptr, nullptr));
}

TEST(CbcBinaryEntryTest, EmptyIndexIncludesTerminalBucket) {
    CbcBinaryLayout layout{};
    unsigned char bytes[12]{};
    CbcBinaryCursor output{};
    cbc_binary_cursor_init(&output, bytes, sizeof(bytes));
    cbc_binary_index_write(&layout, &output, ILLEGAL_ENTITY, CBC_BINARY_METHOD_DEFS, 0, -1);
    ASSERT_FALSE(output.failed);
    EXPECT_EQ(12u, output.position);
    EXPECT_EQ(1u, bytes[0]);
    for (unsigned index = 1; index < sizeof(bytes); ++index)
        EXPECT_EQ(0u, bytes[index]);
}

TEST(CbcBinaryEntryTest, NilExtensionBoundsAreOmitted) {
    std::unique_ptr<CbcFile, decltype(&cbc_file_destroy)> file(cbc_file_create(), cbc_file_destroy);
    auto empty = cbc_value_list(file.get(), nullptr, 0);
    auto nil = cbc_make_typesig(file.get(), CBC_SYMBOL_TYPE_NIL, empty);
    auto constraints = cbc_value_list(file.get(), &nil, 1);
    cbc_file_add_extension(file.get(), nil, empty, empty, cbc_value_integer(file.get(), 1), constraints);
    cbc_file_set_file_version(file.get(), 1);
    CbcBuffer output{};
    char const* error = nullptr;
    ASSERT_TRUE(cbc_encode_binary(file.get(), cbc_file_root(file.get()), &output, &error)) << (error ? error : "");
    EXPECT_GT(output.size, 37u);
    cbc_buffer_release(&output);
}

TEST(CbcBinaryEntryTest, RejectsIncompatibleMethodArity) {
    std::unique_ptr<CbcFile, decltype(&cbc_file_destroy)> file(cbc_file_create(), cbc_file_destroy);
    auto empty = cbc_value_list(file.get(), nullptr, 0);
    auto none = cbc_value_none(file.get());
    auto name = cbc_value_string(file.get(), "method", 6);
    auto signature = cbc_make_typesig(file.get(), CBC_SYMBOL_TYPE_UNIT, empty);
    auto method = cbc_make_method_def(file.get(), name, name, signature, none, empty, none, none, none,
                                      cbc_value_integer(file.get(), 128));
    cbc_file_add_type_def(file.get(), name, none, cbc_value_list(file.get(), &method, 1), empty, empty,
                          cbc_value_integer(file.get(), 0), cbc_value_symbol(file.get(), CBC_SYMBOL_ENUM_NOT_ENUM),
                          empty, empty);
    cbc_file_set_file_version(file.get(), 1);
    CbcBuffer output{};
    char const* error = nullptr;
    EXPECT_FALSE(cbc_encode_binary(file.get(), cbc_file_root(file.get()), &output, &error));
    EXPECT_EQ(nullptr, output.data);
    ASSERT_NE(nullptr, error);
    EXPECT_NE(nullptr, std::strstr(error, "validation"));
}
