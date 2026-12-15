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
    const std::vector<InlineCallSite>& sites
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
    const auto layout = ExpandFrame(caller, requiredGrowth, addedSaveSize);
    if (!layout) {
        return std::nullopt;
    }
    const auto availableArea = reusableArea + layout->inlineAreaGrowth;
    // The lowest used inline slot must fit in a signed frame-relative offset.
    const auto deepestOffset = static_cast<int64_t>(layout->staticFrameSize - availableArea) + sharedAreaSize;
    if (-deepestOffset < std::numeric_limits<int32_t>::min()) {
        return std::nullopt;
    }

    InlineFramePlan plan { .physicalFrame = { .layout = *layout, .savedIMask = mergedIMask, .savedFMask = mergedFMask } };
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
