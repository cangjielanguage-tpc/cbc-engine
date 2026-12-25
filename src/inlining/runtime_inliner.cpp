#include "runtime_inliner.h"

#include "cbc/emitter/emitter.h"
#include "cbc/offsets_index.h"
#include "inlining/inline_eligibility.h"
#include "inlining/inline_plan.h"
#include "inlining/runtime_bytecode.h"
#include "inlining/runtime_metadata.h"
#include "interpreter/function_handle.h"
#include "utils/assertion.h"
#include "utils/heap.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <optional>
#include <vector>

namespace Cbc {

bool promoteCallerSaves = true;
int64_t maxInlineSavedRegisters = 8;

namespace {

using Interpretation::ExecBytecodeInfo;
using namespace Inlining;

struct PreparedInlining {
    const ExecBytecodeInfo* source;
    PhysicalFramePlan physicalFrame;
    Utils::Vector<uint8_t> bytecode;
    RelocatedMetadata metadata;
    std::vector<RewrittenCodeEdit> edits;
};

// Emit register saves and restores for the assigned slots. Initialize the
// inline locals before the new logical frame becomes visible to GC.
// TAIL_REG is volatile. A caller that needs its tail pointer across a call
// already preserves it in a separate register or slot tracked by StackPtrsInfo.
InlineFrameCode MakeInlineFrameCode(
    const InlineFramePlacement& placement, std::optional<uint16_t> incomingBase
)
{
    Emitter::Emitter entry;
    Emitter::Emitter restore;
    int32_t firstSlot = 0;
    uint16_t iMask = 0;
    uint16_t fMask = 0;
    for (uint32_t index = 0; index < placement.iRegSaveOffsets.size(); ++index) {
        const auto offset = placement.iRegSaveOffsets[index];
        if (offset != 0) {
            firstSlot = firstSlot == 0 ? offset : std::max(firstSlot, offset);
            iMask |= 1U << index;
        }
    }
    for (uint32_t index = 0; index < placement.fRegSaveOffsets.size(); ++index) {
        const auto offset = placement.fRegSaveOffsets[index];
        if (offset != 0) {
            firstSlot = firstSlot == 0 ? offset : std::max(firstSlot, offset);
            fMask |= 1U << index;
        }
    }

    if (firstSlot != 0) {
        entry.FrameRegisters(false, firstSlot, iMask, fMask);
        restore.FrameRegisters(true, firstSlot, iMask, fMask);
    }
    if (placement.localsSize != 0) {
        entry.ZeroFrame(placement.localsOffset, placement.localsSize);
    }
    if (incomingBase) {
        entry.LeaStackParam(IReg::TAIL_REG, *incomingBase);
    }
    return { entry.FinishWithoutFixups(), restore.FinishWithoutFixups() };
}

// Revalidate the planned call site and callee version, then prepare the relocated
// body and its entry and restore code to replace the original call.
std::optional<PreparedInlineSite> PrepareSite(
    const InlineCallSite& site,
    const ExecBytecodeInfo& caller,
    const InlineContext& callerContext,
    const RuntimeInliner& inliner,
    const std::vector<RuntimeInstruction>& callerInstructions,
    const InlineFramePlacement& placement,
    const ArgumentLayout& arguments
)
{
    const auto instruction = std::lower_bound(
        callerInstructions.begin(),
        callerInstructions.end(),
        site.runtimeCallSiteOffset,
        [](const auto& candidate, uint32_t offset) { return candidate.offset < offset; }
    );
    if (instruction == callerInstructions.end() || instruction->offset != site.runtimeCallSiteOffset ||
        instruction->opcode != RT::Opcode::DIRECT_CALL_2I) {
        return std::nullopt;
    }
    const auto cbcOffset = callerContext.FindContainingCbcOffset(caller, site.runtimeCallSiteOffset);
    if (!cbcOffset.has_value() || cbcOffset.value() != site.cbcCallSiteOffset || site.calleeFuh == nullptr) {
        return std::nullopt;
    }

    auto* const callerEnd = caller.code.bytecode + caller.code.bytecodeSize;
    auto* const callStart = caller.code.bytecode + site.runtimeCallSiteOffset;
    Decoder::ByteReader reader(callStart, caller.code.bytecode, callerEnd);
    const auto call = RT::B9i64::Decode(reader);
    if (call.imm64.imm != reinterpret_cast<uintptr_t>(site.calleeFuh)) {
        return std::nullopt;
    }

    auto* callee        = site.expectedCalleeBytecode;
    auto* currentCallee = site.calleeFuh->bytecode.load();
    if (callee == nullptr || currentCallee != callee || callee->version != site.expectedCalleeVersion ||
        WouldInlineRecursively(caller, site.runtimeCallSiteOffset, *callee)) {
        return std::nullopt;
    }
    auto calleeContext = inliner.GetContext(*callee);
    if (!calleeContext) {
        return std::nullopt;
    }
    const auto* stackCall = FindStackCall(caller, site.runtimeCallSiteOffset);
    if (callee->abiInfo.hasTailReg != (stackCall != nullptr)) {
        return std::nullopt;
    }
    std::optional<uint16_t> incomingBase;
    if (stackCall) {
        const auto base = arguments.scratchSize + calleeContext->inlineArgumentSize;
        if (base > UINT16_MAX || stackCall->argumentSize > arguments.caller.scratchSize ||
            base + stackCall->argumentSize > arguments.scratchSize + arguments.inlineSize) {
            return std::nullopt;
        }
        incomingBase = static_cast<uint16_t>(base);
    }
    const auto calleeInstructions = DecodeRuntimeBytecode(callee->code);
    auto body = RelocateInlineBody(callee->code, calleeInstructions, placement.relocation);
    if (!body.has_value()) {
        return std::nullopt;
    }

    return PreparedInlineSite {
        .callee          = callee,
        .calleeContext   = std::move(calleeContext),
        .oldBegin        = site.runtimeCallSiteOffset,
        .oldEnd          = site.runtimeCallSiteOffset + instruction->size,
        .callerCbcOffset = *cbcOffset,
        .stackCall       = stackCall,
        .incomingArgBase = incomingBase,
        .placement       = placement,
        .body            = std::move(*body),
        .frameCode       = MakeInlineFrameCode(placement, incomingBase),
    };
}

// Prepare the replacements in call-site order.
std::optional<PreparedSites> PrepareSites(
    const InlinePlan& plan,
    const ExecBytecodeInfo& source,
    const InlineContext& callerContext,
    const RuntimeInliner& inliner,
    const std::vector<RuntimeInstruction>& instructions,
    const InlineFramePlan& framePlan
)
{
    PreparedSites prepared { .arguments = framePlan.arguments };
    prepared.sites.reserve(plan.callSites.size());

    uint32_t previousEnd = 0;
    for (size_t i = 0; i < plan.callSites.size(); ++i) {
        const auto& site = plan.callSites[i];

        auto insertion = PrepareSite(
            site, source, callerContext, inliner, instructions, framePlan.placements[i],
            prepared.arguments
        );
        if (!insertion.has_value() || insertion->oldBegin < previousEnd) {
            return std::nullopt;
        }
        previousEnd = insertion->oldEnd;
        prepared.sites.push_back(std::move(*insertion));
    }
    return prepared;
}

// Splice the prepared sites into the caller and record their new starts and size
// edits. Use the edits to patch the original caller's branches after assembly.
std::optional<AssembledBytecode> EmitBytecode(
    const Interpretation::Code& source,
    const std::vector<RuntimeInstruction>& instructions,
    PreparedSites& prepared
)
{
    auto& sites = prepared.sites;
    const auto& caller = prepared.arguments.caller;
    AssembledBytecode assembled;
    assembled.edits.reserve(sites.size());
    Emitter::Segment output;
    auto append = [&](const uint8_t* bytes, size_t size) {
        for (size_t i = 0; i < size; ++i) {
            output.AddW8(bytes[i]);
        }
    };
    auto site = sites.begin();
    for (const auto& instruction : instructions) {
        const auto begin      = output.Pos();
        const bool inlineCall = site != sites.end() && site->oldBegin == instruction.offset;
        const auto maxSize = inlineCall ? static_cast<uint64_t>(site->frameCode.entry.Size()) + site->body.bytecode.Size() +
                                              site->frameCode.restore.Size()
                                        : static_cast<uint64_t>(instruction.size) + (caller.topShiftBytes != 0 ? 3 : 0);
        if (maxSize >= static_cast<uint64_t>(std::numeric_limits<int32_t>::max() - begin)) {
            return std::nullopt;
        }
        if (inlineCall) {
            append(site->frameCode.entry.Data(), site->frameCode.entry.Size());
            site->bodyStart = static_cast<uint32_t>(output.Pos());
            append(site->body.bytecode.Data(), site->body.bytecode.Size());
            append(site->frameCode.restore.Data(), site->frameCode.restore.Size());
            ++site;
        } else {
            const bool setup = site != sites.end() && site->stackCall && instruction.offset >= site->stackCall->setupBegin;
            if (!setup && caller.topShiftBytes == 0 && caller.inlineArgumentShiftBytes == 0) {
                append(source.bytecode + instruction.offset, instruction.size);
            } else {
                const auto frame = setup ? caller.ForCallSetup(*site->incomingArgBase, site->stackCall->argumentSize) : caller;
                if (!EmitRelocatedInstruction(output, source, instruction, frame)) {
                    return std::nullopt;
                }
            }
        }
        const auto size = static_cast<uint32_t>(output.Pos() - begin);
        if (inlineCall || size != instruction.size) {
            assembled.edits.push_back({ instruction.offset, instruction.offset + instruction.size, size });
        }
    }
    ASSERT(site == sites.end());
    const auto branchPatches = PrepareBranchPatches(source, instructions, assembled.edits);
    if (!branchPatches.has_value()) {
        return std::nullopt;
    }
    assembled.bytecode = output.Finish();
    ApplyBranchPatches(assembled.bytecode.Data(), assembled.bytecode.Size(), *branchPatches);
    return assembled;
}

// Check the plan against the current caller, lay out inline frames, and prepare
// the replacement bytecode and metadata for Rebuild.
std::optional<PreparedInlining> PrepareInlining(const InlinePlan& plan, const RuntimeInliner& inliner)
{
    if (plan.callerFuh == nullptr || plan.callSites.empty()) {
        return std::nullopt;
    }

    auto* source        = plan.expectedBytecode;
    auto* currentCaller = plan.callerFuh->bytecode.load();
    if (source == nullptr || currentCaller != source || source->version != plan.expectedVersion ||
        source->ownerFuh != plan.callerFuh || source->code.bytecodeSize >= std::numeric_limits<int32_t>::max()) {
        return std::nullopt;
    }

    const auto callerContext = inliner.GetContext(*source);
    if (!callerContext) {
        return std::nullopt;
    }
    auto framePlan = PlanInlineFrames(*source, *callerContext, plan.callSites, inliner);
    if (!framePlan.has_value()) {
        return std::nullopt;
    }
    const auto instructions = DecodeRuntimeBytecode(source->code);
    if (!instructions.empty() && instructions.back().opcode >= RT::Opcode::OPCODE_NUM) {
        return std::nullopt;
    }
    auto sites = PrepareSites(plan, *source, *callerContext, inliner, instructions, *framePlan);
    if (!sites.has_value()) {
        return std::nullopt;
    }
    const auto& layout = framePlan->physicalFrame.layout;
    auto assembled = EmitBytecode(source->code, instructions, *sites);
    if (!assembled.has_value()) {
        return std::nullopt;
    }
    auto metadata = RelocateMetadata(*source, *callerContext, layout, *sites, *assembled);
    if (!metadata.has_value()) {
        return std::nullopt;
    }

    return PreparedInlining {
        .source      = source,
        .physicalFrame = framePlan->physicalFrame,
        .bytecode    = std::move(assembled->bytecode),
        .metadata    = std::move(*metadata),
        .edits       = std::move(assembled->edits),
    };
}

} // namespace

std::shared_ptr<const InlineContext> RuntimeInliner::GetContext(const ExecBytecodeInfo& bytecode) const
{
    if (bytecode.version == 0) {
        static const auto empty = std::make_shared<const InlineContext>();
        return empty;
    }

    std::lock_guard guard(mutex);
    const auto found = contexts.find(bytecode.ownerFuh);
    if (found == contexts.end() || found->second.bytecode != &bytecode) {
        return nullptr;
    }
    return found->second.context;
}

void RuntimeInliner::PublishContext(const ExecBytecodeInfo& bytecode, InlineContext context)
{
    ASSERT(bytecode.ownerFuh != nullptr && bytecode.version != 0);
    auto snapshot = std::make_shared<const InlineContext>(std::move(context));
    std::lock_guard guard(mutex);
    contexts.insert_or_assign(bytecode.ownerFuh, PublishedContext { &bytecode, std::move(snapshot) });
}

std::optional<RebuiltBytecode> RuntimeInliner::Rebuild(const InlinePlan& plan, Memory::Heap& heap) const
{
    auto prepared = PrepareInlining(plan, *this);
    if (!prepared.has_value()) {
        return std::nullopt;
    }

    auto* source            = prepared->source;
    const auto bytecodeSize = prepared->bytecode.Size();
    auto* newBytecode       = static_cast<uint8_t*>(heap.Allocate(bytecodeSize, alignof(uint8_t)));
    if (bytecodeSize != 0) {
        std::memcpy(newBytecode, prepared->bytecode.Data(), bytecodeSize);
    }
    auto& metadata = prepared->metadata;

    const auto& physicalFrame = prepared->physicalFrame;
    const auto& layout = physicalFrame.layout;

    auto bytecode = ExecBytecodeInfo {
        .code =
            Interpretation::Code {
                .bytecodeSize = bytecodeSize,
                .bytecode     = newBytecode,
            },
        .savedIRegs               = Interpretation::NonVolatileRegs(physicalFrame.savedIMask),
        .savedFRegs               = Interpretation::NonVolatileRegs(physicalFrame.savedFMask),
        .frameSize                = layout.frameSize,
        .staticFrameSize          = layout.staticFrameSize,
        .untypedSlotCount         = source->untypedSlotCount,
        .abiInfo                  = source->abiInfo,
        .gcInfo                   = std::move(metadata.gcInfo),
        .stackPtrsInfo            = std::move(metadata.stackPtrsInfo),
        .offsetsIndex             = std::move(metadata.offsetsIndex),
        .bcPositionsForExceptions = std::move(metadata.bcPositionsForExceptions),
        .exceptionRegions         = std::move(metadata.exceptionRegions),
        .inlineTraceFrames        = std::move(metadata.traceFrames),
        .inlineInfo               = std::move(metadata.inlineInfo),
        .inlineAreaSize           = layout.inlineAreaSize,
        .stackCallSites           = std::move(metadata.stackCallSites),
        .version                  = source->version,
        .ownerFuh                 = source->ownerFuh,
    };
    return RebuiltBytecode { std::move(bytecode), std::move(metadata.inlineContext), std::move(prepared->edits) };
}

} // namespace Cbc
