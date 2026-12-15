#include "runtime_frame.h"

#include "cbc/frame.h"
#include "inlining/inline_context.h"
#include "inlining/inline_plan.h"
#include "inlining/runtime_inliner.h"
#include "interpreter/code.h"
#include "utils/math.h"

#include <algorithm>
#include <bitset>
#include <limits>

namespace Cbc {

using Interpretation::ExecBytecodeInfo;
using Interpretation::StackCallSite;

const StackCallSite* FindStackCall(const ExecBytecodeInfo& bytecode, uint32_t callPos)
{
    const auto& sites = bytecode.stackCallSites;
    const auto it = std::lower_bound(sites.begin(), sites.end(), callPos, [](const auto& site, uint32_t pos) {
        return site.callPos < pos;
    });
    return it != sites.end() && it->callPos == callPos ? &*it : nullptr;
}

uint32_t GetScratchSize(const ExecBytecodeInfo& bytecode, const InlineContext& context)
{
    ASSERT(bytecode.staticFrameSize <= bytecode.frameSize);
    ASSERT(context.inlineArgumentSize <= bytecode.frameSize - bytecode.staticFrameSize);
    return bytecode.frameSize - bytecode.staticFrameSize - context.inlineArgumentSize;
}

namespace {

InlineFramePlacement PlaceInlineFrame(
    const ExpandedFrameLayout& layout,
    const Interpretation::ExecBytecodeInfo& callee,
    uint32_t availableAreaSize,
    uint16_t inlineIMask,
    uint16_t inlineFMask
)
{
    const auto frameShift = layout.staticFrameSize - availableAreaSize;
    std::array<int32_t, IReg::COUNT> iRegSaveOffsets {};
    std::array<int32_t, FReg::COUNT> fRegSaveOffsets {};
    auto offset = -static_cast<int64_t>(frameShift);
    // Reserve the callee's full save area in trampoline order.
    for (auto regs = callee.savedIRegs; !regs.IsEmpty();) {
        const auto reg  = regs.ExtractReg();
        offset         -= STACK_SLOT_SIZE;
        if ((inlineIMask & (1U << reg)) != 0) {
            iRegSaveOffsets[reg] = static_cast<int32_t>(offset);
        }
    }
    for (auto regs = callee.savedFRegs; !regs.IsEmpty();) {
        const auto reg  = regs.ExtractReg();
        offset         -= STACK_SLOT_SIZE;
        if ((inlineFMask & (1U << reg)) != 0) {
            fRegSaveOffsets[reg] = static_cast<int32_t>(offset);
        }
    }
    const auto localsOffset = static_cast<int32_t>(-static_cast<int64_t>(frameShift) - callee.staticFrameSize);
    return InlineFramePlacement {
        .frameShift      = frameShift, // shift for slots
        .gcSlotByteShift = availableAreaSize - callee.staticFrameSize,
        .iRegSaveOffsets = iRegSaveOffsets,
        .fRegSaveOffsets = fRegSaveOffsets,
        .localsOffset    = localsOffset,
        .localsSize      = static_cast<uint32_t>(offset - localsOffset),
    };
}

std::optional<ArgumentLayout> PlanArguments(
    const ExecBytecodeInfo& source, const InlineContext& callerContext,
    const std::vector<InlineCallSite>& sites, const RuntimeInliner& inliner, ExpandedFrameLayout& layout
)
{
    const auto oldScratch = GetScratchSize(source, callerContext);
    uint64_t scratch = oldScratch;
    uint32_t inlineGrowth = 0;
    for (const auto& site : sites) {
        const auto& callee = *site.expectedCalleeBytecode;
        const auto calleeContext = inliner.GetContext(callee);
        if (!calleeContext) {
            return std::nullopt;
        }
        scratch = std::max(scratch, uint64_t(GetScratchSize(callee, *calleeContext)));
        const auto* call = FindStackCall(source, site.runtimeCallSiteOffset);
        const auto incomingSize = call ? call->argumentSize : 0;
        const auto areaSize = uint64_t(calleeContext->inlineArgumentSize) + incomingSize;
        if (areaSize > UINT16_MAX + 1U) {
            return std::nullopt;
        }
        const auto requiredSize = MathUtils::AlignUp(static_cast<uint32_t>(areaSize), FRAME_ALIGNMENT);
        auto reusableSize = callerContext.inlineArgumentSize;
        // Earlier insertions on other paths may reuse these slots. Active
        // ancestors determine the upper end of the area available here.
        auto owner = callerContext.FindOwner(site.runtimeCallSiteOffset);
        while (owner) {
            const auto& frame = callerContext.Get(*owner);
            if (frame.incomingArgBase) {
                ASSERT(*frame.incomingArgBase >= oldScratch);
                reusableSize = std::min(reusableSize, *frame.incomingArgBase - oldScratch);
            }
            owner = frame.parent;
        }
        inlineGrowth = std::max(inlineGrowth, std::max(requiredSize, reusableSize) - reusableSize);
    }
    // Keep a common outgoing area at sp for real calls. Previously inserted
    // argument areas stay above the shared space needed by this batch.
    const auto remainder = (uint64_t(layout.staticFrameSize) + scratch) % FRAME_ALIGNMENT;
    scratch += (FRAME_ALIGNMENT - remainder) % FRAME_ALIGNMENT;
    const auto inlineSize = uint64_t(callerContext.inlineArgumentSize) + inlineGrowth;
    const auto dynamicSize = scratch + inlineSize;
    if (dynamicSize > UINT16_MAX + 1U ||
        dynamicSize > std::numeric_limits<uint32_t>::max() - layout.staticFrameSize) {
        return std::nullopt;
    }
    layout.frameSize = layout.staticFrameSize + static_cast<uint32_t>(dynamicSize);
    return ArgumentLayout { oldScratch, source.frameSize - source.staticFrameSize, static_cast<uint32_t>(scratch),
                           static_cast<uint32_t>(inlineSize), static_cast<uint32_t>(scratch - oldScratch + inlineGrowth) };
}

} // namespace

std::optional<ExpandedFrameLayout> ExpandFrame(
    const Interpretation::ExecBytecodeInfo& caller, uint32_t requiredInlineAreaGrowth, uint32_t addedSaveSize
)
{
    if (caller.staticFrameSize > caller.frameSize || caller.inlineAreaSize > caller.staticFrameSize) {
        return std::nullopt;
    }

    const auto alignment = Cbc::FRAME_ALIGNMENT;
    const auto maxSize   = std::numeric_limits<uint32_t>::max();
    if (requiredInlineAreaGrowth > maxSize - (alignment - 1U) || addedSaveSize > maxSize - (alignment - 1U)) {
        return std::nullopt;
    }

    const auto inlineAreaGrowth = MathUtils::AlignUp(requiredInlineAreaGrowth, alignment);
    const auto callerSlotShift  = MathUtils::AlignUp(addedSaveSize, alignment);
    if (inlineAreaGrowth > maxSize - caller.frameSize || callerSlotShift > maxSize - caller.frameSize - inlineAreaGrowth) {
        return std::nullopt;
    }

    const auto growth = inlineAreaGrowth + callerSlotShift;
    return ExpandedFrameLayout {
        .frameSize        = caller.frameSize + growth,
        .staticFrameSize  = caller.staticFrameSize + growth,
        .inlineAreaSize   = caller.inlineAreaSize + inlineAreaGrowth,
        .inlineAreaGrowth = inlineAreaGrowth,
        .callerSlotShift  = callerSlotShift,
    };
}

std::optional<InlineFramePlan> PlanInlineFrames(
    const Interpretation::ExecBytecodeInfo& caller,
    const InlineContext& callerContext,
    const std::vector<InlineCallSite>& sites,
    const RuntimeInliner& inliner
)
{
    const auto callerIMask  = caller.savedIRegs.Mask();
    const auto callerFMask  = caller.savedFRegs.Mask();
    auto mergedIMask        = callerIMask;
    auto mergedFMask        = callerFMask;
    uint32_t sharedAreaSize = 0;
    bool hasNestedSite      = false;
    for (const auto& site : sites) {
        const auto* callee = site.expectedCalleeBytecode;
        if (callee == nullptr) {
            return std::nullopt;
        }
        sharedAreaSize = std::max(sharedAreaSize, callee->staticFrameSize);
        hasNestedSite |= callerContext.FindOwner(site.runtimeCallSiteOffset).has_value();
        if (promoteCallerSaves) {
            mergedIMask |= callee->savedIRegs.Mask();
            mergedFMask |= callee->savedFRegs.Mask();
        }
    }

    // A site inside an existing inline body can run while its ancestors' slots are live.
    // Use a fresh shared area for this plan if it contains such a site.
    const auto reusableArea   = hasNestedSite ? 0U : caller.inlineAreaSize;
    const auto requiredGrowth = std::max(sharedAreaSize, reusableArea) - reusableArea;
    using RegMask = std::bitset<Interpretation::NonVolatileRegs::REGS_MAX_NUM>;
    const auto addedSaveSize =
        (RegMask(mergedIMask ^ callerIMask).count() + RegMask(mergedFMask ^ callerFMask).count()) * STACK_SLOT_SIZE;
    auto layout = ExpandFrame(caller, requiredGrowth, addedSaveSize);
    if (!layout) {
        return std::nullopt;
    }
    const auto availableArea = reusableArea + layout->inlineAreaGrowth;
    // The lowest used inline slot must fit in a signed frame-relative offset.
    const auto deepestOffset = static_cast<int64_t>(layout->staticFrameSize - availableArea) + sharedAreaSize;
    if (-deepestOffset < std::numeric_limits<int32_t>::min()) {
        return std::nullopt;
    }

    const auto arguments = PlanArguments(caller, callerContext, sites, inliner, *layout);
    if (!arguments) {
        return std::nullopt;
    }
    InlineFramePlan plan {
        .arguments = *arguments,
        .physicalFrame = { .layout = *layout, .savedIMask = mergedIMask, .savedFMask = mergedFMask },
    };
    plan.placements.reserve(sites.size());
    const auto inlineIMask = promoteCallerSaves ? callerIMask : std::numeric_limits<uint16_t>::max();
    const auto inlineFMask = promoteCallerSaves ? callerFMask : std::numeric_limits<uint16_t>::max();
    for (const auto& site : sites) {
        plan.placements.push_back(
            PlaceInlineFrame(*layout, *site.expectedCalleeBytecode, availableArea, inlineIMask, inlineFMask)
        );
    }
    return plan;
}

} // namespace Cbc
