#ifndef CBC_PRINT_STATE_H
#define CBC_PRINT_STATE_H

#include "cbc_encode.h"
#include "cbc_instructions.h"
#include "cbc_schema.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    CBC_SYMBOL_OTHER,
    CBC_SYMBOL_INSTRUCTION,
    CBC_SYMBOL_OPERAND
} CbcSymbolFamily;

typedef struct {
    CbcSymbolFamily family;
    CbcInstruction instruction;
    CbcOperandKind operand;
} CbcPrintSymbol;

typedef struct {
    ExprUniverse const* universe;
    Entity tags[TAG_COUNT];
    Entity instructions[CBC_INSTR_COUNT];
    Entity operands[CBC_OPERAND_COUNT];
} CbcPrintState;

void cbc_print_state_init(CbcPrintState* state, ExprUniverse const* universe);
CbcPrintSymbol cbc_print_symbol(CbcPrintState const* state, Entity entity);
int cbc_print_is_tag(CbcPrintState const* state, Entity entity, Tag tag);

#ifdef __cplusplus
}
#endif

#endif
