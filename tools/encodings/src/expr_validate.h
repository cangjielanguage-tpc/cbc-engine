#ifndef EXPR_VALIDATE_H
#define EXPR_VALIDATE_H

#include "expressions.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    EXPR_VALID,
    EXPR_INVALID_ARGUMENT,
    EXPR_INVALID_ENTITY,
    EXPR_INVALID_TAG,
    EXPR_INVALID_STRING,
    EXPR_INVALID_LIST,
    EXPR_VALIDATION_DEPTH
} ExprValidationStatus;

typedef struct {
    Entity entity;
    Entity parent;
    uint32_t index;
} ExprValidationLocation;

typedef struct {
    void (*visit)(void* context, ExprValidationLocation const* location, Tag tag, Expression const* value);
    void (*error)(void* context, ExprValidationLocation const* location, ExprValidationStatus status);
} ExprValidationVisitor;

typedef struct {
    uint32_t max_depth;
} ExprValidationOptions;

ExprValidationStatus expr_validate(ExprUniverse const* universe, Entity root,
    ExprValidationOptions const* options, ExprValidationVisitor const* visitor, void* context);

#ifdef __cplusplus
}
#endif
#endif
