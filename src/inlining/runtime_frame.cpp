#include "runtime_frame.h"

#include "cbc/frame.h"
#include "inlining/inline_plan.h"
#include "interpreter/code.h"
#include "utils/math.h"

#include <algorithm>
#include <bitset>
#include <limits>
#include <unordered_map>

namespace Cbc {

namespace {

InlineFramePlacement PlaceInlineFrame(
    const ExpandedFrameLayout& layout,
    const Interpretation::ExecBytecodeInfo& callee,
    uint32_t areaOffset,
    uint16_t callerIMask,
    uint16_t callerFMask,
    bool dedicated
)
{
    const auto frameShift = layout.staticFrameSize - layout.inlineAreaSize + areaOffset;
    std::array<int32_t, IReg::COUNT> iRegSaveOffsets {};
    std::array<int32_t, FReg::COUNT> fRegSaveOffsets {};
    auto offset = -static_cast<int64_t>(frameShift);
    // Reserve the callee's full save area in trampoline order.
    for (auto regs = callee.savedIRegs; !regs.IsEmpty();) {
        const auto reg  = regs.ExtractReg();
        offset         -= STACK_SLOT_SIZE;
        if ((callerIMask & (1U << reg)) != 0) {
            iRegSaveOffsets[reg] = static_cast<int32_t>(offset);
        }
    }
    for (auto regs = callee.savedFRegs; !regs.IsEmpty();) {
        const auto reg  = regs.ExtractReg();
        offset         -= STACK_SLOT_SIZE;
        if ((callerFMask & (1U << reg)) != 0) {
            fRegSaveOffsets[reg] = static_cast<int32_t>(offset);
        }
    }
    const auto localsOffset = static_cast<int32_t>(-static_cast<int64_t>(frameShift) - callee.staticFrameSize);
    return InlineFramePlacement {
        .frameShift      = frameShift, // shift for slots
        .gcSlotByteShift = layout.inlineAreaSize - areaOffset - callee.staticFrameSize,
        .iRegSaveOffsets = iRegSaveOffsets,
        .fRegSaveOffsets = fRegSaveOffsets,
        .localsOffset    = localsOffset,
        .localsSize      = static_cast<uint32_t>(offset - localsOffset),
        .clearOnReturn   = dedicated,
    };
}

} // namespace

std::optional<ExpandedFrameLayout> ExpandFrame(
    const Interpretation::ExecBytecodeInfo& caller, uint32_t requiredInlineAreaSize, uint32_t addedSaveSize
)
{
    if (caller.staticFrameSize > caller.frameSize) {
        return std::nullopt;
    }

    const auto alignment = Cbc::FRAME_ALIGNMENT;
    const auto maxSize   = std::numeric_limits<uint32_t>::max();
    if (requiredInlineAreaSize > maxSize - (alignment - 1U) || addedSaveSize > maxSize - (alignment - 1U)) {
        return std::nullopt;
    }

    const auto inlineAreaSize  = MathUtils::AlignUp(requiredInlineAreaSize, alignment);
    const auto callerSlotShift = MathUtils::AlignUp(addedSaveSize, alignment);
    if (inlineAreaSize > maxSize - caller.frameSize || callerSlotShift > maxSize - caller.frameSize - inlineAreaSize) {
        return std::nullopt;
    }

    const auto growth = inlineAreaSize + callerSlotShift;
    return ExpandedFrameLayout {
        .frameSize       = caller.frameSize + growth,
        .staticFrameSize = caller.staticFrameSize + growth,
        .inlineAreaSize  = inlineAreaSize,
        .callerSlotShift = callerSlotShift,
    };
}

std::optional<InlineFramePlan> PlanInlineFrames(
    const Interpretation::ExecBytecodeInfo& caller, const std::vector<InlineCallSite>& sites
)
{
    const auto callerIMask     = caller.savedIRegs.Mask();
    const auto callerFMask     = caller.savedFRegs.Mask();
    auto mergedIMask           = callerIMask;
    auto mergedFMask           = callerFMask;
    uint32_t sharedAreaSize = 0;  // static frame size among callees that reuse the shared area.
    uint32_t dedicatedAreaSize = 0;  // sum of static frame sizes, counted once per dedicated callee version.
    std::unordered_map<const Interpretation::ExecBytecodeInfo*, uint32_t> dedicatedFrameOffsets;
    for (const auto& site : sites) {
        const auto* callee = site.expectedCalleeBytecode;
        if (callee == nullptr) {
            return std::nullopt;
        }
        if (!callee->gcInfo.positionalInfo.Empty() && !callee->gcInfo.refOffsets.Empty()) {
            // Frame-wide roots cannot overlap a different layout.
            if (dedicatedFrameOffsets.try_emplace(callee, dedicatedAreaSize).second) {
                if (callee->staticFrameSize > std::numeric_limits<uint32_t>::max() - dedicatedAreaSize) {
                    return std::nullopt;
                }
                dedicatedAreaSize += callee->staticFrameSize;
            }
        } else {
            sharedAreaSize = std::max(sharedAreaSize, callee->staticFrameSize);
        }
        mergedIMask |= callee->savedIRegs.Mask();
        mergedFMask |= callee->savedFRegs.Mask();
    }

    // Grow the caller frame for inline storage and newly saved registers.
    if (sharedAreaSize > std::numeric_limits<uint32_t>::max() - dedicatedAreaSize) {
        return std::nullopt;
    }
    using RegMask = std::bitset<Interpretation::NonVolatileRegs::REGS_MAX_NUM>;
    const auto addedSaveSize =
        (RegMask(mergedIMask ^ callerIMask).count() + RegMask(mergedFMask ^ callerFMask).count()) * STACK_SLOT_SIZE;
    const auto requiredAreaSize = dedicatedAreaSize + sharedAreaSize;
    const auto layout           = ExpandFrame(caller, requiredAreaSize, addedSaveSize);
    // The lowest used inline slot must fit in a signed frame-relative offset.
    if (!layout.has_value() ||
        -(static_cast<int64_t>(caller.staticFrameSize) + layout->callerSlotShift + requiredAreaSize) <
            std::numeric_limits<int32_t>::min()) {
        return std::nullopt;
    }

    // Keep placements in call-site order. The shared area follows the dedicated areas.
    InlineFramePlan plan { .layout = *layout, .savedIMask = mergedIMask, .savedFMask = mergedFMask };
    plan.placements.reserve(sites.size());
    for (const auto& site : sites) {
        const auto dedicated         = dedicatedFrameOffsets.find(site.expectedCalleeBytecode);
        const bool hasDedicatedFrame = dedicated != dedicatedFrameOffsets.end();
        const auto areaOffset        = hasDedicatedFrame ? dedicated->second : dedicatedAreaSize;
        plan.placements.push_back(PlaceInlineFrame(
            *layout, *site.expectedCalleeBytecode, areaOffset, callerIMask, callerFMask, hasDedicatedFrame
        ));
    }
    // Rebase frame-wide GC roots to the bottom of the expanded static frame.
    for (const auto& [callee, areaOffset] : dedicatedFrameOffsets) {
        const auto shift = layout->inlineAreaSize - areaOffset - callee->staticFrameSize;
        for (auto offset : callee->gcInfo.refOffsets) {
            plan.inlineRefOffsets.PushBack(shift + offset);
        }
    }
    return plan;
}

} // namespace Cbc
