#ifndef EXPRESSIONS_H
#define EXPRESSIONS_H

#include "alloc.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { EXPR_ILLEGAL, EXPR_STRING, EXPR_INT_NUMBER, EXPR_FLOAT_NUMBER, EXPR_LIST, EXPR_MAP };

typedef uint8_t Tag;
typedef uint32_t Entity;
typedef uint32_t Name;

#define ILLEGAL_ENTITY UINT32_MAX

typedef struct {
    uint32_t count;
    Entity items[];
} EntityArray;

typedef struct {
    Entity* arr;
    uint32_t size;
    uint32_t capacity;
    Arena* arena;
} EntityBuffer;

struct ExprString {
    uint32_t size;
    char string[];
};

typedef union {
    struct ExprString const* string;
    uint64_t inum;
    double fnum;
    EntityArray const* entities;
} Expression;

struct ExprInternEntry;
typedef struct {
    Expression* expressions;
    Tag* tags;
    uint32_t expr_count;
    uint32_t capacity;

    uint32_t intern_capacity;
    uint32_t intern_threshold;

    struct ExprInternEntry* intern_entries;

    Arena* arena;
} ExprUniverse;

#define BUF_FIXED(arr) entity_buffer_new_fixed_size(arr, sizeof(arr) / sizeof(*arr))

EntityBuffer entity_buffer_new_fixed_size(Entity* array, uint32_t capacity);
void entity_buffer_init(EntityBuffer* buffer, Arena* arena);
void entity_buffer_expect(EntityBuffer* buffer, uint32_t size);
void entity_buffer_pushback(EntityBuffer* buffer, Entity entity);
void entity_buffer_clear(EntityBuffer* buffer);

void expr_universe_init(ExprUniverse* universe, Arena* arena);
Entity expr_find_string(ExprUniverse const* universe, char const* string, uint32_t size);
Entity expr_intern_string(ExprUniverse* universe, char const* string, uint32_t size);
Entity expr_intern_inum(ExprUniverse* universe, uint64_t inum);
Entity expr_intern_fnum(ExprUniverse* universe, double fnum);
Entity expr_intern_list_array(ExprUniverse* universe, Entity const* items, uint32_t count);
Entity expr_intern_map(ExprUniverse* universe, Entity const* items, uint32_t count);
int expr_compare_keys(ExprUniverse const* universe, Entity left, Entity right);
int expr_map_valid(ExprUniverse const* universe, Entity const* items, uint32_t count);
Entity expr_map_find(ExprUniverse const* universe, Entity map, Entity key);

#ifdef __cplusplus
}
#endif

#endif // EXPRESSIONS_H
