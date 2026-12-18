#ifndef CBC_INSTRUCTION_SCHEMA_H
#define CBC_INSTRUCTION_SCHEMA_H

#include "cbc_instructions.h"
#include "cbc_selectors.h"
#include "cbc_print_state.h"
#include "expr_print.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    CBC_PAYLOAD_NONE,
    CBC_PAYLOAD_UNSIGNED,
    CBC_PAYLOAD_SIGNED,
    CBC_PAYLOAD_FLOAT,
    CBC_PAYLOAD_LABEL,
    CBC_PAYLOAD_RECORD,
    CBC_PAYLOAD_GROUP,
    CBC_PAYLOAD_INTEGER_WIDTH,
    CBC_PAYLOAD_FLOAT_WIDTH,
    CBC_PAYLOAD_ARITHMETIC_WIDTH,
    CBC_PAYLOAD_CAST_FROM,
    CBC_PAYLOAD_CAST_TO,
    CBC_PAYLOAD_FUNARY_OP,
    CBC_PAYLOAD_FBIN_OP,
    CBC_PAYLOAD_COMMON_OP,
    CBC_PAYLOAD_CHECKED_OP,
    CBC_PAYLOAD_SATURATING_OP,
    CBC_PAYLOAD_BRANCH_OP,
    CBC_PAYLOAD_LOAD_ACCESS_KIND,
    CBC_PAYLOAD_STORE_ACCESS_KIND,
    CBC_PAYLOAD_RETURN_OP,
    CBC_PAYLOAD_ALTERNATIVE
} CbcOperandPayload;

typedef struct {
    CbcOperandKind kinds[3];
    size_t kind_count;
    uint64_t minimum;
    uint64_t maximum;
    uint64_t const* values;
    size_t value_count;
} CbcOperandMember;

typedef struct {
    CbcOperandKind kind;
    CbcOperandPayload payload;
    uint64_t minimum;
    uint64_t maximum;
    Tag record_tag;
    CbcSelectorSet const* enumeration;
    CbcOperandMember const* members;
    size_t member_count;
    uint32_t minimum_count;
    uint32_t maximum_count;
    int repeated;
    CbcOperandKind alternatives[3];
    size_t alternative_count;
} CbcOperandSchema;

CbcOperandSchema const* cbc_operand_schema(CbcOperandKind kind);
int cbc_instruction_present(ExprPrinter* printer, CbcPrintState const* state,
                             Entity entity, Tag tag, Expression const* value);

#ifdef __cplusplus
}
#endif
#endif
