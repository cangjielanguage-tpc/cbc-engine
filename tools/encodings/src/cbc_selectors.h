#ifndef CBC_SELECTORS_H
#define CBC_SELECTORS_H

#include "cbc_instructions.h"

typedef enum {
    CBC_SELECTOR_PLAIN,
    CBC_SELECTOR_FLOAT_COMPARISON,
    CBC_SELECTOR_REFERENCE_COMPARISON
} CbcSelectorCategory;

typedef struct {
    char const* name;
    CbcOperandKind destination;
    CbcOperandKind source;
    int immediate;
    CbcSelectorCategory category;
} CbcSelector;

typedef enum {
    CBC_CAST_I8, CBC_CAST_U8, CBC_CAST_I16, CBC_CAST_U16,
    CBC_CAST_I32, CBC_CAST_U32, CBC_CAST_I64, CBC_CAST_U64,
    CBC_CAST_F16, CBC_CAST_F32, CBC_CAST_F64, CBC_CAST_TYPE_COUNT
} CbcCastType;

typedef struct {
    CbcCastType from;
    CbcCastType to;
} CbcCast;

typedef struct {
    CbcSelector const* values;
    size_t count;
} CbcSelectorSet;

#ifdef __cplusplus
extern "C" {
#endif

extern CbcSelectorSet const cbc_selector_sets[CBC_OPERAND_COUNT];

int cbc_selector_find(CbcOperandKind kind, struct ExprString const* text, CbcSelector* result);
int cbc_cast_type_parse(struct ExprString const* text, CbcCastType* result);
int cbc_cast_supported(CbcCast cast, int checked);
CbcOperandKind cbc_cast_bank(CbcCastType type);

#ifdef __cplusplus
}
#endif

#endif
