#include "cbc_records.h"

#include <string.h>

enum {
    INSTRUCTION_BASE = TAG_COUNT + 1,
    OPERAND_BASE = INSTRUCTION_BASE + CBC_INSTR_COUNT,
    CLASSIFICATION_COUNT = OPERAND_BASE + CBC_OPERAND_COUNT
};

_Static_assert(CLASSIFICATION_COUNT - 1 <= UINT16_MAX, "classification IDs must fit uint16_t");

static Entity classify_name(CbcVocabulary* vocabulary, char const* name, unsigned classification) {
    Entity entity = expr_find_string(vocabulary->universe, name, (uint32_t)strlen(name));
    if (entity != ILLEGAL_ENTITY) {
        vocabulary->classifications[entity] = (uint16_t)classification;
    }
    return entity;
}

void cbc_vocabulary_init(CbcVocabulary* vocabulary, ExprUniverse const* universe, Arena* arena) {
    *vocabulary = (CbcVocabulary){.universe = universe, .entity_count = universe->expr_count};
    vocabulary->classifications = arena_zalloc(arena, (size_t)universe->expr_count * sizeof(uint16_t));
    for (unsigned tag = 0; tag < TAG_COUNT; tag++) {
        vocabulary->tags[tag] = classify_name(vocabulary, cbc_tag_name((Tag)tag), tag + 1);
    }
    for (unsigned instruction = 0; instruction < CBC_INSTR_COUNT; instruction++) {
        classify_name(vocabulary, cbc_instruction_name((CbcInstruction)instruction), INSTRUCTION_BASE + instruction);
    }
    for (unsigned operand = 0; operand < CBC_OPERAND_COUNT; operand++) {
        classify_name(vocabulary, cbc_operand_name((CbcOperandKind)operand), OPERAND_BASE + operand);
    }
}

static unsigned classification(CbcVocabulary const* vocabulary, Entity entity, unsigned base, unsigned count) {
    if (!vocabulary->classifications || entity >= vocabulary->entity_count) {
        return count;
    }
    unsigned value = vocabulary->classifications[entity];
    return value >= base && value < base + count ? value - base : count;
}

unsigned cbc_vocabulary_symbol(CbcVocabulary const* vocabulary, Entity entity) {
    return classification(vocabulary, entity, 1, TAG_COUNT);
}

CbcInstruction cbc_vocabulary_instruction(CbcVocabulary const* vocabulary, Entity entity) {
    return (CbcInstruction)classification(vocabulary, entity, INSTRUCTION_BASE, CBC_INSTR_COUNT);
}

CbcOperandKind cbc_vocabulary_operand(CbcVocabulary const* vocabulary, Entity entity) {
    return (CbcOperandKind)classification(vocabulary, entity, OPERAND_BASE, CBC_OPERAND_COUNT);
}

EntityArray const* cbc_record_entries(CbcVocabulary const* vocabulary, Entity record) {
    ExprUniverse const* universe = vocabulary->universe;
    return record < vocabulary->entity_count && universe->tags[record] == EXPR_MAP
               ? universe->expressions[record].entities
               : NULL;
}

Entity cbc_record_property(CbcVocabulary const* vocabulary, Entity record, Tag property) {
    return expr_map_find(vocabulary->universe, record, vocabulary->tags[property]);
}

CbcRecordSchema const* cbc_record_schema(CbcVocabulary const* vocabulary, Entity record) {
    unsigned etag = cbc_vocabulary_symbol(vocabulary, cbc_record_property(vocabulary, record, CBC_PROP_ETAG));
    for (size_t index = 0; index < cbc_schemas_count; index++) {
        CbcRecordSchema const* schema = &cbc_schemas[index];
        if (etag != schema->etag) {
            continue;
        }
        if (schema->discriminator_property >= 0) {
            Entity value = cbc_record_property(vocabulary, record, (Tag)schema->discriminator_property);
            if (cbc_vocabulary_symbol(vocabulary, value) == (unsigned)schema->discriminator_value) {
                return schema;
            }
        } else if (etag == CBC_ETAG_TYPESIG) {
            unsigned type = cbc_vocabulary_symbol(vocabulary, cbc_record_property(vocabulary, record, CBC_PROP_TYPE));
            if (type >= CBC_TYPE_NIL && type <= CBC_TYPE_VAR_ARG_LABEL) {
                return schema;
            }
        } else {
            return schema;
        }
    }
    return NULL;
}

CbcFieldSchema const* cbc_record_field(CbcRecordSchema const* schema, unsigned property) {
    for (size_t index = 0; index < schema->field_count; index++) {
        if (schema->fields[index].property == property) {
            return &schema->fields[index];
        }
    }
    return NULL;
}
