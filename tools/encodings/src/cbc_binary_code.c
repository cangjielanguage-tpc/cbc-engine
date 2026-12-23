#include "../../../src/cbc/opcode_values.h"
#include "cbc_binary_internal.h"
#include "cbc_selectors.h"
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef enum {
    BINARY_BRANCH_UNSUPPORTED = -1,
    BINARY_BRANCH_EQ = 0,
    BINARY_BRANCH_NE = 1,
    BINARY_BRANCH_LT = 2,
    BINARY_BRANCH_GE = 3,
    BINARY_BRANCH_ULT = 4,
    BINARY_BRANCH_UGE = 5,
    BINARY_BRANCH_REQ = 6,
    BINARY_BRANCH_RNE = 7,
    BINARY_BRANCH_FEQ = 8,
    BINARY_BRANCH_FNE = 9,
    BINARY_BRANCH_FLT = 10,
    BINARY_BRANCH_FNLT = 11,
    BINARY_BRANCH_FGE = 12,
    BINARY_BRANCH_FNGE = 13,
    BINARY_BRANCH_TESTZ = 14,
    BINARY_BRANCH_TESTNZ = 15
} BinaryBranchCondition;

typedef enum {
    BINARY_RETURN_RET32 = 0,
    BINARY_RETURN_RET64 = 1,
    BINARY_RETURN_FRET32 = 2,
    BINARY_RETURN_FRET64 = 3,
    BINARY_RETURN_RET_REF = 7,
    BINARY_RETURN_FRET16 = 9
} BinaryReturnOperation;

static uint64_t binary_selector_number(CbcBinaryLayout* layout, CbcOperandKind kind, Entity entity) {
    CbcBinaryNode const* node = cbc_binary_node(&layout->model, entity);
    assert(node && node->kind == EXPR_STRING && kind < CBC_OPERAND_COUNT);
    struct ExprString const* text = node->value.string;
    CbcSelectorSet const* set = &cbc_selector_sets[kind];
    for (size_t index = 0; index < set->count; ++index) {
        char const* name = set->values[index].name;
        if (strlen(name) == text->size && !memcmp(name, text->string, text->size)) {
            if (kind == CBC_INTEGER_WIDTH || kind == CBC_FLOAT_WIDTH || kind == CBC_ARITHMETIC_WIDTH) {
                uint64_t number = 0;
                for (size_t digit = 0; digit < text->size; ++digit) {
                    number = number * 10 + (unsigned)(text->string[digit] - '0');
                }
                return number;
            } else if (kind == CBC_BRANCH_OP) {
                static BinaryBranchCondition const physical[] = {
                    BINARY_BRANCH_EQ,          BINARY_BRANCH_NE,          BINARY_BRANCH_GE,
                    BINARY_BRANCH_UNSUPPORTED, BINARY_BRANCH_LT,          BINARY_BRANCH_UNSUPPORTED,
                    BINARY_BRANCH_UGE,         BINARY_BRANCH_UNSUPPORTED, BINARY_BRANCH_ULT,
                    BINARY_BRANCH_UNSUPPORTED, BINARY_BRANCH_TESTZ,       BINARY_BRANCH_TESTNZ,
                    BINARY_BRANCH_UNSUPPORTED, BINARY_BRANCH_UNSUPPORTED, BINARY_BRANCH_REQ,
                    BINARY_BRANCH_RNE,         BINARY_BRANCH_FEQ,         BINARY_BRANCH_FNE,
                    BINARY_BRANCH_FLT,         BINARY_BRANCH_FNLT,        BINARY_BRANCH_UNSUPPORTED,
                    BINARY_BRANCH_UNSUPPORTED, BINARY_BRANCH_FGE,         BINARY_BRANCH_FNGE,
                    BINARY_BRANCH_UNSUPPORTED, BINARY_BRANCH_UNSUPPORTED};
                assert(index < sizeof(physical) / sizeof(*physical) && physical[index] != BINARY_BRANCH_UNSUPPORTED);
                return (unsigned)physical[index];
            } else if (kind == CBC_RETURN_OP) {
                static BinaryReturnOperation const physical[] = {BINARY_RETURN_RET32,   BINARY_RETURN_RET64,
                                                                 BINARY_RETURN_RET_REF, BINARY_RETURN_FRET16,
                                                                 BINARY_RETURN_FRET32,  BINARY_RETURN_FRET64};
                assert(index < sizeof(physical) / sizeof(*physical));
                return physical[index];
            } else {
                return index;
            }
        }
    }
    assert(0 && "verified instruction selector");
    return 0;
}

void cbc_binary_operation(CbcBinaryLayout* layout, Entity entity, CbcBinaryOperation* operation) {
    *operation = (CbcBinaryOperation){.source = entity};
    CbcBinaryNode const* node = cbc_binary_node(&layout->model, entity);
    assert(node && node->kind == EXPR_LIST && node->child_count);
    Entity opcode = node->children[0].node->source;
    unsigned instruction = cbc_binary_model_instruction(&layout->model, opcode);
    assert(instruction < CBC_INSTR_COUNT);
    operation->kind = (CbcInstruction)instruction;
    unsigned count = node->child_count - 1;
    assert(count <= CBC_MAX_INSTRUCTION_OPERANDS && count == cbc_instruction_arity(operation->kind));
    for (unsigned index = 0; index < count; ++index) {
        CbcBinaryNode const* pair = node->children[index + 1].node;
        assert(pair->kind == EXPR_LIST && pair->child_count == 2);
        CbcBinaryNode const* value = pair->children[1].node;
        operation->operands[index] = value->source;
        CbcOperandKind kind = cbc_instruction_operand_kind(operation->kind, index);
        if (kind >= CBC_INTEGER_WIDTH) {
            operation->numbers[index] = binary_selector_number(layout, kind, value->source);
        } else if (value->kind == EXPR_INT_NUMBER) {
            operation->numbers[index] = value->value.inum;
        }
    }
}

static uint64_t binary_member(CbcBinaryLayout* layout, Entity group, unsigned index) {
    Entity pair = cbc_binary_child(&layout->model, group, index);
    Entity value = cbc_binary_child(&layout->model, pair, 1);
    CbcBinaryNode const* node = cbc_binary_node(&layout->model, value);
    assert(node && node->kind == EXPR_INT_NUMBER);
    return node->value.inum;
}

static void binary_arguments(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, Entity group) {
    enum { INTEGER_ARGUMENT_BASE = 1, FLOAT_ARGUMENT_BASE = 15, STACK_ARGUMENT_BASE = 31 };
    uint32_t count = cbc_binary_count(&layout->model, group);
    for (uint32_t index = 0; index < count; ++index) {
        Entity pair = cbc_binary_child(&layout->model, group, index);
        Entity tag = cbc_binary_child(&layout->model, pair, 0);
        Entity value = cbc_binary_child(&layout->model, pair, 1);
        CbcBinaryNode const* node = cbc_binary_node(&layout->model, value);
        unsigned kind = cbc_binary_model_operand(&layout->model, tag);
        assert(kind < CBC_OPERAND_COUNT && node && node->kind == EXPR_INT_NUMBER);
        assert(kind != CBC_OPERAND_IREG || node->value.inum < FLOAT_ARGUMENT_BASE - INTEGER_ARGUMENT_BASE);
        unsigned bias = kind == CBC_OPERAND_IREG   ? INTEGER_ARGUMENT_BASE
                        : kind == CBC_OPERAND_FREG ? FLOAT_ARGUMENT_BASE
                                                   : STACK_ARGUMENT_BASE;
        assert(node->value.inum <= UINT64_MAX - bias);
        put_uleb(cursor, node->value.inum + bias);
    }
    cbc_binary_fixed(cursor, 0, 1);
    return;
}

static uint64_t binary_round_shift(uint64_t value, unsigned shift) {
    if (shift >= 64) {
        return 0;
    }
    uint64_t result = value >> shift;
    uint64_t remainder = value & ((UINT64_C(1) << shift) - 1);
    uint64_t midpoint = UINT64_C(1) << (shift - 1);
    return result + (remainder > midpoint || (remainder == midpoint && (result & 1)));
}

static uint16_t binary_half(double value) {
    uint64_t raw;
    memcpy(&raw, &value, 8);
    uint16_t sign = (uint16_t)((raw >> 48) & 0x8000);
    unsigned exponent = (unsigned)((raw >> 52) & 0x7ff);
    uint64_t fraction = raw & UINT64_C(0x000fffffffffffff);
    if (exponent == 0x7ff) {
        uint16_t payload = (uint16_t)(fraction >> 42);
        return (uint16_t)(sign | 0x7c00 | (fraction ? (payload ? payload : 1) : 0));
    }
    if (exponent < 998) {
        return sign;
    }
    if (exponent > 1038) {
        return (uint16_t)(sign | 0x7c00);
    }
    uint64_t significand = fraction | (UINT64_C(1) << 52);
    if (exponent < 1009) {
        return (uint16_t)(sign | binary_round_shift(significand, 1051 - exponent));
    }
    return (uint16_t)(sign | ((((uint64_t)exponent - 1009) << 10) + binary_round_shift(significand, 42)));
}

static int64_t binary_shift_four(uint64_t value) {
    // expected arithmetic shift
    // formally, right shift for signed numbers is implementation-defined
    return ((int64_t)value) >> 4;
}

static void put_pair(CbcBinaryCursor* output, uint64_t high, uint64_t low) {
    assert(high <= 15 && low <= 15);
    cbc_binary_nibbles(output, (unsigned)high, (unsigned)low);
}

static void put_type_reference(CbcBinaryLayout* layout, CbcBinaryCursor* output, Entity entity) {
    cbc_binary_type_reference(layout, output, entity);
}

static void put_method_reference(CbcBinaryLayout* layout, CbcBinaryCursor* output, Entity entity) {
    cbc_binary_method_reference(layout, output, entity);
}

static void put_field_reference(CbcBinaryLayout* layout, CbcBinaryCursor* output, Entity entity) {
    cbc_binary_field_reference(layout, output, entity);
}

static unsigned binary_float_opcode(uint64_t width) {
    return width == 16 ? CBC_OPCODE_Float16 : width == 32 ? CBC_OPCODE_Float32 : CBC_OPCODE_Float64;
}

static void binary_register_pair(CbcBinaryCursor* cursor, unsigned opcode, uint64_t first, uint64_t second) {
    put_w8(cursor, opcode);
    put_pair(cursor, first, second);
    return;
}

static void binary_register_triple(CbcBinaryCursor* cursor, unsigned opcode, uint64_t const* numbers) {
    put_w8(cursor, opcode);
    put_pair(cursor, numbers[0], numbers[1]);
    put_pair(cursor, numbers[2], 0);
    return;
}

static void binary_arithmetic(CbcBinaryCursor* cursor, unsigned opcode, uint64_t const* numbers, int immediate) {
    put_w8(cursor, opcode);
    put_pair(cursor, numbers[0], numbers[2]);
    put_pair(cursor, numbers[3], immediate ? numbers[4] & 15 : numbers[4]);
    if (immediate) {
        put_sleb(cursor, binary_shift_four(numbers[4]));
    }
    return;
}

static unsigned binary_integer_width(uint64_t width) { return width == 8 ? 0 : width == 16 ? 1 : width == 32 ? 2 : 3; }

static void binary_register_symbol(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, unsigned group, uint64_t reg,
                                   Entity type) {
    put_w8(cursor, CBC_OPCODE_RegSymGroup);
    put_pair(cursor, group, reg);
    put_type_reference(layout, cursor, type);
    return;
}

static void binary_method_call(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, unsigned opcode, Entity reference,
                               Entity arguments) {
    put_w8(cursor, opcode);
    put_method_reference(layout, cursor, reference);
    binary_arguments(layout, cursor, arguments);
    return;
}

static void binary_closure_call(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, unsigned opcode, Entity signature,
                                Entity arguments) {
    put_w8(cursor, opcode);
    put_type_reference(layout, cursor, signature);
    binary_arguments(layout, cursor, arguments);
    return;
}

static void binary_generic_option(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, unsigned opcode,
                                  CbcBinaryOperation const* operation, int payload) {
    uint64_t const* numbers = operation->numbers;
    Entity const* operands = operation->operands;
    put_w8(cursor, opcode);
    put_pair(cursor, numbers[0], numbers[1]);
    if (payload) {
        put_pair(cursor, binary_member(layout, operands[2], 0), binary_member(layout, operands[2], 1));
    } else {
        put_pair(cursor, numbers[2], 0);
    }
    put_type_reference(layout, cursor, operands[3]);
    return;
}

static void binary_branch_register(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, unsigned opcode,
                                   uint64_t const* numbers, Entity source, int64_t displacement) {
    if (displacement < INT32_MIN || displacement > INT32_MAX) {
        cbc_binary_fail(layout, source, "branch exceeds 32 bits");
        cursor->failed = 1;
        return;
    }
    put_w8(cursor, CBC_OPCODE_WidePrefix);
    put_w8(cursor, opcode);
    put_pair(cursor, numbers[0], numbers[1]);
    put_pair(cursor, numbers[2], (uint64_t)displacement & 15);
    cbc_binary_fixed(cursor, (uint64_t)binary_shift_four((uint64_t)displacement), 4);
    return;
}

static void binary_branch_immediate(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, unsigned opcode,
                                    uint64_t const* numbers, Entity source, int64_t displacement) {
    if (displacement < INT32_MIN || displacement > INT32_MAX) {
        cbc_binary_fail(layout, source, "branch exceeds 32 bits");
        cursor->failed = 1;
        return;
    }
    put_w8(cursor, CBC_OPCODE_WidePrefix);
    put_w8(cursor, opcode);
    put_pair(cursor, numbers[0], numbers[1]);
    put_sleb(cursor, (int64_t)numbers[2]);
    cbc_binary_fixed(cursor, (uint64_t)displacement, 4);
    return;
}

static void binary_compare_register(CbcBinaryCursor* cursor, unsigned opcode, uint64_t const* numbers) {
    put_w8(cursor, opcode);
    put_pair(cursor, numbers[0], numbers[1]);
    put_pair(cursor, numbers[2], numbers[3]);
    return;
}

static void binary_compare_immediate(CbcBinaryCursor* cursor, unsigned opcode, uint64_t const* numbers) {
    put_w8(cursor, opcode);
    put_pair(cursor, numbers[0], numbers[1]);
    put_pair(cursor, numbers[2], numbers[3] & 15);
    put_sleb(cursor, binary_shift_four(numbers[3]));
    return;
}

static void binary_array_access(CbcBinaryCursor* cursor, unsigned opcode, uint64_t const* numbers) {
    put_w8(cursor, opcode);
    put_pair(cursor, numbers[1], numbers[0]);
    put_pair(cursor, numbers[2], numbers[3]);
    return;
}

static void binary_untyped_access(CbcBinaryCursor* cursor, unsigned opcode, uint64_t const* numbers) {
    put_w8(cursor, opcode);
    put_pair(cursor, numbers[1], numbers[0]);
    put_uleb(cursor, numbers[2]);
    return;
}

static void binary_raw_access(CbcBinaryCursor* cursor, unsigned opcode, uint64_t const* numbers) {
    put_w8(cursor, opcode);
    put_pair(cursor, numbers[1], numbers[2]);
    put_pair(cursor, numbers[0], numbers[3] & 15);
    put_sleb(cursor, binary_shift_four(numbers[3]));
    return;
}

static void binary_tail_access(CbcBinaryCursor* cursor, unsigned opcode, uint64_t const* numbers) {
    put_w8(cursor, opcode);
    put_pair(cursor, numbers[1], numbers[2]);
    put_pair(cursor, numbers[0], 0);
    put_uleb(cursor, numbers[3]);
    return;
}

static void binary_cas(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, CbcBinaryOperation const* operation) {
    uint64_t const* numbers = operation->numbers;
    Entity const* operands = operation->operands;
    Entity field_pair = cbc_binary_child(&layout->model, operands[1], 1);
    Entity field = cbc_binary_child(&layout->model, field_pair, 1);
    put_w8(cursor, CBC_OPCODE_CAS);
    put_pair(cursor, numbers[0], binary_member(layout, operands[1], 0));
    put_pair(cursor, numbers[2], numbers[3]);
    put_field_reference(layout, cursor, field);
    return;
}

static void binary_field_access(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, unsigned opcode,
                                CbcBinaryOperation const* operation) {
    uint64_t const* numbers = operation->numbers;
    Entity const* operands = operation->operands;
    put_w8(cursor, opcode);
    put_pair(cursor, numbers[0], numbers[1]);
    put_field_reference(layout, cursor, operands[2]);
    return;
}

static void binary_static_access(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, unsigned opcode,
                                 CbcBinaryOperation const* operation) {
    uint64_t const* numbers = operation->numbers;
    Entity const* operands = operation->operands;
    put_w8(cursor, opcode);
    put_pair(cursor, numbers[0], 0);
    put_field_reference(layout, cursor, operands[1]);
    return;
}

static void binary_typed_access(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, unsigned opcode,
                                CbcBinaryOperation const* operation) {
    uint64_t const* numbers = operation->numbers;
    Entity const* operands = operation->operands;
    put_w8(cursor, opcode);
    put_pair(cursor, numbers[0], 0);
    put_uleb(cursor, numbers[1]);
    put_field_reference(layout, cursor, operands[2]);
    return;
}

static void binary_derived_access(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, unsigned opcode,
                                  CbcBinaryOperation const* operation) {
    uint64_t const* numbers = operation->numbers;
    Entity const* operands = operation->operands;
    put_w8(cursor, opcode);
    put_pair(cursor, numbers[0], 0);
    put_pair(cursor, numbers[1], numbers[2]);
    put_field_reference(layout, cursor, operands[3]);
    return;
}

static void binary_generic_access(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, unsigned opcode,
                                  CbcBinaryOperation const* operation) {
    uint64_t const* numbers = operation->numbers;
    Entity const* operands = operation->operands;
    put_w8(cursor, opcode);
    put_pair(cursor, numbers[0], binary_member(layout, operands[1], 0));
    put_pair(cursor, binary_member(layout, operands[1], 1), numbers[2]);
    put_field_reference(layout, cursor, operands[3]);
    return;
}

static void binary_atomic_update(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, unsigned opcode,
                                 CbcBinaryOperation const* operation) {
    uint64_t const* numbers = operation->numbers;
    Entity const* operands = operation->operands;
    put_w8(cursor, opcode);
    put_pair(cursor, numbers[0], numbers[1]);
    put_pair(cursor, numbers[2], 0);
    put_field_reference(layout, cursor, operands[3]);
    return;
}

static void binary_copy(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, unsigned opcode,
                        CbcBinaryOperation const* operation) {
    Entity const* operands = operation->operands;
    put_w8(cursor, opcode);
    put_pair(cursor, binary_member(layout, operands[0], 0), binary_member(layout, operands[0], 1));
    put_pair(cursor, binary_member(layout, operands[1], 0), binary_member(layout, operands[1], 1));
    put_type_reference(layout, cursor, operands[2]);
    return;
}

static void binary_copy_generic(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, unsigned opcode,
                                CbcBinaryOperation const* operation) {
    uint64_t const* numbers = operation->numbers;
    Entity const* operands = operation->operands;
    put_w8(cursor, opcode);
    put_pair(cursor, binary_member(layout, operands[0], 0), binary_member(layout, operands[0], 1));
    put_pair(cursor, binary_member(layout, operands[1], 0), binary_member(layout, operands[1], 1));
    put_pair(cursor, numbers[2], 0);
    return;
}

static void binary_copy_local(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, unsigned opcode,
                              CbcBinaryOperation const* operation) {
    uint64_t const* numbers = operation->numbers;
    Entity const* operands = operation->operands;
    put_w8(cursor, opcode);
    put_pair(cursor, numbers[0], numbers[1]);
    put_type_reference(layout, cursor, operands[2]);
    return;
}

static void binary_copy_local_generic(CbcBinaryCursor* cursor, unsigned opcode, CbcBinaryOperation const* operation) {
    uint64_t const* numbers = operation->numbers;
    put_w8(cursor, opcode);
    put_pair(cursor, numbers[0], numbers[1]);
    put_pair(cursor, numbers[2], 0);
    return;
}

static void binary_copy_from_local(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, unsigned opcode,
                                   CbcBinaryOperation const* operation) {
    uint64_t const* numbers = operation->numbers;
    Entity const* operands = operation->operands;
    put_w8(cursor, opcode);
    put_pair(cursor, binary_member(layout, operands[0], 0), binary_member(layout, operands[0], 1));
    put_pair(cursor, 0, numbers[1]);
    put_type_reference(layout, cursor, operands[2]);
    return;
}

static void binary_copy_from_local_generic(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, unsigned opcode,
                                           CbcBinaryOperation const* operation) {
    uint64_t const* numbers = operation->numbers;
    Entity const* operands = operation->operands;
    put_w8(cursor, opcode);
    put_pair(cursor, binary_member(layout, operands[0], 0), binary_member(layout, operands[0], 1));
    put_pair(cursor, numbers[1], numbers[2]);
    return;
}

static void binary_copy_to_local(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, unsigned opcode,
                                 CbcBinaryOperation const* operation) {
    uint64_t const* numbers = operation->numbers;
    Entity const* operands = operation->operands;
    put_w8(cursor, opcode);
    put_pair(cursor, 0, numbers[0]);
    put_pair(cursor, binary_member(layout, operands[1], 0), binary_member(layout, operands[1], 1));
    put_type_reference(layout, cursor, operands[2]);
    return;
}

static void binary_copy_to_local_generic(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, unsigned opcode,
                                         CbcBinaryOperation const* operation) {
    uint64_t const* numbers = operation->numbers;
    Entity const* operands = operation->operands;
    put_w8(cursor, opcode);
    put_pair(cursor, numbers[0], binary_member(layout, operands[1], 0));
    put_pair(cursor, binary_member(layout, operands[1], 1), numbers[2]);
    return;
}

static void binary_copy_type_slot(CbcBinaryCursor* cursor, unsigned opcode, CbcBinaryOperation const* operation) {
    uint64_t const* numbers = operation->numbers;
    put_w8(cursor, opcode);
    put_uleb(cursor, numbers[0]);
    put_uleb(cursor, numbers[1]);
    return;
}

static void binary_copy_type_slot_generic(CbcBinaryCursor* cursor, unsigned opcode,
                                          CbcBinaryOperation const* operation) {
    uint64_t const* numbers = operation->numbers;
    put_w8(cursor, opcode);
    put_uleb(cursor, numbers[0]);
    put_uleb(cursor, numbers[1]);
    put_pair(cursor, numbers[2], 0);
    return;
}

static void binary_copy_from_type_slot(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, unsigned opcode,
                                       CbcBinaryOperation const* operation) {
    uint64_t const* numbers = operation->numbers;
    Entity const* operands = operation->operands;
    put_w8(cursor, opcode);
    put_pair(cursor, binary_member(layout, operands[0], 0), binary_member(layout, operands[0], 1));
    put_uleb(cursor, numbers[1]);
    return;
}

static void binary_copy_from_type_slot_generic(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, unsigned opcode,
                                               CbcBinaryOperation const* operation) {
    uint64_t const* numbers = operation->numbers;
    Entity const* operands = operation->operands;
    put_w8(cursor, opcode);
    put_pair(cursor, binary_member(layout, operands[0], 0), binary_member(layout, operands[0], 1));
    put_uleb(cursor, numbers[1]);
    put_pair(cursor, numbers[2], 0);
    return;
}

static void binary_copy_to_type_slot(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, unsigned opcode,
                                     CbcBinaryOperation const* operation) {
    uint64_t const* numbers = operation->numbers;
    Entity const* operands = operation->operands;
    put_w8(cursor, opcode);
    put_uleb(cursor, numbers[0]);
    put_pair(cursor, binary_member(layout, operands[1], 0), binary_member(layout, operands[1], 1));
    return;
}

static void binary_copy_to_type_slot_generic(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, unsigned opcode,
                                             CbcBinaryOperation const* operation) {
    uint64_t const* numbers = operation->numbers;
    Entity const* operands = operation->operands;
    put_w8(cursor, opcode);
    put_uleb(cursor, numbers[0]);
    put_pair(cursor, binary_member(layout, operands[1], 0), binary_member(layout, operands[1], 1));
    put_pair(cursor, numbers[2], 0);
    return;
}

void cbc_binary_instruction_write(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, CbcBinaryOperation const* operation,
                                  int64_t displacement) {
    uint64_t const* numbers = operation->numbers;
    Entity const* operands = operation->operands;
    unsigned kind = operation->kind;
    switch (kind) {
    case CBC_INSTR_BIND: return;
    case CBC_INSTR_NOP: put_w8(cursor, CBC_OPCODE_Nop); return;
    case CBC_INSTR_GC_POINT: put_w8(cursor, CBC_OPCODE_GcPoint); return;
    case CBC_INSTR_JUMP:
        if (displacement < INT32_MIN || displacement > INT32_MAX) {
            cbc_binary_fail(layout, operation->source, "jump displacement exceeds signed 32-bit range");
            cursor->failed = 1;
            return;
        }
        put_w8(cursor, CBC_OPCODE_WidePrefix);
        put_w8(cursor, CBC_OPCODE_Jump);
        cbc_binary_fixed(cursor, (uint32_t)displacement, 4);
        return;
    case CBC_INSTR_MOV:
        binary_register_pair(cursor, numbers[0] == 32 ? CBC_OPCODE_Mov32 : CBC_OPCODE_Mov64, numbers[1], numbers[2]);
        return;
    case CBC_INSTR_FMOV:
        binary_register_pair(cursor,
                             numbers[0] == 16   ? CBC_OPCODE_FMov16
                             : numbers[0] == 32 ? CBC_OPCODE_FMov32
                                                : CBC_OPCODE_FMov64,
                             numbers[1], numbers[2]);
        return;
    case CBC_INSTR_MOVI:
        put_w8(cursor, numbers[0] == 32 ? CBC_OPCODE_Mov32i : CBC_OPCODE_Mov64i);
        put_pair(cursor, numbers[1], numbers[2] & 15);
        put_sleb(cursor, binary_shift_four(numbers[2]));
        return;
    case CBC_INSTR_FMOVI: {
        put_w8(cursor, numbers[0] == 16   ? CBC_OPCODE_FMov16i
                       : numbers[0] == 32 ? CBC_OPCODE_FMov32i
                                          : CBC_OPCODE_FMov64i);
        put_pair(cursor, 0, numbers[1]);
        double value = cbc_binary_node(&layout->model, operands[2])->value.fnum;
        uint64_t bits = 0;
        if (numbers[0] == 16) {
            bits = binary_half(value);
        } else if (numbers[0] == 32) {
            float single = (float)value;
            uint32_t raw;
            memcpy(&raw, &single, 4);
            bits = raw;
        } else {
            memcpy(&bits, &value, 8);
        }
        cbc_binary_fixed(cursor, bits, (unsigned)numbers[0] / 8);
        return;
    }
    case CBC_INSTR_I2F:
    case CBC_INSTR_F2I:
        put_w8(cursor, binary_float_opcode(numbers[0]));
        put_pair(cursor, kind == CBC_INSTR_I2F ? 8 : 9, numbers[1]);
        put_pair(cursor, 0, numbers[2]);
        return;
    case CBC_INSTR_FBIN:
        put_w8(cursor, binary_float_opcode(numbers[1]));
        put_pair(cursor, numbers[0] == 4 ? 10 : numbers[0], numbers[2]);
        put_pair(cursor, numbers[3], numbers[4]);
        return;
    case CBC_INSTR_FUNARY:
        if (numbers[0] < 3) {
            put_w8(cursor, binary_float_opcode(numbers[1]));
            put_pair(cursor, numbers[0] + 5, numbers[2]);
            put_pair(cursor, 0, numbers[3]);
        } else {
            put_w8(cursor, numbers[1] == 16   ? CBC_OPCODE_FMathUnary16
                           : numbers[1] == 32 ? CBC_OPCODE_FMathUnary32
                                              : CBC_OPCODE_FMathUnary64);
            put_pair(cursor, numbers[0] - 3, 0);
            put_pair(cursor, numbers[2], numbers[3]);
        }
        return;
    case CBC_INSTR_FPOWI:
        assert(numbers[0] != 16);
        put_w8(cursor, numbers[0] == 32 ? CBC_OPCODE_FPowi32 : CBC_OPCODE_FPowi64);
        put_pair(cursor, 0, numbers[1]);
        put_pair(cursor, numbers[2], numbers[3]);
        return;
    case CBC_INSTR_COMMONI:
        binary_arithmetic(cursor, numbers[1] == 32 ? CBC_OPCODE_BinaryImm32 : CBC_OPCODE_BinaryImm64, numbers, 1);
        return;
    case CBC_INSTR_CHECKEDI:
        binary_arithmetic(cursor, CBC_OPCODE_CBinaryImm8 + binary_integer_width(numbers[1]), numbers, 1);
        return;
    case CBC_INSTR_SATURATINGI:
        binary_arithmetic(cursor, CBC_OPCODE_SBinImm8 + binary_integer_width(numbers[1]), numbers, 1);
        return;
    case CBC_INSTR_COMMON:
        binary_arithmetic(cursor, numbers[1] == 32 ? CBC_OPCODE_Binary32 : CBC_OPCODE_Binary64, numbers, 0);
        return;
    case CBC_INSTR_CHECKED:
        binary_arithmetic(cursor, CBC_OPCODE_CBinary8 + binary_integer_width(numbers[1]), numbers, 0);
        return;
    case CBC_INSTR_SATURATING:
        binary_arithmetic(cursor, CBC_OPCODE_SBin8 + binary_integer_width(numbers[1]), numbers, 0);
        return;
    case CBC_INSTR_CAST_IREG_IREG:
    case CBC_INSTR_CAST_IREG_FREG:
    case CBC_INSTR_CAST_FREG_IREG:
    case CBC_INSTR_CAST_FREG_FREG:
    case CBC_INSTR_CHECKED_CAST_IREG_IREG:
    case CBC_INSTR_CHECKED_CAST_IREG_FREG:
        put_w8(cursor, kind >= CBC_INSTR_CHECKED_CAST_IREG_IREG ? CBC_OPCODE_CheckedCast : CBC_OPCODE_Cast);
        put_pair(cursor, numbers[1], numbers[0]);
        put_pair(cursor, numbers[2], numbers[3]);
        return;
    case CBC_INSTR_RETURN_IREG:
    case CBC_INSTR_RETURN_FREG:
        put_w8(cursor, CBC_OPCODE_RegGroup);
        put_pair(cursor, numbers[0], numbers[1]);
        return;
    case CBC_INSTR_NULL_CHECK:
        binary_register_pair(cursor, CBC_OPCODE_RegGroup, CBC_REG_OPCODE_NullCheck, numbers[0]);
        return;
    case CBC_INSTR_DIVISOR_CHECK:
        binary_register_pair(cursor, CBC_OPCODE_RegGroup, CBC_REG_OPCODE_DivCheck, numbers[0]);
        return;
    case CBC_INSTR_CATCH: binary_register_pair(cursor, CBC_OPCODE_RegGroup, CBC_REG_OPCODE_Catch, numbers[0]); return;
    case CBC_INSTR_THROW: binary_register_pair(cursor, CBC_OPCODE_RegGroup, CBC_REG_OPCODE_Throw, numbers[0]); return;
    case CBC_INSTR_MOV_REF:
        put_w8(cursor, CBC_OPCODE_MovRef);
        put_pair(cursor, numbers[0], numbers[1]);
        return;
    case CBC_INSTR_MOV_BP:
    case CBC_INSTR_MOV_BP_LOCAL:
        put_w8(cursor, CBC_OPCODE_MovBP);
        put_pair(cursor, numbers[0], kind == CBC_INSTR_MOV_BP_LOCAL);
        return;
    case CBC_INSTR_NEW_OBJ: binary_register_symbol(layout, cursor, CBC_REG_SYM_OPCODE_NewObj, 1, operands[0]); return;
    case CBC_INSTR_NEW_OBJ_GENERIC:
        binary_register_symbol(layout, cursor, CBC_REG_SYM_OPCODE_NewObjGeneric, numbers[0], operands[1]);
        return;
    case CBC_INSTR_NEW_CLOSURE:
        binary_register_symbol(layout, cursor, CBC_REG_SYM_OPCODE_NewClosure, numbers[0], operands[1]);
        return;
    case CBC_INSTR_NEW_CLOSURE_GENERIC:
        binary_register_symbol(layout, cursor, CBC_REG_SYM_OPCODE_NewClosureGeneric, numbers[0], operands[1]);
        return;
    case CBC_INSTR_SPAWN:
        binary_register_symbol(layout, cursor, CBC_REG_SYM_OPCODE_Spawn, numbers[0], operands[1]);
        return;
    case CBC_INSTR_SPAWN_FUTURE:
        binary_register_symbol(layout, cursor, CBC_REG_SYM_OPCODE_SpawnFuture, numbers[0], operands[1]);
        return;
    case CBC_INSTR_LOAD_TYPE_INFO_SIG:
        binary_register_symbol(layout, cursor, CBC_REG_SYM_OPCODE_LoadTypeInfoSig, numbers[0], operands[1]);
        return;
    case CBC_INSTR_LOAD_TYPE_INFO_GENERIC:
        binary_register_symbol(layout, cursor, CBC_REG_SYM_OPCODE_LoadTypeInfoGeneric, numbers[0], operands[1]);
        return;
    case CBC_INSTR_TYPE_SIZE_SIG:
        binary_register_symbol(layout, cursor, CBC_REG_SYM_OPCODE_TypeSize, numbers[0], operands[1]);
        return;
    case CBC_INSTR_TYPE_ALIGN_SIG:
        binary_register_symbol(layout, cursor, CBC_REG_SYM_OPCODE_TypeAlign, numbers[0], operands[1]);
        return;
    case CBC_INSTR_NEW_ARRAY:
        put_w8(cursor, CBC_OPCODE_NewArr);
        put_pair(cursor, 1, 2);
        put_type_reference(layout, cursor, operands[0]);
        return;
    case CBC_INSTR_NEW_ARRAY_GENERIC:
        put_w8(cursor, CBC_OPCODE_NewArrGeneric);
        put_pair(cursor, 1, 2);
        put_pair(cursor, numbers[0], 0);
        return;
    case CBC_INSTR_PREPARE_RECORD:
        put_w8(cursor, CBC_OPCODE_PrepareRecord);
        put_uleb(cursor, numbers[0]);
        return;
    case CBC_INSTR_LOAD_STACK_REC:
        put_w8(cursor, CBC_OPCODE_LoadStackRec);
        put_pair(cursor, numbers[0], 0);
        put_uleb(cursor, numbers[1]);
        return;
    case CBC_INSTR_INIT_STRING: {
        uint32_t offset = 0;
        Entity value = cbc_binary_field(layout, operands[1], CBC_PROP_VALUE);
        int found = cbc_binary_string_offset(&layout->model, &layout->strings, value, &offset);
        assert(found);
        (void)found;
        put_w8(cursor, CBC_OPCODE_InitString);
        put_uleb(cursor, offset);
        put_uleb(cursor, numbers[0]);
        return;
    }
    case CBC_INSTR_STORE_UNTYPED_IMM:
        put_w8(cursor, CBC_OPCODE_StoreUntypedImm);
        put_uleb(cursor, numbers[1]);
        put_sleb(cursor, (int64_t)numbers[0]);
        return;
    case CBC_INSTR_TYPE_ARG:
        put_w8(cursor, CBC_OPCODE_TypeArg);
        put_pair(cursor, numbers[0], numbers[2]);
        put_uleb(cursor, numbers[1]);
        return;
    case CBC_INSTR_BFX:
        put_w8(cursor, CBC_OPCODE_BFX);
        put_pair(cursor, numbers[0], numbers[1]);
        put_w8(cursor, (binary_member(layout, operands[2], 0) == 64 ? 128 : 0) |
                           (binary_member(layout, operands[2], 1) == 64 ? 64 : 0) |
                           binary_member(layout, operands[2], 3));
        put_w8(cursor, (binary_member(layout, operands[2], 2) ? 128 : 0) | binary_member(layout, operands[2], 4));
        return;
    case CBC_INSTR_CALL_INDIRECT:
        put_w8(cursor, CBC_OPCODE_CallCFunc);
        put_pair(cursor, numbers[0], 0);
        put_method_reference(layout, cursor, operands[1]);
        binary_arguments(layout, cursor, operands[2]);
        return;
    case CBC_INSTR_CALL_DIRECT:
        binary_method_call(layout, cursor, CBC_OPCODE_CallDirect, operands[0], operands[1]);
        return;
    case CBC_INSTR_CALL_VIRT: binary_method_call(layout, cursor, CBC_OPCODE_CallVirt, operands[0], operands[1]); return;
    case CBC_INSTR_CALL_INTERF:
        binary_method_call(layout, cursor, CBC_OPCODE_CallInterf, operands[0], operands[1]);
        return;
    case CBC_INSTR_CALL_INTERF_GENERIC:
        put_w8(cursor, CBC_OPCODE_CallInterfGeneric);
        put_w16(cursor, 0);
        put_method_reference(layout, cursor, operands[0]);
        binary_arguments(layout, cursor, operands[1]);
        return;
    case CBC_INSTR_CALL_CLOSURE:
        binary_closure_call(layout, cursor, CBC_OPCODE_CallClosure, operands[0], operands[1]);
        return;
    case CBC_INSTR_CALL_CLOSURE_GENERIC:
        binary_closure_call(layout, cursor, CBC_OPCODE_CallClosureGeneric, operands[0], operands[1]);
        return;
    case CBC_INSTR_LEA_CFOREIGN:
        put_w8(cursor, CBC_OPCODE_LeaCForeign);
        put_pair(cursor, numbers[0], 0);
        put_method_reference(layout, cursor, operands[1]);
        return;
    case CBC_INSTR_OFFSET:
    case CBC_INSTR_ADD_OFFSET:
        put_w8(cursor, kind == CBC_INSTR_OFFSET ? CBC_OPCODE_Offset : CBC_OPCODE_AddOffset);
        put_pair(cursor, numbers[0], numbers[2]);
        put_field_reference(layout, cursor, operands[1]);
        return;
    case CBC_INSTR_INSTANCE_OF:
        put_w8(cursor, CBC_OPCODE_InstanceOf);
        put_pair(cursor, numbers[0], numbers[1]);
        put_type_reference(layout, cursor, operands[2]);
        return;
    case CBC_INSTR_INDEX:
        put_w8(cursor, CBC_OPCODE_Index);
        put_pair(cursor, numbers[0], numbers[1]);
        put_pair(cursor, numbers[2], 0);
        put_type_reference(layout, cursor, operands[3]);
        return;
    case CBC_INSTR_INDEX_GENERIC:
        put_w8(cursor, CBC_OPCODE_IndexGeneric);
        put_pair(cursor, numbers[0], numbers[1]);
        put_pair(cursor, numbers[2], numbers[3]);
        return;
    case CBC_INSTR_CONST_INDEX_GENERIC:
        put_w8(cursor, CBC_OPCODE_ConstIndexGeneric);
        put_pair(cursor, numbers[0], numbers[1]);
        put_pair(cursor, numbers[3], 0);
        put_sleb(cursor, (int64_t)numbers[2]);
        return;
    case CBC_INSTR_BOX_IREG:
    case CBC_INSTR_BOX_FREG:
    case CBC_INSTR_BOX_REC:
    case CBC_INSTR_UNBOX_IREG:
    case CBC_INSTR_UNBOX_FREG:
    case CBC_INSTR_UNBOX_REC: {
        uint32_t id = 0;
        int found = cbc_binary_type_id(&layout->model, &layout->types, operands[2], &id);
        assert(found);
        (void)found;
        int box = kind == CBC_INSTR_BOX_IREG || kind == CBC_INSTR_BOX_FREG || kind == CBC_INSTR_BOX_REC;
        put_w8(cursor, box ? (id < CBC_BINARY_BUILTIN_COUNT ? CBC_OPCODE_Box : CBC_OPCODE_BoxRec)
                           : (id < CBC_BINARY_BUILTIN_COUNT ? CBC_OPCODE_Unbox : CBC_OPCODE_UnboxRec));
        put_pair(cursor, numbers[0], numbers[1]);
        if (id < CBC_BINARY_BUILTIN_COUNT) {
            put_w8(cursor, id);
        } else {
            put_uleb(cursor, id);
        }
        return;
    }
    case CBC_INSTR_BOX_TYPED:
    case CBC_INSTR_UNBOX_TYPED:
    case CBC_INSTR_BOX_TYPED_GENERIC:
        put_w8(cursor, kind == CBC_INSTR_BOX_TYPED     ? CBC_OPCODE_BoxT
                       : kind == CBC_INSTR_UNBOX_TYPED ? CBC_OPCODE_UnboxT
                                                       : CBC_OPCODE_BoxTGeneric);
        put_pair(cursor, kind == CBC_INSTR_BOX_TYPED_GENERIC ? numbers[2] : 0, numbers[1]);
        put_uleb(cursor, numbers[0]);
        return;
    case CBC_INSTR_TAG_GENERIC: binary_generic_option(layout, cursor, CBC_OPCODE_TagGeneric, operation, 0); return;
    case CBC_INSTR_PAYLOAD_GENERIC:
        binary_generic_option(layout, cursor, CBC_OPCODE_PayloadGeneric, operation, 1);
        return;
    case CBC_INSTR_NEW_NONE_GENERIC:
        binary_generic_option(layout, cursor, CBC_OPCODE_NewNoneGeneric, operation, 0);
        return;
    case CBC_INSTR_NEW_SOME_GENERIC:
        binary_generic_option(layout, cursor, CBC_OPCODE_NewSomeGeneric, operation, 1);
        return;
    case CBC_INSTR_LOAD_TYPE_INFO_OBJ:
        binary_register_pair(cursor, CBC_OPCODE_LoadTypeInfoObj, numbers[0], numbers[1]);
        return;
    case CBC_INSTR_ARRAY_LENGTH: binary_register_pair(cursor, CBC_OPCODE_ArrayLength, numbers[0], numbers[1]); return;
    case CBC_INSTR_ARRAY_INDEX_CHECK:
        binary_register_pair(cursor, CBC_OPCODE_ArrayIndexCheck, numbers[0], numbers[1]);
        return;
    case CBC_INSTR_LEA_BOX: binary_register_pair(cursor, CBC_OPCODE_LeaBox, numbers[0], numbers[1]); return;
    case CBC_INSTR_TYPE_SIZE: binary_register_pair(cursor, CBC_OPCODE_TypeSize, numbers[0], numbers[1]); return;
    case CBC_INSTR_TYPE_ALIGN: binary_register_pair(cursor, CBC_OPCODE_TypeAlign, numbers[0], numbers[1]); return;
    case CBC_INSTR_ZERO_VALUE_IREG:
    case CBC_INSTR_ZERO_VALUE_FREG:
        binary_register_pair(cursor, CBC_OPCODE_ZeroValGeneric, numbers[0], numbers[1]);
        return;
    case CBC_INSTR_BOX_GENERIC: binary_register_triple(cursor, CBC_OPCODE_BoxGeneric, numbers); return;
    case CBC_INSTR_ASSIGN_GENERIC: binary_register_triple(cursor, CBC_OPCODE_AssignGeneric, numbers); return;
    case CBC_INSTR_INSTANCE_OF_GENERIC: binary_register_triple(cursor, CBC_OPCODE_InstanceOfGeneric, numbers); return;
    case CBC_INSTR_BCC32_IREG:
    case CBC_INSTR_BCC32_FREG:
        binary_branch_register(layout, cursor, CBC_OPCODE_Bcc32, numbers, operation->source, displacement);
        return;
    case CBC_INSTR_BCC32I:
        binary_branch_immediate(layout, cursor, CBC_OPCODE_BccImm32, numbers, operation->source, displacement);
        return;
    case CBC_INSTR_SCC32_IREG:
    case CBC_INSTR_SCC32_FREG: binary_compare_register(cursor, CBC_OPCODE_Scc32, numbers); return;
    case CBC_INSTR_SCC32I: binary_compare_immediate(cursor, CBC_OPCODE_SccImm32, numbers); return;
    case CBC_INSTR_BCC64_IREG:
    case CBC_INSTR_BCC64_FREG:
        binary_branch_register(layout, cursor, CBC_OPCODE_Bcc64, numbers, operation->source, displacement);
        return;
    case CBC_INSTR_BCC64I:
        binary_branch_immediate(layout, cursor, CBC_OPCODE_BccImm64, numbers, operation->source, displacement);
        return;
    case CBC_INSTR_SCC64_IREG:
    case CBC_INSTR_SCC64_FREG: binary_compare_register(cursor, CBC_OPCODE_Scc64, numbers); return;
    case CBC_INSTR_SCC64I: binary_compare_immediate(cursor, CBC_OPCODE_SccImm64, numbers); return;
    case CBC_INSTR_BCC16:
        binary_branch_register(layout, cursor, CBC_OPCODE_Bcc16, numbers, operation->source, displacement);
        return;
    case CBC_INSTR_SCC16: binary_compare_register(cursor, CBC_OPCODE_Scc16, numbers); return;
    case CBC_INSTR_LOAD_ARRAY_IREG:
    case CBC_INSTR_LOAD_ARRAY_FREG: binary_array_access(cursor, CBC_OPCODE_LoadArray, numbers); return;
    case CBC_INSTR_STORE_ARRAY_IREG:
    case CBC_INSTR_STORE_ARRAY_FREG: binary_array_access(cursor, CBC_OPCODE_StoreArray, numbers); return;
    case CBC_INSTR_LOAD_RAW_MEMORY_IREG:
    case CBC_INSTR_LOAD_RAW_MEMORY_FREG: binary_raw_access(cursor, CBC_OPCODE_LoadRawMemory, numbers); return;
    case CBC_INSTR_STORE_RAW_MEMORY_IREG:
    case CBC_INSTR_STORE_RAW_MEMORY_FREG: binary_raw_access(cursor, CBC_OPCODE_StoreRawMemory, numbers); return;
    case CBC_INSTR_LOAD_TAIL_PARAM_IREG:
    case CBC_INSTR_LOAD_TAIL_PARAM_FREG: binary_tail_access(cursor, CBC_OPCODE_LoadTailParam, numbers); return;
    case CBC_INSTR_LOAD_UNTYPED_IREG:
    case CBC_INSTR_LOAD_UNTYPED_FREG: binary_untyped_access(cursor, CBC_OPCODE_LoadUntyped, numbers); return;
    case CBC_INSTR_STORE_UNTYPED_IREG:
    case CBC_INSTR_STORE_UNTYPED_FREG: binary_untyped_access(cursor, CBC_OPCODE_StoreUntyped, numbers); return;
    case CBC_INSTR_CAS: binary_cas(layout, cursor, operation); return;
    case CBC_INSTR_ATOMIC_LOAD: binary_field_access(layout, cursor, CBC_OPCODE_AtomicLoad, operation); return;
    case CBC_INSTR_ATOMIC_STORE: binary_field_access(layout, cursor, CBC_OPCODE_AtomicStore, operation); return;
    case CBC_INSTR_ATOMIC_SWAP: binary_atomic_update(layout, cursor, CBC_OPCODE_Swap, operation); return;
    case CBC_INSTR_ATOMIC_FETCH_ADD: binary_atomic_update(layout, cursor, CBC_OPCODE_AtomicFetchAdd, operation); return;
    case CBC_INSTR_ATOMIC_FETCH_SUB: binary_atomic_update(layout, cursor, CBC_OPCODE_AtomicFetchSub, operation); return;
    case CBC_INSTR_ATOMIC_FETCH_AND: binary_atomic_update(layout, cursor, CBC_OPCODE_AtomicFetchAnd, operation); return;
    case CBC_INSTR_ATOMIC_FETCH_OR: binary_atomic_update(layout, cursor, CBC_OPCODE_AtomicFetchOr, operation); return;
    case CBC_INSTR_ATOMIC_FETCH_XOR: binary_atomic_update(layout, cursor, CBC_OPCODE_AtomicFetchXor, operation); return;
    case CBC_INSTR_LD_IREG:
    case CBC_INSTR_LD_FREG: binary_field_access(layout, cursor, CBC_OPCODE_Ld, operation); return;
    case CBC_INSTR_LD_STATIC_IREG:
    case CBC_INSTR_LD_STATIC_FREG: binary_static_access(layout, cursor, CBC_OPCODE_LdStatic, operation); return;
    case CBC_INSTR_LD_TYPED_IREG:
    case CBC_INSTR_LD_TYPED_FREG: binary_typed_access(layout, cursor, CBC_OPCODE_LdTyped, operation); return;
    case CBC_INSTR_LD_DERIVED_IREG:
    case CBC_INSTR_LD_DERIVED_FREG: binary_derived_access(layout, cursor, CBC_OPCODE_LdDerived, operation); return;
    case CBC_INSTR_LD_GENERIC_IREG:
    case CBC_INSTR_LD_GENERIC_FREG: binary_generic_access(layout, cursor, CBC_OPCODE_LdGeneric, operation); return;
    case CBC_INSTR_ST_IREG:
    case CBC_INSTR_ST_FREG: binary_field_access(layout, cursor, CBC_OPCODE_St, operation); return;
    case CBC_INSTR_ST_STATIC_IREG:
    case CBC_INSTR_ST_STATIC_FREG: binary_static_access(layout, cursor, CBC_OPCODE_StStatic, operation); return;
    case CBC_INSTR_ST_TYPED_IREG:
    case CBC_INSTR_ST_TYPED_FREG: binary_typed_access(layout, cursor, CBC_OPCODE_StTyped, operation); return;
    case CBC_INSTR_ST_DERIVED_IREG:
    case CBC_INSTR_ST_DERIVED_FREG: binary_derived_access(layout, cursor, CBC_OPCODE_StDerived, operation); return;
    case CBC_INSTR_ST_GENERIC_IREG:
    case CBC_INSTR_ST_GENERIC_FREG: binary_generic_access(layout, cursor, CBC_OPCODE_StGeneric, operation); return;
    case CBC_INSTR_LEA: binary_field_access(layout, cursor, CBC_OPCODE_Lea, operation); return;
    case CBC_INSTR_LEA_STATIC: binary_field_access(layout, cursor, CBC_OPCODE_LeaStatic, operation); return;
    case CBC_INSTR_LEA_GENERIC: binary_derived_access(layout, cursor, CBC_OPCODE_LeaGeneric, operation); return;
    case CBC_INSTR_COPY: binary_copy(layout, cursor, CBC_OPCODE_Copy, operation); return;
    case CBC_INSTR_COPY_GENERIC: binary_copy_generic(layout, cursor, CBC_OPCODE_CopyGeneric, operation); return;
    case CBC_INSTR_COPY_LOCAL: binary_copy_local(layout, cursor, CBC_OPCODE_CopyLocal, operation); return;
    case CBC_INSTR_COPY_LOCAL_GENERIC:
        binary_copy_local_generic(cursor, CBC_OPCODE_CopyLocalGeneric, operation);
        return;
    case CBC_INSTR_COPY_FROM_LOCAL: binary_copy_from_local(layout, cursor, CBC_OPCODE_CopyFromLocal, operation); return;
    case CBC_INSTR_COPY_FROM_LOCAL_GENERIC:
        binary_copy_from_local_generic(layout, cursor, CBC_OPCODE_CopyFromLocalGeneric, operation);
        return;
    case CBC_INSTR_COPY_TO_LOCAL: binary_copy_to_local(layout, cursor, CBC_OPCODE_CopyToLocal, operation); return;
    case CBC_INSTR_COPY_TO_LOCAL_GENERIC:
        binary_copy_to_local_generic(layout, cursor, CBC_OPCODE_CopyToLocalGeneric, operation);
        return;
    case CBC_INSTR_COPY_TYPE_SLOT: binary_copy_type_slot(cursor, CBC_OPCODE_CopyTypeSlot, operation); return;
    case CBC_INSTR_COPY_TYPE_SLOT_GENERIC:
        binary_copy_type_slot_generic(cursor, CBC_OPCODE_CopyTypeSlotGeneric, operation);
        return;
    case CBC_INSTR_COPY_FROM_TYPE_SLOT:
        binary_copy_from_type_slot(layout, cursor, CBC_OPCODE_CopyFromTypeSlot, operation);
        return;
    case CBC_INSTR_COPY_FROM_TYPE_SLOT_GENERIC:
        binary_copy_from_type_slot_generic(layout, cursor, CBC_OPCODE_CopyFromTypeSlotGeneric, operation);
        return;
    case CBC_INSTR_COPY_TO_TYPE_SLOT:
        binary_copy_to_type_slot(layout, cursor, CBC_OPCODE_CopyToTypeSlot, operation);
        return;
    case CBC_INSTR_COPY_TO_TYPE_SLOT_GENERIC:
        binary_copy_to_type_slot_generic(layout, cursor, CBC_OPCODE_CopyToTypeSlotGeneric, operation);
        return;
    default: assert(0 && "instruction has a physical encoding"); return;
    }
}

enum {
    BINARY_SOURCE_METADATA,
    BINARY_EXCEPTION_METADATA,
    BINARY_LIVENESS_METADATA,
    BINARY_STACK_METADATA,
    BINARY_METADATA_COUNT,
    BINARY_FIRST_RESOURCE_REGISTER = 1,
    BINARY_STACK_RESOURCE_BASE = 14
};

typedef struct {
    Entity name;
    uint32_t position;
} BinaryLabel;
typedef struct {
    Entity entity;
    uint32_t position;
    uint32_t order;
} BinaryMetadata;

static EntityArray const empty_sequence = {.count = 0};

static EntityArray const* binary_code_list(CbcBinaryLayout const* layout, Entity entity, unsigned property) {
    Entity value = cbc_binary_field(layout, entity, property);
    return value == ILLEGAL_ENTITY ? &empty_sequence : cbc_binary_node(&layout->model, value)->value.entities;
}

static int binary_label_compare(void const* lhs, void const* rhs) {
    Entity a = ((BinaryLabel const*)lhs)->name, b = ((BinaryLabel const*)rhs)->name;
    return (a > b) - (a < b);
}

static int binary_metadata_compare(void const* lhs, void const* rhs) {
    BinaryMetadata const* a = lhs;
    BinaryMetadata const* b = rhs;
    return a->position != b->position ? (a->position > b->position) - (a->position < b->position)
                                      : (a->order > b->order) - (a->order < b->order);
}

static uint32_t binary_label_position(BinaryLabel const* labels, uint32_t count, Entity name) {
    BinaryLabel key = {.name = name};
    BinaryLabel const* found = bsearch(&key, labels, count, sizeof(*labels), binary_label_compare);
    assert(found);
    return found->position;
}

static int binary_branch(unsigned kind) {
    return kind == CBC_INSTR_JUMP || kind == CBC_INSTR_BCC32_IREG || kind == CBC_INSTR_BCC32_FREG ||
           kind == CBC_INSTR_BCC32I || kind == CBC_INSTR_BCC64_IREG || kind == CBC_INSTR_BCC64_FREG ||
           kind == CBC_INSTR_BCC64I || kind == CBC_INSTR_BCC16;
}

static void binary_metadata_write(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, unsigned section, Entity code,
                                  BinaryLabel const* labels, uint32_t label_count, BinaryMetadata const* metadata,
                                  uint32_t metadata_count) {
    if (section == BINARY_EXCEPTION_METADATA) {
        EntityArray const* exceptions = binary_code_list(layout, code, CBC_PROP_EXCEPTIONS);
        for (uint32_t exception_index = 0; exception_index < exceptions->count; ++exception_index) {
            unsigned const properties[] = {CBC_PROP_START, CBC_PROP_END, CBC_PROP_TARGET};
            for (unsigned index = 0; index < 3; ++index) {
                uint32_t position = binary_label_position(
                    labels, label_count,
                    cbc_binary_field(layout, exceptions->items[exception_index], properties[index]));
                put_uleb(cursor, position);
            }
        }
        return;
    }
    for (uint32_t index = 0; index < metadata_count; ++index) {
        Entity entry = metadata[index].entity;
        unsigned mask_property =
            section == BINARY_LIVENESS_METADATA ? CBC_PROP_LIVE_REFS_MASK : CBC_PROP_LIVE_STACK_MASK;
        unsigned slots_property =
            section == BINARY_LIVENESS_METADATA ? CBC_PROP_LIVE_REFS_SLOTS : CBC_PROP_LIVE_STACK_SLOTS;
        if (section == BINARY_SOURCE_METADATA) {
            if (cbc_binary_field(layout, entry, CBC_PROP_SOURCE_LINE) == ILLEGAL_ENTITY) {
                continue;
            }
            put_uleb(cursor, metadata[index].position);
            put_uleb(cursor, cbc_binary_number(layout, entry, CBC_PROP_SOURCE_LINE));
            continue;
        }
        if (cbc_binary_field(layout, entry, mask_property) == ILLEGAL_ENTITY &&
            cbc_binary_field(layout, entry, slots_property) == ILLEGAL_ENTITY &&
            (section != BINARY_LIVENESS_METADATA ||
             cbc_binary_field(layout, entry, CBC_PROP_DERIVED_POINTERS) == ILLEGAL_ENTITY)) {
            continue;
        }
        put_uleb(cursor, metadata[index].position);
        uint64_t mask = cbc_binary_number(layout, entry, mask_property);
        EntityArray const* slots = binary_code_list(layout, entry, slots_property);
        if (section == BINARY_LIVENESS_METADATA) {
            put_w16(cursor, mask);
            put_uleb(cursor, (slots)->count);

            for (uint32_t slot_index = 0; slot_index < slots->count; ++slot_index) {
                put_uleb(cursor, cbc_binary_node(&layout->model, slots->items[slot_index])->value.inum);
            }
            EntityArray const* pointers = binary_code_list(layout, entry, CBC_PROP_DERIVED_POINTERS);
            put_uleb(cursor, (pointers)->count);

            for (uint32_t pair_index = 0; pair_index < pointers->count; ++pair_index) {
                put_uleb(cursor, cbc_binary_number(layout, pointers->items[pair_index], CBC_PROP_BASE));
                put_uleb(cursor, cbc_binary_number(layout, pointers->items[pair_index], CBC_PROP_DERIVED));
            }
        } else {
            uint32_t count = (slots)->count;
            for (unsigned reg = BINARY_FIRST_RESOURCE_REGISTER; reg < BINARY_STACK_RESOURCE_BASE; ++reg) {
                if (mask & (1u << reg)) {
                    ++count;
                }
            }
            put_uleb(cursor, count);
            for (unsigned reg = BINARY_FIRST_RESOURCE_REGISTER; reg < BINARY_STACK_RESOURCE_BASE; ++reg) {
                if (mask & (1u << reg)) {
                    put_uleb(cursor, reg);
                }
            }

            for (uint32_t slot_index = 0; slot_index < slots->count; ++slot_index) {
                put_uleb(cursor, cbc_binary_node(&layout->model, slots->items[slot_index])->value.inum +
                                     BINARY_STACK_RESOURCE_BASE);
            }
        }
    }
    return;
}

// Measure instructions and labels, emit the header and relocated code, then relocate metadata.
void cbc_binary_code_write(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, Entity entity) {
    assert(binary_code_list(layout, entity, CBC_PROP_VARIABLE_SIZE_TYPES)->count == 0);
    assert(cbc_binary_number(layout, entity, CBC_PROP_UNTYPED_STACK_SLOTS) <= UINT32_MAX);
    assert(cbc_binary_number(layout, entity, CBC_PROP_MAX_CALLEE_STACK_ARGS) <= UINT32_MAX);
    Entity segment = cbc_binary_field(layout, entity, CBC_PROP_SEGMENT);
    uint32_t count = (binary_code_list(layout, segment, CBC_PROP_INSTRUCTIONS))->count;
    CbcBinaryOperation* operations = arena_alloc(&layout->scratch, (size_t)count * sizeof(*operations));
    uint32_t* ends = arena_alloc(&layout->scratch, (size_t)count * sizeof(*ends));
    BinaryLabel* labels = arena_alloc(&layout->scratch, (size_t)count * sizeof(*labels));
    uint32_t label_count = 0;
    uint32_t bytecode_size;
    // Retain normalized operations, measured boundaries and bound labels for emission.
    {
        EntityArray const* list = binary_code_list(layout, segment, CBC_PROP_INSTRUCTIONS);
        CbcBinaryCursor measuring;
        cbc_binary_cursor_init(&measuring, NULL, UINT32_MAX);
        for (uint32_t index = 0; index < count; ++index) {
            cbc_binary_operation(layout, list->items[index], &operations[index]);
            if (operations[index].kind == CBC_INSTR_BIND) {
                labels[label_count++] = (BinaryLabel){operations[index].operands[0], measuring.position};
            }
            cbc_binary_instruction_write(layout, &measuring, &operations[index], 0);
            if (measuring.failed) {
                cursor->failed = 1;
                return;
            }
            ends[index] = measuring.position;
        }
        bytecode_size = measuring.position;
    }
    qsort(labels, label_count, sizeof(*labels), binary_label_compare);
    for (uint32_t index = 1; index < label_count; ++index) {
        assert(labels[index - 1].name != labels[index].name);
    }
    // Write the method header using the measured bytecode size.
    {
        put_uleb(cursor, cbc_binary_number(layout, entity, CBC_PROP_UNTYPED_STACK_SLOTS));
        EntityArray const* allocated = binary_code_list(layout, entity, CBC_PROP_STACK_ALLOCATED_TYPES);
        put_uleb(cursor, (allocated)->count);
        for (uint32_t index = 0; index < allocated->count; index++) {
            cbc_binary_type_reference(layout, cursor, allocated->items[index]);
        }
        put_uleb(cursor, 0);
        put_w8(cursor, cbc_binary_number(layout, entity, CBC_PROP_NONVOL_I_REGS));
        put_w8(cursor, cbc_binary_number(layout, entity, CBC_PROP_NONVOL_F_REGS));
        put_uleb(cursor, cbc_binary_number(layout, entity, CBC_PROP_MAX_CALLEE_STACK_ARGS));
        put_w8(cursor, cbc_binary_number(layout, entity, CBC_PROP_NATIVE_CALLS));
        put_uleb(cursor, bytecode_size);
        if (cursor->failed) {
            cursor->failed = 1;
            return;
        }
    }
    // Emit instructions with branches resolved against the measured boundaries.
    {
        uint32_t instruction_start = cursor->position;
        (void)instruction_start;
        for (uint32_t index = 0; index < count; ++index) {
            int64_t delta = 0;
            if (binary_branch(operations[index].kind)) {
                unsigned operand = operations[index].kind == CBC_INSTR_JUMP ? 0 : 3;
                uint32_t position = binary_label_position(labels, label_count, operations[index].operands[operand]);
                delta = (int64_t)position - ends[index];
            }
            cbc_binary_instruction_write(layout, cursor, &operations[index], delta);
            if (cursor->failed) {
                return;
            }
            assert(cursor->position - instruction_start == ends[index]);
        }
    }
    uint32_t metadata_count = (binary_code_list(layout, entity, CBC_PROP_CODE_METADATA))->count;
    BinaryMetadata* metadata = arena_alloc(&layout->scratch, (size_t)metadata_count * sizeof(*metadata));
    // Resolve metadata positions before writing its independent sections.
    {
        EntityArray const* entries = binary_code_list(layout, entity, CBC_PROP_CODE_METADATA);
        for (uint32_t index = 0; index < metadata_count; ++index) {
            uint32_t position = binary_label_position(
                labels, label_count, cbc_binary_field(layout, entries->items[index], CBC_PROP_POSITION));
            metadata[index] = (BinaryMetadata){entries->items[index], position, index};
        }
    }
    qsort(metadata, metadata_count, sizeof(*metadata), binary_metadata_compare);
    for (unsigned section = 0; section < BINARY_METADATA_COUNT; ++section) {
        CbcBinaryCursor measuring;
        cbc_binary_cursor_init(&measuring, NULL, UINT32_MAX);
        binary_metadata_write(layout, &measuring, section, entity, labels, label_count, metadata, metadata_count);
        if (measuring.failed) {
            cursor->failed = 1;
            return;
        }
        put_uleb(cursor, measuring.position);
        binary_metadata_write(layout, cursor, section, entity, labels, label_count, metadata, metadata_count);
        if (cursor->failed) {
            return;
        }
    }
    return;
}
