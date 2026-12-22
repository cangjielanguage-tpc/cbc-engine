#include "cbc_binary_internal.h"
#include <assert.h>
#include <string.h>

void cbc_binary_cursor_init(CbcBinaryCursor* cursor, unsigned char* data, uint32_t capacity) {
    *cursor = (CbcBinaryCursor){data, capacity, 0, 0};
}

int cbc_binary_bytes(CbcBinaryCursor* cursor, void const* data, uint32_t size) {
    if (cursor->failed || size > cursor->capacity - cursor->position) {
        cursor->failed = 1;
        return 0;
    }
    if (cursor->data && size) {
        memcpy(cursor->data + cursor->position, data, size);
    }
    cursor->position += size;
    return 1;
}

int cbc_binary_fixed(CbcBinaryCursor* cursor, uint64_t value, unsigned width) {
    if (width > sizeof(value)) {
        cursor->failed = 1;
        return 0;
    }
    unsigned char bytes[8];
    for (unsigned index = 0; index < width; ++index) {
        bytes[index] = (unsigned char)value;
        value >>= 8;
    }
    return cbc_binary_bytes(cursor, bytes, width);
}

static void put_unsigned(CbcBinaryCursor* cursor, uint64_t value, unsigned width) {
    if (width < sizeof(value) && value >= (UINT64_C(1) << (width * 8))) {
        cursor->failed = 1;
        return;
    }
    cbc_binary_fixed(cursor, value, width);
}

void put_w8(CbcBinaryCursor* cursor, uint64_t value) { put_unsigned(cursor, value, 1); }
void put_w16(CbcBinaryCursor* cursor, uint64_t value) { put_unsigned(cursor, value, 2); }
void put_w32(CbcBinaryCursor* cursor, uint64_t value) { put_unsigned(cursor, value, 4); }
void put_uleb(CbcBinaryCursor* cursor, uint64_t value) { cbc_binary_uleb(cursor, value); }
void put_sleb(CbcBinaryCursor* cursor, int64_t value) { cbc_binary_sleb(cursor, value); }

int cbc_binary_uleb(CbcBinaryCursor* cursor, uint64_t value) {
    do {
        unsigned byte = (unsigned)(value & 127);
        value >>= 7;
        if (!cbc_binary_fixed(cursor, byte | (value ? 128 : 0), 1)) {
            return 0;
        }
    } while (value);
    return 1;
}

int cbc_binary_sleb(CbcBinaryCursor* cursor, int64_t value) {
    for (;;) {
        unsigned byte = (unsigned)((uint64_t)value & 127);
        value = value >= 0 ? value / 128 : -1 - (int64_t)((~(uint64_t)value) >> 7);
        int done = (value == 0 && !(byte & 64)) || (value == -1 && (byte & 64));
        if (!cbc_binary_fixed(cursor, byte | (done ? 0 : 128), 1)) {
            return 0;
        }
        if (done) {
            return 1;
        }
    }
}

int cbc_binary_nibbles(CbcBinaryCursor* cursor, unsigned high, unsigned low) {
    if (high > 15 || low > 15) {
        cursor->failed = 1;
        return 0;
    }
    return cbc_binary_fixed(cursor, high * 16 + low, 1);
}

int cbc_binary_location_offset(CbcBinaryLayout const* layout, CbcBinaryLocation location, CbcBinaryOffsetBase base,
                               uint32_t* offset) {
    if (!offset || location.section >= CBC_BINARY_TABLE_COUNT) {
        return 0;
    }
    CbcBinarySection const* section = &layout->sections[location.section];
    if (location.offset > section->size) {
        return 0;
    }
    uint64_t value = location.offset;
    if (base != CBC_BINARY_SECTION_RELATIVE) {
        value += section->file_position;
        if (base == CBC_BINARY_POOL_RELATIVE) {
            if (value < CBC_BINARY_HEADER_SIZE) {
                return 0;
            }
            value -= CBC_BINARY_HEADER_SIZE;
        } else if (base != CBC_BINARY_FILE_RELATIVE) {
            return 0;
        }
    }
    if (value > UINT32_MAX) {
        return 0;
    }
    *offset = (uint32_t)value;
    return 1;
}

int cbc_binary_entry_offset(CbcBinaryLayout* layout, Entity entity, CbcBinaryTableKind kind, uint32_t* offset) {
    assert(kind < CBC_BINARY_TABLE_COUNT && layout->sections[kind].planned);
    uint32_t id = cbc_binary_id(&layout->model, kind, entity);
    if (id == CBC_BINARY_NO_ID || id >= layout->sections[kind].count) {
        return cbc_binary_fail(layout, entity, "missing definition handle");
    }
    CbcBinaryLocation location = {kind, layout->sections[kind].offsets[id]};
    return cbc_binary_location_offset(layout, location, CBC_BINARY_POOL_RELATIVE, offset);
}

Entity cbc_binary_field(CbcBinaryLayout const* layout, Entity entity, unsigned property) {
    return cbc_binary_property(cbc_binary_tagged_node(&layout->model, entity), property);
}

uint64_t cbc_binary_number(CbcBinaryLayout const* layout, Entity entity, unsigned property) {
    Entity value = cbc_binary_field(layout, entity, property);
    CbcBinaryNode const* node = cbc_binary_node(&layout->model, value);
    return node ? node->value.inum : 0;
}

unsigned cbc_binary_symbol(CbcBinaryLayout const* layout, Entity entity) {
    return cbc_binary_model_symbol(&layout->model, entity);
}

int cbc_binary_absent(CbcBinaryLayout const* layout, Entity entity) {
    return entity == ILLEGAL_ENTITY || cbc_binary_symbol(layout, entity) == CBC_NONE;
}

int cbc_binary_fail(CbcBinaryLayout* layout, Entity entity, char const* message) {
    if (!layout->error) {
        layout->error = message;
        layout->error_entity = entity;
    }
    return 0;
}

int cbc_binary_has_flag(CbcBinaryLayout const* layout, Entity entity, unsigned flag) {
    Entity flags = cbc_binary_field(layout, entity, CBC_PROP_FLAGS);
    if (flags == ILLEGAL_ENTITY) {
        return 0;
    }
    CbcBinaryNode const* node = cbc_binary_node(&layout->model, flags);
    for (uint32_t index = 0; node && index < node->child_count; ++index) {
        if (cbc_binary_symbol(layout, node->children[index].node->source) == flag) {
            return 1;
        }
    }
    return 0;
}

void cbc_binary_type_reference(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, Entity entity) {
    assert(layout->types.assigned);
    uint32_t id = 0;
    int found = cbc_binary_type_id(&layout->model, &layout->types, entity, &id);
    assert(found);
    (void)found;
    put_uleb(cursor, id);
}

static void binary_member_reference(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, Entity entity,
                                    CbcBinaryTableKind table) {
    uint32_t id = cbc_binary_id(&layout->model, table, entity);
    assert(id != CBC_BINARY_NO_ID);
    put_uleb(cursor, id);
}

void cbc_binary_method_reference(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, Entity entity) {
    binary_member_reference(layout, cursor, entity, CBC_BINARY_METHOD_REFS);
}

void cbc_binary_field_reference(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, Entity entity) {
    binary_member_reference(layout, cursor, entity, CBC_BINARY_FIELD_REFS);
}

#include "cbc_binary.h"
#include <stdio.h>
#include <stdlib.h>

static int binary_tuples(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, int planning) {
    assert(layout->ids_ready);
    EntityBuffer const* methods = &layout->model.tables[CBC_BINARY_METHOD_REFS].entities;
    uint32_t tuple = 0;
    for (uint32_t index = 0; index < methods->size; ++index) {
        Entity method = methods->arr[index];
        if (!cbc_binary_has_flag(layout, method, CBC_FLAG_HAS_FTVARS)) {
            continue;
        }
        if (planning) {
            layout->tuple_offsets[tuple] = cursor->position - layout->strings.size;
        } else if (layout->tuple_offsets[tuple] != cursor->position - layout->strings.size) {
            return 0;
        }
        Entity arguments = cbc_binary_field(layout, method, CBC_PROP_TYPEVARS);
        EntityList* list = cbc_binary_node(&layout->model, arguments)->value.entities;
        if (!cbc_binary_fixed(cursor, CBC_SIGNATURE_TUPLE, 1) || !cbc_binary_uleb(cursor, entity_list_length(list))) {
            return 0;
        }
        for (; list != &entity_list_dummy; list = list->link) {
            cbc_binary_type_reference(layout, cursor, list->entity);
        }
        ++tuple;
    }
    return 1;
}

// Collect shared values, assign reference IDs, then measure sections in dependency order.
static int binary_prepare(CbcBinaryLayout* layout, ExprUniverse const* universe, Entity root) {
    if (!cbc_binary_model_build(&layout->model, universe, root, &layout->arena)) {
        return cbc_binary_fail(layout, layout->model.error_entity, layout->model.error);
    }
    if (cbc_binary_number(layout, root, CBC_PROP_FILE_VERSION) != CBC_BINARY_VERSION) {
        return cbc_binary_fail(layout, root, "only CBC version 1 is supported");
    }
    // Check backend compatibility before planning output.
    {
        EntityBuffer const* definitions = &layout->model.tables[CBC_BINARY_FIELD_DEFS].entities;
        for (uint32_t index = 0; index < definitions->size; ++index) {
            Entity field = definitions->arr[index];
            if (!cbc_binary_absent(layout, cbc_binary_field(layout, field, CBC_PROP_VALUE))) {
                return cbc_binary_fail(layout, field, "engine does not support field constants");
            }
        }
    }
    if (!cbc_binary_strings_plan(&layout->model, &layout->strings, &layout->arena) ||
        !cbc_binary_types_assign(&layout->model, &layout->types, &layout->arena) ||
        !cbc_binary_types_plan(&layout->model, &layout->strings, &layout->types, layout->strings.size)) {
        return cbc_binary_fail(layout, root, "string or type planning failed");
    }
    // Assign synthetic signature IDs after the shared signatures.
    {
        uint32_t methods = layout->model.tables[CBC_BINARY_METHOD_REFS].entities.size;
        uint32_t fields = layout->model.tables[CBC_BINARY_FIELD_REFS].entities.size;
        if (methods > UINT16_MAX || fields > UINT16_MAX) {
            return cbc_binary_fail(layout, root, "too many member references");
        }
        layout->tuple_ids = arena_alloc(&layout->arena, (size_t)methods * sizeof(*layout->tuple_ids));
        layout->tuple_offsets = arena_alloc(&layout->arena, (size_t)methods * sizeof(*layout->tuple_offsets));
        for (uint32_t index = 0; index < methods; ++index) {
            Entity method = layout->model.tables[CBC_BINARY_METHOD_REFS].entities.arr[index];
            layout->tuple_ids[index] = CBC_BINARY_NO_ID;
            if (cbc_binary_has_flag(layout, method, CBC_FLAG_HAS_FTVARS)) {
                if ((uint64_t)CBC_BINARY_BUILTIN_COUNT + layout->types.signature_count + layout->tuple_count >=
                    UINT32_MAX) {
                    return 0;
                }
                layout->tuple_ids[index] =
                    CBC_BINARY_BUILTIN_COUNT + layout->types.signature_count + layout->tuple_count++;
            }
        }
    }
    layout->ids_ready = 1;
    CbcBinaryCursor cursor;
    cbc_binary_cursor_init(&cursor, NULL, UINT32_MAX - CBC_BINARY_HEADER_SIZE);
    cursor.position = layout->strings.size + layout->types.size;
    if (cursor.position > cursor.capacity) {
        return cbc_binary_fail(layout, root, "pool exceeds file offset range");
    }
    layout->sections[CBC_BINARY_STRINGS] = (CbcBinarySection){.kind = CBC_BINARY_STRINGS,
                                                              .file_position = CBC_BINARY_HEADER_SIZE,
                                                              .size = layout->strings.size,
                                                              .count = layout->strings.count,
                                                              .planned = 1,
                                                              .offsets = layout->strings.offsets};
    layout->sections[CBC_BINARY_TYPES] =
        (CbcBinarySection){.kind = CBC_BINARY_TYPES,
                           .file_position = CBC_BINARY_HEADER_SIZE + layout->strings.size,
                           .count = layout->types.signature_count,
                           .offsets = layout->types.offsets};
    if (!binary_tuples(layout, &cursor, 1)) {
        return 0;
    }
    layout->sections[CBC_BINARY_TYPES].size = cursor.position - layout->strings.size;
    layout->sections[CBC_BINARY_TYPES].planned = 1;
    // Measure dependent sections in their required order.
    {
        static CbcBinaryTableKind const planning_order[] = {
            CBC_BINARY_METHOD_REFS, CBC_BINARY_FIELD_REFS, CBC_BINARY_CODE,      CBC_BINARY_METHOD_DEFS,
            CBC_BINARY_FIELD_DEFS,  CBC_BINARY_TYPE_DEFS,  CBC_BINARY_EXTENSIONS};
        for (unsigned next = 0; next < sizeof(planning_order) / sizeof(*planning_order); ++next) {
            CbcBinaryTableKind table = planning_order[next];
            EntityBuffer const* entries = &layout->model.tables[table].entities;
            CbcBinarySection* section = &layout->sections[table];
            section->kind = (CbcBinaryTableKind)table;
            section->file_position = CBC_BINARY_HEADER_SIZE + cursor.position;
            section->count = entries->size;
            section->size = cursor.capacity - cursor.position;
            section->offsets = arena_alloc(&layout->arena, (size_t)entries->size * sizeof(uint32_t));
            layout->sections[table].sizes = arena_alloc(&layout->arena, (size_t)entries->size * sizeof(uint32_t));
            for (uint32_t index = 0; index < entries->size; ++index) {
                uint32_t start = cursor.position;
                section->offsets[index] = start - (section->file_position - CBC_BINARY_HEADER_SIZE);
                cbc_binary_entry_write(layout, &cursor, (CbcBinaryTableKind)table, entries->arr[index]);
                arena_free(&layout->scratch);
                if (cursor.failed) {
                    return cbc_binary_fail(layout, entries->arr[index], "entry measurement failed");
                }
                layout->sections[table].sizes[index] = cursor.position - start;
            }
            section->size = cursor.position - (section->file_position - CBC_BINARY_HEADER_SIZE);
            section->planned = 1;
        }
    }
    layout->pool_size = cursor.position;
    return 1;
}

static int binary_pool(CbcBinaryLayout* layout, CbcBinaryCursor* cursor) {
    assert(layout->ids_ready);
    for (unsigned table = 0; table < CBC_BINARY_TABLE_COUNT; ++table) {
        assert(layout->sections[table].planned);
    }
    if (!cbc_binary_strings_emit(&layout->model, &layout->strings, cursor) ||
        !cbc_binary_types_emit(&layout->model, &layout->strings, &layout->types, cursor) ||
        !binary_tuples(layout, cursor, 0)) {
        return 0;
    }
    for (unsigned table = CBC_BINARY_METHOD_REFS; table < CBC_BINARY_TABLE_COUNT; ++table) {
        EntityBuffer const* entries = &layout->model.tables[table].entities;
        for (uint32_t index = 0; index < entries->size; ++index) {
            uint32_t start = cursor->position;
            if (start != layout->sections[table].file_position - CBC_BINARY_HEADER_SIZE +
                             layout->sections[table].offsets[index]) {
                return 0;
            }
            cbc_binary_entry_write(layout, cursor, (CbcBinaryTableKind)table, entries->arr[index]);
            arena_free(&layout->scratch);
            if (cursor->failed || cursor->position - start != layout->sections[table].sizes[index]) {
                return cbc_binary_fail(layout, entries->arr[index], "entry emission size mismatch");
            }
        }
    }
    return cursor->position == layout->pool_size;
}

static int binary_tail(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, uint32_t* extension_position,
                       uint32_t* info_position) {
    Entity root = layout->model.root;
    cbc_binary_index_write(layout, cursor, cbc_binary_field(layout, root, CBC_PROP_TYPES), CBC_BINARY_TYPE_DEFS, 0, -1);
    arena_free(&layout->scratch);
    if (cursor->failed) {
        return 0;
    }
    uint32_t positions[3];
    uint32_t counts[3] = {layout->model.tables[CBC_BINARY_METHOD_REFS].entities.size,
                          layout->model.tables[CBC_BINARY_FIELD_REFS].entities.size,
                          layout->types.signature_count + layout->tuple_count};
    for (unsigned table = 0; table < 3; ++table) {
        positions[table] = cursor->position;
        for (uint32_t index = 0; index < counts[table]; ++index) {
            uint32_t offset =
                table == 2
                    ? (index < layout->types.signature_count
                           ? layout->strings.size + layout->types.offsets[index]
                           : layout->strings.size + layout->tuple_offsets[index - layout->types.signature_count])
                    : layout->sections[table == 0 ? CBC_BINARY_METHOD_REFS : CBC_BINARY_FIELD_REFS].file_position -
                          CBC_BINARY_HEADER_SIZE +
                          layout->sections[table == 0 ? CBC_BINARY_METHOD_REFS : CBC_BINARY_FIELD_REFS].offsets[index];
            if (!cbc_binary_fixed(cursor, offset, 4)) {
                return 0;
            }
        }
    }
    *extension_position = cursor->position;
    // Measure and emit the extension-offset sequence.
    {
        CbcBinaryCursor measuring;
        cbc_binary_cursor_init(&measuring, NULL, UINT32_MAX);
        Entity extensions = cbc_binary_field(layout, root, CBC_PROP_EXTENSIONS);
        for (unsigned pass = 0; pass < 2; ++pass) {
            if (pass && !cbc_binary_uleb(cursor, measuring.position)) {
                return 0;
            }
            for (EntityList* link = cbc_binary_node(&layout->model, extensions)->value.entities;
                 link != &entity_list_dummy; link = link->link) {
                uint32_t id = cbc_binary_id(&layout->model, CBC_BINARY_EXTENSIONS, link->entity);
                if (id == CBC_BINARY_NO_ID ||
                    !cbc_binary_uleb(pass ? cursor : &measuring,
                                     layout->sections[CBC_BINARY_EXTENSIONS].file_position - CBC_BINARY_HEADER_SIZE +
                                         layout->sections[CBC_BINARY_EXTENSIONS].offsets[id])) {
                    return 0;
                }
            }
        }
    }
    while (cursor->position % CBC_BINARY_INFO_ALIGNMENT) {
        put_w8(cursor, 0);
        if (cursor->failed) {
            return 0;
        }
    }
    *info_position = cursor->position;
    if (!cbc_binary_fixed(cursor, 0, 2) || !cbc_binary_fixed(cursor, 0, 4)) {
        return 0;
    }
    for (unsigned table = 0; table < 3; ++table) {
        if (!cbc_binary_uleb(cursor, counts[table]) || !cbc_binary_fixed(cursor, positions[table], 4)) {
            return 0;
        }
    }
    return 1;
}

static int binary_header(CbcBinaryLayout* layout, unsigned char* data, uint32_t extensions, uint32_t info) {
    CbcBinaryCursor cursor;
    cbc_binary_cursor_init(&cursor, data, CBC_BINARY_HEADER_SIZE);
    unsigned char const magic[] = {'C', 'B', 'C', CBC_BINARY_VERSION};
    if (!cbc_binary_bytes(&cursor, magic, sizeof(magic)) ||
        !cbc_binary_fixed(&cursor, CBC_BINARY_HEADER_SIZE + layout->pool_size, 4) ||
        !cbc_binary_fixed(&cursor, CBC_BINARY_HEADER_SIZE, 4) || !cbc_binary_fixed(&cursor, extensions, 4) ||
        !cbc_binary_fixed(&cursor, info, 4)) {
        return 0;
    }
    unsigned const properties[] = {CBC_PROP_MAIN_TYPE_NAME, CBC_PROP_DEPS, CBC_PROP_AOT_DEPS, CBC_PROP_FOREIGN_LIBS};
    for (unsigned index = 0; index < 4; ++index) {
        Entity value = cbc_binary_field(layout, layout->model.root, properties[index]);
        uint32_t offset = UINT32_MAX;
        if (!cbc_binary_absent(layout, value) &&
            !cbc_binary_string_offset(&layout->model, &layout->strings, value, &offset)) {
            return 0;
        }
        if (!cbc_binary_fixed(&cursor, offset, 4)) {
            return 0;
        }
    }
    int header_complete = cbc_binary_fixed(&cursor, 0, 1);
    assert(!header_complete || cursor.position == CBC_BINARY_HEADER_SIZE);
    return header_complete;
}

// Validate and plan, measure and allocate, then emit and publish the completed image.
int cbc_encode_binary(CbcFile* file, CbcValue root, CbcBuffer* result, char const** error) {
    static _Thread_local char diagnostic[256];
    CbcBinaryLayout layout = {0};
    unsigned char* output = NULL;
    int success = 0;
    if (error) {
        *error = NULL;
    }
    if (!result) {
        if (error) {
            *error = "missing CBC output buffer";
        }
        return 0;
    }
    *result = (CbcBuffer){0};
    if (!file || cbc_file_validate(file, root, NULL, NULL) != CBC_SUCCESS) {
        cbc_binary_fail(&layout, root, "semantic CBC validation failed");
        goto cleanup;
    }
    if (!binary_prepare(&layout, cbc_file_universe(file), root)) {
        goto cleanup;
    }
    if (layout.pool_size > UINT32_MAX - CBC_BINARY_HEADER_SIZE) {
        goto cleanup;
    }
    // Measure the complete image before allocating its independently owned bytes.
    {
        CbcBinaryCursor measuring;
        uint32_t extensions, info;
        cbc_binary_cursor_init(&measuring, NULL, UINT32_MAX);
        measuring.position = CBC_BINARY_HEADER_SIZE + layout.pool_size;
        if (!binary_tail(&layout, &measuring, &extensions, &info)) {
            goto cleanup;
        }
        layout.file_size = measuring.position;
    }
    output = malloc(layout.file_size);
    if (!output) {
        cbc_binary_fail(&layout, root, "cannot allocate CBC output");
        goto cleanup;
    }
    // Emit the planned pool, then the file-level indexes and header.
    {
        CbcBinaryCursor cursor;
        cbc_binary_cursor_init(&cursor, output + CBC_BINARY_HEADER_SIZE, layout.pool_size);
        if (!binary_pool(&layout, &cursor)) {
            goto cleanup;
        }
    }
    {
        CbcBinaryCursor cursor;
        uint32_t extensions, info;
        cbc_binary_cursor_init(&cursor, output, layout.file_size);
        cursor.position = CBC_BINARY_HEADER_SIZE + layout.pool_size;
        if (!binary_tail(&layout, &cursor, &extensions, &info) || cursor.position != layout.file_size ||
            !binary_header(&layout, output, extensions, info)) {
            goto cleanup;
        }
    }
    *result = (CbcBuffer){output, layout.file_size};
    output = NULL;
    success = 1;
cleanup:
    if (!success && error) {
        snprintf(diagnostic, sizeof(diagnostic), "%s (entity %u)",
                 layout.error ? layout.error : "CBC layout or emission failed", layout.error_entity);
        *error = diagnostic;
    }
    free(output);
    arena_free(&layout.scratch);
    arena_free(&layout.arena);
    return success;
}
