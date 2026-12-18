#ifndef CBC_INSTRUCTIONS_H
#define CBC_INSTRUCTIONS_H

#include "cbc_encode.h"
#include "cbc.h"
#include <assert.h>
#include <stdint.h>

enum {
    CBC_INSTR_MOV,
    CBC_INSTR_FMOV,
    CBC_INSTR_I2F,
    CBC_INSTR_F2I,
    CBC_INSTR_MOVI,
    CBC_INSTR_FMOVI,
    CBC_INSTR_FBIN,
    CBC_INSTR_FUNARY,
    CBC_INSTR_FPOWI,
    CBC_INSTR_COMMON,
    CBC_INSTR_COMMONI,
    CBC_INSTR_CHECKED,
    CBC_INSTR_CHECKEDI,
    CBC_INSTR_SATURATING,
    CBC_INSTR_SATURATINGI,
    CBC_INSTR_CAST_IREG_IREG,
    CBC_INSTR_CAST_FREG_IREG,
    CBC_INSTR_CAST_IREG_FREG,
    CBC_INSTR_CAST_FREG_FREG,
    CBC_INSTR_CHECKED_CAST_IREG_IREG,
    CBC_INSTR_CHECKED_CAST_IREG_FREG,
    CBC_INSTR_BCC32_IREG,
    CBC_INSTR_BCC32_FREG,
    CBC_INSTR_SCC32_IREG,
    CBC_INSTR_SCC32_FREG,
    CBC_INSTR_BCC32I,
    CBC_INSTR_SCC32I,
    CBC_INSTR_BCC64_IREG,
    CBC_INSTR_BCC64_FREG,
    CBC_INSTR_SCC64_IREG,
    CBC_INSTR_SCC64_FREG,
    CBC_INSTR_BCC64I,
    CBC_INSTR_SCC64I,
    CBC_INSTR_BCC16,
    CBC_INSTR_SCC16,
    CBC_INSTR_LOAD_ARRAY_IREG,
    CBC_INSTR_LOAD_ARRAY_FREG,
    CBC_INSTR_LOAD_RAW_MEMORY_IREG,
    CBC_INSTR_LOAD_RAW_MEMORY_FREG,
    CBC_INSTR_LOAD_TAIL_PARAM_IREG,
    CBC_INSTR_LOAD_TAIL_PARAM_FREG,
    CBC_INSTR_LOAD_UNTYPED_IREG,
    CBC_INSTR_LOAD_UNTYPED_FREG,
    CBC_INSTR_STORE_ARRAY_IREG,
    CBC_INSTR_STORE_ARRAY_FREG,
    CBC_INSTR_STORE_RAW_MEMORY_IREG,
    CBC_INSTR_STORE_RAW_MEMORY_FREG,
    CBC_INSTR_STORE_UNTYPED_IREG,
    CBC_INSTR_STORE_UNTYPED_FREG,
    CBC_INSTR_RETURN_IREG,
    CBC_INSTR_RETURN_FREG,
    CBC_INSTR_NOP,
    CBC_INSTR_MOV_REF,
    CBC_INSTR_MOV_BP_LOCAL,
    CBC_INSTR_MOV_BP,
    CBC_INSTR_JUMP,
    CBC_INSTR_NULL_CHECK,
    CBC_INSTR_DIVISOR_CHECK,
    CBC_INSTR_CATCH,
    CBC_INSTR_THROW,
    CBC_INSTR_SPAWN,
    CBC_INSTR_SPAWN_FUTURE,
    CBC_INSTR_NEW_OBJ,
    CBC_INSTR_NEW_OBJ_GENERIC,
    CBC_INSTR_NEW_CLOSURE,
    CBC_INSTR_NEW_CLOSURE_GENERIC,
    CBC_INSTR_LOAD_TYPE_INFO_SIG,
    CBC_INSTR_LOAD_TYPE_INFO_GENERIC,
    CBC_INSTR_TYPE_ARG,
    CBC_INSTR_BOX_IREG,
    CBC_INSTR_BOX_FREG,
    CBC_INSTR_BOX_REC,
    CBC_INSTR_BOX_TYPED,
    CBC_INSTR_BOX_GENERIC,
    CBC_INSTR_BOX_TYPED_GENERIC,
    CBC_INSTR_UNBOX_IREG,
    CBC_INSTR_UNBOX_FREG,
    CBC_INSTR_UNBOX_REC,
    CBC_INSTR_UNBOX_TYPED,
    CBC_INSTR_OFFSET,
    CBC_INSTR_ADD_OFFSET,
    CBC_INSTR_TAG_GENERIC,
    CBC_INSTR_PAYLOAD_GENERIC,
    CBC_INSTR_NEW_NONE_GENERIC,
    CBC_INSTR_NEW_SOME_GENERIC,
    CBC_INSTR_ASSIGN_GENERIC,
    CBC_INSTR_INSTANCE_OF_GENERIC,
    CBC_INSTR_CALL_DIRECT,
    CBC_INSTR_CALL_VIRT,
    CBC_INSTR_CALL_INTERF,
    CBC_INSTR_CALL_INTERF_GENERIC,
    CBC_INSTR_CALL_CLOSURE,
    CBC_INSTR_CALL_CLOSURE_GENERIC,
    CBC_INSTR_PREPARE_RECORD,
    CBC_INSTR_TYPE_SIZE_SIG,
    CBC_INSTR_TYPE_ALIGN_SIG,
    CBC_INSTR_TYPE_SIZE,
    CBC_INSTR_TYPE_ALIGN,
    CBC_INSTR_LOAD_STACK_REC,
    CBC_INSTR_NEW_ARRAY,
    CBC_INSTR_NEW_ARRAY_GENERIC,
    CBC_INSTR_LOAD_TYPE_INFO_OBJ,
    CBC_INSTR_INSTANCE_OF,
    CBC_INSTR_GC_POINT,
    CBC_INSTR_INIT_STRING,
    CBC_INSTR_ARRAY_LENGTH,
    CBC_INSTR_ARRAY_INDEX_CHECK,
    CBC_INSTR_STORE_UNTYPED_IMM,
    CBC_INSTR_BFX,
    CBC_INSTR_ATOMIC_LOAD,
    CBC_INSTR_ATOMIC_STORE,
    CBC_INSTR_CAS,
    CBC_INSTR_LEA,
    CBC_INSTR_LEA_STATIC,
    CBC_INSTR_LEA_GENERIC,
    CBC_INSTR_LEA_BOX,
    CBC_INSTR_COPY,
    CBC_INSTR_COPY_GENERIC,
    CBC_INSTR_INDEX,
    CBC_INSTR_INDEX_GENERIC,
    CBC_INSTR_CONST_INDEX_GENERIC,
    CBC_INSTR_ZERO_VALUE_IREG,
    CBC_INSTR_ZERO_VALUE_FREG,
    CBC_INSTR_LEA_CFOREIGN,
    CBC_INSTR_CALL_INDIRECT,
    CBC_INSTR_ATOMIC_SWAP,
    CBC_INSTR_ATOMIC_FETCH_ADD,
    CBC_INSTR_ATOMIC_FETCH_SUB,
    CBC_INSTR_ATOMIC_FETCH_AND,
    CBC_INSTR_ATOMIC_FETCH_OR,
    CBC_INSTR_ATOMIC_FETCH_XOR,
    CBC_INSTR_LD_IREG,
    CBC_INSTR_LD_FREG,
    CBC_INSTR_LD_STATIC_IREG,
    CBC_INSTR_LD_STATIC_FREG,
    CBC_INSTR_LD_TYPED_IREG,
    CBC_INSTR_LD_TYPED_FREG,
    CBC_INSTR_LD_DERIVED_IREG,
    CBC_INSTR_LD_DERIVED_FREG,
    CBC_INSTR_LD_GENERIC_IREG,
    CBC_INSTR_LD_GENERIC_FREG,
    CBC_INSTR_ST_IREG,
    CBC_INSTR_ST_FREG,
    CBC_INSTR_ST_STATIC_IREG,
    CBC_INSTR_ST_STATIC_FREG,
    CBC_INSTR_ST_TYPED_IREG,
    CBC_INSTR_ST_TYPED_FREG,
    CBC_INSTR_ST_DERIVED_IREG,
    CBC_INSTR_ST_DERIVED_FREG,
    CBC_INSTR_ST_GENERIC_IREG,
    CBC_INSTR_ST_GENERIC_FREG,
    CBC_INSTR_COPY_LOCAL,
    CBC_INSTR_COPY_LOCAL_GENERIC,
    CBC_INSTR_COPY_FROM_LOCAL,
    CBC_INSTR_COPY_FROM_LOCAL_GENERIC,
    CBC_INSTR_COPY_TO_LOCAL,
    CBC_INSTR_COPY_TO_LOCAL_GENERIC,
    CBC_INSTR_COPY_TYPE_SLOT,
    CBC_INSTR_COPY_TYPE_SLOT_GENERIC,
    CBC_INSTR_COPY_FROM_TYPE_SLOT,
    CBC_INSTR_COPY_FROM_TYPE_SLOT_GENERIC,
    CBC_INSTR_COPY_TO_TYPE_SLOT,
    CBC_INSTR_COPY_TO_TYPE_SLOT_GENERIC,

    CBC_INSTR_BIND,

    CBC_INSTR_COUNT
};

enum {
    CBC_OPERAND_NONE,
    CBC_OPERAND_IREG,
    CBC_OPERAND_FREG,
    CBC_OPERAND_TYPED_SLOT,
    CBC_OPERAND_UNTYPED_SLOT,
    CBC_OPERAND_INT_IMMEDIATE,
    CBC_OPERAND_FLOAT_IMMEDIATE,
    CBC_OPERAND_LABEL,
    CBC_OPERAND_FIELD,
    CBC_OPERAND_METHOD,
    CBC_OPERAND_SIGNATURE,
    CBC_OPERAND_STRING,
    CBC_OPERAND_RAW_DATA,
    CBC_OPERAND_ARGUMENTS,
    CBC_OPERAND_LOCATION,
    CBC_OPERAND_TYPE_INFOS,
    CBC_OPERAND_BITFIELD,
    CBC_INTEGER_WIDTH,
    CBC_FLOAT_WIDTH,
    CBC_ARITHMETIC_WIDTH,
    CBC_CAST_FROM,
    CBC_CAST_TO,
    CBC_FUNARY_OP,
    CBC_FBIN_OP,
    CBC_COMMON_OP,
    CBC_CHECKED_OP,
    CBC_SATURATING_OP,
    CBC_BRANCH_OP,
    CBC_LOAD_ACCESS_KIND,
    CBC_STORE_ACCESS_KIND,
    CBC_RETURN_OP,
    CBC_OPERAND_OUTER_TI,

    CBC_OPERAND_COUNT
};

static_assert(CBC_INSTR_COUNT < 256,   "too many instructions");
static_assert(CBC_OPERAND_COUNT < 256, "too many operand kinds");
typedef uint8_t CbcInstruction;
typedef uint8_t CbcOperandKind;

#define CBC_MAX_INSTRUCTION_OPERANDS 8

typedef struct {
    char const* name;
    CbcOperandKind operands[CBC_MAX_INSTRUCTION_OPERANDS];
} CbcInstructionSchema;

#ifdef __cplusplus
extern "C" {
#endif

CbcInstructionSchema const* cbc_instruction_schema(CbcInstruction instruction);
char const* cbc_operand_name(CbcOperandKind kind);
Entity cbc_encode_operand(CbcEncoder* encoder, CbcOperandKind kind, Entity payload);
Entity cbc_encode_ireg(CbcEncoder* encoder, uint32_t number);
Entity cbc_encode_freg(CbcEncoder* encoder, uint32_t number);
Entity cbc_encode_int_immediate(CbcEncoder* encoder, int64_t value);
Entity cbc_encode_float_immediate(CbcEncoder* encoder, double value);
Entity cbc_encode_label(CbcEncoder* encoder, char const* name);
Entity cbc_encode_operand_group(CbcEncoder* encoder, CbcOperandKind kind, Entity const* operands, uint32_t count);
Entity cbc_encode_integer_width(CbcEncoder* encoder, CbcWidth value);
Entity cbc_encode_float_width(CbcEncoder* encoder, CbcWidth value);
Entity cbc_encode_arithmetic_width(CbcEncoder* encoder, CbcWidth value);
Entity cbc_encode_cast_from(CbcEncoder* encoder, CbcCastType value);
Entity cbc_encode_cast_to(CbcEncoder* encoder, CbcCastType value);
Entity cbc_encode_funary_op(CbcEncoder* encoder, CbcFunaryOp value);
Entity cbc_encode_fbin_op(CbcEncoder* encoder, CbcFbinOp value);
Entity cbc_encode_common_op(CbcEncoder* encoder, CbcCommonOp value);
Entity cbc_encode_checked_op(CbcEncoder* encoder, CbcCheckedOp value);
Entity cbc_encode_saturating_op(CbcEncoder* encoder, CbcSaturatingOp value);
Entity cbc_encode_branch_op(CbcEncoder* encoder, CbcBranchOp value);
Entity cbc_encode_load_access_kind(CbcEncoder* encoder, CbcLoadAccessKind value);
Entity cbc_encode_store_access_kind(CbcEncoder* encoder, CbcStoreAccessKind value);
Entity cbc_encode_return_op(CbcEncoder* encoder, CbcReturnOp value);
Entity cbc_encode_instruction(CbcEncoder* encoder, CbcInstruction instruction, Entity const* operands, uint32_t count);
char const* cbc_instruction_name(CbcInstruction instruction);
uint32_t cbc_instruction_arity(CbcInstruction instruction);
CbcOperandKind cbc_instruction_operand_kind(CbcInstruction instruction, uint32_t index);

#ifdef __cplusplus
}
#endif

#endif
