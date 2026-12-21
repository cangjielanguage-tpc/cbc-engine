#pragma once

#include "cbc/isa.h"

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace Interpretation {
struct ExecBytecodeInfo;
struct Resource;
struct StackCallSite;
}

namespace Cbc {

struct InlineCallSite;
class InlineContext;
class RuntimeInliner;

// One transform per source frame. All distances are bytes; only GCSlot
// and slot resources use indices relative to the static bottom.
struct FrameRelocation {
    uint32_t topShiftBytes = 0;
    uint32_t staticBottomShiftBytes = 0;
    uint32_t inlineArgumentShiftBytes = 0;
    uint32_t scratchSize = 0;
    uint32_t sourceSize = 0; // Original dynamic area including scratch.
    uint32_t setupBase = 0;
    uint32_t setupSize = UINT16_MAX + 1U;

    std::optional<int32_t> FrameOffset(int32_t offset) const;
    uint32_t GCOffset(uint32_t offset) const { return offset + staticBottomShiftBytes; }
    uint32_t GCSlot(uint32_t slot) const;
    Interpretation::Resource RelocateResource(Interpretation::Resource resource) const;
    uint32_t ArgumentBase(uint32_t offset) const;
    uint32_t ArgumentLimit(uint32_t offset) const;
    bool RelocateArgument(uint16_t& offset, uint32_t width) const;

    // Only the selected call's setup moves out of scratch. Existing inline
    // arguments still use their original boundary and shift.
    FrameRelocation ForCallSetup(uint32_t base, uint32_t size) const;
};

struct ExpandedFrameLayout {
    uint32_t frameSize;
    uint32_t staticFrameSize;
    uint32_t inlineAreaSize;   // Total space below the physical caller's own locals.
    uint32_t inlineAreaGrowth; // Space added below the previous version's static bottom.
    uint32_t callerSlotShift;
};

struct InlineFramePlacement {
    FrameRelocation relocation;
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
    FrameRelocation caller;
    uint32_t scratchSize;
    uint32_t inlineSize;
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
