#pragma once

#include "cbc/isa_rt.h"
#include "utils/assertion.h"

#include <array>

namespace Cbc::Inlining {

enum class Operand : uint8_t {
    Copy,
    CallerOnly,
    Return,

    LiteralCall,
    LiteralNativeCall,
    LiteralBinary,
    LiteralComparison,
    LiteralAddress,

    FrameShort,
    FrameLong,
    FrameImmediate,
    FrameCopy,
    FrameCopyGeneric,
    FrameDestination,
    FrameDestinationGeneric,
    FrameSource,
    FrameSourceGeneric,
    FrameUnbox,
    FrameString,

    StackArgument,
    StackArgumentFloat,
    StackArgumentAddress,
    FrameToStack16,
    FrameToStack32,
    FrameRange,
};

enum class Branch : uint8_t {
    None,
    Signed12,
    Signed32,
    SharedLiteral12
};

struct InstructionInfo {
    Operand operand;
    Branch branch   = Branch::None;
    RT::Opcode wide = RT::Opcode::OPCODE_NUM;
};

// Duplicate cases are ill-formed. An omitted opcode fails constant evaluation
// when CBC_RT_OPCODES instantiates the table below.
constexpr InstructionInfo Classify(RT::Opcode opcode)
{
    using Op = RT::Opcode;
    switch (opcode) {
        case Op::HALT: return { Operand::CallerOnly };
        case Op::RET:  return { Operand::Return };

        case Op::BCC16I:        return { Operand::Copy, Branch::Signed12, Op::BCC16L };
        case Op::BCC32I:        return { Operand::Copy, Branch::Signed12, Op::BCC32L };
        case Op::BCC64I:        return { Operand::Copy, Branch::Signed12, Op::BCC64L };
        case Op::BCC16L:        return { Operand::Copy, Branch::SharedLiteral12 };
        case Op::BCC32L:        return { Operand::Copy, Branch::SharedLiteral12 };
        case Op::BCC64L:        return { Operand::Copy, Branch::SharedLiteral12 };
        case Op::BCCI32I:       return { Operand::Copy, Branch::Signed12, Op::BCCI32L };
        case Op::BCCI64I:       return { Operand::Copy, Branch::Signed12, Op::BCCI64L };
        case Op::BCCI32L:       return { Operand::Copy, Branch::SharedLiteral12 };
        case Op::BCCI64L:       return { Operand::Copy, Branch::SharedLiteral12 };
        case Op::BCCL32I:       return { Operand::LiteralComparison, Branch::Signed12, Op::BCCL32L };
        case Op::BCCL64I:       return { Operand::LiteralComparison, Branch::Signed12, Op::BCCL64L };
        case Op::BCCL32L:       return { Operand::LiteralComparison, Branch::SharedLiteral12 };
        case Op::BCCL64L:       return { Operand::LiteralComparison, Branch::SharedLiteral12 };
        case Op::JMP32:         return { Operand::Copy, Branch::Signed32 };
        case Op::BRANCH_IS_REF: return { Operand::Copy, Branch::Signed12 };

        case Op::DIRECT_CALL_2I:
        case Op::DIRECT_CALL_2C: return { Operand::LiteralCall };
        case Op::DIRECT_CALL_2N: return { Operand::LiteralNativeCall };

        case Op::BINI32L:
        case Op::BINI64L:
        case Op::SCCI32L:
        case Op::SCCI64L: return { Operand::LiteralBinary };

        case Op::LOAD_ADDR:
        case Op::STORE_ADDR: return { Operand::LiteralAddress };

        case Op::LOAD_FRAME:    return { Operand::FrameShort, Branch::None, Op::LOAD_LONG_FRAME };
        case Op::LOAD_FRAME_F:  return { Operand::FrameShort, Branch::None, Op::LOAD_LONG_FRAME_F };
        case Op::STORE_FRAME:   return { Operand::FrameShort, Branch::None, Op::STORE_LONG_FRAME };
        case Op::STORE_FRAME_F: return { Operand::FrameShort, Branch::None, Op::STORE_LONG_FRAME_F };

        case Op::LOAD_LONG_FRAME:
        case Op::LOAD_LONG_FRAME_F:
        case Op::STORE_LONG_FRAME:
        case Op::STORE_LONG_FRAME_F: return { Operand::FrameLong };

        case Op::STORE_FRAME_IMM_1:
        case Op::STORE_FRAME_IMM_2:
        case Op::STORE_FRAME_IMM_4:
        case Op::STORE_FRAME_IMM_8: return { Operand::FrameImmediate };

        case Op::COPY_TYPESLOT: return { Operand::FrameCopy };

        case Op::COPY_TYPESLOT_GENERIC: return { Operand::FrameCopyGeneric };

        case Op::COPY_TO_TYPESLOT: return { Operand::FrameDestination };

        case Op::COPY_TO_TYPESLOT_GENERIC: return { Operand::FrameDestinationGeneric };

        case Op::COPY_FROM_TYPESLOT: return { Operand::FrameSource };

        case Op::COPY_FROM_TYPESLOT_GENERIC: return { Operand::FrameSourceGeneric };

        case Op::UNBOX_T: return { Operand::FrameUnbox };

        case Op::STRING_INIT: return { Operand::FrameString };

        case Op::STK_PARAM: return { Operand::StackArgument };

        case Op::STK_PARAM_F: return { Operand::StackArgumentFloat };

        case Op::LEA_STACK_PARAM: return { Operand::StackArgumentAddress };

        case Op::STK_PARAM_S16: return { Operand::FrameToStack16, Branch::None, Op::STK_PARAM_S32 };

        case Op::STK_PARAM_S32: return { Operand::FrameToStack32 };

        case Op::ZERO_FRAME: return { Operand::FrameRange };

        case Op::SPAWN:
        case Op::SPAWN_FUTURE:
        case Op::LOAD_GENERIC:
        case Op::LOAD_GENERIC_TI:
        case Op::CALL_CFUNC:
        case Op::INTERFACE_CALL:
        case Op::INTERFACE_CALL_GENERIC:
        case Op::NOP:
        case Op::MOV:
        case Op::MOVI:
        case Op::FMOV:
        case Op::MOVI2F:
        case Op::MOVF2I:
        case Op::FMOVI16:
        case Op::FMOVI32:
        case Op::FMOVI64:
        case Op::BIN32:
        case Op::BIN64:
        case Op::BINI32I:
        case Op::BINI64I:
        case Op::FBIN16:
        case Op::FBIN32:
        case Op::FBIN64:
        case Op::FUN16:
        case Op::FUN32:
        case Op::FUN64:
        case Op::FMATHUN16:
        case Op::FMATHUN32:
        case Op::FMATHUN64:
        case Op::FPOWI32:
        case Op::FPOWI64:
        case Op::NEWOBJ:
        case Op::NEWOBJ_PINNED:
        case Op::NEWOBJ_G:
        case Op::NEWOBJ_PINNED_G:
        case Op::NEWOBJ_ACC_G:
        case Op::NEWARR:
        case Op::NEWARR_G:
        case Op::INITCLOSURE:
        case Op::INITCLOSURE_SRET:
        case Op::LOAD_OBJ:
        case Op::STORE_OBJ:
        case Op::LOAD_ARR:
        case Op::STORE_ARR:
        case Op::LOAD_REC:
        case Op::STORE_REC:
        case Op::LOAD_LONG_DERIVED:
        case Op::STORE_LONG_DERIVED:
        case Op::LOAD_LONG_REC:
        case Op::STORE_LONG_REC:
        case Op::STORE_GENERIC:
        case Op::STORE_GENERIC_1:
        case Op::STORE_GENERIC_4:
        case Op::LEA_GENERIC:
        case Op::INIT_NONE_GENERIC_OPT0:
        case Op::INIT_SOME_GENERIC_OPT0:
        case Op::INIT_SOME_GENERIC_OPT1:
        case Op::LOAD_OBJ_F:
        case Op::STORE_OBJ_F:
        case Op::LOAD_ARR_F:
        case Op::STORE_ARR_F:
        case Op::LOAD_REC_F:
        case Op::STORE_REC_F:
        case Op::LOAD_LONG_DERIVED_F:
        case Op::STORE_LONG_DERIVED_F:
        case Op::LOAD_LONG_REC_F:
        case Op::STORE_LONG_REC_F:
        case Op::SCC32:
        case Op::SCC64:
        case Op::FSCC16:
        case Op::FSCC32:
        case Op::FSCC64:
        case Op::SCCI32I:
        case Op::SCCI64I:
        case Op::TYPE_ARG:
        case Op::CAST:
        case Op::CHECKED_CAST:
        case Op::CALL_CLOSURE:
        case Op::CALL_CLOSURE_SRET:
        case Op::CALL_CLOSURE_GENERIC:
        case Op::VIRTUAL_CALL:
        case Op::GC_POINT:
        case Op::BFXS:
        case Op::BFXZ:
        case Op::NULLCHECK:
        case Op::DIVCHECK:
        case Op::ARRAY_INDEX_CHECK:
        case Op::IOF:
        case Op::NEWBOX:
        case Op::NEWBOX2:
        case Op::OFFSET:
        case Op::READ_STRUCT_FIELD:
        case Op::WRITE_STRUCT_FIELD:
        case Op::THROW:
        case Op::CATCH:
        case Op::LOG:
        case Op::ASSIGN_GENERIC:
        case Op::IOF_GENERIC:
        case Op::ATOMIC_FETCH_ADD_8:
        case Op::ATOMIC_FETCH_ADD_16:
        case Op::ATOMIC_FETCH_ADD_32:
        case Op::ATOMIC_FETCH_ADD_64:
        case Op::ATOMIC_FETCH_SUB_8:
        case Op::ATOMIC_FETCH_SUB_16:
        case Op::ATOMIC_FETCH_SUB_32:
        case Op::ATOMIC_FETCH_SUB_64:
        case Op::ATOMIC_FETCH_AND_8:
        case Op::ATOMIC_FETCH_AND_16:
        case Op::ATOMIC_FETCH_AND_32:
        case Op::ATOMIC_FETCH_AND_64:
        case Op::ATOMIC_FETCH_OR_8:
        case Op::ATOMIC_FETCH_OR_16:
        case Op::ATOMIC_FETCH_OR_32:
        case Op::ATOMIC_FETCH_OR_64:
        case Op::ATOMIC_FETCH_XOR_8:
        case Op::ATOMIC_FETCH_XOR_16:
        case Op::ATOMIC_FETCH_XOR_32:
        case Op::ATOMIC_FETCH_XOR_64:
        case Op::CAS_8:
        case Op::CAS_16:
        case Op::CAS_32:
        case Op::CAS_64:
        case Op::CAS_REF:
        case Op::ATOMIC_SWAP_8:
        case Op::ATOMIC_SWAP_16:
        case Op::ATOMIC_SWAP_32:
        case Op::ATOMIC_SWAP_64:
        case Op::ATOMIC_SWAP_REF:
        case Op::ATOMIC_LOAD:
        case Op::ATOMIC_STORE:
        case Op::CBIN8:
        case Op::CBIN16:
        case Op::CBIN32:
        case Op::CBIN64:
        case Op::CBINI8I:
        case Op::CBINI16I:
        case Op::CBINI32I:
        case Op::CBINI64I:
        case Op::CBINI8W:
        case Op::CBINI16W:
        case Op::CBINI32W:
        case Op::CBINI64W:
        case Op::COPY_DERIVED:
        case Op::COPY_DERIVED_GENERIC:
        case Op::COPY_LOCAL:
        case Op::COPY_TO_LOCAL:
        case Op::COPY_FROM_LOCAL:
        case Op::COPY_LOCAL_GENERIC:
        case Op::COPY_TO_LOCAL_GENERIC:
        case Op::COPY_FROM_LOCAL_GENERIC:
        case Op::INDEX:
        case Op::INDEX_GENERIC:
        case Op::CONST_INDEX_GENERIC:
        case Op::SBIN8:
        case Op::SBIN16:
        case Op::SBIN32:
        case Op::SBIN64:
        case Op::SBINIMM8:
        case Op::SBINIMM16:
        case Op::SBINIMM32:
        case Op::SBINIMM64:
        case Op::SBINIMM8W:
        case Op::SBINIMM16W:
        case Op::SBINIMM32W:
        case Op::SBINIMM64W:
        case Op::TYPESIZE:
        case Op::TYPEALIGN:               return { Operand::Copy };
        case Op::OPCODE_NUM:              break;
    }
    FATAL("Unclassified RT opcode");
}

struct RuntimeOpcodeInfo : InstructionInfo {
    void (*decode)(Decoder::ByteReader&);
};

template <class Encoding> void DecodeAndAdvance(Decoder::ByteReader& reader)
{
    static_cast<void>(Encoding::Decode(reader));
}

#define INLINE_INFO(name, encoding, format)                                                                            \
    RuntimeOpcodeInfo { Classify(RT::Opcode::name), DecodeAndAdvance<RT::encoding> },
inline constexpr std::array<RuntimeOpcodeInfo, RT::Opcode::OPCODE_NUM> OPCODES { { CBC_RT_OPCODES(INLINE_INFO) } };
#undef INLINE_INFO

inline const RuntimeOpcodeInfo& Info(RT::Opcode opcode)
{
    if (opcode >= RT::Opcode::OPCODE_NUM) {
        FATAL("Unknown RT opcode");
    }
    return OPCODES[opcode];
}

} // namespace Cbc::Inlining
