#pragma once

#include "cbc/isa.h"

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace Interpretation {
struct ExecBytecodeInfo;
struct StackCallSite;
}

namespace Cbc {

struct InlineCallSite;
class InlineContext;
class RuntimeInliner;

struct ExpandedFrameLayout {
    uint32_t frameSize;
    uint32_t staticFrameSize;
    uint32_t inlineAreaSize;   // Total space below the physical caller's own locals.
    uint32_t inlineAreaGrowth; // Space added below the previous version's static bottom.
    uint32_t callerSlotShift;
};

struct InlineFramePlacement {
    uint32_t frameShift;      // Distance from the caller's frame top to this inline frame.
    uint32_t gcSlotByteShift; // Distance from the new static frame bottom to the callee's bottom.
    // Offsets from the caller's frame top. Zero means this register needs no inline save.
    std::array<int32_t, IReg::COUNT> iRegSaveOffsets;
    std::array<int32_t, FReg::COUNT> fRegSaveOffsets;
    int32_t localsOffset;
    uint32_t localsSize;
};

struct PhysicalFramePlan {
    ExpandedFrameLayout layout;
    uint16_t savedIMask;
    uint16_t savedFMask;
};

struct ArgumentLayout {
    uint32_t oldScratchSize;
    uint32_t oldDynamicSize;
    uint32_t scratchSize;
    uint32_t inlineSize;
    uint32_t callerShift;
};

struct InlineFramePlan {
    ArgumentLayout arguments;
    PhysicalFramePlan physicalFrame;
    std::vector<InlineFramePlacement> placements; // In call-site order.
};

// Reserve space above the caller's slots for new saves and below them for inline bodies.
std::optional<ExpandedFrameLayout> ExpandFrame(
    const Interpretation::ExecBytecodeInfo& caller, uint32_t requiredInlineAreaGrowth, uint32_t addedSaveSize = 0
);

// Size the shared inline area and compute each site's placement in the caller frame.
std::optional<InlineFramePlan> PlanInlineFrames(
    const Interpretation::ExecBytecodeInfo& caller,
    const InlineContext& callerContext,
    const std::vector<InlineCallSite>& sites,
    const RuntimeInliner& inliner
);

const Interpretation::StackCallSite* FindStackCall(const Interpretation::ExecBytecodeInfo& bytecode, uint32_t callPos);
uint32_t GetScratchSize(const Interpretation::ExecBytecodeInfo& bytecode, const InlineContext& context);

} // namespace Cbc
