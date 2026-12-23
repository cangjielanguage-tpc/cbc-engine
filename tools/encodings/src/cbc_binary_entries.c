#include "cbc_binary_internal.h"
#include <assert.h>

static void binary_string_write(CbcBinaryModel const* model, Entity entity, CbcBinaryCursor* cursor) {
    assert(entity < model->entity_count && cbc_binary_node(model, entity)->kind == EXPR_STRING);
    struct ExprString const* text = cbc_binary_node(model, entity)->value.string;
    put_uleb(cursor, text->size);
    cbc_binary_bytes(cursor, text->string, text->size);
}

int cbc_binary_strings_plan(CbcBinaryModel const* model, CbcBinaryStrings* strings, Arena* arena) {
    EntityBuffer const* entities = &model->tables[CBC_BINARY_STRINGS].entities;
    *strings = (CbcBinaryStrings){.count = entities->size};
    if ((uint64_t)entities->size * sizeof(*strings->offsets) > SIZE_MAX) {
        return 0;
    }
    strings->offsets = arena_alloc(arena, entities->size * sizeof(*strings->offsets));
    CbcBinaryCursor cursor;
    cbc_binary_cursor_init(&cursor, NULL, UINT32_MAX);
    for (uint32_t index = 0; index < entities->size; ++index) {
        strings->offsets[index] = cursor.position;
        binary_string_write(model, entities->arr[index], &cursor);
        if (cursor.failed) {
            return 0;
        }
    }
    strings->size = cursor.position;
    return 1;
}

int cbc_binary_strings_emit(CbcBinaryModel const* model, CbcBinaryStrings const* strings, CbcBinaryCursor* cursor) {
    EntityBuffer const* entities = &model->tables[CBC_BINARY_STRINGS].entities;
    if (strings->count != entities->size) {
        return 0;
    }
    uint32_t start = cursor->position;
    for (uint32_t index = 0; index < entities->size; ++index) {
        assert(cursor->failed || cursor->position - start == strings->offsets[index]);
        binary_string_write(model, entities->arr[index], cursor);
        if (cursor->failed) {
            return 0;
        }
    }
    return cursor->position - start == strings->size;
}

int cbc_binary_string_offset(CbcBinaryModel const* model, CbcBinaryStrings const* strings, Entity entity,
                             uint32_t* offset) {
    uint32_t id = cbc_binary_id(model, CBC_BINARY_STRINGS, entity);
    if (id >= strings->count || !offset) {
        return 0;
    }
    *offset = strings->offsets[id];
    return 1;
}

#include "cbc_encode.h"

typedef struct {
    unsigned semantic;
    uint32_t physical;
} BinaryPrimitive;

static BinaryPrimitive const binary_primitives[] = {
    {CBC_TYPE_NIL, 0},           {CBC_TYPE_VOID, 1}, {CBC_TYPE_UNIT, 2},   {CBC_TYPE_NOTHING, 3},
    {CBC_TYPE_BOOLEAN, 4},       {CBC_TYPE_I8, 5},   {CBC_TYPE_U8, 6},     {CBC_TYPE_I16, 7},
    {CBC_TYPE_U16, 8},           {CBC_TYPE_I32, 9},  {CBC_TYPE_U32, 10},   {CBC_TYPE_UCHAR32, 11},
    {CBC_TYPE_I64, 12},          {CBC_TYPE_U64, 13}, {CBC_TYPE_IADDR, 14}, {CBC_TYPE_UADDR, 15},
    {CBC_TYPE_BSTRING, 16},      {CBC_TYPE_F16, 17}, {CBC_TYPE_F32, 18},   {CBC_TYPE_F64, 19},
    {CBC_TYPE_VAR_ARG_LABEL, 20}};

static unsigned binary_type_kind(CbcBinaryModel const* model, Entity entity) {
    Entity value = cbc_binary_property(cbc_binary_tagged_node(model, entity), CBC_PROP_TYPE);
    return cbc_binary_model_symbol(model, value);
}

int cbc_binary_types_assign(CbcBinaryModel const* model, CbcBinaryTypes* types, Arena* arena) {
    EntityBuffer const* entries = &model->tables[CBC_BINARY_TYPES].entities;
    *types = (CbcBinaryTypes){0};
    if ((uint64_t)entries->size * sizeof(uint32_t) > SIZE_MAX) {
        return 0;
    }
    types->logical_to_physical = arena_alloc(arena, entries->size * sizeof(uint32_t));
    for (uint32_t index = 0; index < entries->size; ++index) {
        unsigned kind = binary_type_kind(model, entries->arr[index]);
        uint32_t id = CBC_BINARY_NO_ID;
        for (size_t primitive = 0; primitive < sizeof(binary_primitives) / sizeof(*binary_primitives); ++primitive) {
            if (binary_primitives[primitive].semantic == kind) {
                id = binary_primitives[primitive].physical;
            }
        }
        if (id == CBC_BINARY_NO_ID) {
            if (types->signature_count > UINT32_MAX - CBC_BINARY_BUILTIN_COUNT) {
                return 0;
            }
            id = CBC_BINARY_BUILTIN_COUNT + types->signature_count++;
        }
        types->logical_to_physical[index] = id;
    }
    types->offsets = arena_alloc(arena, types->signature_count * sizeof(uint32_t));
    types->assigned = 1;
    return 1;
}

int cbc_binary_type_id(CbcBinaryModel const* model, CbcBinaryTypes const* types, Entity entity, uint32_t* id) {
    assert(types->assigned);
    if (!id) {
        return 0;
    }
    if (entity == ILLEGAL_ENTITY || cbc_binary_model_symbol(model, entity) == CBC_NONE) {
        *id = 0;
        return 1;
    }
    uint32_t logical = cbc_binary_id(model, CBC_BINARY_TYPES, entity);
    if (logical == CBC_BINARY_NO_ID) {
        return 0;
    }
    *id = types->logical_to_physical[logical];
    return 1;
}

static void binary_type_reference(CbcBinaryModel const* model, CbcBinaryTypes const* types, Entity entity,
                                  CbcBinaryCursor* cursor) {
    uint32_t id = 0;
    int found = cbc_binary_type_id(model, types, entity, &id);
    assert(found);
    (void)found;
    put_uleb(cursor, id);
}

static void binary_type_children(CbcBinaryModel const* model, CbcBinaryTypes const* types, Entity sequence,
                                 CbcBinaryCursor* cursor) {
    if (sequence == ILLEGAL_ENTITY) {
        return;
    }
    assert(sequence < model->entity_count && cbc_binary_node(model, sequence)->kind == EXPR_LIST);
    EntityArray const* sequence_array = cbc_binary_node(model, sequence)->value.entities;
    for (uint32_t index = 0; index < sequence_array->count; ++index) {
        binary_type_reference(model, types, sequence_array->items[index], cursor);
    }
}

static void binary_type_write(CbcBinaryModel const* model, CbcBinaryStrings const* strings, CbcBinaryTypes const* types,
                              Entity entity, CbcBinaryCursor* cursor) {
    CbcBinaryNode const* entry = cbc_binary_tagged_node(model, entity);
    unsigned kind = binary_type_kind(model, entity);
    Entity arguments = cbc_binary_property(entry, CBC_PROP_TYPEARGS);
    uint32_t arity = arguments == ILLEGAL_ENTITY ? 0 : (cbc_binary_node(model, arguments)->value.entities)->count;
    unsigned tag;
    switch (kind) {
    case CBC_TYPE_NAMED: tag = arity ? CBC_SIGNATURE_GENERIC_NAMED : CBC_SIGNATURE_NAMED; break;
    case CBC_TYPE_AOT_NAMED: tag = arity ? CBC_SIGNATURE_GENERIC_AOT_NAMED : CBC_SIGNATURE_AOT_NAMED; break;
    case CBC_TYPE_RECORD: tag = arity ? CBC_SIGNATURE_GENERIC_RECORD : CBC_SIGNATURE_RECORD; break;
    case CBC_TYPE_AOT_RECORD: tag = arity ? CBC_SIGNATURE_GENERIC_AOT_RECORD : CBC_SIGNATURE_AOT_RECORD; break;
    case CBC_TYPE_OPTION: tag = CBC_SIGNATURE_OPTION; break;
    case CBC_TYPE_UNION_ENUM: tag = CBC_SIGNATURE_UNION_ENUM; break;
    case CBC_TYPE_PRIMITIVE_ENUM: tag = CBC_SIGNATURE_PRIMITIVE_ENUM; break;
    case CBC_TYPE_FUNCTIONAL: tag = CBC_SIGNATURE_FUNCTIONAL; break;
    case CBC_TYPE_TUPLE: tag = CBC_SIGNATURE_TUPLE; break;
    case CBC_TYPE_PACKED_TUPLE: tag = CBC_SIGNATURE_PACKED_TUPLE; break;
    case CBC_TYPE_FUNC_VARIABLE: tag = CBC_SIGNATURE_FUNC_VARIABLE; break;
    case CBC_TYPE_CLASS_VARIABLE: tag = CBC_SIGNATURE_CLASS_VARIABLE; break;
    case CBC_TYPE_ARRAY: tag = CBC_SIGNATURE_ARRAY; break;
    case CBC_TYPE_VARRAY: tag = CBC_SIGNATURE_VARRAY; break;
    case CBC_TYPE_CPOINTER: tag = CBC_SIGNATURE_CPOINTER; break;
    case CBC_TYPE_NULLABLE: tag = CBC_SIGNATURE_NULLABLE; break;
    case CBC_TYPE_BOX: tag = CBC_SIGNATURE_BOX; break;
    case CBC_TYPE_FST: tag = CBC_SIGNATURE_FST; break;
    default: assert(0 && "verified signature kind"); return;
    }
    put_w8(cursor, tag);
    switch (tag) {
    case CBC_SIGNATURE_NAMED:
    case CBC_SIGNATURE_AOT_NAMED:
    case CBC_SIGNATURE_GENERIC_RECORD:
    case CBC_SIGNATURE_GENERIC_NAMED:
    case CBC_SIGNATURE_RECORD:
    case CBC_SIGNATURE_AOT_RECORD:
    case CBC_SIGNATURE_GENERIC_AOT_NAMED:
    case CBC_SIGNATURE_GENERIC_AOT_RECORD:
    case CBC_SIGNATURE_OPTION:
    case CBC_SIGNATURE_UNION_ENUM:
    case CBC_SIGNATURE_PRIMITIVE_ENUM: {
        uint32_t offset = 0;
        int found = cbc_binary_string_offset(model, strings, cbc_binary_property(entry, CBC_PROP_NAME), &offset);
        assert(found);
        (void)found;
        put_uleb(cursor, offset);
        if (tag == CBC_SIGNATURE_GENERIC_RECORD || tag == CBC_SIGNATURE_GENERIC_NAMED ||
            tag >= CBC_SIGNATURE_GENERIC_AOT_NAMED) {
            assert(arity <= UINT8_MAX);
            put_w8(cursor, arity);
            binary_type_children(model, types, arguments, cursor);
        }
        return;
    }
    case CBC_SIGNATURE_FUNCTIONAL:
        assert(arity <= UINT8_MAX);
        put_w8(cursor, arity);
        binary_type_children(model, types, arguments, cursor);
        binary_type_reference(model, types, cbc_binary_property(entry, CBC_PROP_RESULT), cursor);
        return;
    case CBC_SIGNATURE_TUPLE:
    case CBC_SIGNATURE_PACKED_TUPLE:
        put_uleb(cursor, arity);
        binary_type_children(model, types, arguments, cursor);
        return;
    case CBC_SIGNATURE_FUNC_VARIABLE:
    case CBC_SIGNATURE_CLASS_VARIABLE: {
        Entity index = cbc_binary_property(entry, CBC_PROP_ID);
        uint64_t number = cbc_binary_node(model, index)->value.inum;
        assert(number <= UINT8_MAX);
        put_w8(cursor, number);
        return;
    }
    case CBC_SIGNATURE_VARRAY: {
        Entity length = cbc_binary_property(entry, CBC_PROP_LENGTH);
        uint64_t value = cbc_binary_node(model, length)->value.inum;
        assert(value <= UINT32_MAX);
        put_uleb(cursor, value);
        break;
    }
    default: break;
    }
    binary_type_reference(model, types, cbc_binary_property(entry, CBC_PROP_SIGNATURE), cursor);
}

int cbc_binary_types_plan(CbcBinaryModel const* model, CbcBinaryStrings const* strings, CbcBinaryTypes* types,
                          uint32_t pool_base) {
    EntityBuffer const* entries = &model->tables[CBC_BINARY_TYPES].entities;
    CbcBinaryCursor cursor;
    cbc_binary_cursor_init(&cursor, NULL, UINT32_MAX - pool_base);
    types->pool_base = pool_base;
    for (uint32_t index = 0; index < entries->size; ++index) {
        uint32_t id = types->logical_to_physical[index];
        if (id < CBC_BINARY_BUILTIN_COUNT) {
            continue;
        }
        types->offsets[id - CBC_BINARY_BUILTIN_COUNT] = cursor.position;
        binary_type_write(model, strings, types, entries->arr[index], &cursor);
        if (cursor.failed) {
            return 0;
        }
    }
    types->size = cursor.position;
    return 1;
}

int cbc_binary_types_emit(CbcBinaryModel const* model, CbcBinaryStrings const* strings, CbcBinaryTypes const* types,
                          CbcBinaryCursor* cursor) {
    EntityBuffer const* entries = &model->tables[CBC_BINARY_TYPES].entities;
    uint32_t start = cursor->position;
    for (uint32_t index = 0; index < entries->size; ++index) {
        uint32_t id = types->logical_to_physical[index];
        if (id < CBC_BINARY_BUILTIN_COUNT) {
            continue;
        }
        assert(cursor->failed || cursor->position - start == types->offsets[id - CBC_BINARY_BUILTIN_COUNT]);
        binary_type_write(model, strings, types, entries->arr[index], cursor);
        if (cursor->failed) {
            return 0;
        }
    }
    return cursor->position - start == types->size;
}

static EntityArray const empty_sequence = {.count = 0};

static EntityArray const* binary_list(CbcBinaryLayout const* layout, Entity entity) {
    return entity == ILLEGAL_ENTITY ? &empty_sequence : cbc_binary_node(&layout->model, entity)->value.entities;
}

static int binary_selected(CbcBinaryLayout const* layout, Entity entity, unsigned flag, int selection) {
    return selection < 0 || cbc_binary_has_flag(layout, entity, flag) == selection;
}

static void put_string(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, Entity entity) {
    uint32_t offset = 0;
    int found = cbc_binary_string_offset(&layout->model, &layout->strings, entity, &offset);
    assert(found);
    (void)found;
    put_w32(cursor, offset);
}

static uint32_t binary_name_hash(CbcBinaryLayout const* layout, Entity entity) {
    Entity name = cbc_binary_field(layout, entity, CBC_PROP_NAME);
    struct ExprString const* text = cbc_binary_node(&layout->model, name)->value.string;
    uint32_t hash = 0;
    for (uint32_t index = 0; index < text->size; ++index) {
        hash = hash * 31 + (unsigned char)text->string[index];
    }
    return hash;
}

void cbc_binary_index_write(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, Entity sequence, CbcBinaryTableKind kind,
                            unsigned flag, int selection) {
    uint32_t count = 0;
    EntityArray const* sequence_array = binary_list(layout, sequence);
    for (uint32_t index = 0; index < sequence_array->count; ++index) {
        count += binary_selected(layout, sequence_array->items[index], flag, selection);
    }
    if (count == UINT32_MAX) {
        cursor->failed = 1;
        return;
    }
    put_w32(cursor, count + 1);
    put_w32(cursor, count);
    if (!count) {
        put_w32(cursor, 0);
        return;
    }
    if (cursor->failed) {
        return;
    }
    uint32_t* starts = arena_zalloc(&layout->scratch, ((size_t)count + 1) * sizeof(*starts));
    uint32_t* positions = arena_alloc(&layout->scratch, (size_t)count * sizeof(*positions));
    uint32_t* offsets = arena_alloc(&layout->scratch, (size_t)count * sizeof(*offsets));

    for (uint32_t index = 0; index < sequence_array->count; ++index) {
        if (binary_selected(layout, sequence_array->items[index], flag, selection)) {
            ++starts[binary_name_hash(layout, sequence_array->items[index]) % count + 1];
        }
    }
    for (uint32_t bucket = 0; bucket < count; ++bucket) {
        starts[bucket + 1] += starts[bucket];
        positions[bucket] = starts[bucket];
    }

    for (uint32_t index = 0; index < sequence_array->count; ++index) {
        if (!binary_selected(layout, sequence_array->items[index], flag, selection)) {
            continue;
        }
        uint32_t offset;
        if (!cbc_binary_entry_offset(layout, sequence_array->items[index], kind, &offset)) {
            cursor->failed = 1;
            return;
        }
        offsets[positions[binary_name_hash(layout, sequence_array->items[index]) % count]++] = offset;
    }
    for (uint32_t index = 0; index <= count; ++index) {
        put_w32(cursor, starts[index]);
    }
    for (uint32_t index = 0; index < count; ++index) {
        put_w32(cursor, offsets[index]);
    }
}

static void put_type_sequence(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, Entity sequence) {
    CbcBinaryCursor measuring;
    cbc_binary_cursor_init(&measuring, NULL, UINT32_MAX);
    for (unsigned pass = 0; pass < 2; ++pass) {
        CbcBinaryCursor* output = pass ? cursor : &measuring;
        if (pass) {
            if (measuring.failed) {
                cursor->failed = 1;
                return;
            }
            put_uleb(cursor, measuring.position);
        }
        EntityArray const* sequence_array = binary_list(layout, sequence);
        for (uint32_t index = 0; index < sequence_array->count; ++index) {
            cbc_binary_type_reference(layout, output, sequence_array->items[index]);
        }
    }
}

static void put_definition_sequence(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, Entity sequence,
                                    CbcBinaryTableKind kind, unsigned flag, int selection) {
    CbcBinaryCursor measuring;
    cbc_binary_cursor_init(&measuring, NULL, UINT32_MAX);
    for (unsigned pass = 0; pass < 2; ++pass) {
        CbcBinaryCursor* output = pass ? cursor : &measuring;
        if (pass) {
            if (measuring.failed) {
                cursor->failed = 1;
                return;
            }
            put_uleb(cursor, measuring.position);
        }
        EntityArray const* sequence_array = binary_list(layout, sequence);
        for (uint32_t index = 0; index < sequence_array->count; ++index) {
            if (!binary_selected(layout, sequence_array->items[index], flag, selection)) {
                continue;
            }
            uint32_t offset;
            if (!cbc_binary_entry_offset(layout, sequence_array->items[index], kind, &offset)) {
                cursor->failed = 1;
                return;
            }
            put_uleb(output, offset);
        }
    }
}

static unsigned binary_access(CbcBinaryLayout const* layout, Entity entity) {
    return cbc_binary_has_flag(layout, entity, CBC_FLAG_PUBLIC)      ? 1
           : cbc_binary_has_flag(layout, entity, CBC_FLAG_PRIVATE)   ? 2
           : cbc_binary_has_flag(layout, entity, CBC_FLAG_PROTECTED) ? 3
                                                                     : 0;
}

static unsigned binary_abi(CbcBinaryLayout const* layout, Entity entity) {
    static unsigned const flags[] = {CBC_FLAG_STATIC,        CBC_FLAG_HAS_THIS_TI,  CBC_FLAG_MUT,
                                     CBC_FLAG_REC_RECEIVER,  CBC_FLAG_REF_RECEIVER, CBC_FLAG_PRIM_RECEIVER,
                                     CBC_FLAG_FPRIM_RECEIVER};
    for (unsigned index = 1; index < sizeof(flags) / sizeof(*flags); ++index) {
        if (cbc_binary_has_flag(layout, entity, flags[index])) {
            return index;
        }
    }
    return 0;
}

static void put_optional_string(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, Entity entity, unsigned tag) {
    if (cbc_binary_absent(layout, entity)) {
        return;
    }
    uint32_t offset = 0;
    int found = cbc_binary_string_offset(&layout->model, &layout->strings, entity, &offset);
    assert(found);
    (void)found;
    put_w8(cursor, tag);
    put_uleb(cursor, offset);
}

static void put_type(CbcBinaryLayout* layout, CbcBinaryCursor* output, Entity entity) {
    cbc_binary_type_reference(layout, output, entity);
}

static void put_attribute(CbcBinaryCursor* output, unsigned tag, uint64_t value) {
    put_w8(output, tag);
    put_uleb(output, value);
}

static void put_index(CbcBinaryLayout* layout, CbcBinaryCursor* output, Entity sequence, CbcBinaryTableKind kind,
                      unsigned flag, int selection) {
    cbc_binary_index_write(layout, output, sequence, kind, flag, selection);
}

static int binary_has_bounds(CbcBinaryLayout const* layout, Entity constraints) {
    uint32_t count = cbc_binary_count(&layout->model, constraints);
    for (uint32_t index = 0; index < count; ++index) {
        Entity type = cbc_binary_child(&layout->model, constraints, index);
        if (cbc_binary_symbol(layout, cbc_binary_field(layout, type, CBC_PROP_TYPE)) != CBC_TYPE_NIL) {
            return 1;
        }
    }
    return 0;
}

void cbc_binary_entry_write(CbcBinaryLayout* layout, CbcBinaryCursor* output, CbcBinaryTableKind table, Entity entity) {
    Entity name = cbc_binary_field(layout, entity, CBC_PROP_NAME);
    switch (table) {
    case CBC_BINARY_CODE: cbc_binary_code_write(layout, output, entity); return;
    case CBC_BINARY_METHOD_REFS: {
        assert(layout->ids_ready);
        enum { SRET = 1, OUTER_TYPE = 2, TYPEVARS = 4, ABI_SHIFT = 3, AOT = 64 };
        unsigned flags = binary_abi(layout, entity) << ABI_SHIFT;
        if (cbc_binary_has_flag(layout, entity, CBC_FLAG_SRET))
            flags |= SRET;
        if (cbc_binary_has_flag(layout, entity, CBC_FLAG_HAS_OUTER_TI))
            flags |= OUTER_TYPE;
        if (cbc_binary_has_flag(layout, entity, CBC_FLAG_HAS_FTVARS))
            flags |= TYPEVARS;
        if (cbc_binary_has_flag(layout, entity, CBC_FLAG_CJN_AOT))
            flags |= AOT;
        put_string(layout, output, name);
        put_w8(output, flags);
        put_type(layout, output, cbc_binary_field(layout, entity, CBC_PROP_REF_TYPE));
        put_type(layout, output, cbc_binary_field(layout, entity, CBC_PROP_SIGNATURE));
        if (flags & TYPEVARS) {
            uint32_t id = cbc_binary_id(&layout->model, table, entity);
            put_uleb(output, layout->tuple_ids[id]);
        }
        if (flags & AOT) {
            Entity aot = cbc_binary_field(layout, entity, CBC_PROP_AOT_DATA);
            unsigned kind = cbc_binary_symbol(layout, cbc_binary_field(layout, aot, CBC_PROP_KIND));
            enum { DIRECT_CALL, VIRTUAL_CALL, INTERFACE_CALL };
            if (kind == CBC_AOT_DIRECT_CALL) {
                put_w8(output, DIRECT_CALL);
                put_string(layout, output, cbc_binary_field(layout, aot, CBC_PROP_LINKAGE_NAME));
            } else if (kind == CBC_AOT_VIRTUAL_CALL) {
                put_w8(output, VIRTUAL_CALL);
                put_w16(output, cbc_binary_number(layout, aot, CBC_PROP_VIRTUAL_NUMBER));
                put_w16(output, cbc_binary_number(layout, aot, CBC_PROP_EXTENSION_NUMBER));
            } else if (kind == CBC_AOT_INTERFACE_CALL) {
                put_w8(output, INTERFACE_CALL);
                put_w16(output, cbc_binary_number(layout, aot, CBC_PROP_INTERFACE_NUMBER));
            } else {
                assert(0 && "verified method AOT payload");
            }
        }
        break;
    }
    case CBC_BINARY_FIELD_REFS: {
        enum { SINGLE, CONST_INDEX, MULTI, NONE, STATIC_AOT = 64, INSTANCE_AOT = 128 };
        unsigned kind = cbc_binary_symbol(layout, cbc_binary_field(layout, entity, CBC_PROP_KIND));
        Entity aot = cbc_binary_field(layout, entity, CBC_PROP_AOT_DATA);
        if (kind == CBC_FIELD_REF_SINGLE) {
            unsigned tag = SINGLE;
            if (!cbc_binary_absent(layout, aot)) {
                unsigned aot_kind = cbc_binary_symbol(layout, cbc_binary_field(layout, aot, CBC_PROP_KIND));
                tag = aot_kind == CBC_AOT_STATIC_FIELD ? STATIC_AOT : INSTANCE_AOT;
            }
            put_w8(output, tag);
            put_string(layout, output, name);
            put_type(layout, output, cbc_binary_field(layout, entity, CBC_PROP_REF_TYPE));
            put_type(layout, output, cbc_binary_field(layout, entity, CBC_PROP_TYPE));
            if (tag == STATIC_AOT) {
                put_string(layout, output, cbc_binary_field(layout, aot, CBC_PROP_LINKAGE_NAME));
            } else if (tag == INSTANCE_AOT) {
                put_w32(output, cbc_binary_number(layout, aot, CBC_PROP_ORDINAL));
            }
        } else if (kind == CBC_FIELD_REF_CONST_INDEX) {
            put_w8(output, CONST_INDEX);
            put_w32(output, cbc_binary_number(layout, entity, CBC_PROP_INDEX));
            put_type(layout, output, cbc_binary_field(layout, entity, CBC_PROP_REF_TYPE));
            put_type(layout, output, cbc_binary_field(layout, entity, CBC_PROP_TYPE));
        } else if (kind == CBC_FIELD_REF_MULTI) {
            Entity children = cbc_binary_field(layout, entity, CBC_PROP_SUBREFS);
            uint32_t count = cbc_binary_count(&layout->model, children);
            put_w8(output, MULTI);
            put_uleb(output, count);
            for (uint32_t index = 0; index < count; ++index) {
                cbc_binary_field_reference(layout, output, cbc_binary_child(&layout->model, children, index));
            }
        } else if (kind == CBC_FIELD_REF_NONE) {
            put_w8(output, NONE);
            put_type(layout, output, cbc_binary_field(layout, entity, CBC_PROP_SIGNATURE));
        } else {
            assert(0 && "verified field reference kind");
        }
        break;
    }
    case CBC_BINARY_METHOD_DEFS: {
        enum {
            FINAL = 8,
            FOREIGN = 16,
            ABSTRACT = 32,
            SRET = 64,
            VIRTUAL = 128,
            AOT = 256,
            PACKAGE_INIT = 512,
            LITERAL_INIT = 1024,
            OUTER_TYPE = 2048,
            ABI_SHIFT = 12
        };
        unsigned flags = binary_access(layout, entity) | (binary_abi(layout, entity) << ABI_SHIFT);
        if (cbc_binary_has_flag(layout, entity, CBC_FLAG_FINAL))
            flags |= FINAL;
        if (cbc_binary_has_flag(layout, entity, CBC_FLAG_FOREIGN))
            flags |= FOREIGN;
        if (cbc_binary_has_flag(layout, entity, CBC_FLAG_ABSTRACT))
            flags |= ABSTRACT;
        if (cbc_binary_has_flag(layout, entity, CBC_FLAG_SRET))
            flags |= SRET;
        if (cbc_binary_has_flag(layout, entity, CBC_FLAG_VIRTUAL))
            flags |= VIRTUAL;
        if (cbc_binary_has_flag(layout, entity, CBC_FLAG_CJN_AOT))
            flags |= AOT;
        if (cbc_binary_has_flag(layout, entity, CBC_FLAG_PKG_INIT))
            flags |= PACKAGE_INIT;
        if (cbc_binary_has_flag(layout, entity, CBC_FLAG_LIT_INIT))
            flags |= LITERAL_INIT;
        if (cbc_binary_has_flag(layout, entity, CBC_FLAG_HAS_OUTER_TI))
            flags |= OUTER_TYPE;
        put_string(layout, output, name);
        put_string(layout, output, cbc_binary_field(layout, entity, CBC_PROP_TYPE_NAME));
        put_w8(output, CBC_BINARY_REGION);
        put_type(layout, output, cbc_binary_field(layout, entity, CBC_PROP_SIGNATURE));
        put_w16(output, flags);
        Entity code = cbc_binary_field(layout, entity, CBC_PROP_CODE);
        if (!cbc_binary_absent(layout, code)) {
            uint32_t offset;
            if (!cbc_binary_entry_offset(layout, code, CBC_BINARY_CODE, &offset)) {
                output->failed = 1;
                return;
            }
            put_attribute(output, CBC_BINARY_ATTRIBUTE_CODE, offset);
        }
        put_optional_string(layout, output, cbc_binary_field(layout, entity, CBC_PROP_SOURCE_FULL_NAME),
                            CBC_BINARY_ATTRIBUTE_SOURCE_NAME);
        put_optional_string(layout, output, cbc_binary_field(layout, entity, CBC_PROP_SOURCE_FILE_NAME),
                            CBC_BINARY_ATTRIBUTE_SOURCE_FILE);
        put_optional_string(layout, output, cbc_binary_field(layout, entity, CBC_PROP_LINKAGE_NAME),
                            CBC_BINARY_ATTRIBUTE_LINKAGE);
        uint64_t arity = cbc_binary_number(layout, entity, CBC_PROP_ARITY);
        assert(arity <= 127);
        if (arity) {
            put_w8(output, CBC_BINARY_ATTRIBUTE_ARITY);
            put_w8(output, arity);
        }
        put_w8(output, CBC_BINARY_ATTRIBUTE_END);
        break;
    }
    case CBC_BINARY_FIELD_DEFS: {
        enum { STATIC = 4, FINAL = 8, VOLATILE = 16, AOT = 32 };
        assert(cbc_binary_absent(layout, cbc_binary_field(layout, entity, CBC_PROP_VALUE)));
        unsigned flags = binary_access(layout, entity);
        if (cbc_binary_has_flag(layout, entity, CBC_FLAG_STATIC))
            flags |= STATIC;
        if (cbc_binary_has_flag(layout, entity, CBC_FLAG_FINAL))
            flags |= FINAL;
        if (cbc_binary_has_flag(layout, entity, CBC_FLAG_VOLATILE))
            flags |= VOLATILE;
        if (cbc_binary_has_flag(layout, entity, CBC_FLAG_CJN_AOT))
            flags |= AOT;
        put_string(layout, output, name);
        put_w8(output, CBC_BINARY_REGION);
        put_type(layout, output, cbc_binary_field(layout, entity, CBC_PROP_TYPE));
        put_w8(output, flags);
        put_w8(output, CBC_BINARY_ATTRIBUTE_END);
        break;
    }
    case CBC_BINARY_TYPE_DEFS: {
        enum {
            PUBLIC = 1,
            FINAL = 2,
            ABSTRACT = 4,
            SEALED = 8,
            INTERFACE = 16,
            LAMBDA = 32,
            RECORD = 64,
            AOT = 128,
            PATCH = 256,
            ENUM = 512
        };
        unsigned flags = 0;
        if (cbc_binary_has_flag(layout, entity, CBC_FLAG_PUBLIC))
            flags |= PUBLIC;
        if (cbc_binary_has_flag(layout, entity, CBC_FLAG_FINAL))
            flags |= FINAL;
        if (cbc_binary_has_flag(layout, entity, CBC_FLAG_ABSTRACT))
            flags |= ABSTRACT;
        if (cbc_binary_has_flag(layout, entity, CBC_FLAG_SEALED))
            flags |= SEALED;
        if (cbc_binary_has_flag(layout, entity, CBC_FLAG_INTERFACE))
            flags |= INTERFACE;
        if (cbc_binary_has_flag(layout, entity, CBC_FLAG_LAMBDA))
            flags |= LAMBDA;
        if (cbc_binary_has_flag(layout, entity, CBC_FLAG_RECORD))
            flags |= RECORD;
        if (cbc_binary_has_flag(layout, entity, CBC_FLAG_CJN_AOT))
            flags |= AOT;
        if (cbc_binary_has_flag(layout, entity, CBC_FLAG_PATCH))
            flags |= PATCH;
        if (cbc_binary_has_flag(layout, entity, CBC_FLAG_ENUM))
            flags |= ENUM;
        put_string(layout, output, name);
        put_w8(output, CBC_BINARY_REGION);
        put_w16(output, flags);
        put_type(layout, output, cbc_binary_field(layout, entity, CBC_PROP_SUPER));
        Entity methods = cbc_binary_field(layout, entity, CBC_PROP_METHODS);
        Entity fields = cbc_binary_field(layout, entity, CBC_PROP_FIELDS);
        put_index(layout, output, methods, CBC_BINARY_METHOD_DEFS, 0, -1);
        put_definition_sequence(layout, output, methods, CBC_BINARY_METHOD_DEFS, CBC_FLAG_VIRTUAL, 1);
        put_index(layout, output, fields, CBC_BINARY_FIELD_DEFS, CBC_FLAG_STATIC, 1);
        put_definition_sequence(layout, output, fields, CBC_BINARY_FIELD_DEFS, CBC_FLAG_STATIC, 0);
        Entity interfaces = cbc_binary_field(layout, entity, CBC_PROP_INTERFACES);
        if (cbc_binary_count(&layout->model, interfaces)) {
            put_w8(output, CBC_BINARY_ATTRIBUTE_INTERFACES);
            put_type_sequence(layout, output, interfaces);
        }
        uint64_t arity = cbc_binary_number(layout, entity, CBC_PROP_ARITY);
        assert(arity <= UINT8_MAX);
        if (arity)
            put_attribute(output, CBC_BINARY_ATTRIBUTE_ARITY, arity);
        unsigned kind = cbc_binary_symbol(layout, cbc_binary_field(layout, entity, CBC_PROP_ENUM_KIND));
        if (kind == CBC_ENUM_UNION) {
            put_w8(output, CBC_BINARY_ATTRIBUTE_UNION);
            put_type_sequence(layout, output, cbc_binary_field(layout, entity, CBC_PROP_UNION_FIELDS));
        } else if (kind == CBC_ENUM_OPTION0) {
            put_w8(output, CBC_BINARY_ATTRIBUTE_OPTION0);
        } else if (kind == CBC_ENUM_OPTION1) {
            put_w8(output, CBC_BINARY_ATTRIBUTE_OPTION1);
        } else if (kind == CBC_ENUM_PRIMITIVE) {
            put_w8(output, CBC_BINARY_ATTRIBUTE_PRIMITIVE_ENUM);
        }
        put_w8(output, CBC_BINARY_ATTRIBUTE_END);
        break;
    }
    case CBC_BINARY_EXTENSIONS: {
        put_type(layout, output, cbc_binary_field(layout, entity, CBC_PROP_EXTENDED_TYPE));
        put_definition_sequence(layout, output, cbc_binary_field(layout, entity, CBC_PROP_METHODS),
                                CBC_BINARY_METHOD_DEFS, CBC_FLAG_VIRTUAL, 1);
        Entity interfaces = cbc_binary_field(layout, entity, CBC_PROP_INTERFACES);
        if (cbc_binary_count(&layout->model, interfaces)) {
            put_w8(output, CBC_BINARY_ATTRIBUTE_INTERFACES);
            put_type_sequence(layout, output, interfaces);
        }
        uint64_t arity = cbc_binary_number(layout, entity, CBC_PROP_ARITY);
        assert(arity <= UINT8_MAX);
        if (arity)
            put_attribute(output, CBC_BINARY_ATTRIBUTE_ARITY, arity);
        Entity constraints = cbc_binary_field(layout, entity, CBC_PROP_CONSTRAINTS);
        if (binary_has_bounds(layout, constraints)) {
            put_w8(output, CBC_BINARY_ATTRIBUTE_BOUNDS);
            put_type_sequence(layout, output, constraints);
        }
        put_w8(output, CBC_BINARY_ATTRIBUTE_END);
        break;
    }
    default: assert(0 && "entry table has a writer");
    }
}
