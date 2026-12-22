#ifndef CBC_OPCODE_VALUES_H
#define CBC_OPCODE_VALUES_H

#include "isa_opcodes.h"

#define CBC_DECLARE_OPCODE_VALUE(opcode, handler) CBC_OPCODE_##opcode,
typedef enum CbcOpcode { ISA_OPCODES(CBC_DECLARE_OPCODE_VALUE) } CbcOpcode;
#undef CBC_DECLARE_OPCODE_VALUE

#define CBC_DECLARE_REG_SYM_OPCODE_VALUE(opcode) CBC_REG_SYM_OPCODE_##opcode,
typedef enum CbcRegSymOpcode { ISA_REG_SYM_GROUP_OPCODES(CBC_DECLARE_REG_SYM_OPCODE_VALUE) } CbcRegSymOpcode;
#undef CBC_DECLARE_REG_SYM_OPCODE_VALUE

#define CBC_DECLARE_REG_OPCODE_VALUE(opcode) CBC_REG_OPCODE_##opcode,
typedef enum CbcRegOpcode { ISA_REG_GROUP_OPCODES(CBC_DECLARE_REG_OPCODE_VALUE) } CbcRegOpcode;
#undef CBC_DECLARE_REG_OPCODE_VALUE

#endif
