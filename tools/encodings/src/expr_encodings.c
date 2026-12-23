#include "expr_encodings.h"
#include "alloc.h"
#include "errors.h"
#include "expressions.h"
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

typedef struct {
    char* buffer;
    uint32_t size;
    uint32_t capacity;
} ByteBuffer;

#define ENTITY_ID_SIZE sizeof(Entity)

char const MAGIC[] = "EFMT:CBC";
#define MAGIC_SIZE 8

#define ENDIANESS_IGNORE 0
#define ENDIANESS_HANDLE 1
#define MAX_DECODED_EXPR_COUNT (4 * 1024 * 1024)

static int checked_copy(char** cursor, void const* src, uint32_t size, uint32_t* size_left, int handle_endianess) {
    if (*size_left < size) {
        return 1;
    }
    (void)handle_endianess;
    memcpy(*cursor, src, size);
    *cursor += size;
    *size_left -= size;
    return 0;
}

static void xchecked_copy(char** cursor, void const* src, uint32_t size, uint32_t* size_left, int handle_endianess) {
    if (checked_copy(cursor, src, size, size_left, handle_endianess)) {
        xdie("out of bounds copy");
    }
}

static char* compute_offset(char* start, uint32_t section_size, uint32_t* offs_acc) {
    char* res = start + *offs_acc;
    *offs_acc += section_size;
    return res;
}

void encode_expressions(ExprUniverse* universe, Entity root, char** result, uint32_t* result_size) {
    if (root >= universe->expr_count) {
        xdie("root entity is out of range");
    }
    Arena scratch_arena = ARENA_INITIALIZER;

    Expression* expressions = universe->expressions;
    Tag* tags = universe->tags;
    uint32_t expr_count = universe->expr_count;

    uint32_t* offsets = arena_alloc(&scratch_arena, sizeof(uint32_t) * expr_count);
    uint32_t* sizes = arena_alloc(&scratch_arena, sizeof(uint32_t) * expr_count);

    for (uint32_t i = 0; i < expr_count; i++) {
        uint32_t size = 1;
        switch (tags[i]) {
            case EXPR_INT_NUMBER: size += sizeof(uint64_t); break;
            case EXPR_FLOAT_NUMBER: size += sizeof(double); break;
            case EXPR_MAP:
            case EXPR_LIST:
                size += sizeof(uint32_t);
                size += ENTITY_ID_SIZE * (expressions[i].entities)->count;
                break;

            case EXPR_STRING:
                if (expressions[i].string->size > UINT32_MAX - size - sizeof(uint32_t))
                    xdie("string too large to encode");
                size += sizeof(uint32_t);
                size += expressions[i].string->size;
                break;
        }
        sizes[i] = size;
    }

    uint32_t offset = 0;
    for (uint32_t i = 0; i < expr_count; i++) {
        offsets[i] = offset;
        offset += sizes[i];
    }
    uint32_t header_size = MAGIC_SIZE + sizeof(uint32_t);
    uint32_t payload_size = offset;
    uint32_t offset_table_size = sizeof(uint32_t) + sizeof(uint32_t) * expr_count;

    assert(strlen(MAGIC) == MAGIC_SIZE);
    uint32_t total_size = header_size + offset_table_size + payload_size;
    char* buffer = malloc(total_size);
    if (!buffer) {
        xdie("out of memory");
    }

    uint32_t offs_acc = 0;
    char* header = compute_offset(buffer, header_size, &offs_acc);
    char* offset_table = compute_offset(buffer, offset_table_size, &offs_acc);
    char* payload = compute_offset(buffer, payload_size, &offs_acc);
    assert(offs_acc == total_size);

    {
        uint32_t left = header_size;
        char* cursor = header;
        xchecked_copy(&cursor, MAGIC, MAGIC_SIZE, &left, ENDIANESS_IGNORE);
        xchecked_copy(&cursor, &root, sizeof(root), &left, ENDIANESS_HANDLE);
        assert(left == 0);
    }

    {
        uint32_t left = offset_table_size;
        char* cursor = offset_table;
        xchecked_copy(&cursor, &expr_count, sizeof(uint32_t), &left, ENDIANESS_HANDLE);
        for (uint32_t i = 0; i < expr_count; i++) {
            xchecked_copy(&cursor, &offsets[i], sizeof(uint32_t), &left, ENDIANESS_HANDLE);
        }
        assert(left == 0);
    }

    for (uint32_t i = 0; i < expr_count; i++) {
        uint32_t size = sizes[i];
        uint32_t offset = offsets[i];
        Expression expr = expressions[i];
        char* cursor = payload + offset;
        xchecked_copy(&cursor, &tags[i], 1, &size, ENDIANESS_HANDLE);
        switch (tags[i]) {
            case EXPR_INT_NUMBER: xchecked_copy(&cursor, &expr.inum, sizeof(uint64_t), &size, ENDIANESS_HANDLE); break;
            case EXPR_FLOAT_NUMBER: xchecked_copy(&cursor, &expr.fnum, sizeof(double), &size, ENDIANESS_HANDLE); break;
            case EXPR_MAP:
            case EXPR_LIST: {
                uint32_t len = tags[i] == EXPR_MAP ? expr.entities->count / 2 : expr.entities->count;
                xchecked_copy(&cursor, &len, sizeof(len), &size, ENDIANESS_HANDLE);
                EntityArray const* elements = expr.entities;
                for (uint32_t index = 0; index < elements->count; ++index) {
                    xchecked_copy(&cursor, &elements->items[index], sizeof(Entity), &size, ENDIANESS_HANDLE);
                }
                break;
            }
            case EXPR_STRING: {
                uint32_t len = expr.string->size;
                xchecked_copy(&cursor, &len, sizeof(len), &size, ENDIANESS_HANDLE);
                if (len != 0)
                    xchecked_copy(&cursor, expr.string->string, len, &size, ENDIANESS_IGNORE);
                break;
            }
        }
        assert(size == 0 && "mismatch of computed size and actual encoding of expressions");
    }

    *result = buffer;
    *result_size = total_size;
    arena_free(&scratch_arena);
}

static int decode(void* dst, char const** cursor, uint32_t size, uint32_t* size_left, int handle_endianess) {
    if (*size_left < size) {
        return 1;
    }
    (void)handle_endianess;
    memcpy(dst, *cursor, size);
    *cursor += size;
    *size_left -= size;
    return 0;
}

int decode_expressions(char const* data, uint32_t size, ExprUniverse* universe, Entity* root) {
    if (!root) {
        return DECODE_ERR_INCORRECT_FORMAT;
    }
    assert(strlen(MAGIC) == MAGIC_SIZE);
    char const* cursor = data;
    char const* end = data + size;

    // Check magic.
    if (size < MAGIC_SIZE || strncmp(cursor, MAGIC, MAGIC_SIZE) != 0) {
        return DECODE_ERR_MAGIC;
    }
    cursor += MAGIC_SIZE;
    size -= MAGIC_SIZE;

    Entity root_id;
    if (decode(&root_id, &cursor, sizeof(root_id), &size, ENDIANESS_HANDLE)) {
        return DECODE_ERR_SIZE_MISMATCH;
    }

    // Read offset table of expressions.
    uint32_t expr_count;
    if (decode(&expr_count, &cursor, sizeof(expr_count), &size, ENDIANESS_HANDLE)) {
        return DECODE_ERR_SIZE_MISMATCH;
    }
    if (expr_count > MAX_DECODED_EXPR_COUNT) {
        return DECODE_ERR_TOO_BIG;
    }

    if (root_id >= expr_count) {
        return DECODE_ERR_INCORRECT_FORMAT;
    }

    int error = DECODE_OK;
    Arena scratch_arena = ARENA_INITIALIZER;

    uint32_t* offsets = arena_alloc(&scratch_arena, sizeof(*offsets) * expr_count);
    for (uint32_t i = 0; i < expr_count; i++) {
        if (decode(&offsets[i], &cursor, sizeof(uint32_t), &size, ENDIANESS_HANDLE)) {
            error = DECODE_ERR_SIZE_MISMATCH;
            goto end;
        }
    }

    struct EntityIdList {
        uint32_t length;
        uint32_t entity_ids[];
    };

    struct EncodedExpr {
        double fnum;
        uint64_t inum;
        struct {
            char const* string;
            uint32_t size;
        } string;
        struct EntityIdList* ids;
    };

    // Read all expressions and their tags.
    Tag* tags = arena_alloc(&scratch_arena, sizeof(*tags) * expr_count);
    struct EncodedExpr* exprs = arena_alloc(&scratch_arena, sizeof(*exprs) * expr_count);

    char const* payload = cursor;
    assert(size == (end - payload));

    for (uint32_t i = 0; i < expr_count; i++) {
        uint32_t offset = offsets[i];
        if (offset >= size) {
            error = DECODE_OUT_OF_BOUNDS;
            goto end;
        }
        uint32_t left = size - offset;
        char const* c = payload + offset;

        Tag tag;
        if (decode(&tag, &c, sizeof(tag), &left, ENDIANESS_HANDLE)) {
            error = DECODE_OUT_OF_BOUNDS;
            goto end;
        }
        tags[i] = tag;
        // Be sure that offsets/indicies are within a proper range.
        switch (tag) {
            case EXPR_FLOAT_NUMBER: {
                if (decode(&exprs[i].fnum, &c, sizeof(exprs[i].fnum), &left, ENDIANESS_HANDLE)) {
                    error = DECODE_OUT_OF_BOUNDS;
                    goto end;
                }
                break;
            }
            case EXPR_INT_NUMBER: {
                if (decode(&exprs[i].inum, &c, sizeof(exprs[i].inum), &left, ENDIANESS_HANDLE)) {
                    error = DECODE_OUT_OF_BOUNDS;
                    goto end;
                }
                break;
            }
            case EXPR_STRING: {
                uint32_t length;
                if (decode(&length, &c, sizeof(length), &left, ENDIANESS_HANDLE)) {
                    error = DECODE_OUT_OF_BOUNDS;
                    goto end;
                }
                if (length > left) {
                    error = DECODE_OUT_OF_BOUNDS;
                    goto end;
                }
                exprs[i].string.string = c; // not memory from scratch arena
                exprs[i].string.size = length;
                break;
            }
            case EXPR_MAP:
            case EXPR_LIST: {
                uint32_t length;
                if (decode(&length, &c, sizeof(length), &left, ENDIANESS_HANDLE)) {
                    error = DECODE_OUT_OF_BOUNDS;
                    goto end;
                }
                if (tag == EXPR_MAP) {
                    if (length > UINT32_MAX / 2) {
                        error = DECODE_OUT_OF_BOUNDS;
                        goto end;
                    }
                    length *= 2;
                }
                if ((1ULL * length) * sizeof(uint32_t) > left) {
                    error = DECODE_OUT_OF_BOUNDS;
                    goto end;
                }
                struct EntityIdList* list =
                    arena_alloc(&scratch_arena, offsetof(struct EntityIdList, entity_ids) + sizeof(uint32_t) * length);
                for (uint32_t i = 0; i < length; i++) {
                    if (decode(&list->entity_ids[i], &c, sizeof(uint32_t), &left, ENDIANESS_HANDLE)) {
                        error = DECODE_OUT_OF_BOUNDS;
                        goto end;
                    }
                    // Be sure that referenced entities are within range.
                    if (list->entity_ids[i] >= expr_count) {
                        error = DECODE_ERR_INCORRECT_FORMAT;
                        goto end;
                    }
                }
                list->length = length;
                exprs[i].ids = list;
                break;
            }
            default: error = DECODE_ERR_INCORRECT_FORMAT; goto end;
        }
    }

    // Kahn's algorithm for top sorting. Instead tracking the set of edges, track the number of incoming edges
    // (ref_count).
    uint32_t* top_sorted = arena_alloc(&scratch_arena, sizeof(uint32_t) * expr_count);
    uint32_t* work_list = arena_alloc(&scratch_arena, sizeof(uint32_t) * expr_count);
    int64_t* ref_counters = arena_alloc(&scratch_arena, sizeof(int64_t) * expr_count);
    memset(ref_counters, 0, sizeof(int64_t) * expr_count);
    int64_t total_ref_count = 0;

    int64_t sorted_cursor = expr_count - 1;
    uint32_t work_list_top = 0;

    for (uint32_t i = 0; i < expr_count; i++) {
        if (tags[i] == EXPR_LIST || tags[i] == EXPR_MAP) {
            struct EntityIdList* children = exprs[i].ids;
            for (uint32_t j = 0; j < children->length; j++) {
                uint32_t child = children->entity_ids[j];
                ref_counters[child]++;
                total_ref_count++;
            }
        }
    }

    for (uint32_t i = 0; i < expr_count; i++) {
        if (ref_counters[i] == 0) {
            work_list[work_list_top++] = i;
        }
    }

    while (work_list_top > 0) {
        uint32_t node = work_list[--work_list_top];
        top_sorted[sorted_cursor--] = node;
        if (tags[node] != EXPR_LIST && tags[node] != EXPR_MAP) {
            continue;
        }
        struct EntityIdList* children = exprs[node].ids;
        for (uint32_t j = 0; j < children->length; j++) {
            uint32_t child = children->entity_ids[j];
            ref_counters[child]--;
            total_ref_count--;
            assert(ref_counters[child] >= 0);
            assert(total_ref_count >= 0);
            if (ref_counters[child] == 0) {
                work_list[work_list_top++] = child;
            }
        }
    }

    if (total_ref_count > 0) {
        error = DECODE_ERR_CYCLE;
        goto end;
    }

    assert(sorted_cursor == -1);
    // Topologically sorted expressions would help with proper expr id (parsed) -> entity id (interned)
    // mapping of tree-like structures. We are always filling the mapping from leafs to roots.

    Entity illegal_entity = UINT32_MAX;
    Entity* expr_to_entity = arena_alloc(&scratch_arena, sizeof(uint32_t) * expr_count);
    for (uint32_t i = 0; i < expr_count; i++) {
        expr_to_entity[i] = illegal_entity;
    }

    EntityBuffer buffer = {.arena = &scratch_arena};

    for (uint32_t i = 0; i < expr_count; i++) {
        uint32_t expr_id = top_sorted[i];
        Entity* entity_loc = &expr_to_entity[expr_id];
        struct EncodedExpr entry = exprs[expr_id];
        switch (tags[expr_id]) {
            case EXPR_FLOAT_NUMBER: *entity_loc = expr_intern_fnum(universe, entry.fnum); break;
            case EXPR_INT_NUMBER: *entity_loc = expr_intern_inum(universe, entry.inum); break;
            case EXPR_STRING: *entity_loc = expr_intern_string(universe, entry.string.string, entry.string.size); break;
            case EXPR_MAP:
            case EXPR_LIST:
                entity_buffer_clear(&buffer);
                entity_buffer_expect(&buffer, entry.ids->length);
                for (uint32_t i = 0; i < entry.ids->length; i++) {
                    uint32_t expr_child = entry.ids->entity_ids[i];
                    Entity entity = expr_to_entity[expr_child];
                    assert(entity != illegal_entity); // guaranteed by topological sort
                    entity_buffer_pushback(&buffer, entity);
                }
                if (tags[expr_id] == EXPR_MAP && !expr_map_valid(universe, buffer.arr, buffer.size)) {
                    error = DECODE_ERR_INCORRECT_FORMAT;
                    goto end;
                }
                *entity_loc = tags[expr_id] == EXPR_MAP ? expr_intern_map(universe, buffer.arr, buffer.size)
                                                        : expr_intern_list_array(universe, buffer.arr, buffer.size);
                break;
        }
    }

    *root = expr_to_entity[root_id];
    error = DECODE_OK;
end:
    arena_free(&scratch_arena);
    return error;
}
