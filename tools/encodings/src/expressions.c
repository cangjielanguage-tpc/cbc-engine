#include "expressions.h"
#include "alloc.h"
#include "errors.h"

#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

void expr_universe_init(ExprUniverse* universe, Arena* arena) {
    memset(universe, 0, sizeof(*universe));

    universe->arena = arena;
}

struct ExprInternEntry {
    Expression key;
    Tag key_tag;
    Entity value;
};

typedef union {
    Expression expr;
    struct {
        char const* string;
        uint32_t string_size;
    };
    struct {
        Entity const* items;
        uint32_t count;
    };
} FatExpression;

static uint32_t string_hash(FatExpression expr) {
    uint32_t hash = 0xf1;
    for (uint32_t index = 0; index < expr.string_size; index++) {
        hash = 31 * hash + (unsigned char)expr.string[index];
    }
    return hash;
}

static uint32_t value_hash(uint64_t value) {
    value ^= value << 17u;
    value ^= value >> 5u;
    value ^= value << 13u;
    return value >> 32;
}

static uint32_t list_hash(FatExpression expr) {
    uint32_t hash = 2166136261u;
    Entity const* items = expr.items;
    uint32_t count = expr.count;
    for (uint32_t index = 0; index < count; index++) {
        hash = (hash ^ items[index]) * 16777619u;
    }
    return hash ^ (hash >> 16);
}

static uint32_t fnum_hash(FatExpression expr) {
    uint64_t v;
    memcpy(&v, &expr.expr.fnum, sizeof(v));
    static_assert(sizeof(double) == sizeof(v), "expected 64-bit doubles");
    return value_hash(v);
}

static uint32_t inum_hash(FatExpression expr) { return value_hash((uint64_t)expr.expr.inum); }

static int string_eq(FatExpression l, Expression r) {
    return l.string_size == r.string->size &&
           (l.string_size == 0 || memcmp(l.string, r.string->string, l.string_size) == 0);
}

Entity expr_find_string(ExprUniverse const* universe, char const* string, uint32_t size) {
    if (universe->intern_capacity == 0) {
        return ILLEGAL_ENTITY;
    }

    FatExpression key = {.string = string, .string_size = size};
    uint32_t mask = universe->intern_capacity - 1;
    uint32_t slot = string_hash(key) & mask;
    for (uint32_t probe = 0; probe < universe->intern_capacity; probe++) {
        struct ExprInternEntry const* entry = &universe->intern_entries[slot];
        if (entry->key_tag == EXPR_ILLEGAL)
            return ILLEGAL_ENTITY;
        if (entry->key_tag == EXPR_STRING && string_eq(key, entry->key))
            return entry->value;
        slot = (slot + 1) & mask;
    }
    return ILLEGAL_ENTITY;
}

static int list_eq(FatExpression l, Expression r) {
    Entity const* items = l.items;
    uint32_t count = l.count;
    return count == r.entities->count && (!count || !memcmp(items, r.entities->items, (size_t)count * sizeof(Entity)));
}

static int fnum_eq(FatExpression l, Expression r) { return memcmp(&l.expr.fnum, &r.fnum, sizeof(r.fnum)) == 0; }

static int inum_eq(FatExpression l, Expression r) { return l.expr.inum == r.inum; }

typedef uint32_t (*ExprHash)(FatExpression);
typedef int (*ExprEq)(FatExpression, Expression);

static const ExprHash hashes[] = {
    [EXPR_STRING] = &string_hash,     [EXPR_LIST] = &list_hash,       [EXPR_MAP] = &list_hash,
    [EXPR_FLOAT_NUMBER] = &fnum_hash, [EXPR_INT_NUMBER] = &inum_hash,
};

static const ExprEq equalities[] = {
    [EXPR_STRING] = &string_eq,     [EXPR_LIST] = &list_eq,       [EXPR_MAP] = &list_eq,
    [EXPR_FLOAT_NUMBER] = &fnum_eq, [EXPR_INT_NUMBER] = &inum_eq,
};

static struct ExprInternEntry* expr_intern_find(ExprUniverse* table, FatExpression expr, Tag tag) {
    uint32_t hash = hashes[tag](expr);
    uint32_t mask = table->intern_capacity - 1;
    uint32_t slot = hash & mask;

    ExprEq eq = equalities[tag];

    struct ExprInternEntry* entries = table->intern_entries;
    for (;;) {
        if (entries[slot].key_tag == EXPR_ILLEGAL) {
            return &entries[slot];
        } else if (entries[slot].key_tag == tag && eq(expr, entries[slot].key)) {
            return &entries[slot];
        }
        slot = (slot + 1) & mask;
    }
}

static FatExpression expr2fat(Expression expr, Tag tag) {
    FatExpression res = {0};
    if (tag == EXPR_STRING) {
        res.string = expr.string->string;
        res.string_size = expr.string->size;
    } else if (tag == EXPR_LIST || tag == EXPR_MAP) {
        res.items = expr.entities->items;
        res.count = expr.entities->count;
    } else {
        res.expr = expr;
    }
    return res;
}

static void expr_intern_grow(ExprUniverse* table) {
    uint32_t old_capacity = table->intern_capacity;
    if (old_capacity > UINT32_MAX / 2 ||
        (uint64_t)(old_capacity ? old_capacity * 2 : 16) * sizeof(struct ExprInternEntry) > SIZE_MAX) {
        xdie("expression capacity overflow");
    }
    uint32_t new_capacity = 2 * old_capacity;
    new_capacity = new_capacity == 0 ? 16 : new_capacity;
    uint32_t new_threshold = 0.8f * new_capacity;

    struct ExprInternEntry* new_entries = arena_alloc(table->arena, sizeof(struct ExprInternEntry) * new_capacity);
    memset(new_entries, 0, sizeof(struct ExprInternEntry) * new_capacity);

    ExprUniverse new_table = {
        .intern_capacity = new_capacity,
        .intern_entries = new_entries,
    };

    for (uint32_t i = 0; i < old_capacity; i++) {
        if (table->intern_entries[i].key_tag != EXPR_ILLEGAL) {
            struct ExprInternEntry* entry =
                expr_intern_find(&new_table, expr2fat(table->intern_entries[i].key, table->intern_entries[i].key_tag),
                                 table->intern_entries[i].key_tag);
            assert(entry->key_tag == EXPR_ILLEGAL);
            *entry = table->intern_entries[i];
        }
    }
    table->intern_capacity = new_capacity;
    table->intern_threshold = new_threshold;
    table->intern_entries = new_entries;
}

static Entity expr_intern(ExprUniverse* universe, FatExpression expr, Tag tag) {
    if (universe->expr_count >= universe->intern_threshold) {
        expr_intern_grow(universe);
    }
    struct ExprInternEntry* entry = expr_intern_find(universe, expr, tag);
    if (entry->key_tag != EXPR_ILLEGAL) {
        return entry->value;
    }

    uint32_t size = universe->expr_count;
    if (size >= universe->capacity) {
        if (universe->capacity > UINT32_MAX / 2 ||
            (uint64_t)(universe->capacity ? universe->capacity * 2 : 16) * sizeof(Expression) > SIZE_MAX) {
            xdie("expression capacity overflow");
        }
        uint32_t new_capacity = 2 * universe->capacity;
        new_capacity = new_capacity == 0 ? 16 : new_capacity;
        void* new_expressions = arena_alloc(universe->arena, sizeof(Expression) * new_capacity);
        void* new_tags = arena_alloc(universe->arena, sizeof(Tag) * new_capacity);
        if (size != 0) {
            memcpy(new_expressions, universe->expressions, sizeof(Expression) * size);
            memcpy(new_tags, universe->tags, sizeof(Tag) * size);
        }
        universe->expressions = new_expressions;
        universe->tags = new_tags;
        universe->capacity = new_capacity;
    }
    assert(entry->key_tag == EXPR_ILLEGAL);
    Entity entity = size;

    Expression interned_expr;
    if (tag == EXPR_STRING) {
        if ((uint64_t)expr.string_size + sizeof(struct ExprString) + 1 > SIZE_MAX) {
            xdie("string allocation overflow");
        }
        struct ExprString* copy = arena_alloc(universe->arena, sizeof(*copy) + (size_t)expr.string_size + 1);
        copy->size = expr.string_size;
        if (expr.string_size != 0)
            memcpy(copy->string, expr.string, expr.string_size);
        copy->string[expr.string_size] = 0;
        interned_expr.string = copy;
    } else if (tag == EXPR_LIST || tag == EXPR_MAP) {
        uint32_t count = expr.count;
        if ((uint64_t)count * sizeof(Entity) + sizeof(EntityArray) > SIZE_MAX) {
            xdie("list allocation overflow");
        }
        EntityArray* copy = arena_alloc(universe->arena, sizeof(*copy) + (size_t)count * sizeof(Entity));
        copy->count = count;
        if (count) {
            memcpy(copy->items, expr.items, (size_t)count * sizeof(Entity));
        }
        interned_expr.entities = copy;
    } else {
        interned_expr = expr.expr;
    }

    universe->expressions[size] = interned_expr;
    universe->tags[size] = tag;
    universe->expr_count++;
    entry->key = interned_expr;
    entry->key_tag = tag;
    entry->value = entity;
    return entity;
}

static void entity_buffer_realloc(EntityBuffer* buffer, uint32_t new_capacity) {
    if (!buffer->arena) {
        xdie("attempting to reallocate fixed-size buffer");
    }
    if ((uint64_t)new_capacity * sizeof(Entity) > SIZE_MAX)
        xdie("buffer capacity overflow");
    Entity* new_arr = arena_alloc(buffer->arena, sizeof(Entity) * new_capacity);
    if (buffer->size != 0)
        memcpy(new_arr, buffer->arr, sizeof(Entity) * buffer->size);
    buffer->arr = new_arr;
    buffer->capacity = new_capacity;
}

void entity_buffer_init(EntityBuffer* buffer, Arena* arena) {
    memset(buffer, 0, sizeof(*buffer));
    buffer->arena = arena;
}

EntityBuffer entity_buffer_new_fixed_size(Entity* array, uint32_t capacity) {
    EntityBuffer buffer;
    memset(&buffer, 0, sizeof(buffer));
    buffer.arr = array;
    buffer.capacity = capacity;
    return buffer;
}

void entity_buffer_expect(EntityBuffer* buffer, uint32_t size) {
    uint32_t new_capacity = buffer->capacity;
    if (new_capacity == 0) {
        new_capacity = 16;
    }
    while (size > new_capacity) {
        if (new_capacity > UINT32_MAX / 2)
            xdie("buffer capacity overflow");
        new_capacity *= 2;
    }

    if (new_capacity != buffer->capacity) {
        entity_buffer_realloc(buffer, new_capacity);
    }
}

void entity_buffer_pushback(EntityBuffer* buffer, Entity entity) {
    if (buffer->size >= buffer->capacity) {
        if (buffer->capacity > UINT32_MAX / 2)
            xdie("buffer capacity overflow");
        uint32_t new_capacity = 2 * buffer->capacity;
        if (new_capacity == 0) {
            new_capacity = 16;
        }
        entity_buffer_realloc(buffer, new_capacity);
    }
    buffer->arr[buffer->size++] = entity;
}

void entity_buffer_clear(EntityBuffer* buffer) { buffer->size = 0; }

Entity expr_intern_string(ExprUniverse* universe, char const* string, uint32_t size) {
    if (size != 0 && !string)
        xdie("null string with nonzero size");
    return expr_intern(universe, (FatExpression){.string = string, .string_size = size}, EXPR_STRING);
}

Entity expr_intern_inum(ExprUniverse* universe, uint64_t inum) {
    return expr_intern(universe, (FatExpression){.expr.inum = inum}, EXPR_INT_NUMBER);
}

Entity expr_intern_fnum(ExprUniverse* universe, double fnum) {
    return expr_intern(universe, (FatExpression){.expr.fnum = fnum}, EXPR_FLOAT_NUMBER);
}

Entity expr_intern_list_array(ExprUniverse* universe, Entity const* items, uint32_t count) {
    return expr_intern(universe, (FatExpression){.items = items, .count = count}, EXPR_LIST);
}

int expr_compare_keys(ExprUniverse const* universe, Entity left, Entity right) {
    struct ExprString const* first = universe->expressions[left].string;
    struct ExprString const* second = universe->expressions[right].string;
    uint32_t length = first->size < second->size ? first->size : second->size;
    int order = memcmp(first->string, second->string, length);
    return order ? order : (first->size > second->size) - (first->size < second->size);
}

int expr_map_valid(ExprUniverse const* universe, Entity const* items, uint32_t count) {
    if (count && !items) {
        return 0;
    }
    for (uint32_t index = 0; index < count; index += 2) {
        if (items[index] >= universe->expr_count || items[index + 1] >= universe->expr_count ||
            universe->tags[items[index]] != EXPR_STRING ||
            (index && expr_compare_keys(universe, items[index - 2], items[index]) >= 0)) {
            return 0;
        }
    }
    return 1;
}

typedef struct {
    Entity key;
    Entity value;
    struct ExprString const* text;
} MapPair;

static int compare_map_pairs(void const* left, void const* right) {
    struct ExprString const* first = ((MapPair const*)left)->text;
    struct ExprString const* second = ((MapPair const*)right)->text;
    uint32_t length = first->size < second->size ? first->size : second->size;
    int order = memcmp(first->string, second->string, length);
    return order ? order : (first->size > second->size) - (first->size < second->size);
}

Entity expr_intern_map(ExprUniverse* universe, Entity const* items, uint32_t count) {
    if ((count % 2) || (count && !items)) {
        xdie("invalid map entries");
    }
    MapPair local_pairs[64];
    Entity local_entries[128];
    uint32_t pair_count = count / 2;
    uint64_t bytes = (uint64_t)pair_count * sizeof(MapPair) + (uint64_t)count * sizeof(Entity);
    if (bytes > SIZE_MAX) {
        xdie("map allocation overflow");
    }
    void* allocated = NULL;
    MapPair* pairs = local_pairs;
    Entity* sorted = local_entries;
    if (count >= sizeof(local_entries) / sizeof(*local_entries)) {
        allocated = malloc((size_t)bytes);
        if (!allocated) {
            xdie("out of memory");
        }
        pairs = allocated;
        sorted = (Entity*)(pairs + pair_count);
    }
    for (uint32_t index = 0; index < pair_count; index++) {
        Entity key = items[index * 2];
        Entity value = items[index * 2 + 1];
        if (key >= universe->expr_count || universe->tags[key] != EXPR_STRING || value >= universe->expr_count) {
            xdie("invalid map key or value");
        }
        pairs[index] = (MapPair){key, value, universe->expressions[key].string};
    }
    qsort(pairs, pair_count, sizeof(*pairs), compare_map_pairs);
    for (uint32_t index = 0; index < pair_count; index++) {
        if (index && compare_map_pairs(&pairs[index - 1], &pairs[index]) == 0) {
            xdie("duplicate map key");
        }
        sorted[index * 2] = pairs[index].key;
        sorted[index * 2 + 1] = pairs[index].value;
    }
    Entity result = expr_intern(universe, (FatExpression){.items = sorted, .count = count}, EXPR_MAP);
    free(allocated);
    return result;
}

Entity expr_map_find(ExprUniverse const* universe, Entity map, Entity key) {
    if (map >= universe->expr_count || universe->tags[map] != EXPR_MAP || key >= universe->expr_count ||
        universe->tags[key] != EXPR_STRING) {
        return ILLEGAL_ENTITY;
    }
    EntityArray const* entries = universe->expressions[map].entities;
    uint32_t first = 0;
    uint32_t last = entries->count / 2;
    while (first < last) {
        uint32_t middle = first + (last - first) / 2;
        int order = expr_compare_keys(universe, entries->items[middle * 2], key);
        if (order < 0) {
            first = middle + 1;
        } else if (order > 0) {
            last = middle;
        } else {
            return entries->items[middle * 2 + 1];
        }
    }
    return ILLEGAL_ENTITY;
}
