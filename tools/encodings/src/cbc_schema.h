#ifndef CBC_SCHEMA_H
#define CBC_SCHEMA_H

#include "cbc_encode.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    CBC_VALUE_ENTITY,
    CBC_VALUE_STRING,
    CBC_VALUE_UNSIGNED,
    CBC_VALUE_SIGNED,
    CBC_VALUE_SYMBOL,
    CBC_VALUE_SEQUENCE,
    CBC_VALUE_RECORD,
    CBC_VALUE_GENERIC
} CbcValueKind;

typedef struct {
    Tag property;
    CbcValueKind kind;
    int allows_none;
    int optional;
    int bounded;
    uint64_t minimum;
    uint64_t maximum;
    uint64_t forbidden_bits;
    int bounded_count;
    size_t minimum_count;
    size_t maximum_count;
} CbcFieldSchema;

typedef struct {
    Tag etag;
    int discriminator_property;
    int discriminator_value;
    CbcFieldSchema const* fields;
    size_t field_count;
} CbcRecordSchema;

typedef struct {
    Entity property;
    Entity value;
    CbcFieldSchema const* schema;
} CbcProperty;

extern CbcRecordSchema const* cbc_schemas;
extern const size_t cbc_schemas_count;

int cbc_entity_is_tag(ExprUniverse const* universe, Entity entity, Tag tag);
CbcRecordSchema const* cbc_schema_find(ExprUniverse const* universe, CbcProperty const* properties, size_t count);

#ifdef __cplusplus
}
#endif
#endif
