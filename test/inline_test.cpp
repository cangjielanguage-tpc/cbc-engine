#include <gtest/gtest.h>

#include "cbc/emitter/emitter.h"
#include "inlining/inline_eligibility.h"
#include "inlining/inline_plan.h"
#include "inlining/runtime_bytecode.h"
#include "inlining/runtime_frame.h"
#include "inlining/runtime_inliner.h"
#include "interpreter/code.h"
#include "interpreter/interpretation_loop.h"
#include "mock/interpreter.h"
#include "interpreter/ectype.h"
#include "runtimesupport/impl/reg_table.h"
#include "testutils.h"
#include "utils/math.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <limits>
#include <vector>

namespace Cbc {
namespace {

std::optional<Interpretation::ExecBytecodeInfo> Rebuild(const InlinePlan& plan, Memory::Heap& heap)
{
    auto rebuilt = RuntimeInliner().Rebuild(plan, heap);
    if (!rebuilt) {
        return std::nullopt;
    }
    return std::move(rebuilt->bytecode);
}

Interpretation::ExecBytecodeInfo MakeFrame(
    uint32_t frameSize, uint32_t staticFrameSize, Interpretation::Code code = {}
)
{
    return Interpretation::ExecBytecodeInfo {
        .code            = code,
        .savedIRegs     = Interpretation::NonVolatileRegs(0),
        .savedFRegs     = Interpretation::NonVolatileRegs(0),
        .frameSize       = frameSize,
        .staticFrameSize = staticFrameSize,
    };
}

TEST(RuntimeFrameExpansion, KeepsFrameWithoutInlineArea)
{
    const auto caller = MakeFrame(32, 16);
    const auto layout = ExpandFrame(caller, 0);

    ASSERT_TRUE(layout.has_value());
    EXPECT_EQ(layout->frameSize, 32U);
    EXPECT_EQ(layout->staticFrameSize, 16U);
    EXPECT_EQ(layout->inlineAreaSize, 0U);
}

TEST(RuntimeFrameExpansion, AlignsInlineAreaAndPreservesOutgoingArea)
{
    const auto caller = MakeFrame(48, 24);
    const auto layout = ExpandFrame(caller, 17);

    ASSERT_TRUE(layout.has_value());
    EXPECT_EQ(layout->inlineAreaSize, 32U);
    EXPECT_EQ(layout->staticFrameSize, 56U);
    EXPECT_EQ(layout->frameSize, 80U);
    EXPECT_EQ(layout->frameSize - layout->staticFrameSize, caller.frameSize - caller.staticFrameSize);
}

TEST(RuntimeFrameExpansion, AlignsCallerSlotShiftForNewSaves)
{
    const auto caller = MakeFrame(64, 40);
    const auto layout = ExpandFrame(caller, 8, 8);

    ASSERT_TRUE(layout.has_value());
    EXPECT_EQ(layout->frameSize, 96U);
    EXPECT_EQ(layout->staticFrameSize, 72U);
    EXPECT_EQ(layout->inlineAreaSize, 16U);
    EXPECT_EQ(layout->callerSlotShift, 16U);
}

TEST(RuntimeFrameExpansion, SavesCalleeRegistersAtTheInlineSiteWithoutPromotion)
{
    const auto caller = MakeFrame(16, 16);
    auto callee = MakeFrame(16, 16);
    callee.savedIRegs = Interpretation::NonVolatileRegs(1U << IReg::IR8);
    callee.savedFRegs = Interpretation::NonVolatileRegs(1U << FReg::FR8);

    const bool previous = promoteCallerSaves;
    promoteCallerSaves = false;
    const auto plan = PlanInlineFrames(caller, {}, { { .expectedCalleeBytecode = &callee } }, RuntimeInliner {});
    promoteCallerSaves = previous;

    ASSERT_TRUE(plan);
    EXPECT_EQ(plan->physicalFrame.layout.callerSlotShift, 0U);
    EXPECT_EQ(plan->physicalFrame.savedIMask, 0U);
    EXPECT_EQ(plan->physicalFrame.savedFMask, 0U);
    ASSERT_EQ(plan->placements.size(), 1U);
    EXPECT_NE(plan->placements[0].iRegSaveOffsets[IReg::IR8], 0);
    EXPECT_NE(plan->placements[0].fRegSaveOffsets[FReg::FR8], 0);
}

TEST(RuntimeFrameExpansion, FrameAndGCAddressesAgreeWithAndWithoutPromotion)
{
    const auto caller = MakeFrame(48, 32);
    auto small = MakeFrame(32, 16);
    auto large = MakeFrame(80, 48);
    small.savedIRegs = Interpretation::NonVolatileRegs(1U << IReg::IR8);
    for (bool promote : { false, true }) {
        const bool previous = promoteCallerSaves;
        promoteCallerSaves = promote;
        const auto plan = PlanInlineFrames(caller, {},
            { { .expectedCalleeBytecode = &small }, { .expectedCalleeBytecode = &large } }, RuntimeInliner {});
        promoteCallerSaves = previous;
        ASSERT_TRUE(plan);
        const auto newSize = plan->physicalFrame.layout.staticFrameSize;
        const auto check = [newSize](const FrameRelocation& frame, uint32_t oldSize) {
            const auto fromTop = frame.FrameOffset(-static_cast<int32_t>(oldSize));
            ASSERT_TRUE(fromTop);
            EXPECT_EQ(static_cast<int64_t>(newSize) + *fromTop, frame.GCOffset(0));
            EXPECT_EQ(frame.GCSlot(0) * sizeof(uint64_t), frame.GCOffset(0));
        };
        check(plan->arguments.caller, caller.staticFrameSize);
        check(plan->placements[0].relocation, small.staticFrameSize);
        check(plan->placements[1].relocation, large.staticFrameSize);
    }
}

TEST(RuntimeFrameExpansion, RejectsOverflowBeforeEmittingFrameAccess)
{
    LimitedHeap<1024> heap;
    Emitter::Emitter emitter;
    emitter.LoadFrame(Format::LoadAccessKind::LD_64, IReg::IR1, INT32_MIN);
    const auto code = emitter.Build(heap);
    const auto instruction = DecodeRuntimeBytecode(code).front();
    Emitter::Segment output;
    EXPECT_FALSE(EmitRelocatedInstruction(output, code, instruction, { .topShiftBytes = 16 }));
    EXPECT_EQ(output.Pos(), 0U);
}

TEST(RuntimeFrameExpansion, RejectsInvalidCallerLayout)
{
    const auto caller = MakeFrame(16, 24);
    EXPECT_FALSE(ExpandFrame(caller, 8).has_value());
}

TEST(RuntimeFrameExpansion, RejectsOverflow)
{
    const auto caller = MakeFrame(std::numeric_limits<uint32_t>::max() - 15U, 0);
    EXPECT_FALSE(ExpandFrame(caller, 1).has_value());
    EXPECT_FALSE(ExpandFrame(MakeFrame(0, 0), std::numeric_limits<uint32_t>::max()).has_value());
}

void WriteI12(std::vector<uint8_t>& bytecode, uint32_t offset, int64_t delta)
{
    uint16_t encoded = static_cast<uint16_t>((static_cast<uint16_t>(delta) & 0xfffU) << 4U);
    std::memcpy(bytecode.data() + offset + sizeof(uint8_t), &encoded, sizeof(encoded));
}

void WriteBranchIsRef(std::vector<uint8_t>& bytecode, uint32_t offset, int64_t delta)
{
    bytecode[offset] = static_cast<uint8_t>(RT::Opcode::BRANCH_IS_REF);
    WriteI12(bytecode, offset, delta);
}

void WriteBcc(std::vector<uint8_t>& bytecode, uint32_t offset, int32_t delta)
{
    bytecode[offset] = static_cast<uint8_t>(RT::Opcode::BCC32);
    std::memcpy(bytecode.data() + offset + RT::B7xrrri32::SIZE - sizeof(delta), &delta, sizeof(delta));
}

void WriteJmp(std::vector<uint8_t>& bytecode, uint32_t offset, int64_t delta)
{
    bytecode[offset]   = static_cast<uint8_t>(RT::Opcode::JMP32);
    const auto encoded = static_cast<uint32_t>(static_cast<int32_t>(delta));
    std::memcpy(bytecode.data() + offset + sizeof(uint8_t), &encoded, sizeof(encoded));
}

std::vector<uint8_t> MakeBcc(uint32_t branchOffset, int64_t delta)
{
    const auto target = static_cast<int64_t>(branchOffset) + RT::B7xrrri32::SIZE + delta;
    const auto end    = std::max<int64_t>(branchOffset + RT::B7xrrri32::SIZE, target + 1);
    EXPECT_GT(end, 0);

    std::vector<uint8_t> bytecode(static_cast<size_t>(end), static_cast<uint8_t>(RT::Opcode::NOP));
    WriteBcc(bytecode, branchOffset, delta);
    return bytecode;
}

std::vector<uint8_t> Rewrite(const std::vector<uint8_t>& bytecode, const std::vector<RewrittenCodeEdit>& edits)
{
    std::vector<uint8_t> rewritten;
    uint32_t cursor = 0;
    for (const auto& edit : edits) {
        rewritten.insert(rewritten.end(), bytecode.begin() + cursor, bytecode.begin() + edit.oldBegin);
        rewritten.insert(rewritten.end(), edit.newSize, static_cast<uint8_t>(RT::Opcode::NOP));
        cursor = edit.oldEnd;
    }
    rewritten.insert(rewritten.end(), bytecode.begin() + cursor, bytecode.end());
    return rewritten;
}

std::optional<std::vector<BranchPatch>> Prepare(
    std::vector<uint8_t>& bytecode, const std::vector<RewrittenCodeEdit>& edits
)
{
    Interpretation::Code code { .bytecodeSize = bytecode.size(), .bytecode = bytecode.data() };
    return PrepareBranchPatches(code, DecodeRuntimeBytecode(code), edits);
}

uint16_t ReadXi12(const std::vector<uint8_t>& bytecode, uint32_t offset)
{
    uint16_t encoded;
    std::memcpy(&encoded, bytecode.data() + offset + sizeof(uint8_t), sizeof(encoded));
    return encoded >> 4U;
}

int64_t ReadI12(const std::vector<uint8_t>& bytecode, uint32_t offset)
{
    return static_cast<int64_t>(MathUtils::SignExtend<uint64_t>(ReadXi12(bytecode, offset), 12));
}

int64_t ReadI32(const std::vector<uint8_t>& bytecode, uint32_t offset)
{
    uint32_t encoded;
    std::memcpy(&encoded, bytecode.data() + offset + sizeof(uint8_t), sizeof(encoded));
    return static_cast<int64_t>(static_cast<int32_t>(encoded));
}

TEST(RuntimeInlining, KeepsCallerOnlyInstructionsOutOfInlineBodies)
{
    using Op = RT::Opcode;
    uint8_t bytes[] = { Op::HALT, Op::RET };
    Interpretation::Code code { .bytecodeSize = sizeof(bytes), .bytecode = bytes };
    const auto instructions = DecodeRuntimeBytecode(code);
    ASSERT_EQ(instructions.size(), 2U);
    EXPECT_TRUE(FindInlineBodyRejection(instructions));
    EXPECT_FALSE(RelocateInlineBody(code, instructions, { .topShiftBytes = 16 }));

    Emitter::Segment caller;
    for (const auto& instruction : instructions) {
        ASSERT_TRUE(EmitRelocatedInstruction(caller, code, instruction, { .topShiftBytes = 16 }));
    }
    const auto result = caller.Finish();
    ASSERT_EQ(result.Size(), sizeof(bytes));
    EXPECT_EQ(std::memcmp(result.Data(), bytes, sizeof(bytes)), 0);
}

TEST(RuntimeInlining, ReportsSpecificInlineBodyRejections)
{
    using Op = RT::Opcode;
    const auto empty = FindInlineBodyRejection({});
    ASSERT_TRUE(empty);
    EXPECT_EQ(empty->issue, InlineBodyIssue::Empty);

    const auto callerOnly = FindInlineBodyRejection({ { Op::HALT, 0, 1 }, { Op::RET, 1, 1 } });
    ASSERT_TRUE(callerOnly);
    EXPECT_EQ(callerOnly->issue, InlineBodyIssue::CallerOnly);

    const auto terminator = FindInlineBodyRejection({ { Op::GC_POINT, 7, 1 } });
    ASSERT_TRUE(terminator);
    EXPECT_EQ(terminator->issue, InlineBodyIssue::InvalidTerminator);
    EXPECT_EQ(terminator->instruction.offset, 7U);

    uint8_t bytes[] = { Op::RET, Op::OPCODE_NUM };
    Interpretation::Code code { .bytecodeSize = sizeof(bytes), .bytecode = bytes };
    const auto decoded = DecodeRuntimeBytecode(code);
    ASSERT_EQ(decoded.size(), 2U);
    const auto invalid = FindInlineBodyRejection(decoded);
    ASSERT_TRUE(invalid);
    EXPECT_EQ(invalid->issue, InlineBodyIssue::InvalidOpcode);
    EXPECT_EQ(invalid->instruction.offset, 1U);
}

TEST(RuntimeInlining, AcceptsUnreachableSafepointAfterThrow)
{
    LimitedHeap<1024> heap;
    Emitter::Emitter emitter;
    emitter.Throw(IReg::IR1);
    emitter.GcPoint();
    const auto code = emitter.Build(heap);
    const auto instructions = DecodeRuntimeBytecode(code);
    ASSERT_EQ(instructions.size(), 2U);
    EXPECT_FALSE(FindInlineBodyRejection(instructions));
}

TEST(RuntimeBranchRelocation, ShortDeltaLimits)
{
    EXPECT_TRUE(FitsBranchDelta(RT::Opcode::BRANCH_IS_REF, 2047));
    EXPECT_FALSE(FitsBranchDelta(RT::Opcode::BRANCH_IS_REF, 2048));
    EXPECT_TRUE(FitsBranchDelta(RT::Opcode::BRANCH_IS_REF, -2048));
    EXPECT_FALSE(FitsBranchDelta(RT::Opcode::BRANCH_IS_REF, -2049));
}

TEST(RuntimeBranchRelocation, JmpDeltaLimits)
{
    EXPECT_TRUE(FitsBranchDelta(RT::Opcode::JMP32, std::numeric_limits<int32_t>::max()));
    EXPECT_FALSE(FitsBranchDelta(RT::Opcode::JMP32, static_cast<int64_t>(std::numeric_limits<int32_t>::max()) + 1));
    EXPECT_TRUE(FitsBranchDelta(RT::Opcode::JMP32, std::numeric_limits<int32_t>::min()));
    EXPECT_FALSE(FitsBranchDelta(RT::Opcode::JMP32, static_cast<int64_t>(std::numeric_limits<int32_t>::min()) - 1));
}

TEST(RuntimeBranchRelocation, ForwardBranchAtLimit)
{
    std::vector<uint8_t> bytecode(2043, static_cast<uint8_t>(RT::Opcode::NOP));
    WriteBranchIsRef(bytecode, 0, 2039);
    auto patches  = Prepare(bytecode, { RewrittenCodeEdit { .oldBegin = 100, .oldEnd = 103, .newSize = 11 } });

    ASSERT_TRUE(patches.has_value());
    ASSERT_EQ(patches->size(), 1U);
    EXPECT_EQ(patches->front().offset, 0U);
    EXPECT_EQ(patches->front().operand, 2047);

    ApplyBranchPatches(bytecode.data(), static_cast<uint32_t>(bytecode.size()), *patches);
    EXPECT_EQ(ReadI12(bytecode, 0), 2047);
}

TEST(RuntimeBranchRelocation, ForwardBranchKeepsItsEncodingPast2047)
{
    auto bytecode = MakeBcc(0, 2039);
    const std::vector<RewrittenCodeEdit> edits { { .oldBegin = 100, .oldEnd = 103, .newSize = 12 } };
    const auto patches = Prepare(bytecode, edits);

    ASSERT_TRUE(patches.has_value());
    auto rewritten = Rewrite(bytecode, edits);
    ApplyBranchPatches(rewritten.data(), static_cast<uint32_t>(rewritten.size()), *patches);
    EXPECT_EQ(rewritten[0], static_cast<uint8_t>(RT::Opcode::BCC32));
    EXPECT_EQ(ReadI32(rewritten, 2), 2048);
}

TEST(RuntimeBranchRelocation, BackwardBranchAtLimit)
{
    std::vector<uint8_t> bytecode(2040, static_cast<uint8_t>(RT::Opcode::NOP));
    WriteBranchIsRef(bytecode, 2037, -2040);
    auto patches  = Prepare(bytecode, { RewrittenCodeEdit { .oldBegin = 100, .oldEnd = 103, .newSize = 11 } });

    ASSERT_TRUE(patches.has_value());
    ASSERT_EQ(patches->size(), 1U);
    EXPECT_EQ(patches->front().offset, 2045U);
    EXPECT_EQ(patches->front().operand, -2048);
}

TEST(RuntimeBranchRelocation, BackwardBranchKeepsItsEncodingPastMinus2048)
{
    auto bytecode = MakeBcc(2033, -2040);
    const std::vector<RewrittenCodeEdit> edits { { .oldBegin = 100, .oldEnd = 103, .newSize = 12 } };
    const auto patches = Prepare(bytecode, edits);

    ASSERT_TRUE(patches.has_value());
    auto rewritten = Rewrite(bytecode, edits);
    ApplyBranchPatches(rewritten.data(), static_cast<uint32_t>(rewritten.size()), *patches);
    EXPECT_EQ(rewritten[2042], static_cast<uint8_t>(RT::Opcode::BCC32));
    EXPECT_EQ(ReadI32(rewritten, 2044), -2049);
}

TEST(RuntimeBranchRelocation, RejectsShortBranchOverflow)
{
    std::vector<uint8_t> bytecode(2043, static_cast<uint8_t>(RT::Opcode::NOP));
    WriteBranchIsRef(bytecode, 0, 2039);
    const std::vector<RewrittenCodeEdit> edits { { .oldBegin = 100, .oldEnd = 103, .newSize = 12 } };
    EXPECT_FALSE(Prepare(bytecode, edits).has_value());
}

TEST(RuntimeBranchRelocation, EditBeforeBranchKeepsDelta)
{
    auto bytecode = MakeBcc(100, 20);
    auto patches  = Prepare(bytecode, { RewrittenCodeEdit { .oldBegin = 10, .oldEnd = 13, .newSize = 11 } });

    ASSERT_TRUE(patches.has_value());
    ASSERT_EQ(patches->size(), 1U);
    EXPECT_EQ(patches->front().offset, 108U);
    EXPECT_EQ(patches->front().operand, 20);
}

TEST(RuntimeBranchRelocation, EditAfterTargetKeepsDelta)
{
    auto bytecode = MakeBcc(0, 20);
    bytecode.resize(40, static_cast<uint8_t>(RT::Opcode::NOP));
    auto patches = Prepare(bytecode, { RewrittenCodeEdit { .oldBegin = 30, .oldEnd = 33, .newSize = 11 } });

    ASSERT_TRUE(patches.has_value());
    ASSERT_EQ(patches->size(), 1U);
    EXPECT_EQ(patches->front().offset, 0U);
    EXPECT_EQ(patches->front().operand, 20);
}

TEST(RuntimeBranchRelocation, MultipleEditsAccumulate)
{
    std::vector<uint8_t> bytecode(60, static_cast<uint8_t>(RT::Opcode::NOP));
    WriteBcc(bytecode, 0, 46);
    const std::vector<RewrittenCodeEdit> edits {
        RewrittenCodeEdit { .oldBegin = 10, .oldEnd = 13, .newSize = 7 },
        RewrittenCodeEdit { .oldBegin = 30, .oldEnd = 33, .newSize = 10 },
    };
    auto patches = Prepare(bytecode, edits);

    ASSERT_TRUE(patches.has_value());
    ASSERT_EQ(patches->size(), 1U);
    EXPECT_EQ(patches->front().operand, 57);
}

TEST(RuntimeBranchRelocation, TargetAtEditBeginningEntersInsertedBody)
{
    std::vector<uint8_t> bytecode(20, static_cast<uint8_t>(RT::Opcode::NOP));
    WriteBcc(bytecode, 0, 3);
    auto patches = Prepare(bytecode, { RewrittenCodeEdit { .oldBegin = 10, .oldEnd = 13, .newSize = 7 } });

    ASSERT_TRUE(patches.has_value());
    ASSERT_EQ(patches->size(), 1U);
    EXPECT_EQ(patches->front().operand, 3);
}

TEST(RuntimeBranchRelocation, TargetAfterEditSkipsInsertedBody)
{
    std::vector<uint8_t> bytecode(20, static_cast<uint8_t>(RT::Opcode::NOP));
    WriteBcc(bytecode, 0, 6);
    auto patches = Prepare(bytecode, { RewrittenCodeEdit { .oldBegin = 10, .oldEnd = 13, .newSize = 7 } });

    ASSERT_TRUE(patches.has_value());
    ASSERT_EQ(patches->size(), 1U);
    EXPECT_EQ(patches->front().operand, 10);
}

TEST(RuntimeBranchRelocation, LoopEdgesAreRelocated)
{
    std::vector<uint8_t> bytecode(25, static_cast<uint8_t>(RT::Opcode::NOP));
    WriteBcc(bytecode, 0, 17);
    WriteJmp(bytecode, 16, -21);
    const std::vector<RewrittenCodeEdit> edits {
        RewrittenCodeEdit { .oldBegin = 8, .oldEnd = 11, .newSize = 9 },
    };

    auto patches = Prepare(bytecode, edits);
    ASSERT_TRUE(patches.has_value());
    ASSERT_EQ(patches->size(), 2U);
    EXPECT_EQ((*patches)[0].offset, 0U);
    EXPECT_EQ((*patches)[0].operand, 23);
    EXPECT_EQ((*patches)[1].offset, 22U);
    EXPECT_EQ((*patches)[1].operand, -27);

    auto rewritten = Rewrite(bytecode, edits);
    ApplyBranchPatches(rewritten.data(), static_cast<uint32_t>(rewritten.size()), *patches);
    EXPECT_EQ(ReadI32(rewritten, 2), 23);
    EXPECT_EQ(ReadI32(rewritten, 22), -27);
}

TEST(RuntimeInlining, WidensCallerSlotAccessAndRelocatesBranchesWhenMergingRegisterSaves)
{
    LimitedHeap<1024> heap;
    Interpretation::DynamicFunctionHandle callerFuh(nullptr, { 0 }, nullptr);
    Interpretation::DynamicFunctionHandle calleeFuh(nullptr, { 0 }, nullptr);

    Emitter::Emitter calleeEmitter;
    const auto calleeExit = calleeEmitter.NewLabel();
    calleeEmitter.Mov(IReg::IR8, IReg::IR1);
    calleeEmitter.Mov(FReg::FR8, FReg::FR0);
    calleeEmitter.Mov(IReg::IR9, IReg::IR1);
    calleeEmitter.Mov(FReg::FR9, FReg::FR0);
    calleeEmitter.MovImm(Format::Width::W64, IReg::IR1, 7);
    calleeEmitter.Jmp(calleeExit);
    calleeEmitter.MovImm(Format::Width::W64, IReg::IR1, 0);
    calleeEmitter.Bind(calleeExit);
    calleeEmitter.Ret();
    Interpretation::ExecBytecodeInfo callee {
        .code            = calleeEmitter.Build(heap),
        .savedIRegs      = Interpretation::NonVolatileRegs((1U << IReg::IR8) | (1U << IReg::IR9)),
        .savedFRegs      = Interpretation::NonVolatileRegs((1U << FReg::FR8) | (1U << FReg::FR9)),
        .frameSize       = 32,
        .staticFrameSize = 32,
        .ownerFuh        = &calleeFuh,
    };
    calleeFuh.bytecode.store(&callee);

    // The caller's static area puts the register saves past the short frame-offset range.
    Emitter::Emitter callerEmitter;
    const auto call         = callerEmitter.NewLabel();
    const auto continuation = callerEmitter.NewLabel();
    const auto statePoint   = callerEmitter.NewLabel();
    callerEmitter.MovImm(Format::Width::W64, IReg::IR8, 5);
    callerEmitter.FMovI64(FReg::FR8, 3.0);
    callerEmitter.BccImm(Format::CC::EQ, Format::Width::W64, IReg::IR1, 0, continuation);
    callerEmitter.StoreFrame(Format::StoreAccessKind::ST_64, IReg::IR8, -2048);
    callerEmitter.Bind(call);
    callerEmitter.DirectCall2i(reinterpret_cast<uintptr_t>(&calleeFuh));
    callerEmitter.Bind(continuation);
    callerEmitter.GcPoint();
    callerEmitter.Bind(statePoint);
    callerEmitter.Add(Format::Width::W64, IReg::IR1, IReg::IR1, IReg::IR8);
    callerEmitter.Mov(FReg::FR0, FReg::FR8);
    callerEmitter.Ret();
    const auto callOffset   = static_cast<uint32_t>(callerEmitter.LabelPosition(call));
    const auto returnOffset = static_cast<uint32_t>(callerEmitter.LabelPosition(statePoint));
    const auto offsets = InstructionOffsetsIndex::Create(
        callerEmitter, { { 0, call }, { 1, continuation }, { 2, statePoint } }
    );
    const auto slotResource = Interpretation::Resource { .idx = IReg::COUNT_ISA_ONLY };
    const auto regResource  = Interpretation::Resource { .idx = IReg::IR8 };
    Interpretation::ExecBytecodeInfo caller {
        .code            = callerEmitter.Build(heap),
        .savedIRegs      = Interpretation::NonVolatileRegs(1U << IReg::IR8),
        .savedFRegs      = Interpretation::NonVolatileRegs(1U << FReg::FR8),
        .frameSize       = 2064,
        .staticFrameSize = 2048,
        .untypedSlotCount = 1,
        .gcInfo = {
            .positionalInfo = { Interpretation::GCPositionalInfo {
                .rewrittenPos = returnOffset,
                .levels = { { .mutPairs = { { regResource, slotResource } } } },
                .untypedRefSlots = { 0 },
                .stackArgAreas = { { .refSlots = { 1 } } },
            } },
            .refOffsets = { 8 },
        },
        .stackPtrsInfo = { .positionalInfo = { Interpretation::StackPtrsPositionalInfo {
            .rewrittenPos = returnOffset,
            .resourcesByLevel = { { slotResource, regResource } },
        } } },
        .offsetsIndex = offsets,
        .ownerFuh = &callerFuh,
    };
    callerFuh.bytecode.store(&caller);

    const InlinePlan plan {
        .callerFuh        = &callerFuh,
        .expectedBytecode = &caller,
        .callSites        = { InlineCallSite {
                   .calleeFuh              = &calleeFuh,
                   .expectedCalleeBytecode = &callee,
                   .cbcCallSiteOffset      = 0,
                   .runtimeCallSiteOffset  = callOffset,
        } },
    };
    auto rewritten = Rebuild(plan, heap);
    ASSERT_TRUE(rewritten.has_value());
    EXPECT_EQ(rewritten->frameSize, 2112U);
    EXPECT_EQ(rewritten->staticFrameSize, 2096U);
    EXPECT_EQ(rewritten->savedIRegs.value, callee.savedIRegs.value);
    EXPECT_EQ(rewritten->savedFRegs.value, callee.savedFRegs.value);
    const auto& gc = rewritten->gcInfo.positionalInfo[0];
    EXPECT_EQ(rewritten->offsetsIndex.FindMappedOffset(InstructionType::CBC, 2), gc.rewrittenPos);
    EXPECT_EQ(gc.untypedRefSlots[0], 4U);
    ASSERT_EQ(gc.stackArgAreas.Size(), 1U);
    EXPECT_EQ(gc.stackArgAreas[0].refSlots[0], 1U);
    ASSERT_EQ(gc.levels[0].mutPairs.Size(), 1U);
    EXPECT_EQ(gc.levels[0].mutPairs[0].first.idx, regResource.idx);
    EXPECT_EQ(gc.levels[0].mutPairs[0].second.idx, slotResource.idx + 4);
    EXPECT_EQ(rewritten->gcInfo.refOffsets[0], 40U);
    EXPECT_EQ(rewritten->stackPtrsInfo.positionalInfo[0].resourcesByLevel[0][0].idx, slotResource.idx + 4);
    EXPECT_EQ(rewritten->stackPtrsInfo.positionalInfo[0].resourcesByLevel[0][1].idx, regResource.idx);

    const auto code = rewritten->code;
    const auto instructions = DecodeRuntimeBytecode(code);
    for (auto opcode : { RT::Opcode::STORE_LONG_FRAME, RT::Opcode::STORE_LONG_FRAME_F,
                         RT::Opcode::LOAD_LONG_FRAME, RT::Opcode::LOAD_LONG_FRAME_F }) {
        EXPECT_EQ(std::count_if(instructions.begin(), instructions.end(), [opcode](const auto& instruction) {
            return instruction.opcode == opcode;
        }), opcode == RT::Opcode::STORE_LONG_FRAME ? 2 : 1);
    }
    const auto branch = std::find_if(instructions.begin(), instructions.end(), [](const auto& instruction) {
        return instruction.opcode == RT::Opcode::BCCI64I;
    });
    ASSERT_NE(branch, instructions.end());
    Decoder::ByteReader branchReader(code.bytecode + branch->offset, code.bytecode, code.bytecode + code.bytecodeSize);
    const auto delta = static_cast<int32_t>(RT::B8xi12ri32::Decode(branchReader).imm32.imm);
    EXPECT_EQ(branch->offset + branch->size + delta, rewritten->offsetsIndex.FindMappedOffset(InstructionType::CBC, 1));
    Decoder::ByteReader reader(code.bytecode, code.bytecode, code.bytecode + code.bytecodeSize);
    std::vector<uint64_t> slots(rewritten->frameSize / sizeof(uint64_t));
    auto* const top = slots.data() + slots.size();
    Interpretation::Ectype ectype {};
    ectype.Put(IReg::IR1, Interpretation::Value::Primitive { .u64 = 2 });
    ectype.Put(FReg::FR0, Interpretation::Value::Primitive { .f64 = 8.0 });
    const auto thunk = Interpretation::InterpretationLoop(
        &ectype,
        { reinterpret_cast<uintptr_t>(top) },
        RTSupport::ThreadHandle(nullptr),
        reader,
        reinterpret_cast<uintptr_t>(slots.data()),
        &callerFuh.base
    );
    EXPECT_EQ(thunk.op, Interpretation::ThunkOp::None);
    EXPECT_EQ(ectype.GetPrimitive(IReg::IR1).u64, 12U);
    EXPECT_EQ(ectype.GetPrimitive(FReg::FR0).f64, 3.0);
    EXPECT_EQ(ectype.GetPrimitive(IReg::IR9).u64, 2U);
    EXPECT_EQ(ectype.GetPrimitive(FReg::FR9).f64, 8.0);
    EXPECT_EQ(*(top - 2064 / sizeof(uint64_t)), 5U);
}

TEST(RuntimeInlining, WidensStackParameterSourceAndRebasesDestination)
{
    LimitedHeap<256> heap;
    Emitter::Emitter emitter;
    emitter.StackParamS16(-32768, 24);
    emitter.Ret();

    const auto code = emitter.Build(heap);
    const auto instructions = DecodeRuntimeBytecode(code);
    ASSERT_EQ(instructions.front().opcode, RT::Opcode::STK_PARAM_S16);
    Emitter::Segment output;
    ASSERT_TRUE(EmitRelocatedInstruction(output, code, instructions.front(),
        { .topShiftBytes = 16, .inlineArgumentShiftBytes = 32, .scratchSize = 16, .sourceSize = 32 }));

    auto bytes = output.Finish();
    Decoder::ByteReader reader(bytes.Data(), bytes.Data(), bytes.Data() + bytes.Size());
    ASSERT_EQ(reader.PeekOpcode(), static_cast<uint8_t>(RT::Opcode::STK_PARAM_S32));
    const auto copy = RT::StackParamS32::Decode(reader);
    EXPECT_EQ(copy.src, -32784);
    EXPECT_EQ(copy.dst, 56);
}

TEST(RuntimeInlining, MergesGCPointRootsAndMovesSharedRegisterRootToSpill)
{
    LimitedHeap<1024> heap;
    Interpretation::DynamicFunctionHandle callerFuh(nullptr, { 0 }, nullptr);
    Interpretation::DynamicFunctionHandle calleeFuh(nullptr, { 0 }, nullptr);
    Interpretation::DynamicFunctionHandle otherCalleeFuh(nullptr, { 0 }, nullptr);
    const auto savedRegs = Interpretation::NonVolatileRegs(1U << IReg::IR8);

    Emitter::Emitter calleeEmitter;
    calleeEmitter.GcPoint();
    calleeEmitter.Ret();
    const Interpretation::Resource callerReg { IReg::IR8 };
    const Interpretation::Resource callerSlot { IReg::COUNT_ISA_ONLY };
    Interpretation::ExecBytecodeInfo callee {
        .code = calleeEmitter.Build(heap),
        .savedIRegs = savedRegs,
        .savedFRegs = Interpretation::NonVolatileRegs(0),
        .frameSize = 32,
        .staticFrameSize = 24,
        .untypedSlotCount = 1,
        .gcInfo = {
            .positionalInfo = { Interpretation::GCPositionalInfo {
                .rewrittenPos = 1,
                .levels = { { .regMask = 1U << IReg::IR8 } },
                .untypedRefSlots = { 0 },
            } },
            .refOffsets = { 8 },
        },
        .ownerFuh = &calleeFuh,
    };
    calleeFuh.bytecode.store(&callee);
    auto otherCallee = callee;
    otherCallee.ownerFuh = &otherCalleeFuh;
    otherCallee.gcInfo.refOffsets.Clear();
    otherCalleeFuh.bytecode.store(&otherCallee);

    Emitter::Emitter callerEmitter;
    const auto call = callerEmitter.NewLabel();
    const auto otherCall = callerEmitter.NewLabel();
    callerEmitter.Bind(call);
    callerEmitter.DirectCall2i(reinterpret_cast<uintptr_t>(&calleeFuh));
    callerEmitter.Bind(otherCall);
    callerEmitter.DirectCall2i(reinterpret_cast<uintptr_t>(&otherCalleeFuh));
    callerEmitter.Ret();
    const auto otherCallOffset = static_cast<uint32_t>(callerEmitter.LabelPosition(otherCall));
    Interpretation::GCPositionalInfo callerMap {
        .rewrittenPos = DIRECT_CALL_2I_SIZE,
        .levels = { { .regMask = 1U << IReg::IR8, .mutPairs = { { callerReg, callerSlot } } } },
        .untypedRefSlots = { 0 },
    };
    auto otherCallerMap = callerMap;
    otherCallerMap.rewrittenPos += otherCallOffset;
    Interpretation::ExecBytecodeInfo caller {
        .code = callerEmitter.Build(heap),
        .savedIRegs = savedRegs,
        .savedFRegs = Interpretation::NonVolatileRegs(0),
        .frameSize = 16,
        .staticFrameSize = 16,
        .untypedSlotCount = 1,
        .gcInfo = { .positionalInfo = { callerMap, otherCallerMap } },
        .offsetsIndex = InstructionOffsetsIndex::Create(callerEmitter, { { 0, call }, { 1, otherCall } }),
        .ownerFuh = &callerFuh,
    };
    callerFuh.bytecode.store(&caller);
    const InlinePlan plan {
        .callerFuh = &callerFuh,
        .expectedBytecode = &caller,
        .callSites = {
            InlineCallSite { .calleeFuh = &calleeFuh, .expectedCalleeBytecode = &callee },
            InlineCallSite {
                .calleeFuh = &otherCalleeFuh,
                .expectedCalleeBytecode = &otherCallee,
                .cbcCallSiteOffset = 1,
                .runtimeCallSiteOffset = otherCallOffset,
            },
        },
    };

    const auto rewritten = Rebuild(plan, heap);
    ASSERT_TRUE(rewritten.has_value());
    EXPECT_EQ(rewritten->staticFrameSize, 48U);
    EXPECT_EQ(rewritten->inlineAreaSize, 32U);
    ASSERT_EQ(rewritten->gcInfo.positionalInfo.Size(), 2U);
    const auto& map = rewritten->gcInfo.positionalInfo[0];
    const auto instructions = DecodeRuntimeBytecode(rewritten->code);
    const auto gcPoint = std::find_if(instructions.begin(), instructions.end(), [](const auto& instruction) {
        return instruction.opcode == RT::Opcode::GC_POINT;
    });
    ASSERT_NE(gcPoint, instructions.end());
    EXPECT_EQ(map.rewrittenPos, gcPoint->offset + gcPoint->size);
    ASSERT_EQ(map.levels.Size(), 2U);
    EXPECT_EQ(map.levels[0].regMask, 1U << IReg::IR8);
    EXPECT_EQ(map.levels[1].regMask, 1U << IReg::IR8);
    EXPECT_EQ(std::vector<uint32_t>(map.untypedRefSlots.begin(), map.untypedRefSlots.end()),
              (std::vector<uint32_t> { 1, 4 }));
    const auto& point = rewritten->inlineInfo.positionalInfo[0];
    EXPECT_EQ(point.rewrittenPos, map.rewrittenPos);
    ASSERT_EQ(point.saves.size(), 1U);
    ASSERT_GT(point.saves[0].iRegSaveOffsets.size(), IReg::IR8);
    EXPECT_EQ(point.saves[0].iRegSaveOffsets[IReg::IR8],
              static_cast<int32_t>(3 * STACK_SLOT_SIZE) - static_cast<int32_t>(rewritten->staticFrameSize));
    EXPECT_TRUE(rewritten->gcInfo.refOffsets.Empty());
    EXPECT_EQ(std::vector<uint32_t>(map.inlineRefOffsets.begin(), map.inlineRefOffsets.end()),
              (std::vector<uint32_t> { 16 }));
    EXPECT_TRUE(rewritten->gcInfo.positionalInfo[1].inlineRefOffsets.Empty());
    EXPECT_EQ(std::count_if(instructions.begin(), instructions.end(), [](const auto& instruction) {
        return instruction.opcode == RT::Opcode::ZERO_FRAME;
    }), 2);
    ASSERT_EQ(map.levels[0].mutPairs.Size(), 1U);
    EXPECT_TRUE(map.levels[1].mutPairs.Empty());
    EXPECT_EQ(map.levels[0].mutPairs[0].first.idx, IReg::IR8);
    EXPECT_EQ(map.levels[0].mutPairs[0].second.idx, IReg::COUNT_ISA_ONLY + 4);

    auto firstPlan = plan;
    firstPlan.callSites.resize(1);
    RuntimeInliner inliner;
    auto firstBuild = inliner.Rebuild(firstPlan, heap);
    ASSERT_TRUE(firstBuild);
    auto& first = firstBuild->bytecode;
    first.version = 1;
    inliner.PublishContext(first, std::move(firstBuild->context));
    const auto remaining = DecodeRuntimeBytecode(first.code);
    const auto remainingCall = std::find_if(remaining.begin(), remaining.end(), [](const auto& instruction) {
        return instruction.opcode == RT::Opcode::DIRECT_CALL_2I;
    });
    ASSERT_NE(remainingCall, remaining.end());
    callerFuh.bytecode.store(&first);
    Interpretation::ExecBytecodeInfo* pinnedSlots[1 + PINNED_BYTECODE_SLOT_OFFSET / sizeof(void*)] { &first };
    auto* fp = &pinnedSlots[PINNED_BYTECODE_SLOT_OFFSET / sizeof(void*)];
    // Suspend v1 at its remaining real call, then publish v2 while the reader is parked.
    std::vector<uintptr_t> slots(first.frameSize / sizeof(uintptr_t));
    Interpretation::Ectype regs {};
    Decoder::ByteReader reader(first.code.bytecode, first.code.bytecode, first.code.bytecode + first.code.bytecodeSize);
    const auto resume = [&] {
        auto* pinned = Interpretation::GetPinnedBytecode(fp);
        return Interpretation::InterpretationLoop(&regs,
            { reinterpret_cast<uintptr_t>(slots.data()) + pinned->frameSize }, RTSupport::ThreadHandle(nullptr),
            reader, reinterpret_cast<uintptr_t>(slots.data()), &callerFuh.base);
    };
    ASSERT_EQ(resume().op, Interpretation::ThunkOp::I2ICall);
    const auto parkedPos = reader.Cursor() - first.code.bytecode;
    auto secondSite = plan.callSites[1];
    secondSite.runtimeCallSiteOffset = remainingCall->offset;
    auto secondBuild = inliner.Rebuild(
        InlinePlan {
            .callerFuh = &callerFuh, .expectedBytecode = &first, .expectedVersion = 1, .callSites = { secondSite }
        },
        heap
    );
    ASSERT_TRUE(secondBuild);
    auto& second = secondBuild->bytecode;
    second.version = 2;
    inliner.PublishContext(second, std::move(secondBuild->context));
    callerFuh.bytecode.store(&second);
    ASSERT_EQ(Interpretation::GetPinnedBytecode(fp), &first);
    EXPECT_NE(Interpretation::GetPinnedBytecode(fp), callerFuh.bytecode.load());
    EXPECT_EQ(Interpretation::GetPinnedBytecode(fp)->inlineTraceFrames.size(), 1U);
    EXPECT_EQ(second.inlineTraceFrames.size(), 2U);
    const auto& parkedMap = Interpretation::GetPinnedBytecode(fp)->gcInfo.positionalInfo[1];
    EXPECT_EQ(parkedMap.rewrittenPos, parkedPos);
    EXPECT_EQ(parkedMap.levels.Size(), 1U);
    EXPECT_EQ(second.gcInfo.positionalInfo[1].levels.Size(), 2U);
    EXPECT_EQ(resume().op, Interpretation::ThunkOp::None);
    EXPECT_FALSE(inliner.GetContext(first));
    EXPECT_EQ(second.staticFrameSize, first.staticFrameSize);
    ASSERT_EQ(second.gcInfo.positionalInfo.Size(), 2U);
    const auto& secondRoots = second.gcInfo.positionalInfo[0].inlineRefOffsets;
    EXPECT_EQ(std::vector<uint32_t>(secondRoots.begin(), secondRoots.end()), (std::vector<uint32_t> { 16 }));
    EXPECT_TRUE(second.gcInfo.positionalInfo[1].inlineRefOffsets.Empty());
    const auto& firstRoots = first.gcInfo.positionalInfo[0].inlineRefOffsets;
    EXPECT_EQ(std::vector<uint32_t>(firstRoots.begin(), firstRoots.end()), (std::vector<uint32_t> { 16 }));
}

TEST(RuntimeInlining, RelocatesStackPointersAtInlineGCPoints)
{
    LimitedHeap<2048> heap;
    Interpretation::DynamicFunctionHandle callerFuh(nullptr, { 0 }, nullptr);
    Interpretation::DynamicFunctionHandle calleeFuh(nullptr, { 0 }, nullptr);
    constexpr auto firstSlot = IReg::COUNT_ISA_ONLY;
    const auto secondAreaOffset = static_cast<int32_t>(STACK_SLOT_SIZE);
    const auto savedRegs = Interpretation::NonVolatileRegs(1U << IReg::IR8);

    Emitter::Emitter calleeEmitter;
    const auto afterPoint = calleeEmitter.NewLabel();
    calleeEmitter.LoadFrame(Format::LoadAccessKind::LD_LEA, IReg::IR8, -24);
    calleeEmitter.GcPoint();
    calleeEmitter.Bind(afterPoint);
    calleeEmitter.GcPoint();
    calleeEmitter.Ret();
    const auto pointEnd = static_cast<uint32_t>(calleeEmitter.LabelPosition(afterPoint));
    Interpretation::ExecBytecodeInfo callee {
        .code = calleeEmitter.Build(heap),
        .savedIRegs = savedRegs,
        .savedFRegs = Interpretation::NonVolatileRegs(0),
        .frameSize = 32,
        .staticFrameSize = 24,
        .untypedSlotCount = 1,
        .abiInfo = { .hasTailReg = true },
        .gcInfo = { .positionalInfo = { { .rewrittenPos = pointEnd }, { .rewrittenPos = pointEnd + 1 } } },
        .stackPtrsInfo = { .positionalInfo = { { pointEnd, { { { IReg::IR8 }, { firstSlot }, { firstSlot } } } } } },
        .ownerFuh = &calleeFuh,
    };
    calleeFuh.bytecode.store(&callee);

    Emitter::Emitter callerEmitter;
    const auto call = callerEmitter.NewLabel();
    callerEmitter.Bind(call);
    callerEmitter.DirectCall2i(reinterpret_cast<uintptr_t>(&calleeFuh));
    callerEmitter.GcPoint();
    callerEmitter.Ret();
    constexpr uint32_t callEnd = DIRECT_CALL_2I_SIZE;
    Interpretation::ExecBytecodeInfo caller {
        .code = callerEmitter.Build(heap),
        .savedIRegs = savedRegs,
        .savedFRegs = Interpretation::NonVolatileRegs(0),
        .frameSize = 2064,
        .staticFrameSize = 2048,
        .untypedSlotCount = 1,
        .gcInfo = { .positionalInfo = {
            { .rewrittenPos = callEnd, .stackArgAreas = {
                { .recSlots = { 0 } },
                { .baseOffset = secondAreaOffset, .refSlots = { 0 } },
            } },
            { .rewrittenPos = callEnd + 1 },
        } },
        .stackPtrsInfo = { .positionalInfo = { { callEnd, { { { IReg::IR8 }, { firstSlot } } } },
                                               { callEnd + 1, { { { IReg::IR8 }, { firstSlot } } } } } },
        .offsetsIndex = InstructionOffsetsIndex::Create(callerEmitter, { { 0, call } }),
        .stackCallSites = { { 0, 0, 16 } },
        .ownerFuh = &callerFuh,
    };
    callerFuh.bytecode.store(&caller);
    const InlinePlan plan {
        .callerFuh = &callerFuh,
        .expectedBytecode = &caller,
        .callSites = { InlineCallSite { .calleeFuh = &calleeFuh, .expectedCalleeBytecode = &callee } },
    };

#ifndef NDEBUG
    callee.stackPtrsInfo.positionalInfo[0].rewrittenPos = 0;
    EXPECT_DEATH(static_cast<void>(Rebuild(plan, heap)), "Nonempty callee stack pointer map");
    callee.stackPtrsInfo.positionalInfo[0].rewrittenPos = pointEnd;
#endif

    const auto rewritten = Rebuild(plan, heap);
    ASSERT_TRUE(rewritten.has_value());
    std::vector<uint32_t> pointEnds;
    for (const auto& instruction : DecodeRuntimeBytecode(rewritten->code)) {
        if (instruction.opcode == RT::Opcode::GC_POINT) {
            pointEnds.push_back(instruction.offset + instruction.size);
        }
    }
    ASSERT_EQ(pointEnds.size(), 3U);
    const auto& gcMaps = rewritten->gcInfo.positionalInfo;
    ASSERT_EQ(gcMaps.Size(), pointEnds.size());
    for (size_t i = 0; i < 2; ++i) {
        EXPECT_EQ(gcMaps[i].rewrittenPos, pointEnds[i]);
        const auto& areas = gcMaps[i].stackArgAreas;
        ASSERT_EQ(areas.Size(), 2U);
        EXPECT_EQ(areas[0].baseOffset, 16);
        ASSERT_EQ(areas[0].recSlots.Size(), 1U);
        EXPECT_EQ(areas[0].recSlots[0], 0U);
        EXPECT_EQ(areas[1].baseOffset, 16 + secondAreaOffset);
        ASSERT_EQ(areas[1].refSlots.Size(), 1U);
        EXPECT_EQ(areas[1].refSlots[0], 0U);
    }
    EXPECT_TRUE(gcMaps[2].stackArgAreas.Empty());
    const auto& maps = rewritten->stackPtrsInfo.positionalInfo;
    ASSERT_EQ(maps.Size(), pointEnds.size());
    std::vector<std::vector<uint32_t>> resources;
    for (size_t i = 0; i < maps.Size(); ++i) {
        EXPECT_EQ(maps[i].rewrittenPos, pointEnds[i]);
        auto& indices = resources.emplace_back();
        EXPECT_EQ(maps[i].resourcesByLevel.Size(), gcMaps[i].levels.Size());
        for (const auto& resource : maps[i].PhysicalResources()) {
            indices.push_back(resource.idx);
        }
    }
    // Only stack slots are rebased. Register resources retain their logical identities.
    EXPECT_EQ(resources, (std::vector<std::vector<uint32_t>> {
        { IReg::IR8, firstSlot + 1, firstSlot + 4 },
        { IReg::IR8, firstSlot + 4 },
        { IReg::IR8, firstSlot + 4 },
    }));
}

TEST(RuntimeInlining, RelocatesPackedDarwinStackStoresByAccessWidth)
{
    LimitedHeap<1024> heap;
    Emitter::Emitter emitter;
    using Store = Format::StoreAccessKind;
    emitter.StackParam(IReg::IR1, 4, Store::ST_32);
    emitter.StackParamF(FReg::FR1, 4, Store::ST_F32);
    emitter.StackParamS16(-8, 6, Store::ST_16);
    emitter.StackParamS32(-65536, 7, Store::ST_8);
    const auto code = emitter.Build(heap);
    for (const auto& op : DecodeRuntimeBytecode(code)) {
        Emitter::Segment output;
        FrameRelocation args { .scratchSize = 16, .sourceSize = 16, .setupBase = 16, .setupSize = 8 };
        EXPECT_TRUE(EmitRelocatedInstruction(output, code, op, args));
        args.setupSize = 7;
        EXPECT_FALSE(EmitRelocatedInstruction(output, code, op, args));
    }
}

TEST(RuntimeInlining, RejectsUnencodableStackArgumentOffsetBeforeEmitting)
{
    LimitedHeap<1024> heap;
    Emitter::Emitter emitter;
    emitter.StackParam(IReg::IR1, 8, Format::StoreAccessKind::ST_64);
    emitter.Ret();
    const auto code = emitter.Build(heap);
    const auto instructions = DecodeRuntimeBytecode(code);
    Emitter::Segment output;
    EXPECT_FALSE(EmitRelocatedInstruction(
        output, code, instructions.front(),
        { .scratchSize = 16, .sourceSize = 16, .setupBase = UINT16_MAX - 7U, .setupSize = 16 }
    ));
    EXPECT_EQ(output.Pos(), 0U);
    EXPECT_FALSE(EmitRelocatedInstruction(
        output, code, instructions.front(), { .scratchSize = 12, .sourceSize = 32 }
    ));
    EXPECT_EQ(output.Pos(), 0U);
}

TEST(RuntimeInlining, SupportsThrowingInstructions)
{
    LimitedHeap<1024> heap;
    TestTypeInfo objectType(sizeof(uint64_t));
    Emitter::Emitter emitter;
    emitter.Throw(IReg::IR1);
    emitter.Catch(IReg::IR1);
    emitter.NullCheck(IReg::IR1);
    emitter.BinaryImm(Format::Checked::CADD, Format::Width::W64, IReg::IR1, IReg::IR1, 4096);
    emitter.NewObj(RTSupport::TypeInfo(&objectType));
    emitter.VirtualCall(0, 0, false);
    emitter.CallClosure(false);
    emitter.Ret();
    const auto code = emitter.Build(heap);
    EXPECT_FALSE(FindInlineBodyRejection(DecodeRuntimeBytecode(code)));
}

TEST(RuntimeInlining, PreservesSpawnAndInterfaceCallWithOutgoingTypeSlots)
{
    LimitedHeap<1024> heap;
    TestTypeInfo type(sizeof(uint64_t));
    Emitter::Emitter emitter;
    emitter.Spawn(RTSupport::TypeInfo(&type));
    emitter.InterfaceCall(5, RTSupport::TypeInfo(&type), true, { IReg::COUNT, IReg::COUNT + 1 });
    emitter.Ret();
    const auto code = emitter.Build(heap);
    auto body = RelocateInlineBody(code, DecodeRuntimeBytecode(code),
        { .topShiftBytes = 64, .inlineArgumentShiftBytes = 32, .scratchSize = 16 });
    ASSERT_TRUE(body);
    ASSERT_EQ(body->bytecode.Size(), code.bytecodeSize - 1);
    EXPECT_EQ(std::memcmp(body->bytecode.Data(), code.bytecode, body->bytecode.Size()), 0);
}

TEST(RuntimeInlining, RelocatesRetainedDirectCallsAndTrailingThrow)
{
    LimitedHeap<1024> heap;
    Interpretation::DynamicFunctionHandle target(nullptr, { 0 }, nullptr);
    const auto compiled = reinterpret_cast<uintptr_t>(+[] {});
    Emitter::Emitter emitter;
    emitter.DirectCall2i(reinterpret_cast<uintptr_t>(&target));
    emitter.DirectCall2c(compiled);
    emitter.DirectCall2n(99, 24, 3);
    emitter.Ret();
    emitter.Catch(IReg::IR1);
    emitter.Throw(IReg::IR1);
    const auto code = emitter.Build(heap);
    const auto instructions = DecodeRuntimeBytecode(code);
    ASSERT_FALSE(FindInlineBodyRejection(instructions));

    auto body = RelocateInlineBody(code, instructions, { .topShiftBytes = 0 });
    ASSERT_TRUE(body);
    auto* begin = body->bytecode.Data();
    Decoder::ByteReader reader(begin, begin, begin + body->bytecode.Size());
    const auto i2i = RT::B9i64::Decode(reader);
    EXPECT_EQ(i2i.opc, RT::Opcode::DIRECT_CALL_2I);
    EXPECT_EQ(i2i.imm64.imm, reinterpret_cast<uintptr_t>(&target));
    const auto i2c = RT::B9i64::Decode(reader);
    EXPECT_EQ(i2c.opc, RT::Opcode::DIRECT_CALL_2C);
    EXPECT_EQ(i2c.imm64.imm, compiled);
    const auto i2n = RT::DirectNativeCall::Decode(reader);
    EXPECT_EQ(i2n.opc, RT::Opcode::DIRECT_CALL_2N);
    EXPECT_EQ(i2n.target.imm, 99U);
    EXPECT_EQ(i2n.vecRegCount, 3);
    EXPECT_EQ(i2n.stackArgsSize, 24);
    const auto ret = RT::B5i32::Decode(reader);
    EXPECT_EQ(ret.opc, RT::Opcode::JMP32);
    EXPECT_EQ(reader.Cursor() - begin + ret.imm32.imm, body->bytecode.Size());
    EXPECT_EQ(RT::B2xr::Decode(reader).opc, RT::Opcode::CATCH);
    EXPECT_EQ(RT::B2xr::Decode(reader).opc, RT::Opcode::THROW);
    EXPECT_EQ(reader.Cursor(), begin + body->bytecode.Size());
}

TEST(RuntimeInlining, ExpandsDirectRecursionOnlyOnce)
{
    LimitedHeap<4096> heap;
    Interpretation::DynamicFunctionHandle fuh(nullptr, { 0 }, nullptr);
    Emitter::Emitter emitter;
    const auto call = emitter.NewLabel();
    emitter.Bind(call);
    emitter.DirectCall2i(reinterpret_cast<uintptr_t>(&fuh));
    emitter.Ret();
    auto source = MakeFrame(16, 16, emitter.Build(heap));
    source.ownerFuh = &fuh;
    source.offsetsIndex = InstructionOffsetsIndex::Create(emitter, { { 0, call } });
    source.gcInfo.positionalInfo.PushBack({ .rewrittenPos = DIRECT_CALL_2I_SIZE });
    fuh.bytecode.store(&source);
    RuntimeInliner inliner;
    const auto expand = [&](auto& version, uint32_t pos) {
        return inliner.Rebuild({ &fuh, &version, version.version, { { &fuh, &version, version.version, 0, pos } } }, heap);
    };
    auto first = expand(source, 0);
    ASSERT_TRUE(first);
    auto& next = first->bytecode;
    ASSERT_EQ(next.inlineTraceFrames.size(), 1U);
    EXPECT_EQ(next.inlineTraceFrames.front().function, &fuh);
    ASSERT_EQ(next.gcInfo.positionalInfo.Size(), 1U);
    EXPECT_EQ(next.gcInfo.positionalInfo[0].levels.Size(), 2U);
    next.version = 1;
    inliner.PublishContext(next, std::move(first->context));
    fuh.bytecode.store(&next);
    const auto instructions = DecodeRuntimeBytecode(next.code);
    const auto remaining = std::find_if(instructions.begin(), instructions.end(), [](const auto& op) {
        return op.opcode == RT::Opcode::DIRECT_CALL_2I;
    });
    ASSERT_NE(remaining, instructions.end());
    EXPECT_TRUE(WouldInlineRecursively(next, remaining->offset, next));
    EXPECT_FALSE(expand(next, remaining->offset));
}

TEST(RuntimeInlining, StopsRecursionInsideAnInlineBodyAndImportedSubtree)
{
    Interpretation::DynamicFunctionHandle a(nullptr, { 0 }, nullptr);
    Interpretation::DynamicFunctionHandle b(nullptr, { 0 }, nullptr);
    Interpretation::DynamicFunctionHandle c(nullptr, { 0 }, nullptr);
    auto caller = MakeFrame(16, 16);
    caller.ownerFuh = &a;
    auto callee = MakeFrame(16, 16);
    callee.ownerFuh = &b;
    EXPECT_FALSE(WouldInlineRecursively(caller, 0, callee));
    caller.inlineTraceFrames.push_back({ .begin = 0, .end = 20, .function = &b });
    EXPECT_TRUE(WouldInlineRecursively(caller, 0, caller));
    EXPECT_FALSE(WouldInlineRecursively(caller, 20, caller));
    EXPECT_TRUE(WouldInlineRecursively(caller, 0, callee));
    EXPECT_FALSE(WouldInlineRecursively(caller, 20, callee));
    callee.ownerFuh = &c;
    callee.inlineTraceFrames.push_back({ .begin = 0, .end = 10, .function = &b });
    EXPECT_TRUE(WouldInlineRecursively(caller, 0, callee));
    EXPECT_FALSE(WouldInlineRecursively(caller, 20, callee));
    callee.inlineTraceFrames[0].function = &a;
    EXPECT_TRUE(WouldInlineRecursively(caller, 20, callee));
}

TEST(RuntimeInlining, ResolvesOuterPhysicalRootWithAndWithoutPromotion)
{
    auto caller = MakeFrame(16, 16);
    auto callee = MakeFrame(16, 16);
    callee.savedIRegs = Interpretation::NonVolatileRegs(1U << IReg::IR13);
    for (bool promote : { false, true }) {
        const bool previous = promoteCallerSaves;
        promoteCallerSaves = promote;
        auto plan = PlanInlineFrames(caller, {}, { { .expectedCalleeBytecode = &callee } }, RuntimeInliner {});
        promoteCallerSaves = previous;
        ASSERT_TRUE(plan);
        const auto& offsets = plan->placements.front().iRegSaveOffsets;
        Interpretation::InlineInfo info;
        info.positionalInfo.push_back({ 1, { { .iRegSaveOffsets = { offsets.begin(), offsets.end() } } } });
        std::vector<uintptr_t> slots(plan->physicalFrame.layout.frameSize / sizeof(uintptr_t));
        auto* top = slots.data() + slots.size();
        auto* expected = promote ? top - 1 : top - 3;
        *expected = 101;
        Interpretation::Ectype regs {};
        GCSupport::RegistersTable table(&regs);
        table = GCSupport::VisitLogicalRegisterLevels(info, 1, 2, reinterpret_cast<uint8_t*>(top), table,
            [](size_t, auto*) {});
        table.UpdateRegLocations(Interpretation::NonVolatileRegs(plan->physicalFrame.savedIMask), top);
        auto* root = table.GetRegLocation(IReg::IR13);
        ASSERT_EQ(root, expected);
        *root += 100;
        EXPECT_EQ(*expected, 201U);
    }
}

TEST(RuntimeInlining, PreservesTailPointerAcrossBothInliningOrders)
{
    LimitedHeap<16384> heap;
    Interpretation::DynamicFunctionHandle a(nullptr, { 0 }, nullptr);
    Interpretation::DynamicFunctionHandle b(nullptr, { 0 }, nullptr);
    Interpretation::DynamicFunctionHandle c(nullptr, { 0 }, nullptr);
    const auto makeCaller = [&](auto& owner, auto& target, bool middle) {
        Emitter::Emitter e;
        if (middle) {
            e.Mov(IReg::IR13, IReg::TAIL_REG);
        }
        const auto setup = e.NewLabel();
        const auto call = e.NewLabel();
        e.Bind(setup);
        e.StackParam(middle ? IReg::IR2 : IReg::IR1, 0);
        e.Bind(call);
        e.DirectCall2i(reinterpret_cast<uintptr_t>(&target));
        if (middle) {
            e.LoadRec(Format::LoadAccessKind::LD_64, IReg::IR3, IReg::IR13, 0);
        }
        e.Ret();
        auto frame = MakeFrame(32, 16, e.Build(heap));
        frame.ownerFuh = &owner;
        frame.abiInfo.hasTailReg = middle;
        frame.savedIRegs = Interpretation::NonVolatileRegs(1U << IReg::IR13);
        frame.offsetsIndex = InstructionOffsetsIndex::Create(e, { { 0, setup } });
        const auto pos = static_cast<uint32_t>(e.LabelPosition(call));
        frame.stackCallSites.push_back({ static_cast<uint32_t>(e.LabelPosition(setup)), pos, 8 });
        frame.gcInfo.positionalInfo.PushBack({ .rewrittenPos = pos + DIRECT_CALL_2I_SIZE });
        if (middle) {
            frame.stackPtrsInfo.positionalInfo.PushBack({ pos + DIRECT_CALL_2I_SIZE, { { { IReg::IR13 } } } });
        }
        return frame;
    };
    auto outer = makeCaller(a, b, false);
    auto middle = makeCaller(b, c, true);
    Emitter::Emitter e;
    e.Mov(IReg::IR13, IReg::TAIL_REG);
    e.GcPoint();
    e.LoadRec(Format::LoadAccessKind::LD_64, IReg::IR4, IReg::IR13, 0);
    e.Ret();
    auto leaf = MakeFrame(16, 16, e.Build(heap));
    leaf.ownerFuh = &c;
    leaf.savedIRegs = middle.savedIRegs;
    leaf.abiInfo.hasTailReg = true;
    const auto point = DecodeRuntimeBytecode(leaf.code)[2].offset;
    leaf.gcInfo.positionalInfo.PushBack({ .rewrittenPos = point });
    leaf.stackPtrsInfo.positionalInfo.PushBack({ point, { { { IReg::IR13 } } } });
    for (bool innerFirst : { false, true }) {
        SCOPED_TRACE(innerFirst);
        RuntimeInliner inliner;
        a.bytecode.store(&outer);
        b.bytecode.store(&middle);
        c.bytecode.store(&leaf);
        const auto insert = [&](auto& caller, auto& callee) {
            return inliner.Rebuild({ caller.ownerFuh, &caller, caller.version, { {
                .calleeFuh = callee.ownerFuh, .expectedCalleeBytecode = &callee,
                .expectedCalleeVersion = callee.version, .runtimeCallSiteOffset = caller.stackCallSites.front().callPos,
            } } }, heap);
        };
        auto first = innerFirst ? insert(middle, leaf) : insert(outer, middle);
        ASSERT_TRUE(first);
        auto& v1 = first->bytecode;
        v1.version = 1;
        v1.ownerFuh->bytecode.store(&v1);
        inliner.PublishContext(v1, std::move(first->context));
        auto result = innerFirst ? insert(outer, v1) : insert(v1, leaf);
        ASSERT_TRUE(result);
        auto& frame = result->bytecode;
        const auto& code = frame.code;
        std::vector<uint64_t> slots(frame.frameSize / sizeof(uint64_t));
        const auto bottom = reinterpret_cast<uintptr_t>(slots.data());
        Decoder::ByteReader reader(code.bytecode, code.bytecode, code.bytecode + code.bytecodeSize);
        Interpretation::Ectype regs {};
        regs.Put(IReg::IR1, Interpretation::Value::Primitive { .u64 = 101 });
        regs.Put(IReg::IR2, Interpretation::Value::Primitive { .u64 = 202 });
        regs.Put(IReg::IR13, Interpretation::Value::Primitive { .u64 = 303 });
        auto thunk = Interpretation::InterpretationLoop(&regs, { bottom + frame.frameSize },
            RTSupport::ThreadHandle(nullptr), reader, bottom, &a.base);
        EXPECT_EQ(thunk.op, Interpretation::ThunkOp::None);
        EXPECT_EQ(regs.GetPrimitive(IReg::IR3).u64, 101U);
        EXPECT_EQ(regs.GetPrimitive(IReg::IR4).u64, 202U);
        EXPECT_EQ(regs.GetPrimitive(IReg::IR13).u64, 303U);
        // Recreate the three live values at the leaf safepoint. Simulate a
        // moving visitor and verify the two saves and the register separately.
        auto* top = slots.data() + slots.size();
        top[-3] = 303;
        top[-5] = 101;
        regs.Put(IReg::IR13, Interpretation::Value::Primitive { .u64 = 202 });
        GCSupport::RegistersTable table(&regs);
        const auto& map = frame.gcInfo.positionalInfo[0];
        ASSERT_EQ(map.levels.Size(), 3U);
        auto outerTable = GCSupport::VisitLogicalRegisterLevels(frame.inlineInfo, map.rewrittenPos, 3,
            reinterpret_cast<uint8_t*>(top), table, [](size_t level, auto* locations) {
                auto* root = locations->GetRegLocation(IReg::IR13);
                const uintptr_t values[] = { 303, 101, 202 };
                EXPECT_EQ(*root, values[level]);
                *root += 1000;
            });
        EXPECT_EQ(outerTable.GetRegLocation(IReg::IR13), top - 3);
        EXPECT_EQ(top[-3], 1303U);
        EXPECT_EQ(top[-5], 1101U);
        EXPECT_EQ(regs.GetPrimitive(IReg::IR13).u64, 1202U);
        ASSERT_EQ(frame.stackPtrsInfo.positionalInfo.Size(), 1U);
        const auto& levels = frame.stackPtrsInfo.positionalInfo[0].resourcesByLevel;
        ASSERT_EQ(levels.Size(), 3U);
        for (size_t i : { 1U, 2U }) {
            ASSERT_EQ(levels[i].Size(), 1U);
            EXPECT_EQ(levels[i][0].idx, IReg::IR13);
        }
    }
}

TEST(RuntimeInlining, KeepsNestedStackArgumentsSeparateFromTheRealCallArea)
{
    LimitedHeap<4096> heap;
    Interpretation::DynamicFunctionHandle outerFuh(nullptr, { 0 }, nullptr);
    Interpretation::DynamicFunctionHandle middleFuh(nullptr, { 0 }, nullptr);
    Interpretation::DynamicFunctionHandle leafFuh(nullptr, { 0 }, nullptr);

    Emitter::Emitter leafEmitter;
    leafEmitter.GcPoint();
    leafEmitter.Ret();
    auto leaf = MakeFrame(16, 16, leafEmitter.Build(heap));
    leaf.abiInfo.hasTailReg = true;
    leaf.ownerFuh = &leafFuh;
    leaf.gcInfo.positionalInfo.PushBack({ .rewrittenPos = 1 });
    leafFuh.bytecode.store(&leaf);

    const auto makeCaller = [&](auto& owner, auto& target, bool hasTail) {
        Emitter::Emitter emitter;
        const auto setup = emitter.NewLabel();
        const auto call = emitter.NewLabel();
        emitter.Bind(setup);
        emitter.StackParam(IReg::IR1, 0, Format::StoreAccessKind::ST_64);
        emitter.Bind(call);
        emitter.DirectCall2i(reinterpret_cast<uintptr_t>(&target));
        emitter.Ret();
        auto caller = MakeFrame(32, 16, emitter.Build(heap));
        caller.abiInfo.hasTailReg = hasTail;
        caller.ownerFuh = &owner;
        caller.offsetsIndex = InstructionOffsetsIndex::Create(emitter, { { 0, setup } });
        const auto callPos = static_cast<uint32_t>(emitter.LabelPosition(call));
        caller.stackCallSites.push_back({ 0, callPos, 8 });
        caller.gcInfo.positionalInfo.PushBack({
            .rewrittenPos = callPos + DIRECT_CALL_2I_SIZE,
            .stackArgAreas = { { .refSlots = { 0 } } },
        });
        return caller;
    };
    auto middle = makeCaller(middleFuh, leafFuh, true);
    auto outer = makeCaller(outerFuh, middleFuh, false);
    middleFuh.bytecode.store(&middle);
    outerFuh.bytecode.store(&outer);

    RuntimeInliner inliner;
    const auto insert = [&](Interpretation::ExecBytecodeInfo& source, Interpretation::ExecBytecodeInfo& target) {
        const InlinePlan plan {
            .callerFuh = source.ownerFuh,
            .expectedBytecode = &source,
            .expectedVersion = source.version,
            .callSites = { {
                .calleeFuh = target.ownerFuh,
                .expectedCalleeBytecode = &target,
                .runtimeCallSiteOffset = source.stackCallSites.front().callPos,
            } },
        };
        return inliner.Rebuild(plan, heap);
    };

    auto first = insert(outer, middle);
    ASSERT_TRUE(first);
    ASSERT_EQ(first->bytecode.stackCallSites.size(), 1U);
    const auto& callMap = first->bytecode.gcInfo.positionalInfo[0];
    ASSERT_EQ(callMap.stackArgAreas.Size(), 2U);
    EXPECT_EQ(callMap.stackArgAreas[0].baseOffset, 0);
    EXPECT_EQ(callMap.stackArgAreas[1].baseOffset, 16);
    EXPECT_EQ(callMap.rewrittenPos, first->bytecode.stackCallSites.front().callPos + DIRECT_CALL_2I_SIZE);

    first->bytecode.version = 1;
    outerFuh.bytecode.store(&first->bytecode);
    inliner.PublishContext(first->bytecode, std::move(first->context));

    // The slot ends inside the physical frame but crosses out of scratch.
    auto& outgoing = first->bytecode.gcInfo.positionalInfo[0].stackArgAreas[0];
    outgoing.baseOffset = 12;
    EXPECT_FALSE(insert(first->bytecode, leaf));
    outgoing.baseOffset = 0;

    auto second = insert(first->bytecode, leaf);
    ASSERT_TRUE(second);
    EXPECT_TRUE(second->bytecode.stackCallSites.empty());
    const auto& gcMap = second->bytecode.gcInfo.positionalInfo[0];
    ASSERT_EQ(gcMap.stackArgAreas.Size(), 2U);
    EXPECT_EQ(gcMap.stackArgAreas[0].baseOffset, 16);
    EXPECT_EQ(gcMap.stackArgAreas[1].baseOffset, 32);

    const auto& code = second->bytecode.code;
    std::vector<uint16_t> stores;
    std::vector<uint16_t> tails;
    for (const auto& instruction : DecodeRuntimeBytecode(code)) {
        Decoder::ByteReader reader(code.bytecode + instruction.offset, code.bytecode, code.bytecode + code.bytecodeSize);
        if (instruction.opcode == RT::Opcode::STK_PARAM) {
            stores.push_back(RT::StackParam::Decode(reader).dst);
        } else if (instruction.opcode == RT::Opcode::LEA_STACK_PARAM) {
            tails.push_back(RT::LeaStackParam::Decode(reader).offset);
        }
    }
    EXPECT_EQ(stores, (std::vector<uint16_t> { 32, 16 }));
    EXPECT_EQ(tails, (std::vector<uint16_t> { 32, 16 }));
}

TEST(RuntimeInlining, IdentifiesInlineBodyByCursorAfterInstruction)
{
    auto bytecode = MakeFrame(0, 0);
    bytecode.inlineTraceFrames.push_back({ .begin = 10, .end = 24 });
    bytecode.inlineTraceFrames.push_back({ .begin = 15, .end = 21, .parent = 0 });
    EXPECT_FALSE(bytecode.FindInlineTraceFrame(10));
    EXPECT_EQ(bytecode.FindInlineTraceFrame(15), 0U);
    EXPECT_EQ(bytecode.FindInlineTraceFrame(21), 1U);
    EXPECT_EQ(bytecode.FindInlineTraceFrame(24), 0U);
    EXPECT_FALSE(bytecode.FindInlineTraceFrame(25));
}

TEST(RuntimeInlining, UnwindsOnlyBoundariesCrossedByException)
{
    uint8_t code[64] {};
    auto pinned = MakeFrame(32, 32, { sizeof(code), code });
    Interpretation::DynamicFunctionHandle fuh(nullptr, { 0 }, nullptr);
    pinned.ownerFuh = &fuh;
    auto newer = MakeFrame(0, 0);
    fuh.bytecode.store(&newer);
    pinned.exceptionRegions = { { 10, 22, 50 }, { 22, 24, 52 } };
    pinned.inlineTraceFrames = {
        { .begin = 10, .end = 30, .function = &fuh, .exceptionRegions = { { 12, 20, 26 } },
          .saves = { { -8, 9, false }, { -16, 9, true } } },
        { .begin = 12, .end = 20, .function = &fuh, .parent = 0, .exceptionRegions = { { 12, 14, 16 } },
          .saves = { { -24, 9, false }, { -32, 9, true } } },
        { .begin = 20, .end = 26, .function = &fuh, .parent = 0,
          .saves = { { -24, 9, false }, { -32, 9, true } } },
    };
    uint64_t slots[] = { 44, 33, 22, 11 };
    auto check = [&](int cursor, int target, uint64_t i, uint64_t f) {
        SCOPED_TRACE(cursor);
        Interpretation::Ectype regs;
        regs.iregs[9].primitive.u64 = 1;
        regs.fregs[9].primitive.u64 = 2;
        const auto result = pinned.UnwindException(cursor, regs, reinterpret_cast<uintptr_t>(slots + 4));
        if (target < 0) {
            EXPECT_FALSE(result);
        } else {
            EXPECT_EQ(result, static_cast<uint32_t>(target));
        }
        EXPECT_EQ(regs.iregs[9].primitive.u64, i);
        EXPECT_EQ(regs.fregs[9].primitive.u64, f);
    };
    check(14, 16, 1, 2);   // Local catch.
    check(15, 26, 33, 44); // First byte after the local try.
    check(20, 26, 33, 44); // Last byte in the first child.
    check(21, 50, 11, 22); // Sibling, both boundaries crossed.
    check(23, 52, 11, 22); // Adjacent physical try.
    check(26, -1, 1, 2);   // Physical unwind owns all restores.
}

TEST(RuntimeInlining, CatchesExceptionFromRetainedCallAcrossTwoInlineBoundaries)
{
    using namespace Format;
    using namespace Interpretation;
    LimitedHeap<4096> heap;
    RuntimeInliner inliner;
    DynamicFunctionHandle physicalFuh(nullptr, { 0 }, nullptr);
    DynamicFunctionHandle middleFuh(nullptr, { 0 }, nullptr);
    DynamicFunctionHandle innerFuh(nullptr, { 0 }, nullptr);
    DynamicFunctionHandle throwingFuh(nullptr, { 0 }, nullptr);
    constexpr auto ireg = IReg::IR13;
    constexpr auto freg = FReg::FR8;

    const auto makeCaller = [&](auto& owner, auto& callee, uint64_t i, double f, bool catches) {
        Emitter::Emitter emitter;
        const auto call = emitter.NewLabel();
        const auto afterCall = emitter.NewLabel();
        const auto handler = emitter.NewLabel();
        emitter.MovImm(Width::W64, ireg, i);
        emitter.FMovI64(freg, f);
        emitter.Bind(call);
        emitter.DirectCall2i(reinterpret_cast<uintptr_t>(&callee));
        emitter.Bind(afterCall);
        emitter.Ret();
        emitter.Bind(handler);
        if (catches) {
            emitter.Catch(IReg::IR2);
            emitter.Ret();
        }
        auto bytecode = MakeFrame(16, 16, emitter.Build(heap));
        bytecode.ownerFuh = &owner;
        bytecode.savedIRegs = NonVolatileRegs(1U << ireg);
        bytecode.savedFRegs = NonVolatileRegs(1U << freg);
        bytecode.offsetsIndex = InstructionOffsetsIndex::Create(emitter, { { 0, call } });
        const auto callEnd = static_cast<uint32_t>(emitter.LabelPosition(afterCall));
        bytecode.gcInfo.positionalInfo.PushBack({ .rewrittenPos = callEnd });
        if (catches) {
            bytecode.exceptionRegions.push_back({ static_cast<uint32_t>(emitter.LabelPosition(call)), callEnd,
                                                  static_cast<uint32_t>(emitter.LabelPosition(handler)) });
        }
        return bytecode;
    };
    const auto insert = [&](ExecBytecodeInfo& caller, ExecBytecodeInfo& callee) {
        const auto callPos = caller.offsetsIndex.FindMappedOffset(InstructionType::CBC, 0).value();
        caller.ownerFuh->bytecode.store(&caller);
        callee.ownerFuh->bytecode.store(&callee);
        return inliner.Rebuild({ caller.ownerFuh, &caller, caller.version,
            { { callee.ownerFuh, &callee, callee.version, 0, callPos } } }, heap);
    };

    auto inner = makeCaller(innerFuh, throwingFuh, 33, 3.0, false);
    auto middle = makeCaller(middleFuh, innerFuh, 22, 2.0, false);
    auto physical = makeCaller(physicalFuh, middleFuh, 11, 1.0, true);
    auto rebuiltMiddle = insert(middle, inner);
    ASSERT_TRUE(rebuiltMiddle);
    rebuiltMiddle->bytecode.version = 1;
    inliner.PublishContext(rebuiltMiddle->bytecode, std::move(rebuiltMiddle->context));
    auto rebuiltPhysical = insert(physical, rebuiltMiddle->bytecode);
    ASSERT_TRUE(rebuiltPhysical);
    const auto& pinned = rebuiltPhysical->bytecode;
    ASSERT_EQ(pinned.inlineTraceFrames.size(), 2U);
    ASSERT_EQ(pinned.inlineTraceFrames[1].parent, 0U);

    Emitter::Emitter throwEmitter;
    throwEmitter.Throw(IReg::IR1);
    auto throwing = MakeFrame(0, 0, throwEmitter.Build(heap));
    throwing.ownerFuh = &throwingFuh;
    throwingFuh.bytecode.store(&throwing);
    const auto& throwCode = throwing.code;
    Decoder::ByteReader throwReader(throwCode.bytecode, throwCode.bytecode, throwCode.bytecode + throwCode.bytecodeSize);
    Decoder::ByteReader reader(pinned.code.bytecode, pinned.code.bytecode, pinned.code.bytecode + pinned.code.bytecodeSize);
    std::vector<uint64_t> slots(pinned.frameSize / sizeof(uint64_t));
    const auto frameStart = reinterpret_cast<uintptr_t>(slots.data() + slots.size());
    Ectype regs;
    const auto resume = [&] {
        return InterpretationLoop(&regs, { frameStart }, RTSupport::ThreadHandle(nullptr), reader,
                                  reinterpret_cast<uintptr_t>(slots.data()), &physicalFuh.base);
    };
    const auto call = resume();
    ASSERT_EQ(call.op, ThunkOp::I2ICall);
    ASSERT_EQ(call.arg, &throwingFuh);
    const auto cursor = static_cast<uint32_t>(reader.Cursor() - pinned.code.bytecode);
    EXPECT_EQ(pinned.FindInlineTraceFrame(cursor), 1U);
    EXPECT_EQ(regs.GetPrimitive(ireg).u64, 33U);
    EXPECT_DOUBLE_EQ(regs.GetPrimitive(freg).f64, 3.0);

    // The unit harness dispatches the retained call without the assembly trampoline.
    int exceptionObject = 0;
    const auto exception = reinterpret_cast<uintptr_t>(&exceptionObject);
    regs.Put(IReg::IR1, Value::Reference { .value = exception });
    uint64_t throwingFrameSlot = 0;
    const auto throwingFrame = reinterpret_cast<uintptr_t>(&throwingFrameSlot);
    const auto thrown = InterpretationLoop(&regs, { throwingFrame }, RTSupport::ThreadHandle(nullptr), throwReader,
                                           throwingFrame, &throwingFuh.base);
    ASSERT_EQ(thrown.op, ThunkOp::HandleException);
    ASSERT_EQ(thrown.arg, &exceptionObject);
    const auto throwCursor = static_cast<uint32_t>(throwReader.Cursor() - throwCode.bytecode);
    EXPECT_FALSE(throwing.UnwindException(throwCursor, regs, throwingFrame));
    const auto target = pinned.UnwindException(cursor, regs, frameStart);
    ASSERT_TRUE(target);
    ASSERT_EQ(pinned.exceptionRegions.size(), 1U);
    EXPECT_EQ(*target, pinned.exceptionRegions.front().target);
    EXPECT_EQ(regs.GetPrimitive(ireg).u64, 11U);
    // EH copies register bits, so compare the representation rather than the active union member.
    const auto fbits = F64(1.0);
    EXPECT_EQ(std::memcmp(&regs.fregs[freg].primitive, &fbits, sizeof(fbits)), 0);
    reader.Advance(static_cast<int64_t>(*target) - cursor);
    regs.Put(IReg::IR_ACC, Value::Reference { .value = exception });
    EXPECT_EQ(resume().op, ThunkOp::None);
    EXPECT_EQ(regs.GetReference(IReg::IR2).value, exception);
}

TEST(RuntimeInlining, RelocatesUnreachableBranchesToGcPointAndEnd)
{
    LimitedHeap<1024> heap;
    for (const bool targetAtEnd : { false, true }) {
        SCOPED_TRACE(targetAtEnd);
        Emitter::Emitter emitter;
        const auto gcPoint = emitter.NewLabel();
        const auto end = emitter.NewLabel();
        emitter.Ret();
        emitter.Jmp(targetAtEnd ? end : gcPoint);
        emitter.Bind(gcPoint);
        emitter.GcPoint();
        emitter.Ret();
        emitter.Bind(end);

        const auto code = emitter.Build(heap);
        const auto instructions = DecodeRuntimeBytecode(code);
        ASSERT_FALSE(FindInlineBodyRejection(instructions));
        auto body = RelocateInlineBody(code, instructions, { .topShiftBytes = 0 });
        ASSERT_TRUE(body);

        auto* const begin = body->bytecode.Data();
        Decoder::ByteReader reader(begin, begin, begin + body->bytecode.Size());
        const auto inlineReturn = RT::B5i32::Decode(reader);
        EXPECT_EQ(inlineReturn.opc, RT::Opcode::JMP32);
        EXPECT_EQ(reader.Cursor() - begin + inlineReturn.imm32.imm, body->bytecode.Size());

        const auto branch = RT::B5i32::Decode(reader);
        EXPECT_EQ(branch.opc, RT::Opcode::JMP32);
        const auto gcPointSize = instructions[instructions.size() - 2].size;
        const auto target = body->bytecode.Size() - (targetAtEnd ? 0U : gcPointSize);
        EXPECT_EQ(reader.Cursor() - begin + branch.imm32.imm, target);
    }
}

TEST(RuntimeInlining, ReconstructsNestedInlineStackTrace)
{
    LimitedHeap<1024> heap;
    Interpretation::DynamicFunctionHandle outerFuh(nullptr, { 0 }, nullptr);
    Interpretation::DynamicFunctionHandle middleFuh(nullptr, { 0 }, nullptr);
    Interpretation::DynamicFunctionHandle leafFuh(nullptr, { 0 }, nullptr);

    Emitter::Emitter leafEmitter;
    const auto leafPoint = leafEmitter.NewLabel();
    leafEmitter.GcPoint();
    leafEmitter.Bind(leafPoint);
    leafEmitter.Ret();
    Interpretation::ExecBytecodeInfo leaf {
        .code = leafEmitter.Build(heap),
        .savedIRegs = Interpretation::NonVolatileRegs(0),
        .savedFRegs = Interpretation::NonVolatileRegs(0),
        .frameSize = 16,
        .staticFrameSize = 16,
        .gcInfo = {
            .positionalInfo = { { .rewrittenPos = static_cast<uint32_t>(leafEmitter.LabelPosition(leafPoint)) } },
            .refOffsets = { 0 },
        },
        .bcPositionsForExceptions = { { static_cast<uint32_t>(leafEmitter.LabelPosition(leafPoint)), 30 } },
        .ownerFuh = &leafFuh,
    };
    leafFuh.bytecode.store(&leaf);

    const auto makeCaller = [&](auto& owner, auto& callee, uint32_t originalCallEnd, uint32_t callCbcOffset = 1) {
        Emitter::Emitter emitter;
        const auto call = emitter.NewLabel();
        const auto callEnd = emitter.NewLabel();
        emitter.Nop();
        emitter.Bind(call);
        emitter.DirectCall2i(reinterpret_cast<uintptr_t>(&callee));
        emitter.Bind(callEnd);
        emitter.Nop();
        emitter.Ret();
        return Interpretation::ExecBytecodeInfo {
            .code = emitter.Build(heap),
            .savedIRegs = Interpretation::NonVolatileRegs(0),
            .savedFRegs = Interpretation::NonVolatileRegs(0),
            .frameSize = 16,
            .staticFrameSize = 16,
            .gcInfo = {
                .positionalInfo = { { .rewrittenPos = static_cast<uint32_t>(emitter.LabelPosition(callEnd)) } },
                .refOffsets = { 0 },
            },
            .offsetsIndex = InstructionOffsetsIndex::Create(emitter, { { callCbcOffset, call } }),
            .bcPositionsForExceptions = { { static_cast<uint32_t>(emitter.LabelPosition(callEnd)), originalCallEnd } },
            .ownerFuh = &owner,
        };
    };
    RuntimeInliner inliner;
    const auto insert = [&](auto& caller, auto& callee, uint32_t callCbcOffset = 1) {
        caller.ownerFuh->bytecode.store(&caller);
        const InlinePlan plan {
            .callerFuh = caller.ownerFuh,
            .expectedBytecode = &caller,
            .expectedVersion = caller.version,
            .callSites = { InlineCallSite {
                .calleeFuh = callee.ownerFuh,
                .expectedCalleeBytecode = &callee,
                .expectedCalleeVersion = callee.version,
                .cbcCallSiteOffset = callCbcOffset,
                .runtimeCallSiteOffset = 1,
            } },
        };
        return inliner.Rebuild(plan, heap);
    };

    auto middle = makeCaller(middleFuh, leafFuh, 20);
    const auto afterCall = middle.gcInfo.positionalInfo[0].rewrittenPos;
    middle.exceptionRegions = { { 0, 1, afterCall }, { 1, afterCall, 0 } };
    auto inlinedMiddle = insert(middle, leaf);
    ASSERT_TRUE(inlinedMiddle);
    inlinedMiddle->bytecode.version = 1;
    inliner.PublishContext(inlinedMiddle->bytecode, std::move(inlinedMiddle->context));
    middleFuh.bytecode.store(&inlinedMiddle->bytecode);
    auto outer = makeCaller(outerFuh, middleFuh, 10);
    const auto inlinedOuter = insert(outer, inlinedMiddle->bytecode);
    ASSERT_TRUE(inlinedOuter);
    ASSERT_EQ(inlinedOuter->context.Size(), 2U);
    const auto& middleFrame = inlinedOuter->context.Get(0);
    const auto& leafFrame = inlinedOuter->context.Get(1);
    EXPECT_EQ(leafFrame.parent, 0U);
    EXPECT_FALSE(middleFrame.parent);
    EXPECT_EQ(inlinedOuter->context.FindOwner(leafFrame.begin), 1U);
    EXPECT_EQ(inlinedOuter->context.FindOwner(leafFrame.end), 0U);
    EXPECT_EQ(leafFrame.callerCbcOffset, 1U);
    // The protected call was replaced, then its parent was imported into outer.
    // The first try must still end before the expanded call, the second after it.
    const auto& regions = inlinedOuter->bytecode.inlineTraceFrames[0].exceptionRegions;
    ASSERT_EQ(regions.size(), 2U);
    const auto entry = middleFrame.begin + 1; // NOP, then the replacement's entry code.
    EXPECT_LT(entry, leafFrame.begin);
    EXPECT_EQ(regions[0].end, entry);
    EXPECT_EQ(regions[0].target, leafFrame.end);
    EXPECT_EQ(regions[1].start, entry);
    EXPECT_EQ(regions[1].end, leafFrame.end);
    EXPECT_EQ(regions[1].target, middleFrame.begin);
    const auto& gcInfo = inlinedOuter->bytecode.gcInfo;
    ASSERT_EQ(gcInfo.positionalInfo.Size(), 1U);
    const auto& map = gcInfo.positionalInfo[0];
    EXPECT_EQ(map.rewrittenPos, leafFrame.end);
    EXPECT_EQ(std::vector<uint32_t>(map.inlineRefOffsets.begin(), map.inlineRefOffsets.end()),
              (std::vector<uint32_t> { 0, 16 }));
    ASSERT_EQ(gcInfo.refOffsets.Size(), 1U);
    EXPECT_EQ(gcInfo.refOffsets[0], 32U);

    const auto trace = inlinedOuter->bytecode.GetStackTraceFrames(leafFrame.end);
    ASSERT_EQ(trace.size(), 3U);
    EXPECT_EQ(trace[0].function, &leafFuh);
    EXPECT_EQ(trace[0].sourcePos, 30U);
    EXPECT_EQ(trace[1].function, &middleFuh);
    EXPECT_EQ(trace[1].sourcePos, 20U);
    EXPECT_EQ(trace[2].function, &outerFuh);
    EXPECT_EQ(trace[2].sourcePos, 10U);

    const auto outside = inlinedOuter->bytecode.GetStackTraceFrames(middleFrame.end + 1);
    ASSERT_EQ(outside.size(), 1U);
    EXPECT_EQ(outside.front().function, &outerFuh);

    // Model an existing inline body with a surviving call. Its logical CBC
    // offset differs from the offset recorded for the physical caller.
    auto outerWithCall = makeCaller(outerFuh, leafFuh, 10);
    auto middleWithCall = makeCaller(middleFuh, leafFuh, 20, 2);
    outerWithCall.gcInfo.positionalInfo[0].inlineRefOffsets.PushBack(8);
    InlineContext outerContext;
    outerContext.AttachSubtree(
        InlineFrame {
            .begin = 0,
            .end = static_cast<uint32_t>(middleWithCall.code.bytecodeSize - 1),
            .callee = &middleFuh,
            .callerCbcOffset = 7,
            .callerSourcePos = 10,
            .offsetsIndex = middleWithCall.offsetsIndex,
            .sourcePositions = middleWithCall.bcPositionsForExceptions,
        },
        {}
    );
    EXPECT_EQ(outerContext.FindContainingCbcOffset(outerWithCall, 1), 2U);
    outerWithCall.version = 1;
    inliner.PublishContext(outerWithCall, std::move(outerContext));
    const auto inlinedInside = insert(outerWithCall, leaf, 2);
    ASSERT_TRUE(inlinedInside);
    ASSERT_EQ(inlinedInside->context.Size(), 2U);
    const auto& nestedLeaf = inlinedInside->context.Get(1);
    EXPECT_EQ(nestedLeaf.parent, 0U);
    EXPECT_EQ(nestedLeaf.callerCbcOffset, 2U);
    EXPECT_EQ(nestedLeaf.callerSourcePos, 20U);
    EXPECT_EQ(inlinedInside->context.FindOwner(nestedLeaf.begin), 1U);
    ASSERT_EQ(inlinedInside->bytecode.gcInfo.positionalInfo.Size(), 1U);
    const auto& nestedRoots = inlinedInside->bytecode.gcInfo.positionalInfo[0].inlineRefOffsets;
    EXPECT_EQ(std::vector<uint32_t>(nestedRoots.begin(), nestedRoots.end()), (std::vector<uint32_t> { 0, 24 }));
    const auto nestedTrace = inlinedInside->bytecode.GetStackTraceFrames(nestedLeaf.end);
    ASSERT_EQ(nestedTrace.size(), 3U);
    EXPECT_EQ(nestedTrace[1].function, &middleFuh);
    EXPECT_EQ(nestedTrace[1].sourcePos, 20U);
    EXPECT_EQ(nestedTrace[2].function, &outerFuh);
    EXPECT_EQ(nestedTrace[2].sourcePos, 10U);
}

TEST(RuntimeInlining, RelocatesTypedAndUntypedSlotsAndClearsThemOnEachInlineEntry)
{
    using namespace Format;
    LimitedHeap<1024> heap;
    TestTypeInfo slotType(sizeof(uint64_t));
    Interpretation::DynamicFunctionHandle callerFuh(nullptr, { 0 }, nullptr);
    Interpretation::DynamicFunctionHandle calleeFuh(nullptr, { 0 }, nullptr);

    // One untyped slot and two typed slots below the IR8 save.
    constexpr int32_t untypedOffset = -32;
    Emitter::Emitter calleeEmitter;
    const auto copyBlock = calleeEmitter.NewLabel();
    calleeEmitter.Mov(IReg::IR8, IReg::IR2);
    calleeEmitter.LoadFrame(LoadAccessKind::LD_64, IReg::IR3, -24);
    calleeEmitter.LoadFrame(LoadAccessKind::LD_64, IReg::IR7, untypedOffset);
    calleeEmitter.StoreFrameImm(StoreAccessKind::ST_64, 9, untypedOffset);
    // The jump crosses a frame store that will grow during relocation.
    calleeEmitter.Jmp(copyBlock);
    calleeEmitter.StoreFrame(StoreAccessKind::ST_64, IReg::IR8, -24);
    calleeEmitter.Bind(copyBlock);
    calleeEmitter.LoadFrame(LoadAccessKind::LD_LEA, IReg::IR4, -24);
    calleeEmitter.MovImm(Width::W64, IReg::IR5, 7);
    calleeEmitter.StoreRec(StoreAccessKind::ST_64, IReg::IR5, IReg::IR4, 0);
    calleeEmitter.CopyToTypeSlot(-16, IReg::IRZ, IReg::IR4, RTSupport::TypeInfo(&slotType));
    calleeEmitter.CopyTypeSlot(-24, -16, RTSupport::TypeInfo(&slotType));
    calleeEmitter.LoadRec(LoadAccessKind::LD_64, IReg::IR1, IReg::IR4, 0);
    calleeEmitter.Add(Width::W64, IReg::IR1, IReg::IR1, IReg::IR3);
    calleeEmitter.Add(Width::W64, IReg::IR1, IReg::IR1, IReg::IR7);
    calleeEmitter.Ret();
    Interpretation::ExecBytecodeInfo callee {
        .code            = calleeEmitter.Build(heap),
        .savedIRegs      = Interpretation::NonVolatileRegs(1U << IReg::IR8),
        .savedFRegs      = Interpretation::NonVolatileRegs(0),
        .frameSize       = 32,
        .staticFrameSize = 32,
        .untypedSlotCount = 1,
        .ownerFuh        = &calleeFuh,
    };
    calleeFuh.bytecode.store(&callee);

    constexpr int32_t callerSlotOffset = -2048;
    Emitter::Emitter callerEmitter;
    const auto call = callerEmitter.NewLabel();
    callerEmitter.MovImm(Width::W64, IReg::IR8, 2);
    callerEmitter.MovImm(Width::W64, IReg::IR2, 1);
    callerEmitter.StoreFrameImm(StoreAccessKind::ST_64, 5, callerSlotOffset);
    callerEmitter.Bind(call);
    callerEmitter.DirectCall2i(reinterpret_cast<uintptr_t>(&calleeFuh));
    callerEmitter.Add(Width::W64, IReg::IR6, IReg::IR6, IReg::IR2);
    callerEmitter.Binary(Common::SUB, Width::W64, IReg::IR8, IReg::IR8, IReg::IR2);
    callerEmitter.Bcc(CC::NE, Width::W64, IReg::IR8, IReg::IRZ, call);
    callerEmitter.Ret();

    const auto callOffset = static_cast<uint32_t>(callerEmitter.LabelPosition(call));
    auto offsets          = InstructionOffsetsIndex::Create(callerEmitter, { { 0, call } });
    Interpretation::ExecBytecodeInfo caller {
        .code            = callerEmitter.Build(heap),
        .savedIRegs      = Interpretation::NonVolatileRegs(1U << IReg::IR8),
        .savedFRegs      = Interpretation::NonVolatileRegs(0),
        .frameSize       = 2048,
        .staticFrameSize = 2048,
        .offsetsIndex    = std::move(offsets),
        .ownerFuh        = &callerFuh,
    };
    callerFuh.bytecode.store(&caller);

    const InlinePlan plan {
        .callerFuh        = &callerFuh,
        .expectedBytecode = &caller,
        .callSites        = { InlineCallSite {
                   .calleeFuh              = &calleeFuh,
                   .expectedCalleeBytecode = &callee,
                   .runtimeCallSiteOffset  = callOffset,
        } },
    };
    auto rewritten = Rebuild(plan, heap);
    ASSERT_TRUE(rewritten.has_value());
    EXPECT_EQ(rewritten->frameSize, 2080U);
    EXPECT_EQ(rewritten->staticFrameSize, 2080U);

    const auto code = rewritten->code;
    Decoder::ByteReader reader(code.bytecode, code.bytecode, code.bytecode + code.bytecodeSize);
    std::vector<uint64_t> slots(rewritten->frameSize / sizeof(uint64_t), 42);
    auto* const top = slots.data() + slots.size();
    Interpretation::Ectype ectype {};
    const auto thunk = Interpretation::InterpretationLoop(
        &ectype,
        { reinterpret_cast<uintptr_t>(top) },
        RTSupport::ThreadHandle(nullptr),
        reader,
        reinterpret_cast<uintptr_t>(slots.data()),
        &callerFuh.base
    );
    EXPECT_EQ(thunk.op, Interpretation::ThunkOp::None);
    EXPECT_EQ(ectype.GetPrimitive(IReg::IR6).u64, 2U);
    EXPECT_EQ(ectype.GetPrimitive(IReg::IR1).u64, 7U);
    EXPECT_EQ(slots.front(), 9U);
    EXPECT_EQ(*(top + callerSlotOffset / static_cast<int32_t>(sizeof(uint64_t))), 5U);
}

TEST(RuntimeInlining, SupportsReferenceAccessAndInstanceOf)
{
    using namespace Format;
    LimitedHeap<1024> heap;
    TestTypeInfo type(sizeof(uint64_t));
    uintptr_t global = 0;
    Emitter::Emitter emitter;
    const auto address = reinterpret_cast<uintptr_t>(&global);
    emitter.LoadObj(LoadAccessKind::LD_REF, IReg::IR1, IReg::IR2, 0);
    emitter.StoreObj(StoreAccessKind::ST_REF, IReg::IR1, IReg::IR2, 0);
    emitter.LoadArray(LoadAccessKind::LD_REF, IReg::IR1, IReg::IR2, IReg::IR3);
    emitter.StoreArray(StoreAccessKind::ST_REF, IReg::IR1, IReg::IR2, IReg::IR3);
    emitter.LoadDerived(LoadAccessKind::LD_REF, IReg::IR1, IReg::IR2, IReg::IR3, 0);
    emitter.StoreDerived(StoreAccessKind::ST_REF, IReg::IR1, IReg::IR2, IReg::IR3, 0);
    emitter.LoadStatic(LoadAccessKind::LD_REF, IReg::IR1, address);
    emitter.StoreStatic(StoreAccessKind::ST_REF, IReg::IR1, address);
    emitter.AtomicLoad(IReg::IR1, LoadAccessKind::LD_REF, IReg::IR2, 0);
    emitter.AtomicStore(IReg::IR1, StoreAccessKind::ST_REF, IReg::IR2, 0);
    emitter.InstanceOf(IReg::IR1, IReg::IR2, RTSupport::TypeInfo(&type));
    emitter.Ret();

    const auto code = emitter.Build(heap);
    EXPECT_FALSE(FindInlineBodyRejection(DecodeRuntimeBytecode(code)));
}

TEST(RuntimeInlining, RelocatesGenericAndAtomicReferenceOperations)
{
    LimitedHeap<1024> heap;
    Emitter::Emitter emitter;
    for (uint32_t offset : { 0U, 8U, 256U }) {
        emitter.StoreGeneric(IReg::IR1, IReg::IR2, IReg::IR3, IReg::IR4, offset);
    }
    emitter.InitSomeGeneric(IReg::IR1, IReg::IR2, true);
    emitter.InitSomeGeneric(IReg::IR1, IReg::IR2, false);
    emitter.AssignGeneric(IReg::IR1, IReg::IR2, IReg::IR3);
    emitter.InstanceOfGeneric(IReg::IR1, IReg::IR2, IReg::IR3);
    emitter.CAS(RT::Opcode::CAS_REF, IReg::IR1, IReg::IR2, IReg::IR3, IReg::IR4, 8);
    emitter.AtomicOp(RT::Opcode::ATOMIC_SWAP_REF, IReg::IR1, IReg::IR2, IReg::IR3, 8);
    emitter.Ret();

    const auto code = emitter.Build(heap);
    const auto instructions = DecodeRuntimeBytecode(code);
    ASSERT_FALSE(FindInlineBodyRejection(instructions));
    const auto body = RelocateInlineBody(code, instructions, { .topShiftBytes = 32 });
    ASSERT_TRUE(body);
    ASSERT_EQ(body->bytecode.Size(), instructions.back().offset);
    EXPECT_EQ(std::memcmp(body->bytecode.Data(), code.bytecode, body->bytecode.Size()), 0);
}

TEST(RuntimeInlining, SupportsStructureCopiesWithBarriers)
{
    LimitedHeap<1024> heap;
    TestTypeInfo slotType(sizeof(uint64_t));
    const auto ti = RTSupport::TypeInfo(&slotType);
    const auto src = IReg::IR1;
    const auto dst = IReg::IR2;
    const auto typeReg = IReg::IR3;
    const auto base = IReg::IR8;
    Emitter::Emitter emitter;
    emitter.CopyDerived(base, dst, IReg::IR9, src, ti);
    emitter.CopyDerivedGeneric(base, dst, IReg::IR9, src, typeReg);
    emitter.CopyLocal(dst, src, ti);
    emitter.CopyLocalGeneric(dst, src, typeReg);
    emitter.CopyToLocal(dst, base, src, ti);
    emitter.CopyFromLocal(base, dst, src, ti);
    emitter.CopyToLocalGeneric(dst, base, src, typeReg);
    emitter.CopyFromLocalGeneric(base, dst, src, typeReg);
    emitter.CopyTypeSlot(-8, -16, ti);
    emitter.CopyTypeSlotGeneric(-8, -16, typeReg);
    emitter.CopyToTypeSlot(-8, base, src, ti);
    emitter.CopyFromTypeSlot(base, dst, -8, ti);
    emitter.CopyToTypeSlotGeneric(-8, base, src, typeReg);
    emitter.CopyFromTypeSlotGeneric(base, dst, -8, typeReg);
    emitter.ReadStructField(dst, base, 8, ti);
    emitter.WriteStructField(src, base, 8, ti);
    emitter.Ret();

    const auto code = emitter.Build(heap);
    EXPECT_FALSE(FindInlineBodyRejection(DecodeRuntimeBytecode(code)));
}

TEST(RuntimeInlining, PreservesEmbeddedImmediatesAcrossRepeatedInlining)
{
    using namespace Format;
    LimitedHeap<2048> heap;
    uint64_t value = 17;
    Interpretation::DynamicFunctionHandle callerFuh(nullptr, { 0 }, nullptr);
    Interpretation::DynamicFunctionHandle calleeFuh(nullptr, { 0 }, nullptr);

    Emitter::Emitter calleeEmitter;
    const auto equal = calleeEmitter.NewLabel();
    const auto exit  = calleeEmitter.NewLabel();
    calleeEmitter.BccImm(CC::EQ, Width::W64, IReg::IR1, 4096, equal);
    calleeEmitter.AddI(Width::W64, IReg::IR1, IReg::IR1, 65537);
    calleeEmitter.Jmp(exit);
    calleeEmitter.Bind(equal);
    calleeEmitter.AddI(Width::W64, IReg::IR1, IReg::IR1, 8192);
    calleeEmitter.Bind(exit);
    calleeEmitter.SCCImm(CC::EQ, Width::W64, IReg::IR2, IReg::IR1, 12288);
    const auto address = reinterpret_cast<uintptr_t>(&value);
    calleeEmitter.LoadStatic(LoadAccessKind::LD_64, IReg::IR3, address);
    calleeEmitter.Add(Width::W64, IReg::IR1, IReg::IR1, IReg::IR3);
    calleeEmitter.StoreStatic(StoreAccessKind::ST_64, IReg::IR1, address);
    calleeEmitter.Ret();
    Interpretation::ExecBytecodeInfo callee {
        .code       = calleeEmitter.Build(heap),
        .savedIRegs = Interpretation::NonVolatileRegs(0),
        .savedFRegs = Interpretation::NonVolatileRegs(0),
        .ownerFuh   = &calleeFuh,
    };
    calleeFuh.bytecode.store(&callee);

    Emitter::Emitter callerEmitter;
    const auto first  = callerEmitter.NewLabel();
    const auto second = callerEmitter.NewLabel();
    const auto target = reinterpret_cast<uintptr_t>(&calleeFuh);
    callerEmitter.MovImm(Width::W64, IReg::IR1, 4096);
    callerEmitter.Bind(first);
    callerEmitter.DirectCall2i(target);
    callerEmitter.Mov(IReg::IR4, IReg::IR2);
    callerEmitter.MovImm(Width::W64, IReg::IR1, 1);
    callerEmitter.Bind(second);
    callerEmitter.DirectCall2i(target);
    callerEmitter.AddI(Width::W64, IReg::IR1, IReg::IR1, 4096);
    callerEmitter.Ret();
    Interpretation::ExecBytecodeInfo caller {
        .code         = callerEmitter.Build(heap),
        .savedIRegs   = Interpretation::NonVolatileRegs(0),
        .savedFRegs   = Interpretation::NonVolatileRegs(0),
        .offsetsIndex = InstructionOffsetsIndex::Create(callerEmitter, { { 0, first }, { 1, second } }),
        .ownerFuh     = &callerFuh,
    };
    callerFuh.bytecode.store(&caller);

    const InlinePlan plan {
        .callerFuh        = &callerFuh,
        .expectedBytecode = &caller,
        .callSites        = {
            { &calleeFuh, &callee, 0, 0, static_cast<uint32_t>(callerEmitter.LabelPosition(first)) },
            { &calleeFuh, &callee, 0, 1, static_cast<uint32_t>(callerEmitter.LabelPosition(second)) },
        },
    };
    const auto rewritten = Rebuild(plan, heap);
    ASSERT_TRUE(rewritten.has_value());
    const auto code = rewritten->code;
    Decoder::ByteReader reader(code.bytecode, code.bytecode, code.bytecode + code.bytecodeSize);
    Interpretation::Ectype ectype {};
    const auto thunk = Interpretation::InterpretationLoop(
        &ectype, { 0 }, RTSupport::ThreadHandle(nullptr), reader, 0, &callerFuh.base
    );
    EXPECT_EQ(thunk.op, Interpretation::ThunkOp::None);
    EXPECT_EQ(ectype.GetPrimitive(IReg::IR1).u64, 81939U);
    EXPECT_EQ(ectype.GetPrimitive(IReg::IR2).u64, 0U);
    EXPECT_EQ(ectype.GetPrimitive(IReg::IR4).u64, 1U);
    EXPECT_EQ(value, 77843U);
}

TEST(RuntimeInlining, RelocatesWideBranchWithoutChangingComparisonValue)
{
    using namespace Format;
    LimitedHeap<4096> heap;
    Emitter::Emitter callee;
    const auto exit = callee.NewLabel();
    constexpr int64_t originalDelta = RT::B4xi12rr::SIZE + 2048;
    callee.BccImm(CC::EQ, Width::W64, IReg::IR1, originalDelta, exit);
    callee.LoadFrame(LoadAccessKind::LD_64, IReg::IR1, -8);
    for (int i = 0; i < 2048; ++i) {
        callee.Nop();
    }
    callee.Bind(exit);
    callee.Ret();

    const auto code = callee.Build(heap);
    const auto instructions = DecodeRuntimeBytecode(code);
    ASSERT_EQ(instructions.front().opcode, RT::Opcode::BCCI64W);
    auto relocated = RelocateInlineBody(code, instructions, { .topShiftBytes = 2048 });
    ASSERT_TRUE(relocated.has_value());
    auto* body = &relocated->bytecode;
    Decoder::ByteReader reader(body->Data(), body->Data(), body->Data() + body->Size());
    const auto branch = RT::B14xri64i32::Decode(reader);
    EXPECT_EQ(branch.opc, RT::Opcode::BCCI64W);
    EXPECT_EQ(branch.xr.imm.CC(), CC::EQ);
    EXPECT_EQ(branch.xr.r.IR(), IReg::IR1);
    EXPECT_EQ(branch.imm64.imm, originalDelta);
    EXPECT_EQ(reader.PeekOpcode(), static_cast<uint8_t>(RT::Opcode::LOAD_LONG_FRAME));
    EXPECT_EQ(branch.imm32.imm, originalDelta + 3);
    EXPECT_EQ(reader.Cursor() - body->Data() + branch.imm32.imm, body->Size());

    body->PushBack(static_cast<uint8_t>(RT::Opcode::RET));
    std::vector<uint64_t> slots(2056 / sizeof(uint64_t));
    slots.front() = 42;
    Interpretation::DynamicFunctionHandle caller(nullptr, { 0 }, nullptr);
    const auto matchValue = static_cast<uint64_t>(originalDelta);
    for (auto input : { matchValue, uint64_t { 0 } }) {
        Decoder::ByteReader bodyReader(body->Data(), body->Data(), body->Data() + body->Size());
        Interpretation::Ectype ectype {};
        ectype.Put(IReg::IR1, Interpretation::Value::Primitive { .u64 = input });
        const auto thunk = Interpretation::InterpretationLoop(
            &ectype,
            { reinterpret_cast<uintptr_t>(slots.data() + slots.size()) },
            RTSupport::ThreadHandle(nullptr),
            bodyReader,
            reinterpret_cast<uintptr_t>(slots.data()),
            &caller.base
        );
        EXPECT_EQ(thunk.op, Interpretation::ThunkOp::None);
        EXPECT_EQ(ectype.GetPrimitive(IReg::IR1).u64, input == matchValue ? matchValue : 42);
    }
}

} // namespace
} // namespace Cbc
