#include "cbc_records.h"
#include "cbc_test_support.h"
#include "cbc_validate.h"
#include <vector>
extern "C" {
#include "expr_encodings.h"
}
#ifdef CBC_WIP_ENCODER
#include "cbc_binary_internal.h"
#endif

TEST(ArenaTest, LocalStorageIsAlignedAndOnlyZeroAllocationClearsBytes) {
    ARENA_LOCAL(arena, 128);
    auto start = arena.cursor;
    auto end = arena.end;
    std::memset(reinterpret_cast<void*>(start), 0x5a, end - start);
    auto first = static_cast<unsigned char*>(arena_alloc(&arena, 17));
    EXPECT_EQ(start, reinterpret_cast<uintptr_t>(first));
    EXPECT_EQ(0u, reinterpret_cast<uintptr_t>(first) % ARENA_ALIGNMENT);
    EXPECT_EQ(nullptr, arena.chunks);
    for (unsigned index = 0; index < 17; index++) {
        EXPECT_EQ(0x5a, first[index]);
    }
    auto zeroed = static_cast<unsigned char*>(arena_zalloc(&arena, 19));
    EXPECT_EQ(start + 32, reinterpret_cast<uintptr_t>(zeroed));
    for (unsigned index = 0; index < 19; index++) {
        EXPECT_EQ(0, zeroed[index]);
    }
    EXPECT_EQ(0x5a, *reinterpret_cast<unsigned char*>(end - 1));
    auto empty = arena_alloc(&arena, 0);
    EXPECT_NE(nullptr, empty);
    EXPECT_EQ(0u, reinterpret_cast<uintptr_t>(empty) % ARENA_ALIGNMENT);
    arena_free(&arena);
    EXPECT_EQ(nullptr, arena.chunks);
    EXPECT_EQ(0u, arena.cursor);
    EXPECT_EQ(0u, arena.end);
    EXPECT_EQ(0x5a, first[0]);
    arena_free(&arena);
}

TEST(ArenaTest, LocalStorageFallsBackToHeapWithoutInvalidatingEarlierAllocations) {
    ARENA_LOCAL(arena, 64);
    ARENA_LOCAL(other, 64);
    auto first = static_cast<unsigned char*>(arena_alloc(&arena, 64));
    std::memset(first, 0x5a, 64);
    EXPECT_EQ(nullptr, arena.chunks);
    auto second = static_cast<unsigned char*>(arena_alloc(&arena, 32));
    ASSERT_NE(nullptr, arena.chunks);
    std::memset(second, 0x6b, 32);
    auto large = static_cast<unsigned char*>(arena_alloc(&arena, 3 * 1024 * 1024));
    large[0] = 0x7c;
    large[3 * 1024 * 1024 - 1] = 0x7d;
    EXPECT_EQ(0x5a, first[63]);
    EXPECT_EQ(0x6b, second[31]);
    EXPECT_EQ(0x7c, large[0]);
    EXPECT_EQ(0x7d, large[3 * 1024 * 1024 - 1]);
    EXPECT_NE(first, arena_alloc(&other, 64));
    EXPECT_EQ(nullptr, other.chunks);
    arena_free(&arena);
    EXPECT_EQ(0x5a, first[0]);
    EXPECT_NE(nullptr, arena_alloc(&arena, 16));
    EXPECT_NE(nullptr, arena.chunks);
    arena_free(&arena);
    arena_free(&other);
}

TEST(CbcRecordsTest, VocabularyClassifiesCompleteCatalogsWithoutFixedEntityNumbers) {
    Arena arena = ARENA_INITIALIZER;
    ExprUniverse universe{};
    expr_universe_init(&universe, &arena);
    auto text = [&](char const* name) {
        return expr_intern_string(&universe, name, static_cast<uint32_t>(std::strlen(name)));
    };
    Entity unrelated = text("unrelated");
    Entity number = expr_intern_inum(&universe, 42);
    for (unsigned kind = CBC_OPERAND_COUNT; kind > 0; kind--) {
        text(cbc_operand_name(static_cast<CbcOperandKind>(kind - 1)));
    }
    for (unsigned kind = CBC_INSTR_COUNT; kind > 0; kind--) {
        text(cbc_instruction_name(static_cast<CbcInstruction>(kind - 1)));
    }
    for (unsigned tag = TAG_COUNT; tag > 0; tag--) {
        text(cbc_tag_name(static_cast<Tag>(tag - 1)));
    }
    uint32_t count = universe.expr_count;
    CbcVocabulary vocabulary{};
    cbc_vocabulary_init(&vocabulary, &universe, &arena);
    EXPECT_EQ(count, universe.expr_count);
    for (unsigned tag = 0; tag < TAG_COUNT; tag++) {
        Entity entity = text(cbc_tag_name(static_cast<Tag>(tag)));
        EXPECT_EQ(entity, vocabulary.tags[tag]);
        EXPECT_EQ(tag, cbc_vocabulary_symbol(&vocabulary, entity));
        EXPECT_EQ(CBC_INSTR_COUNT, cbc_vocabulary_instruction(&vocabulary, entity));
        EXPECT_EQ(CBC_OPERAND_COUNT, cbc_vocabulary_operand(&vocabulary, entity));
    }
    for (unsigned kind = 0; kind < CBC_INSTR_COUNT; kind++) {
        Entity entity = text(cbc_instruction_name(static_cast<CbcInstruction>(kind)));
        EXPECT_EQ(kind, cbc_vocabulary_instruction(&vocabulary, entity));
        EXPECT_EQ(TAG_COUNT, cbc_vocabulary_symbol(&vocabulary, entity));
        EXPECT_EQ(CBC_OPERAND_COUNT, cbc_vocabulary_operand(&vocabulary, entity));
    }
    for (unsigned kind = 0; kind < CBC_OPERAND_COUNT; kind++) {
        Entity entity = text(cbc_operand_name(static_cast<CbcOperandKind>(kind)));
        EXPECT_EQ(kind, cbc_vocabulary_operand(&vocabulary, entity));
        EXPECT_EQ(TAG_COUNT, cbc_vocabulary_symbol(&vocabulary, entity));
        EXPECT_EQ(CBC_INSTR_COUNT, cbc_vocabulary_instruction(&vocabulary, entity));
    }
    for (Entity entity : {unrelated, number, ILLEGAL_ENTITY, count}) {
        EXPECT_EQ(TAG_COUNT, cbc_vocabulary_symbol(&vocabulary, entity));
        EXPECT_EQ(CBC_INSTR_COUNT, cbc_vocabulary_instruction(&vocabulary, entity));
        EXPECT_EQ(CBC_OPERAND_COUNT, cbc_vocabulary_operand(&vocabulary, entity));
    }
    CbcVocabulary absent{};
    EXPECT_EQ(TAG_COUNT, cbc_vocabulary_symbol(&absent, 0));
    EXPECT_EQ(CBC_INSTR_COUNT, cbc_vocabulary_instruction(&absent, 0));
    EXPECT_EQ(CBC_OPERAND_COUNT, cbc_vocabulary_operand(&absent, 0));
    arena_free(&arena);
}

TEST_F(CbcApiTest, SharedRecordAccessHandlesRemappedUniversesAndSchemas) {
    auto code = cbc_code_create(file);
    cbc_code_emit_return_ireg(code, CBC_RETURN_RET32, 1);
    auto owner = cbc_make_named_typesig(file, CBC_SYMBOL_TYPE_NAMED, Text("External"), empty);
    auto field = cbc_make_field_def(file, Text("external"), owner, empty, none);
    auto root = File(List({Method(Body(code))}), List({field}));
    CbcBuffer output{};
    ASSERT_EQ(CBC_SUCCESS, cbc_generate(file, root, &output));
    Arena arena = ARENA_INITIALIZER;
    ExprUniverse universe{};
    expr_universe_init(&universe, &arena);
    Entity prefix = expr_intern_string(&universe, "prefix", 6);
    Entity decoded = ILLEGAL_ENTITY;
    ASSERT_EQ(DECODE_OK,
              decode_expressions(reinterpret_cast<char const*>(output.data), output.size, &universe, &decoded));
    cbc_buffer_release(&output);
    EXPECT_EQ(prefix, expr_find_string(&universe, "prefix", 6));
    CbcVocabulary vocabulary{};
    cbc_vocabulary_init(&vocabulary, &universe, &arena);
    ASSERT_NE(nullptr, cbc_record_entries(&vocabulary, decoded));
    EXPECT_EQ(universe.expressions[decoded].entities, cbc_record_entries(&vocabulary, decoded));
    EXPECT_EQ(nullptr, cbc_record_entries(&vocabulary, prefix));
    EXPECT_EQ(ILLEGAL_ENTITY, cbc_record_property(&vocabulary, prefix, CBC_PROP_ETAG));
    EXPECT_EQ(ILLEGAL_ENTITY, cbc_record_property(&vocabulary, decoded, CBC_PROP_POSITION));
    auto schema = cbc_record_schema(&vocabulary, decoded);
    ASSERT_NE(nullptr, schema);
    EXPECT_EQ(CBC_ETAG_FILE, schema->etag);
    EXPECT_NE(nullptr, cbc_record_field(schema, CBC_PROP_FILE_VERSION));
    EXPECT_EQ(nullptr, cbc_record_field(schema, TAG_COUNT));
    for (Entity entity = 0; entity < universe.expr_count; entity++) {
        auto entries = cbc_record_entries(&vocabulary, entity);
        if (!entries) {
            continue;
        }
        std::vector<CbcProperty> properties;
        for (uint32_t index = 0; index < entries->count; index += 2) {
            properties.push_back({entries->items[index], entries->items[index + 1], nullptr});
        }
        EXPECT_EQ(cbc_schema_find(&universe, properties.data(), properties.size()),
                  cbc_record_schema(&vocabulary, entity));
    }
    CbcValidationError error{};
    EXPECT_EQ(CBC_VALID, cbc_validate_file(&universe, decoded, &error));
    EXPECT_EQ(CBC_VALID, cbc_validate_file(&universe, decoded, &error));
#ifdef CBC_WIP_ENCODER
    CbcBinaryModel model{};
    ASSERT_TRUE(cbc_binary_model_build(&model, &universe, decoded, &arena));
    auto entry = cbc_binary_tagged_node(&model, decoded);
    ASSERT_NE(nullptr, entry);
    EXPECT_EQ(CBC_ETAG_FILE, entry->tag);
    EXPECT_EQ(cbc_record_property(&vocabulary, decoded, CBC_PROP_TYPES), cbc_binary_property(entry, CBC_PROP_TYPES));
#endif
    arena_free(&arena);
}

TEST_F(CbcApiTest, RecordAccessPreservesRequiredAndPresentPropertyErrorOrder) {
    auto unknown = Text("aaa.unknown");
    auto etag = Text("prop.etag");
    auto root = Map({unknown, zero, etag, Text("cbc.file")});
    CbcValidationError error{};
    ASSERT_EQ(CBC_SEMANTIC_ERROR, cbc_file_validate(file, root, &error));
    EXPECT_EQ(CBC_MISSING_PROPERTY, error.code);
    EXPECT_EQ(root, error.entity);
    EXPECT_EQ(Text("prop.file.version"), error.property);
    root = Map({unknown, zero, etag, Text("cbc.file"), Text("prop.file.version"), Number(1), Text("prop.main.type"),
                none, Text("prop.deps"), none, Text("prop.aot.deps"), none, Text("prop.foreign.libs"), none,
                Text("prop.types"), empty, Text("prop.extensions"), empty});
    ASSERT_EQ(CBC_SEMANTIC_ERROR, cbc_file_validate(file, root, &error));
    EXPECT_EQ(CBC_UNKNOWN_PROPERTY, error.code);
    EXPECT_EQ(zero, error.entity);
    EXPECT_EQ(unknown, error.property);
}
