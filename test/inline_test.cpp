#include <gtest/gtest.h>

#include "cbc/emitter/emitter.h"
#include "inlining/inline_plan.h"
#include "inlining/runtime_bytecode.h"
#include "inlining/runtime_frame.h"
#include "inlining/runtime_inliner.h"
#include "interpreter/code.h"
#include "interpreter/interpretation_loop.h"
#include "interpreter/literals.h"
#include "mock/interpreter.h"
#include "testutils.h"
#include "utils/math.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <limits>
#include <vector>

namespace Cbc {
namespace {

Interpretation::ExecBytecodeInfo MakeFrame(uint32_t frameSize, uint32_t staticFrameSize)
{
    return Interpretation::ExecBytecodeInfo {
        .code =
            Interpretation::Code {
                .bytecodeSize = 0,
                .bytecode     = nullptr,
                .literals     = nullptr,
            },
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

void WriteBcc(std::vector<uint8_t>& bytecode, uint32_t offset, int64_t delta)
{
    bytecode[offset] = static_cast<uint8_t>(RT::Opcode::BCC32I);
    WriteI12(bytecode, offset, delta);
    bytecode[offset + 3] = 0;
}

void WriteJmp(std::vector<uint8_t>& bytecode, uint32_t offset, int64_t delta)
{
    bytecode[offset]   = static_cast<uint8_t>(RT::Opcode::JMP32);
    const auto encoded = static_cast<uint32_t>(static_cast<int32_t>(delta));
    std::memcpy(bytecode.data() + offset + sizeof(uint8_t), &encoded, sizeof(encoded));
}

std::vector<uint8_t> MakeBcc(uint32_t branchOffset, int64_t delta)
{
    const auto target = static_cast<int64_t>(branchOffset) + RT::B4xi12rr::SIZE + delta;
    const auto end    = std::max<int64_t>(branchOffset + RT::B4xi12rr::SIZE, target + 1);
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
    std::vector<uint8_t>& bytecode,
    const std::vector<RewrittenCodeEdit>& edits,
    std::vector<Interpretation::Literal>& literals
)
{
    Interpretation::Code code {
        .bytecodeSize = bytecode.size(),
        .bytecode     = bytecode.data(),
        .literals     = nullptr,
    };
    return PrepareBranchPatches(code, DecodeRuntimeBytecode(code), edits, 0, literals);
}

std::optional<std::vector<BranchPatch>> Prepare(
    std::vector<uint8_t>& bytecode, const std::vector<RewrittenCodeEdit>& edits
)
{
    std::vector<Interpretation::Literal> literals;
    return Prepare(bytecode, edits, literals);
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

TEST(RuntimeBranchRelocation, ShortDeltaLimits)
{
    EXPECT_TRUE(FitsBranchDelta(RT::Opcode::BCC32I, 2047));
    EXPECT_FALSE(FitsBranchDelta(RT::Opcode::BCC32I, 2048));
    EXPECT_TRUE(FitsBranchDelta(RT::Opcode::BCC32I, -2048));
    EXPECT_FALSE(FitsBranchDelta(RT::Opcode::BCC32I, -2049));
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
    auto bytecode = MakeBcc(0, 2039);
    auto patches  = Prepare(bytecode, { RewrittenCodeEdit { .oldBegin = 100, .oldEnd = 103, .newSize = 11 } });

    ASSERT_TRUE(patches.has_value());
    ASSERT_EQ(patches->size(), 1U);
    EXPECT_EQ(patches->front().offset, 0U);
    EXPECT_EQ(patches->front().operand, 2047);

    ApplyBranchPatches(bytecode.data(), static_cast<uint32_t>(bytecode.size()), *patches);
    EXPECT_EQ(ReadI12(bytecode, 0), 2047);
}

TEST(RuntimeBranchRelocation, ForwardBranchWidensAt2048)
{
    auto bytecode = MakeBcc(0, 2039);
    const std::vector<RewrittenCodeEdit> edits { { .oldBegin = 100, .oldEnd = 103, .newSize = 12 } };
    std::vector<Interpretation::Literal> literals { { .i64 = 17 } };
    const auto patches = Prepare(bytecode, edits, literals);

    ASSERT_TRUE(patches.has_value());
    auto rewritten = Rewrite(bytecode, edits);
    ApplyBranchPatches(rewritten.data(), static_cast<uint32_t>(rewritten.size()), *patches);
    EXPECT_EQ(rewritten[0], static_cast<uint8_t>(RT::Opcode::BCC32L));
    EXPECT_EQ(ReadXi12(rewritten, 0), 1U);
    ASSERT_EQ(literals.size(), 2U);
    EXPECT_EQ(literals[0].i64, 17);
    EXPECT_EQ(literals[1].i64, 2048);
}

TEST(RuntimeBranchRelocation, BackwardBranchAtLimit)
{
    auto bytecode = MakeBcc(2036, -2040);
    auto patches  = Prepare(bytecode, { RewrittenCodeEdit { .oldBegin = 100, .oldEnd = 103, .newSize = 11 } });

    ASSERT_TRUE(patches.has_value());
    ASSERT_EQ(patches->size(), 1U);
    EXPECT_EQ(patches->front().offset, 2044U);
    EXPECT_EQ(patches->front().operand, -2048);
}

TEST(RuntimeBranchRelocation, BackwardBranchWidensAtMinus2049)
{
    auto bytecode = MakeBcc(2036, -2040);
    const std::vector<RewrittenCodeEdit> edits { { .oldBegin = 100, .oldEnd = 103, .newSize = 12 } };
    std::vector<Interpretation::Literal> literals;
    const auto patches = Prepare(bytecode, edits, literals);

    ASSERT_TRUE(patches.has_value());
    auto rewritten = Rewrite(bytecode, edits);
    ApplyBranchPatches(rewritten.data(), static_cast<uint32_t>(rewritten.size()), *patches);
    EXPECT_EQ(rewritten[2045], static_cast<uint8_t>(RT::Opcode::BCC32L));
    EXPECT_EQ(ReadXi12(rewritten, 2045), 0U);
    ASSERT_EQ(literals.size(), 1U);
    EXPECT_EQ(literals[0].i64, -2049);
}

TEST(RuntimeBranchRelocation, WideningHonorsLiteralTableLimit)
{
    auto bytecode = MakeBcc(0, 2039);
    const std::vector<RewrittenCodeEdit> edits { { .oldBegin = 100, .oldEnd = 103, .newSize = 12 } };
    std::vector<Interpretation::Literal> literals(RT::LIT_TABLE_SIZE - 1);

    ASSERT_TRUE(Prepare(bytecode, edits, literals).has_value());
    ASSERT_EQ(literals.size(), RT::LIT_TABLE_SIZE);
    EXPECT_EQ(literals.back().i64, 2048);
    EXPECT_FALSE(Prepare(bytecode, edits, literals).has_value());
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
    WriteBcc(bytecode, 0, 6);
    auto patches = Prepare(bytecode, { RewrittenCodeEdit { .oldBegin = 10, .oldEnd = 13, .newSize = 7 } });

    ASSERT_TRUE(patches.has_value());
    ASSERT_EQ(patches->size(), 1U);
    EXPECT_EQ(patches->front().operand, 6);
}

TEST(RuntimeBranchRelocation, TargetAfterEditSkipsInsertedBody)
{
    std::vector<uint8_t> bytecode(20, static_cast<uint8_t>(RT::Opcode::NOP));
    WriteBcc(bytecode, 0, 9);
    auto patches = Prepare(bytecode, { RewrittenCodeEdit { .oldBegin = 10, .oldEnd = 13, .newSize = 7 } });

    ASSERT_TRUE(patches.has_value());
    ASSERT_EQ(patches->size(), 1U);
    EXPECT_EQ(patches->front().operand, 13);
}

TEST(RuntimeBranchRelocation, LoopEdgesAreRelocated)
{
    std::vector<uint8_t> bytecode(25, static_cast<uint8_t>(RT::Opcode::NOP));
    WriteBcc(bytecode, 0, 20);
    WriteJmp(bytecode, 16, -21);
    const std::vector<RewrittenCodeEdit> edits {
        RewrittenCodeEdit { .oldBegin = 8, .oldEnd = 11, .newSize = 9 },
    };

    auto patches = Prepare(bytecode, edits);
    ASSERT_TRUE(patches.has_value());
    ASSERT_EQ(patches->size(), 2U);
    EXPECT_EQ((*patches)[0].offset, 0U);
    EXPECT_EQ((*patches)[0].operand, 26);
    EXPECT_EQ((*patches)[1].offset, 22U);
    EXPECT_EQ((*patches)[1].operand, -27);

    auto rewritten = Rewrite(bytecode, edits);
    ApplyBranchPatches(rewritten.data(), static_cast<uint32_t>(rewritten.size()), *patches);
    EXPECT_EQ(ReadI12(rewritten, 0), 26);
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
    callerEmitter.DirectCall2i(callerEmitter.NewAddressSym(reinterpret_cast<uintptr_t>(&calleeFuh)));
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
                .untypedRefSlots = { 0 },
                .paramRefSlots = { 1 },
                .mutPairs = { { regResource, slotResource } },
            } },
            .refOffsets = { 8 },
        },
        .stackPtrsInfo = { .positionalInfo = { Interpretation::StackPtrsPositionalInfo {
            .rewrittenPos = returnOffset,
            .resources = { slotResource, regResource },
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
    EXPECT_EQ(gc.paramRefSlots[0], 1U);
    EXPECT_EQ(gc.mutPairs[0].first.idx, regResource.idx);
    EXPECT_EQ(gc.mutPairs[0].second.idx, slotResource.idx + 4);
    EXPECT_EQ(rewritten->gcInfo.refOffsets[0], 40U);
    EXPECT_EQ(rewritten->stackPtrsInfo.positionalInfo[0].resources[0].idx, slotResource.idx + 4);
    EXPECT_EQ(rewritten->stackPtrsInfo.positionalInfo[0].resources[1].idx, regResource.idx);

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
    const auto delta = MathUtils::SignExtend<uint64_t>(RT::B5xi12ri12::Decode(branchReader).xi12.imm12, 12);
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
        code.literals,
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

TEST(RuntimeInlining, WidensStackParameterCopySourceAndPreservesDestination)
{
    LimitedHeap<256> heap;
    Emitter::Emitter emitter;
    emitter.StackParamS16(-32768, 24);
    emitter.Ret();

    const auto code = emitter.Build(heap);
    const auto instructions = DecodeRuntimeBytecode(code);
    ASSERT_EQ(instructions.front().opcode, RT::Opcode::STK_PARAM_S16);
    Emitter::Segment output;
    EmitRelocatedInstruction(output, code, instructions.front(), 16, 0);

    auto bytes = output.Finish();
    Decoder::ByteReader reader(bytes.Data(), bytes.Data(), bytes.Data() + bytes.Size());
    ASSERT_EQ(reader.PeekOpcode(), static_cast<uint8_t>(RT::Opcode::STK_PARAM_S32));
    const auto copy = RT::StackParamS32::Decode(reader);
    EXPECT_EQ(copy.src, -32784);
    EXPECT_EQ(copy.dst, 24);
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
                .regMask = 1U << IReg::IR8,
                .untypedRefSlots = { 0 },
            } },
            .refOffsets = { 8 },
        },
        .ownerFuh = &calleeFuh,
    };
    calleeFuh.bytecode.store(&callee);
    auto otherCallee = callee;
    otherCallee.ownerFuh = &otherCalleeFuh;
    otherCalleeFuh.bytecode.store(&otherCallee);

    Emitter::Emitter callerEmitter;
    const auto call = callerEmitter.NewLabel();
    const auto otherCall = callerEmitter.NewLabel();
    callerEmitter.Bind(call);
    callerEmitter.DirectCall2i(callerEmitter.NewAddressSym(reinterpret_cast<uintptr_t>(&calleeFuh)));
    callerEmitter.Bind(otherCall);
    callerEmitter.DirectCall2i(callerEmitter.NewAddressSym(reinterpret_cast<uintptr_t>(&otherCalleeFuh)));
    callerEmitter.Ret();
    const auto otherCallOffset = static_cast<uint32_t>(callerEmitter.LabelPosition(otherCall));
    Interpretation::GCPositionalInfo callerMap {
        .rewrittenPos = RT::B3xi12::SIZE,
        .regMask = 1U << IReg::IR8,
        .untypedRefSlots = { 0 },
        .mutPairs = { { callerReg, callerSlot } },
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
    EXPECT_EQ(rewritten->staticFrameSize, 64U);
    ASSERT_EQ(rewritten->gcInfo.positionalInfo.Size(), 2U);
    const auto& map = rewritten->gcInfo.positionalInfo[0];
    const auto instructions = DecodeRuntimeBytecode(rewritten->code);
    const auto gcPoint = std::find_if(instructions.begin(), instructions.end(), [](const auto& instruction) {
        return instruction.opcode == RT::Opcode::GC_POINT;
    });
    ASSERT_NE(gcPoint, instructions.end());
    EXPECT_EQ(map.rewrittenPos, gcPoint->offset + gcPoint->size);
    EXPECT_EQ(map.regMask, 1U << IReg::IR8);
    EXPECT_EQ(std::vector<uint32_t>(map.untypedRefSlots.begin(), map.untypedRefSlots.end()),
              (std::vector<uint32_t> { 3, 6, 5 }));
    EXPECT_EQ(std::vector<uint32_t>(rewritten->gcInfo.refOffsets.begin(), rewritten->gcInfo.refOffsets.end()),
              (std::vector<uint32_t> { 8, 32 }));
    EXPECT_EQ(std::count_if(instructions.begin(), instructions.end(), [](const auto& instruction) {
        return instruction.opcode == RT::Opcode::ZERO_FRAME;
    }), 4);
    ASSERT_EQ(map.mutPairs.Size(), 1U);
    EXPECT_EQ(map.mutPairs[0].first.idx, IReg::COUNT_ISA_ONLY + 5);
    EXPECT_EQ(map.mutPairs[0].second.idx, IReg::COUNT_ISA_ONLY + 6);
}

TEST(RuntimeInlining, RelocatesStackPointersAtInlineGCPoints)
{
    LimitedHeap<2048> heap;
    Interpretation::DynamicFunctionHandle callerFuh(nullptr, { 0 }, nullptr);
    Interpretation::DynamicFunctionHandle calleeFuh(nullptr, { 0 }, nullptr);
    constexpr auto firstSlot = IReg::COUNT_ISA_ONLY;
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
        .stackPtrsInfo = { .positionalInfo = { { pointEnd, { { IReg::IR8 }, { firstSlot }, { firstSlot } } } } },
        .ownerFuh = &calleeFuh,
    };
    calleeFuh.bytecode.store(&callee);

    Emitter::Emitter callerEmitter;
    const auto call = callerEmitter.NewLabel();
    callerEmitter.Bind(call);
    callerEmitter.DirectCall2i(callerEmitter.NewAddressSym(reinterpret_cast<uintptr_t>(&calleeFuh)));
    callerEmitter.GcPoint();
    callerEmitter.Ret();
    constexpr uint32_t callEnd = RT::B3xi12::SIZE;
    Interpretation::ExecBytecodeInfo caller {
        .code = callerEmitter.Build(heap),
        .savedIRegs = savedRegs,
        .savedFRegs = Interpretation::NonVolatileRegs(0),
        .frameSize = 2064,
        .staticFrameSize = 2048,
        .untypedSlotCount = 1,
        .gcInfo = { .positionalInfo = {
            { .rewrittenPos = callEnd, .paramRecSlots = { 1 } },
            { .rewrittenPos = callEnd + 1 },
        } },
        .stackPtrsInfo = { .positionalInfo = { { callEnd, { { IReg::IR8 }, { firstSlot } } },
                                               { callEnd + 1, { { IReg::IR8 }, { firstSlot } } } } },
        .offsetsIndex = InstructionOffsetsIndex::Create(callerEmitter, { { 0, call } }),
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
        ASSERT_EQ(gcMaps[i].paramRecSlots.Size(), 1U);
        EXPECT_EQ(gcMaps[i].paramRecSlots[0], 1U);
    }
    EXPECT_TRUE(gcMaps[2].paramRecSlots.Empty());
    const auto& maps = rewritten->stackPtrsInfo.positionalInfo;
    ASSERT_EQ(maps.Size(), pointEnds.size());
    std::vector<std::vector<uint32_t>> resources;
    for (size_t i = 0; i < maps.Size(); ++i) {
        EXPECT_EQ(maps[i].rewrittenPos, pointEnds[i]);
        auto& indices = resources.emplace_back();
        for (const auto& resource : maps[i].resources) {
            indices.push_back(resource.idx);
        }
    }
    // The callee slot moves over padding. The caller register moves to the spill
    // inside the inline body and remains in the register at the caller's own GC point.
    EXPECT_EQ(resources, (std::vector<std::vector<uint32_t>> {
        { IReg::IR8, firstSlot + 1, firstSlot + 3, firstSlot + 4 },
        { firstSlot + 3, firstSlot + 4 },
        { IReg::IR8, firstSlot + 4 },
    }));
}

TEST(RuntimeInlining, RejectsOutgoingParameterSlotsInCalleeGCMaps)
{
    LimitedHeap<1024> heap;
    Emitter::Emitter emitter;
    emitter.GcPoint();
    emitter.GcPoint();
    emitter.Ret();
    Interpretation::ExecBytecodeInfo callee {
        .code = emitter.Build(heap),
        .savedIRegs = Interpretation::NonVolatileRegs(0),
        .savedFRegs = Interpretation::NonVolatileRegs(0),
    };
    const auto instructions = DecodeRuntimeBytecode(callee.code);
    ASSERT_TRUE(IsSupportedBody(callee.code, instructions));
    for (size_t i = 0; i < 2; ++i) {
        callee.gcInfo.positionalInfo.PushBack({ .rewrittenPos = instructions[i].offset + instructions[i].size });
    }
    auto& map = callee.gcInfo.positionalInfo.Back();
    EXPECT_TRUE(HasSupportedInlineGC(callee));
    map.paramRefSlots.PushBack(0);
    EXPECT_FALSE(HasSupportedInlineGC(callee));
    map.paramRefSlots.Clear();
    map.paramRecSlots.PushBack(0);
    EXPECT_FALSE(HasSupportedInlineGC(callee));
}

TEST(RuntimeInlining, RejectsInstructionsThatRequireInlineEH)
{
    LimitedHeap<1024> heap;
    TestTypeInfo objectType(sizeof(uint64_t));
    const auto rejects = [&](auto emitInstruction, bool canThrow = true) {
        Emitter::Emitter emitter;
        emitInstruction(emitter);
        emitter.Ret();
        const auto code = emitter.Build(heap);
        const auto instructions = DecodeRuntimeBytecode(code);
        EXPECT_FALSE(IsSupportedBody(code, instructions));
        std::vector<Interpretation::Literal> literals;
        const auto body = RelocateInlineBody(code, instructions, 0, 0, literals);
        ASSERT_TRUE(body);
        EXPECT_EQ(body->canThrow, canThrow);
    };
    rejects([](auto& emit) { emit.Throw(IReg::IR1); });
    rejects([](auto& emit) { emit.Catch(IReg::IR1); }, false);
    rejects([](auto& emit) { emit.NullCheck(IReg::IR1); });
    rejects([&](auto& emit) { emit.NewObj(RTSupport::TypeInfo(&objectType)); });
    rejects([](auto& emit) { emit.DirectCall2c(emit.NewAddressSym(reinterpret_cast<uintptr_t>(+[] {}))); });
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
        ASSERT_TRUE(IsSupportedBody(code, instructions));
        std::vector<Interpretation::Literal> literals;
        auto body = RelocateInlineBody(code, instructions, 0, 0, literals);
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
    leafEmitter.Nop();
    leafEmitter.Bind(leafPoint);
    leafEmitter.Ret();
    Interpretation::ExecBytecodeInfo leaf {
        .code = leafEmitter.Build(heap),
        .savedIRegs = Interpretation::NonVolatileRegs(0),
        .savedFRegs = Interpretation::NonVolatileRegs(0),
        .bcPositionsForExceptions = { { static_cast<uint32_t>(leafEmitter.LabelPosition(leafPoint)), 30 } },
        .ownerFuh = &leafFuh,
    };
    leafFuh.bytecode.store(&leaf);

    const auto makeCaller = [&](auto& owner, auto& callee, uint32_t originalCallEnd) {
        Emitter::Emitter emitter;
        const auto call = emitter.NewLabel();
        const auto callEnd = emitter.NewLabel();
        emitter.Nop();
        emitter.Bind(call);
        emitter.DirectCall2i(emitter.NewAddressSym(reinterpret_cast<uintptr_t>(&callee)));
        emitter.Bind(callEnd);
        emitter.Nop();
        emitter.Ret();
        return Interpretation::ExecBytecodeInfo {
            .code = emitter.Build(heap),
            .savedIRegs = Interpretation::NonVolatileRegs(0),
            .savedFRegs = Interpretation::NonVolatileRegs(0),
            .offsetsIndex = InstructionOffsetsIndex::Create(emitter, { { 1, call } }),
            .bcPositionsForExceptions = { { static_cast<uint32_t>(emitter.LabelPosition(callEnd)), originalCallEnd } },
            .ownerFuh = &owner,
        };
    };
    const auto insert = [&](auto& caller, auto& callee) {
        caller.ownerFuh->bytecode.store(&caller);
        const InlinePlan plan {
            .callerFuh = caller.ownerFuh,
            .expectedBytecode = &caller,
            .callSites = { InlineCallSite {
                .calleeFuh = callee.ownerFuh,
                .expectedCalleeBytecode = &callee,
                .cbcCallSiteOffset = 1,
                .runtimeCallSiteOffset = 1,
            } },
        };
        return Rebuild(plan, heap);
    };

    auto middle = makeCaller(middleFuh, leafFuh, 20);
    auto inlinedMiddle = insert(middle, leaf);
    ASSERT_TRUE(inlinedMiddle);
    middleFuh.bytecode.store(&*inlinedMiddle);
    auto outer = makeCaller(outerFuh, middleFuh, 10);
    const auto inlinedOuter = insert(outer, *inlinedMiddle);
    ASSERT_TRUE(inlinedOuter);
    ASSERT_EQ(inlinedOuter->inlineContext.Size(), 2U);
    const auto& middleFrame = inlinedOuter->inlineContext.Get(0);
    const auto& leafFrame = inlinedOuter->inlineContext.Get(1);
    EXPECT_EQ(leafFrame.parent, 0U);
    EXPECT_FALSE(middleFrame.parent);

    const auto trace = inlinedOuter->GetStackTraceFrames(leafFrame.end);
    ASSERT_EQ(trace.size(), 3U);
    EXPECT_EQ(trace[0].function, &leafFuh);
    EXPECT_EQ(trace[0].sourcePos, 30U);
    EXPECT_EQ(trace[1].function, &middleFuh);
    EXPECT_EQ(trace[1].sourcePos, 20U);
    EXPECT_EQ(trace[2].function, &outerFuh);
    EXPECT_EQ(trace[2].sourcePos, 10U);

    const auto outside = inlinedOuter->GetStackTraceFrames(middleFrame.end + 1);
    ASSERT_EQ(outside.size(), 1U);
    EXPECT_EQ(outside.front().function, &outerFuh);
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
    callerEmitter.DirectCall2i(callerEmitter.NewAddressSym(reinterpret_cast<uintptr_t>(&calleeFuh)));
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
        code.literals,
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

TEST(RuntimeInlining, ObjectLoadsWithReferenceBarriersAreRejected)
{
    using namespace Format;
    LimitedHeap<1024> heap;

    Emitter::Emitter primitive;
    primitive.LoadObj(LoadAccessKind::LD_64, IReg::IR1, IReg::IR2, 0);
    primitive.Ret();
    const auto primitiveCode = primitive.Build(heap);
    EXPECT_TRUE(IsSupportedBody(primitiveCode, DecodeRuntimeBytecode(primitiveCode)));

    Emitter::Emitter reference;
    reference.LoadObj(LoadAccessKind::LD_REF, IReg::IR1, IReg::IR2, 0);
    reference.Ret();
    const auto referenceCode = reference.Build(heap);
    EXPECT_FALSE(IsSupportedBody(referenceCode, DecodeRuntimeBytecode(referenceCode)));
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
    EXPECT_TRUE(IsSupportedBody(code, DecodeRuntimeBytecode(code)));
}

TEST(RuntimeInlining, RelocatesLiteralValuesAndReusesCalleeTable)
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
    const auto address = calleeEmitter.NewAddressSym(reinterpret_cast<uintptr_t>(&value));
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
    const auto target = callerEmitter.NewAddressSym(reinterpret_cast<uintptr_t>(&calleeFuh));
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
    const auto callerLiterals = caller.code.literals->size();
    const auto calleeLiterals = callee.code.literals->size();
    ASSERT_EQ(code.literals->size(), callerLiterals + calleeLiterals);
    for (size_t i = 0; i < callerLiterals; ++i) {
        EXPECT_EQ(code.literals->at(i).u64, caller.code.literals->at(i).u64);
    }
    for (size_t i = 0; i < calleeLiterals; ++i) {
        EXPECT_EQ(code.literals->at(callerLiterals + i).u64, callee.code.literals->at(i).u64);
    }

    Decoder::ByteReader reader(code.bytecode, code.bytecode, code.bytecode + code.bytecodeSize);
    Interpretation::Ectype ectype {};
    const auto thunk = Interpretation::InterpretationLoop(
        &ectype, { 0 }, RTSupport::ThreadHandle(nullptr), code.literals, reader, 0, &callerFuh.base
    );
    EXPECT_EQ(thunk.op, Interpretation::ThunkOp::None);
    EXPECT_EQ(ectype.GetPrimitive(IReg::IR1).u64, 81939U);
    EXPECT_EQ(ectype.GetPrimitive(IReg::IR2).u64, 0U);
    EXPECT_EQ(ectype.GetPrimitive(IReg::IR4).u64, 1U);
    EXPECT_EQ(value, 77843U);
}

TEST(RuntimeInlining, RelocatesLiteralBranchWithoutChangingSharedComparisonValue)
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
    ASSERT_EQ(instructions.front().opcode, RT::Opcode::BCCL64L);
    Decoder::ByteReader originalReader(code.bytecode, code.bytecode, code.bytecode + code.bytecodeSize);
    auto originalBranch = RT::B5xi12ri12::Decode(originalReader);
    ASSERT_EQ(code.literals->at(originalBranch.xi12.imm12).i64, originalDelta);
    ASSERT_EQ(code.literals->at(originalBranch.ri12.imm12).i64, originalDelta);
    originalBranch.xi12.imm12 = originalBranch.ri12.imm12;
    Emitter::Segment sharedBranch;
    Encode(sharedBranch, originalBranch);
    const auto sharedBranchBytes = sharedBranch.Finish();
    std::memcpy(code.bytecode, sharedBranchBytes.Data(), sharedBranchBytes.Size());
    ASSERT_TRUE(IsSupportedBody(code, instructions));

    std::vector<Interpretation::Literal> literals { { .i64 = 17 } };
    for (size_t i = 0; i < code.literals->size(); ++i) {
        literals.push_back(code.literals->at(i));
    }
    auto relocated = RelocateInlineBody(code, instructions, 2048, 1, literals);
    ASSERT_TRUE(relocated.has_value());
    auto* body = &relocated->bytecode;
    Decoder::ByteReader reader(body->Data(), body->Data(), body->Data() + body->Size());
    const auto branch = RT::B5xi12ri12::Decode(reader);
    EXPECT_EQ(branch.opc, RT::Opcode::BCCL64L);
    EXPECT_EQ(branch.xi12.imm4.CC(), CC::EQ);
    EXPECT_EQ(branch.ri12.imm12, originalBranch.ri12.imm12 + 1);
    EXPECT_EQ(literals.at(branch.ri12.imm12).i64, originalDelta);
    EXPECT_NE(branch.xi12.imm12, branch.ri12.imm12);
    EXPECT_EQ(reader.PeekOpcode(), static_cast<uint8_t>(RT::Opcode::LOAD_LONG_FRAME));
    EXPECT_EQ(literals.at(branch.xi12.imm12).i64, originalDelta + 3);
    EXPECT_EQ(RT::B5xi12ri12::SIZE + literals.at(branch.xi12.imm12).i64, body->Size());

    const auto literalBytes = literals.size() * sizeof(Interpretation::Literal);
    auto* table = static_cast<Interpretation::LiteralTable*>(heap.Allocate(
        sizeof(Interpretation::LiteralTable) + literalBytes, alignof(Interpretation::LiteralTable)
    ));
    table->_byteSize = literalBytes;
    std::memcpy(table->_table, literals.data(), literalBytes);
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
            table,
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
