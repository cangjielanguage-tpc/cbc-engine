#include "cbc_binary_internal.h"
#include "cbc_schema.h"
#include <string.h>

_Static_assert(CBC_BINARY_CLASSIFICATION_COUNT - 1 <= UINT16_MAX, "classification IDs must fit uint16_t");

static void binary_classify_name(ExprUniverse const* universe, uint16_t* classes, char const* name, unsigned value) {
    Entity entity = expr_find_string(universe, name, (uint32_t)strlen(name));
    if (entity != ILLEGAL_ENTITY) {
        classes[entity] = (uint16_t)value;
    }
}

static CbcBinaryTableKind binary_entry_table(unsigned tag) {
    switch (tag) {
    case CBC_ETAG_TYPESIG: return CBC_BINARY_TYPES;
    case CBC_ETAG_METHOD_REF: return CBC_BINARY_METHOD_REFS;
    case CBC_ETAG_FIELD_REF: return CBC_BINARY_FIELD_REFS;
    case CBC_ETAG_METHOD_CODE: return CBC_BINARY_CODE;
    case CBC_ETAG_METHOD_DEF: return CBC_BINARY_METHOD_DEFS;
    case CBC_ETAG_FIELD_DEF: return CBC_BINARY_FIELD_DEFS;
    case CBC_ETAG_TYPE_DEF: return CBC_BINARY_TYPE_DEFS;
    case CBC_ETAG_EXTENSION: return CBC_BINARY_EXTENSIONS;
    default: return CBC_BINARY_TABLE_COUNT;
    }
}

static int binary_model_error(CbcBinaryModel* model, Entity entity, char const* reason) {
    if (!model->error) {
        model->error = reason;
        model->error_entity = entity;
    }
    return 0;
}

CbcBinaryNode const* cbc_binary_node(CbcBinaryModel const* model, Entity entity) {
    return model->nodes && entity < model->entity_count ? model->nodes[entity] : NULL;
}

CbcBinaryNode const* cbc_binary_tagged_node(CbcBinaryModel const* model, Entity entity) {
    CbcBinaryNode const* node = cbc_binary_node(model, entity);
    return node && node->kind == EXPR_MAP && node->tag <= CBC_ETAG_DERIVED_POINTER ? node : NULL;
}

Entity cbc_binary_property(CbcBinaryNode const* entry, unsigned tag) {
    uint32_t first = 0;
    uint32_t last = entry ? entry->child_count : 0;
    while (first < last) {
        uint32_t middle = first + (last - first) / 2;
        if (entry->children[middle].tag < tag) {
            first = middle + 1;
        } else if (entry->children[middle].tag > tag) {
            last = middle;
        } else {
            return entry->children[middle].node->source;
        }
    }
    return ILLEGAL_ENTITY;
}

uint32_t cbc_binary_count(CbcBinaryModel const* model, Entity entity) {
    CbcBinaryNode const* node = cbc_binary_node(model, entity);
    return node && node->kind == EXPR_LIST ? node->child_count : 0;
}

Entity cbc_binary_child(CbcBinaryModel const* model, Entity entity, uint32_t index) {
    CbcBinaryNode const* node = cbc_binary_node(model, entity);
    return node && index < node->child_count ? node->children[index].node->source : ILLEGAL_ENTITY;
}

static CbcBinaryNode* binary_wrap(CbcBinaryModel* model, Entity entity, EntityBuffer* pending) {
    if (!model->nodes[entity]) {
        CbcBinaryNode* node = arena_zalloc(model->arena, sizeof(*node));
        node->source = entity;
        node->tag = TAG_COUNT;
        node->kind = model->universe->tags[entity];
        node->value = model->universe->expressions[entity];
        model->nodes[entity] = node;
        entity_buffer_pushback(pending, entity);
    }
    return model->nodes[entity];
}

static int binary_wrap_children(CbcBinaryModel* model, CbcBinaryNode* node, EntityBuffer* pending) {
    EntityArray const* list = node->value.entities;
    int is_map = node->kind == EXPR_MAP;
    if (is_map && !expr_map_valid(model->universe, list->items, list->count)) {
        return binary_model_error(model, node->source, "invalid map");
    }
    node->tag = TAG_COUNT;
    node->child_count = is_map ? list->count / 2 : list->count;
    if ((uint64_t)node->child_count * sizeof(*node->children) > SIZE_MAX) {
        return binary_model_error(model, node->source, "too many children");
    }
    node->children = arena_alloc(model->arena, (size_t)node->child_count * sizeof(*node->children));
    for (uint32_t index = 0; index < node->child_count; ++index) {
        unsigned property = TAG_COUNT;
        Entity child = list->items[is_map ? index * 2 + 1 : index];
        if (child >= model->entity_count) {
            return binary_model_error(model, node->source, "invalid child entity");
        }
        if (is_map) {
            property = cbc_binary_model_symbol(model, list->items[index * 2]);
            if (property == CBC_PROP_ETAG) {
                node->tag = cbc_binary_model_symbol(model, child);
            }
        }
        node->children[index] = (CbcBinaryChild){property, binary_wrap(model, child, pending)};
    }
    if (is_map) {
        for (uint32_t index = 1; index < node->child_count; index++) {
            CbcBinaryChild child = node->children[index];
            uint32_t position = index;
            while (position && node->children[position - 1].tag > child.tag) {
                node->children[position] = node->children[position - 1];
                position--;
            }
            node->children[position] = child;
        }
    }
    return 1;
}

int cbc_binary_view_build(CbcBinaryModel* model, ExprUniverse const* universe, Entity root, Arena* arena) {
    *model = (CbcBinaryModel){.universe = universe, .arena = arena, .root = root, .error_entity = ILLEGAL_ENTITY};
    if (!universe || !arena || root >= universe->expr_count) {
        return binary_model_error(model, root, "invalid semantic root");
    }
    uint32_t count = universe->expr_count;
    if ((uint64_t)count * sizeof(*model->nodes) > SIZE_MAX || (uint64_t)count * sizeof(*model->identities) > SIZE_MAX) {
        return binary_model_error(model, root, "semantic universe exceeds addressable memory");
    }
    model->entity_count = count;
    model->classifications = arena_zalloc(arena, (size_t)count * sizeof(*model->classifications));
    model->nodes = arena_zalloc(arena, (size_t)count * sizeof(*model->nodes));
    for (unsigned tag = 0; tag < TAG_COUNT; ++tag) {
        binary_classify_name(universe, model->classifications, cbc_tag_name((Tag)tag), tag + 1);
    }
    for (unsigned instruction = 0; instruction < CBC_INSTR_COUNT; ++instruction) {
        binary_classify_name(universe, model->classifications, cbc_instruction_name((CbcInstruction)instruction),
                             CBC_BINARY_INSTRUCTION_BASE + instruction);
    }
    for (unsigned operand = 0; operand < CBC_OPERAND_COUNT; ++operand) {
        binary_classify_name(universe, model->classifications, cbc_operand_name((CbcOperandKind)operand),
                             CBC_BINARY_OPERAND_BASE + operand);
    }
    EntityBuffer pending;
    entity_buffer_init(&pending, arena);
    binary_wrap(model, root, &pending);
    for (uint32_t next = 0; next < pending.size; ++next) {
        CbcBinaryNode* node = model->nodes[pending.arr[next]];
        if ((node->kind == EXPR_LIST || node->kind == EXPR_MAP) && !binary_wrap_children(model, node, &pending)) {
            return 0;
        }
    }
    return 1;
}

static void binary_register(CbcBinaryModel* model, CbcBinaryTableKind kind, Entity entity) {
    if (model->identities[entity].id == CBC_BINARY_NO_ID) {
        CbcBinaryTable* table = &model->tables[kind];
        model->identities[entity] = (CbcBinaryIdentity){table->entities.size, (uint16_t)kind};
        entity_buffer_pushback(&table->entities, entity);
    }
}

static void binary_collect_strings(CbcBinaryModel* model, CbcBinaryNode const* entry) {
    CbcRecordSchema const* schema = NULL;
    for (size_t index = 0; index < cbc_schemas_count; ++index) {
        CbcRecordSchema const* candidate = &cbc_schemas[index];
        if (candidate->etag != entry->tag) {
            continue;
        }
        if (candidate->discriminator_property >= 0) {
            Entity value = cbc_binary_property(entry, (unsigned)candidate->discriminator_property);
            if (cbc_binary_model_symbol(model, value) != (unsigned)candidate->discriminator_value) {
                continue;
            }
        }
        schema = candidate;
        break;
    }
    if (schema) {
        for (size_t field = 0; field < schema->field_count; ++field) {
            CbcFieldSchema const* description = &schema->fields[field];
            if (description->kind != CBC_VALUE_STRING) {
                continue;
            }
            Entity value = cbc_binary_property(entry, description->property);
            if (value != ILLEGAL_ENTITY &&
                !(description->allows_none && cbc_binary_model_symbol(model, value) == CBC_NONE)) {
                binary_register(model, CBC_BINARY_STRINGS, value);
            }
        }
    }
}

int cbc_binary_model_build(CbcBinaryModel* model, ExprUniverse const* universe, Entity root, Arena* arena) {
    if (!cbc_binary_view_build(model, universe, root, arena)) {
        return 0;
    }
    CbcBinaryNode const* file = cbc_binary_tagged_node(model, root);
    if (!file || file->tag != CBC_ETAG_FILE) {
        return binary_model_error(model, root, "expected file entry");
    }
    model->identities = arena_alloc(arena, (size_t)model->entity_count * sizeof(*model->identities));
    for (uint32_t entity = 0; entity < model->entity_count; ++entity) {
        model->identities[entity] = (CbcBinaryIdentity){CBC_BINARY_NO_ID, CBC_BINARY_TABLE_COUNT};
    }
    for (unsigned table = 0; table < CBC_BINARY_TABLE_COUNT; ++table) {
        entity_buffer_init(&model->tables[table].entities, arena);
    }
    for (uint32_t entity = 0; entity < model->entity_count; ++entity) {
        CbcBinaryNode const* entry = cbc_binary_tagged_node(model, entity);
        if (!entry) {
            continue;
        }
        CbcBinaryTableKind kind = binary_entry_table(entry->tag);
        if (kind != CBC_BINARY_TABLE_COUNT) {
            binary_register(model, kind, entity);
        }
        binary_collect_strings(model, entry);
    }
    return 1;
}

uint32_t cbc_binary_id(CbcBinaryModel const* model, CbcBinaryTableKind table, Entity entity) {
    return model->identities && table < CBC_BINARY_TABLE_COUNT && entity < model->entity_count &&
                   model->identities[entity].table == table
               ? model->identities[entity].id
               : CBC_BINARY_NO_ID;
}
