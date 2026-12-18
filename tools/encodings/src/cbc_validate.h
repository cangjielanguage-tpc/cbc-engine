#ifndef CBC_VALIDATE_H
#define CBC_VALIDATE_H

#include "cbc_encode.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    CBC_VALID,
    CBC_INVALID_ARGUMENT,
    CBC_INVALID_RECORD,
    CBC_INVALID_PAIR,
    CBC_UNKNOWN_PROPERTY,
    CBC_DUPLICATE_PROPERTY,
    CBC_MISSING_PROPERTY,
    CBC_INVALID_VALUE,
    CBC_INVALID_INSTRUCTION,
    CBC_INVALID_OPERAND,
    CBC_INVALID_ARITY,
    CBC_INVALID_SELECTOR,
    CBC_INVALID_COMBINATION,
    CBC_DUPLICATE_LABEL,
    CBC_UNBOUND_LABEL,
    CBC_VALIDATION_DEPTH
} CbcValidationStatus;

typedef struct {
    Entity entity;
    Entity parent;
    Entity property;
    uint32_t index;
    int expected_property;
} CbcValidationLocation;

typedef struct {
    void (*visit)(void* context, CbcValidationLocation const* location);
    void (*error)(void* context, CbcValidationLocation const* location, CbcValidationStatus status);
} CbcValidationVisitor;

CbcValidationStatus cbc_validate_file(ExprUniverse const* universe, Entity root,
    CbcValidationVisitor const* visitor, void* context);
CbcValidationStatus cbc_validate(ExprUniverse const* universe, Entity root,
    CbcValidationVisitor const* visitor, void* context);

#ifdef __cplusplus
}
#endif
#endif
