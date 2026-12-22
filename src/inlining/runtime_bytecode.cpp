#include "runtime_bytecode.h"

#include "cbc/emitter/encoding_rt.h"
#include "cbc/emitter/segment.h"
#include "cbc/frame.h"
#include "engine/decode/decoder.h"
#include "inlining/runtime_opcodes.h"
#include "utils/assertion.h"
#include "utils/math.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <optional>

namespace Cbc {
namespace {

using Inlining::Branch;
using Inlining::Info;
using Inlining::Operand;

int64_t BranchTarget(const Interpretation::Code& code, const RuntimeInstruction& instruction)
{
    const auto branchEnd = static_cast<int64_t>(instruction.offset) + instruction.size;
    if (Info(instruction.opcode).branch == Branch::Signed32) {
        // The displacement is the trailing field in every 32-bit branch encoding.
        int32_t delta;
        std::memcpy(&delta, code.bytecode + branchEnd - sizeof(delta), sizeof(delta));
        return branchEnd + delta;
    }
    Decoder::ByteReader reader(code.bytecode + instruction.offset, code.bytecode, code.bytecode + code.bytecodeSize);
    return branchEnd + MathUtils::SignExtend<int64_t>(RT::B3xi12::Decode(reader).xi12.imm12, 12);
}

// Darwin AArch64 packs small arguments into the same eight-byte slot.
uint32_t StackStoreBytes(Format::StoreAccessKind kind)
{
    using Kind = Format::StoreAccessKind;
    switch (kind) {
        case Kind::ST_8:   return 1;
        case Kind::ST_16:
        case Kind::ST_F16: return 2;
        case Kind::ST_32:
        case Kind::ST_F32: return 4;
        case Kind::ST_REF:
        case Kind::ST_64:
        case Kind::ST_F64: return 8;
        default:           FATAL("Unexpected stack argument store kind");
    }
}

} // namespace

bool EmitRelocatedInstruction(
    Emitter::Segment& output,
    const Interpretation::Code& code,
    const RuntimeInstruction& instruction,
    const FrameRelocation& frame
)
{
    auto* begin = code.bytecode + instruction.offset;
    Decoder::ByteReader reader(begin, code.bytecode, code.bytecode + code.bytecodeSize);
    const auto relocateImm32 = [&](Format::Imm32& operand) {
        const auto offset = frame.FrameOffset(static_cast<int32_t>(operand.imm));
        if (!offset) {
            return false;
        }
        operand.imm = static_cast<uint32_t>(*offset);
        return true;
    };
    const auto& info = Info(instruction.opcode);
    switch (info.operand) {
        case Operand::FrameShort: {
            auto op            = RT::B4xi12rr::Decode(reader);
            const auto shifted = frame.FrameOffset(MathUtils::SignExtend(static_cast<int32_t>(op.xi12.imm12), 12));
            if (!shifted) {
                return false;
            }
            const auto offset = *shifted;
            if (MathUtils::IsNBitsSigned(offset, 12)) {
                op.xi12.imm12 = static_cast<uint16_t>(offset);
                Encode(output, op);
            } else {
                Encode(
                    output,
                    RT::B7xrrri32 {
                        .opc   = info.wide,
                        .xr    = { .imm = op.xi12.imm4, .r = op.rr.x },
                        .rr    = { .x = IReg::IRZ, .y = IReg::IRZ },
                        .imm32 = { .imm = static_cast<uint32_t>(offset) },
                    }
                );
            }
            break;
        }
        case Operand::FrameLong: {
            auto op = RT::B7xrrri32::Decode(reader);
            if (!relocateImm32(op.imm32)) {
                return false;
            }
            Encode(output, op);
            break;
        }
        case Operand::FrameImmediate: {
            auto op            = RT::StoreFrameImm::Decode(reader);
            const auto shifted = frame.FrameOffset(op.offs);
            if (!shifted) {
                return false;
            }
            op.offs = *shifted;
            Encode(output, op);
            break;
        }
        case Operand::FrameCopy: {
            auto op = RT::CopyTypeSlot::Decode(reader);
            if (!relocateImm32(op.dstOffset) || !relocateImm32(op.srcOffset)) {
                return false;
            }
            Encode(output, op);
            break;
        }
        case Operand::FrameCopyGeneric: {
            auto op = RT::CopyTypeSlotGeneric::Decode(reader);
            if (!relocateImm32(op.dstOffset) || !relocateImm32(op.srcOffset)) {
                return false;
            }
            Encode(output, op);
            break;
        }
        case Operand::FrameDestination: {
            auto op = RT::CopyToTypeSlot::Decode(reader);
            if (!relocateImm32(op.dstOffset)) {
                return false;
            }
            Encode(output, op);
            break;
        }
        case Operand::FrameDestinationGeneric: {
            auto op = RT::CopyToTypeSlotGeneric::Decode(reader);
            if (!relocateImm32(op.dstOffset)) {
                return false;
            }
            Encode(output, op);
            break;
        }
        case Operand::FrameSource: {
            auto op = RT::CopyFromTypeSlot::Decode(reader);
            if (!relocateImm32(op.srcOffset)) {
                return false;
            }
            Encode(output, op);
            break;
        }
        case Operand::FrameSourceGeneric: {
            auto op = RT::CopyFromTypeSlotGeneric::Decode(reader);
            if (!relocateImm32(op.srcOffset)) {
                return false;
            }
            Encode(output, op);
            break;
        }
        case Operand::FrameUnbox: {
            auto op = RT::B6xri32::Decode(reader);
            if (!relocateImm32(op.imm32)) {
                return false;
            }
            Encode(output, op);
            break;
        }
        case Operand::FrameString: {
            auto op = RT::B13i64i32::Decode(reader);
            if (!relocateImm32(op.imm32)) {
                return false;
            }
            Encode(output, op);
            break;
        }
        case Operand::StackArgument: {
            auto op = RT::StackParam::Decode(reader);
            if (!frame.RelocateArgument(op.dst, StackStoreBytes(op.stk))) {
                return false;
            }
            Encode(output, op);
            break;
        }
        case Operand::StackArgumentFloat: {
            auto op = RT::StackParamF::Decode(reader);
            if (!frame.RelocateArgument(op.dst, StackStoreBytes(op.stk))) {
                return false;
            }
            Encode(output, op);
            break;
        }
        case Operand::StackArgumentAddress: {
            auto op = RT::LeaStackParam::Decode(reader);
            if (!frame.RelocateArgument(op.offset, 1)) {
                return false;
            }
            Encode(output, op);
            break;
        }
        case Operand::FrameToStack16: {
            auto op = RT::StackParamS16::Decode(reader);
            if (!frame.RelocateArgument(op.dst, StackStoreBytes(op.stk))) {
                return false;
            }
            const auto shifted = frame.FrameOffset(op.src);
            if (!shifted) {
                return false;
            }
            const auto src = *shifted;
            if (MathUtils::IsNBitsSigned(src, 16)) {
                op.src = static_cast<int16_t>(src);
                Encode(output, op);
            } else {
                Encode(output, RT::StackParamS32 { info.wide, src, op.dst, op.stk });
            }
            break;
        }
        case Operand::FrameToStack32: {
            auto op = RT::StackParamS32::Decode(reader);
            if (!frame.RelocateArgument(op.dst, StackStoreBytes(op.stk))) {
                return false;
            }
            const auto shifted = frame.FrameOffset(op.src);
            if (!shifted) {
                return false;
            }
            op.src = *shifted;
            Encode(output, op);
            break;
        }
        case Operand::FrameRange: {
            auto op            = RT::FrameRange::Decode(reader);
            const auto shifted = frame.FrameOffset(op.offset);
            if (!shifted) {
                return false;
            }
            op.offset = *shifted;
            Encode(output, op);
            break;
        }
        case Operand::CallerOnly:
        case Operand::Return:
        case Operand::Copy:
            for (auto* cursor = begin; cursor != begin + instruction.size; ++cursor) {
                output.AddW8(*cursor);
            }
            break;
    }
    return true;
}

std::vector<RuntimeInstruction> DecodeRuntimeBytecode(const Interpretation::Code& code)
{
    std::vector<RuntimeInstruction> instructions;
    auto* const end = code.bytecode + code.bytecodeSize;
    Decoder::ByteReader reader(code.bytecode, code.bytecode, end);
    while (!reader.EndOfMem(end)) {
        const auto begin  = static_cast<uint32_t>(reader.Cursor() - code.bytecode);
        const auto opcode = RT::Opcode(reader.PeekOpcode());
        if (opcode >= RT::Opcode::OPCODE_NUM) {
            instructions.push_back({ opcode, begin, 1 });
            break;
        }
        Info(opcode).decode(reader);
        const auto instructionEnd = static_cast<uint32_t>(reader.Cursor() - code.bytecode);
        instructions.push_back(RuntimeInstruction { opcode, begin, instructionEnd - begin });
    }
    return instructions;
}

bool IsRuntimeBranch(RT::Opcode opcode)
{
    return opcode < RT::Opcode::OPCODE_NUM && Info(opcode).branch != Branch::None;
}

bool FitsBranchDelta(RT::Opcode opcode, int64_t delta)
{
    if (!IsRuntimeBranch(opcode)) {
        return false;
    }
    const auto branch = Info(opcode).branch;
    return MathUtils::IsNBitsSigned(delta, branch == Branch::Signed32 ? 32 : 12);
}

std::optional<std::vector<BranchPatch>> PrepareBranchPatches(
    const Interpretation::Code& code,
    const std::vector<RuntimeInstruction>& instructions,
    const std::vector<RewrittenCodeEdit>& edits
)
{
    std::vector<BranchPatch> patches;
    for (const auto& instruction : instructions) {
        if (!IsRuntimeBranch(instruction.opcode)) {
            continue;
        }

        const auto oldTarget = BranchTarget(code, instruction);
        if (oldTarget < 0 || oldTarget > code.bytecodeSize) {
            return std::nullopt;
        }
        const auto newOffset = RelocateRewrittenPosition(instruction.offset, edits);
        const auto newTarget = RelocateRewrittenPosition(static_cast<uint32_t>(oldTarget), edits);
        if (!newOffset.has_value() || !newTarget.has_value()) {
            return std::nullopt;
        }

        const auto newEnd = static_cast<int64_t>(*newOffset) + instruction.size;
        const auto delta  = static_cast<int64_t>(*newTarget) - newEnd;
        if (!FitsBranchDelta(instruction.opcode, delta)) {
            return std::nullopt;
        }
        patches.push_back(BranchPatch {
            .opcode  = instruction.opcode,
            .offset  = *newOffset,
            .size    = instruction.size,
            .operand = delta,
        });
    }
    return patches;
}

void ApplyBranchPatches(uint8_t* bytecode, uint32_t bytecodeSize, const std::vector<BranchPatch>& patches)
{
    for (const auto& patch : patches) {
        ASSERT(patch.offset < bytecodeSize);
        ASSERT(bytecode[patch.offset] == static_cast<uint8_t>(patch.opcode));
        ASSERT(patch.size <= bytecodeSize - patch.offset);
        switch (Info(patch.opcode).branch) {
            case Branch::Signed12: {
                ASSERT(bytecodeSize - patch.offset >= sizeof(uint8_t) + sizeof(uint16_t));
                uint16_t encoded;
                std::memcpy(&encoded, bytecode + patch.offset + sizeof(uint8_t), sizeof(encoded));
                encoded =
                    static_cast<uint16_t>((encoded & 0xfU) | ((static_cast<uint16_t>(patch.operand) & 0xfffU) << 4U));
                std::memcpy(bytecode + patch.offset + sizeof(uint8_t), &encoded, sizeof(encoded));
                break;
            }
            case Branch::Signed32: {
                ASSERT(patch.size >= sizeof(uint8_t) + sizeof(uint32_t));
                const auto encoded = static_cast<uint32_t>(static_cast<int32_t>(patch.operand));
                std::memcpy(bytecode + patch.offset + patch.size - sizeof(encoded), &encoded, sizeof(encoded));
                break;
            }
            case Branch::None: FATAL("Unsupported runtime branch patch");
        }
    }
}

std::optional<InlineBodyRejection> FindInlineBodyRejection(const std::vector<RuntimeInstruction>& instructions)
{
    if (instructions.empty()) {
        return InlineBodyRejection { InlineBodyIssue::Empty };
    }
    for (const auto& instruction : instructions) {
        if (instruction.opcode >= RT::Opcode::OPCODE_NUM) {
            return InlineBodyRejection { InlineBodyIssue::InvalidOpcode, instruction };
        }
        if (Info(instruction.opcode).operand == Operand::CallerOnly) {
            return InlineBodyRejection { InlineBodyIssue::CallerOnly, instruction };
        }
    }
    const auto& last = instructions.back();
    if (last.opcode == RT::Opcode::GC_POINT && instructions.size() >= 2 &&
        instructions[instructions.size() - 2].opcode == RT::Opcode::THROW) {
        return std::nullopt;
    }
    if (Info(last.opcode).operand != Operand::Return && last.opcode != RT::Opcode::THROW) {
        return InlineBodyRejection { InlineBodyIssue::InvalidTerminator, last };
    }
    return std::nullopt;
}

std::optional<RelocatedInlineBody> RelocateInlineBody(
    const Interpretation::Code& code, const std::vector<RuntimeInstruction>& instructions, const FrameRelocation& frame
)
{
    Emitter::Segment output;
    std::vector<RewrittenCodeEdit> edits;
    std::vector<uint32_t> earlyReturns;
    const bool endsWithReturn   = Info(instructions.back().opcode).operand == Operand::Return;
    const auto instructionCount = instructions.size() - endsWithReturn;
    for (size_t i = 0; i < instructionCount; ++i) {
        const auto& instruction = instructions[i];
        const auto begin        = output.Pos();
        if (Info(instruction.opcode).operand == Operand::Return) {
            earlyReturns.push_back(static_cast<uint32_t>(begin));
            Encode(output, RT::B5i32 { .opc = RT::Opcode::JMP32, .imm32 = { .imm = 0 } });
        } else if (!EmitRelocatedInstruction(output, code, instruction, frame)) {
            return std::nullopt;
        }
        const auto size = static_cast<uint32_t>(output.Pos() - begin);
        if (size != instruction.size) {
            edits.push_back({ instruction.offset, instruction.offset + instruction.size, size });
        }
    }
    if (endsWithReturn) {
        const auto& ret = instructions.back();
        edits.push_back({ ret.offset, ret.offset + ret.size, 0 });
    }
    auto body    = output.Finish();
    auto patches = PrepareBranchPatches(code, instructions, edits);
    if (!patches.has_value()) {
        return std::nullopt;
    }
    for (auto offset : earlyReturns) {
        const auto delta = static_cast<int64_t>(body.Size()) - offset - RT::B5i32::SIZE;
        if (!FitsBranchDelta(RT::Opcode::JMP32, delta)) {
            return std::nullopt;
        }
        patches->push_back(BranchPatch {
            .opcode  = RT::Opcode::JMP32,
            .offset  = offset,
            .size    = RT::B5i32::SIZE,
            .operand = delta,
        });
    }
    ApplyBranchPatches(body.Data(), body.Size(), *patches);
    return RelocatedInlineBody { std::move(body), std::move(edits) };
}

} // namespace Cbc
