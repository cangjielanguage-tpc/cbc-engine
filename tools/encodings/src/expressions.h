#ifndef EXPRESSIONS_H
#define EXPRESSIONS_H

#include "alloc.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    EXPR_ILLEGAL,
    EXPR_STRING,
    EXPR_INT_NUMBER,
    EXPR_FLOAT_NUMBER,
    EXPR_LIST
};

typedef uint8_t Tag;
typedef uint32_t Entity;
typedef uint32_t Name;

#define ILLEGAL_ENTITY UINT32_MAX

struct EntityList {
    Entity entity;
    uint32_t hash;
    struct EntityList* link;
};
typedef struct EntityList EntityList;

extern EntityList entity_list_dummy;

typedef struct {
    EntityList** entries;
    uint32_t size;
    uint32_t capacity;
    uint32_t threshold;
    Arena* arena;
} EntityListInternTable;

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
    uint64_t    inum;
    double      fnum;
    EntityList* entities;
} Expression;

struct ExprInternEntry;
typedef struct {
    Expression* expressions;
    Tag*        tags;
    uint32_t    expr_count;
    uint32_t    capacity;

    uint32_t    intern_capacity;
    uint32_t    intern_threshold;

    struct ExprInternEntry* intern_entries;
    EntityListInternTable   entity_list_table;

    Arena* arena;
} ExprUniverse;

#define BUF_FIXED(arr) entity_buffer_new_fixed_size(arr, sizeof(arr) / sizeof(*arr))

EntityBuffer entity_buffer_new_fixed_size(Entity* array, uint32_t capacity);
void entity_buffer_init(EntityBuffer* buffer, Arena* arena);
void entity_buffer_expect(EntityBuffer* buffer, uint32_t size);
void entity_buffer_pushback(EntityBuffer* buffer, Entity entity);
void entity_buffer_clear(EntityBuffer* buffer);
EntityList* entity_intern(EntityListInternTable* table, EntityBuffer* buffer);
EntityList* entity_cons_intern(EntityListInternTable* table, Entity entity, EntityList* tail);

uint32_t entity_list_length(EntityList* list);
int entity_list_has_length(EntityList const* list, uint32_t length);

void expr_universe_init(ExprUniverse* universe, Arena* arena);
Entity expr_find_string(ExprUniverse const* universe, char const* string, uint32_t size);
Entity expr_intern_string(ExprUniverse* universe, char const* string, uint32_t size);
Entity expr_intern_inum(ExprUniverse* universe, uint64_t inum);
Entity expr_intern_fnum(ExprUniverse* universe, double fnum);
Entity expr_intern_list(ExprUniverse* universe, EntityList* list);

#ifdef __cplusplus
}
#endif

#endif // EXPRESSIONS_H
