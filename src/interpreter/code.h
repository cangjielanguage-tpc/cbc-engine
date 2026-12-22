#ifndef INTERPRETER_CODE_H
#define INTERPRETER_CODE_H

#include "engine/image/flags.h"
#include "utils/vector.h"
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "asm_export.h"
#include "cbc/offsets_index.h"
#include "engine/engine.h"
#include "engine/terms.h"
#include "utils/misc.h"
#include "utils/ostream.h"

namespace Interpretation {

#ifdef CBC_ENGINE_ENABLE_INLINER
struct DynamicFunctionHandle;
class Ectype;

#endif
struct Code {
    std::size_t const bytecodeSize;
    uint8_t* const bytecode;
    // TODO: add offsets converter
};

struct Resource {
    uint32_t idx;

    bool IsReg() { return idx < Cbc::IReg::COUNT_ISA_ONLY; }

    Cbc::IReg AsReg()
    {
        ASSERT(IsReg());
        return Cbc::IReg(static_cast<Cbc::IReg::Value>(idx));
    }

    uint32_t AsSlotNum()
    {
        ASSERT(!IsReg());
        return idx - Cbc::IReg::COUNT_ISA_ONLY;
    }
};

#ifdef CBC_ENGINE_ENABLE_INLINER
struct StackArgArea {
    int32_t baseOffset = 0; // Bytes from the physical frame bottom.
    Utils::Vector<uint32_t> refSlots;
    Utils::Vector<uint32_t> recSlots;
};

struct GCLevelInfo {
    uint16_t regMask = 0;
    Utils::Vector<std::pair<Resource, Resource>> mutPairs;
};

struct GCPositionalInfo {
    uint32_t rewrittenPos;
    Utils::Vector<GCLevelInfo> levels { GCLevelInfo {} };

    // Registers still live in the physical register table, across all levels.
    uint16_t LiveRegisterMask() const
    {
        uint16_t mask = 0;
        for (const auto& level : levels) {
            mask |= level.regMask;
        }
        return mask;
    }
    Utils::Vector<uint32_t> untypedRefSlots;
    Utils::Vector<StackArgArea> stackArgAreas; // Areas with live REF or REC slots.
    Utils::Vector<uint32_t> inlineRefOffsets; // Byte offsets from the static bottom.
};

struct StackPtrsPositionalInfo {
    uint32_t rewrittenPos;
    Utils::Vector<Utils::Vector<Resource>> resourcesByLevel { Utils::Vector<Resource> {} };

    Utils::Vector<Resource> PhysicalResources() const;

    bool Empty() const
    {
        for (const auto& resources : resourcesByLevel) {
            if (!resources.Empty()) {
                return false;
            }
        }
        return true;
    }
};
#else
struct GCPositionalInfo {
    uint32_t rewrittenPos;
    uint16_t regMask;
    Utils::Vector<uint32_t> untypedRefSlots;
    Utils::Vector<uint32_t> paramRefSlots;
    Utils::Vector<uint32_t> paramRecSlots;
    Utils::Vector<std::pair<Resource, Resource>> mutPairs;
};

struct StackPtrsPositionalInfo {
    uint32_t rewrittenPos;
    Utils::Vector<Resource> resources;
};
#endif

struct GcInfo {
    Utils::Vector<GCPositionalInfo> positionalInfo;
    Utils::Vector<uint32_t> refOffsets;
};

struct StackPtrsInfo {
    Utils::Vector<StackPtrsPositionalInfo> positionalInfo;
};

// List of non-zero registers used for storing non-volatile regs.
struct NonVolatileRegs {
    static constexpr int REG_DATA_SIZE = 4;
    static constexpr int REGS_MAX_NUM  = 16;
    uint64_t value {};

    static_assert(REG_DATA_SIZE * REGS_MAX_NUM == 8 * sizeof(value));

    // Encode register list from given mask.
    explicit NonVolatileRegs(uint16_t mask)
    {
        // [reg_0: u4, reg_1: u4, .., reg_n: u4, zeros]
        uint64_t list   = 0;
        uint64_t reg    = 0;
        uint64_t p      = 1;
        uint64_t offset = 0;
        // Ascending order
        while (reg < REGS_MAX_NUM) {
            if (mask & p) {
                list    = list | (reg << offset);
                offset += REG_DATA_SIZE;
            }
            reg++;
            p <<= 1;
        }
        value = list;
    }

    // Extract one register from register list.
    uint8_t ExtractReg()
    {
        uint64_t result = value & (REGS_MAX_NUM - 1);
        value           = value >> REG_DATA_SIZE;
        return result;
    }

    bool IsEmpty() { return value == 0; }
#ifdef CBC_ENGINE_ENABLE_INLINER

    uint16_t Mask() const
    {
        uint16_t mask = 0;
        for (auto regs = *this; !regs.IsEmpty();) {
            mask |= 1U << regs.ExtractReg();
        }
        return mask;
    }
#endif
};

// Call arguments use register indices, or IReg::COUNT + outgoing stack-slot index.
// Outgoing arguments occupy the first untyped slots of the caller's frame.
struct StaticCallTypeInfoArgs {
    static constexpr uint16_t NONE = UINT16_MAX;

    uint16_t outerTi = NONE;
    uint16_t thisTi  = NONE;
};

struct AbiInfo {
    // Bitmap of all parameters (including sret) that point to stack.
    uint16_t stackPtrParams;
    // Bitmap of all reference parameters.
    uint16_t referenceParams;
    // Bitmap of all parameters which are represented as (base, derived) pairs.
    // N-th bit set => (base: N+1-th param, derived: N-th param)
    uint16_t derivedPairs;

    StaticCallTypeInfoArgs staticCallTypeInfoArgs;

    // Amount of parameters being passed by registers
    uint8_t iregParamCount;
    uint8_t fregParamCount;

    bool isSRet;
    bool hasTailReg;
};

#ifdef CBC_ENGINE_ENABLE_INLINER
struct StackTraceFrame {
    const DynamicFunctionHandle* function;
    std::optional<uint32_t> sourcePos;
};

struct InlineRegisterSave {
    int32_t offset; // Relative to frame.start.
    uint8_t reg;
    bool floating;
};

struct InlineTraceFrame {
    uint32_t begin;
    uint32_t end;
    const DynamicFunctionHandle* function;
    std::optional<size_t> parent;
    std::optional<uint32_t> callerSourcePos;
    std::vector<std::pair<uint32_t, uint32_t>> sourcePositions;
    std::vector<Image::ExceptionRegion> exceptionRegions;
    std::vector<InlineRegisterSave> saves;
};

struct InlineRegisterSaves {
    // Indexed by register number; offsets are from the physical frame top.
    // Zero means that the inline entry does not save that register.
    std::vector<int32_t> iRegSaveOffsets;
    std::vector<int32_t> fRegSaveOffsets;
};

struct InlinePositionalInfo {
    uint32_t rewrittenPos;
    // Innermost inline entry first; physical-frame saves are separate.
    std::vector<InlineRegisterSaves> saves;
};

struct InlineInfo {
    std::vector<InlinePositionalInfo> positionalInfo;
};

struct StackCallSite {
    uint32_t setupBegin;
    uint32_t callPos;
    uint32_t argumentSize;
};

#endif
struct ExecBytecodeInfo {
    Code code;
    NonVolatileRegs savedIRegs;
    NonVolatileRegs savedFRegs;
    uint32_t frameSize;
    uint32_t staticFrameSize;
    uint16_t untypedSlotCount;
    AbiInfo abiInfo;
    GcInfo gcInfo;
    StackPtrsInfo stackPtrsInfo;
    Cbc::InstructionOffsetsIndex offsetsIndex; // TODO: remove, use bcPositionsForExceptions
    std::vector<std::pair<uint32_t, uint32_t>> bcPositionsForExceptions;
#ifdef CBC_ENGINE_ENABLE_INLINER
    std::vector<Image::ExceptionRegion> exceptionRegions;
    std::vector<InlineTraceFrame> inlineTraceFrames;
    InlineInfo inlineInfo;
    uint32_t inlineAreaSize = 0;
    std::vector<StackCallSite> stackCallSites;

    // for profiling
    uint64_t version = 0;
    DynamicFunctionHandle* ownerFuh = nullptr;

    // rtPos is the cursor just after the current instruction.
    std::optional<size_t> FindInlineTraceFrame(uint32_t rtPos) const;
    std::optional<uint32_t> UnwindException(uint32_t cursor, Ectype& ectype, uintptr_t frameStart) const;
    std::vector<StackTraceFrame> GetStackTraceFrames(uint32_t rtPos) const;
#endif

    friend Stream::Output& operator<<(Stream::Output& out, const ExecBytecodeInfo& bc);
};

struct AbiInfoFlags {
    bool isSRet : 1;
    bool isMut : 1;
    bool hasOuterTi : 1;
    Image::MethodAbiKind abiKind;
    int funcVars;
};

AbiInfo BuildAbiInfo(Engine::Session& session, Engine::Term signature, AbiInfoFlags flags);

static_assert(
    offsetof(ExecBytecodeInfo, code) + offsetof(Code, bytecodeSize) == EXEC_BYTECODE_INFO_BYTECODE_SIZE_OFFSET
);
static_assert(offsetof(ExecBytecodeInfo, code) + offsetof(Code, bytecode) == EXEC_BYTECODE_INFO_BYTECODE_OFFSET);
static_assert(offsetof(ExecBytecodeInfo, savedIRegs) == EXEC_BYTECODE_INFO_SAVED_IREGS_OFFSET);
static_assert(offsetof(ExecBytecodeInfo, savedFRegs) == EXEC_BYTECODE_INFO_SAVED_FREGS_OFFSET);
static_assert(offsetof(ExecBytecodeInfo, frameSize) == EXEC_BYTECODE_INFO_FRAME_SIZE_OFFSET);

} // namespace Interpretation

#endif // INTERPRETER_CODE_H
