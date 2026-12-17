#include "cbc_print_state.h"

#include <string.h>

static CbcPrintSymbol const unknown = {
    .instruction = CBC_INSTR_COUNT,
    .operand = CBC_OPERAND_COUNT
};

static Entity Find(ExprUniverse const* universe, char const* text) {
    return expr_find_string(universe, text, (uint32_t) strlen(text));
}

void cbc_print_state_init(CbcPrintState* state, ExprUniverse const* universe) {
    *state = (CbcPrintState) {.universe = universe};
    for (Tag tag = 0; tag < TAG_COUNT; tag++) state->tags[tag] = Find(universe, cbc_tag_name(tag));
    for (CbcInstruction kind = 0; kind < CBC_INSTR_COUNT; kind++) {
        state->instructions[kind] = Find(universe, cbc_instruction_name(kind));
    }
    for (CbcOperandKind kind = 0; kind < CBC_OPERAND_COUNT; kind++) {
        state->operands[kind] = Find(universe, cbc_operand_name(kind));
    }
}

static CbcSymbolFamily Namespace(struct ExprString const* text) {
    static struct {
        char const* prefix;
        size_t size;
        CbcSymbolFamily family;
    } const namespaces[] = {
        {"instr.",   sizeof("instr.") - 1,   CBC_SYMBOL_INSTRUCTION},
        {"operand.", sizeof("operand.") - 1, CBC_SYMBOL_OPERAND}
    };
    for (size_t index = 0; index < sizeof(namespaces) / sizeof(*namespaces); index++) {
        if (text->size >= namespaces[index].size
            && !memcmp(text->string, namespaces[index].prefix, namespaces[index].size)) return namespaces[index].family;
    }
    return CBC_SYMBOL_OTHER;
}

CbcPrintSymbol cbc_print_symbol(CbcPrintState const* state, Entity entity) {
    ExprUniverse const* universe = state->universe;
    if (!universe || entity >= universe->expr_count || !universe->tags || !universe->expressions
        || universe->tags[entity] != EXPR_STRING || !universe->expressions[entity].string) return unknown;
    // FIXME: speedup if needed
    for (CbcInstruction kind = 0; kind < CBC_INSTR_COUNT; kind++) {
        if (state->instructions[kind] == entity) return (CbcPrintSymbol) {
            .family = CBC_SYMBOL_INSTRUCTION, .instruction = kind, .operand = CBC_OPERAND_COUNT
        };
    }
    for (CbcOperandKind kind = 0; kind < CBC_OPERAND_COUNT; kind++) {
        if (state->operands[kind] == entity) return (CbcPrintSymbol) {
            .family = CBC_SYMBOL_OPERAND, .instruction = CBC_INSTR_COUNT, .operand = kind
        };
    }
    CbcPrintSymbol result = unknown;
    result.family = Namespace(universe->expressions[entity].string);
    return result;
}

int cbc_print_is_tag(CbcPrintState const* state, Entity entity, Tag tag) {
    return tag < TAG_COUNT && entity != ILLEGAL_ENTITY && entity == state->tags[tag];
}
