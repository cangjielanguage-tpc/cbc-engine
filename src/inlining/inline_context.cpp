#include "inline_context.h"

#include "inlining/runtime_frame.h"
#include "interpreter/code.h"

#include <algorithm>

namespace Cbc {

std::optional<size_t> InlineContext::FindOwner(uint32_t instructionPos) const
{
    for (size_t i = frames.size(); i != 0; --i) {
        const auto& frame = frames[i - 1];
        if (frame.begin <= instructionPos && instructionPos < frame.end) {
            return i - 1;
        }
    }
    return std::nullopt;
}

std::optional<uint32_t> InlineContext::FindContainingCbcOffset(
    const Interpretation::ExecBytecodeInfo& bytecode, uint32_t instructionPos
) const
{
    const auto owner = FindOwner(instructionPos);
    const auto& offsets = owner ? Get(*owner).offsetsIndex : bytecode.offsetsIndex;
    return offsets.FindContainingCbcOffset(instructionPos);
}

std::optional<uint32_t> InlineContext::FindSourcePosition(
    const Interpretation::ExecBytecodeInfo& bytecode, uint32_t rtPos
) const
{
    const auto owner = rtPos == 0 ? std::nullopt : FindOwner(rtPos - 1);
    const auto& positions = owner ? Get(*owner).sourcePositions : bytecode.bcPositionsForExceptions;
    const auto found = std::lower_bound(positions.begin(), positions.end(), rtPos, [](const auto& entry, uint32_t pos) {
        return entry.first < pos;
    });
    return found != positions.end() && found->first == rtPos ? std::optional<uint32_t>(found->second) : std::nullopt;
}

std::vector<Interpretation::RtExceptionRegion> RelocateRegions(
    std::vector<Interpretation::RtExceptionRegion> regions, const std::vector<RewrittenCodeEdit>& edits, uint32_t base
)
{
    for (auto& region : regions) {
        for (auto* offset : { &region.start, &region.end, &region.target }) {
            const auto relocated = RelocateRewrittenPosition(*offset, edits);
            ASSERTION(relocated.has_value(), "Exception region points inside a replaced instruction");
            *offset = *relocated + base;
        }
    }
    return regions;
}

void InlineContext::Relocate(const std::vector<RewrittenCodeEdit>& edits, uint32_t rtBase)
{
    const auto relocate = [&](uint32_t position) {
        const auto relocated = Cbc::RelocateRewrittenPosition(position, edits);
        ASSERTION(relocated.has_value(), "Inline position points inside a replaced instruction");
        return *relocated + rtBase;
    };
    for (auto& frame : frames) {
        frame.begin = relocate(frame.begin);
        frame.end = relocate(frame.end);
        frame.offsetsIndex = frame.offsetsIndex.RelocateRewrittenOffsets(edits, rtBase);
        frame.exceptionRegions = RelocateRegions(std::move(frame.exceptionRegions), edits, rtBase);
        for (auto& entry : frame.sourcePositions) {
            entry.first = relocate(entry.first);
        }
    }
}

bool InlineContext::RelocateFrame(const FrameRelocation& relocation)
{
    for (auto& frame : frames) {
        for (auto* offsets : { &frame.saves.iRegSaveOffsets, &frame.saves.fRegSaveOffsets }) {
            for (auto& offset : *offsets) {
                if (offset == 0) {
                    continue;
                }
                const auto shifted = relocation.FrameOffset(offset);
                if (!shifted) {
                    return false;
                }
                offset = *shifted;
            }
        }
        if (frame.incomingArgBase && !relocation.RelocateArgument(*frame.incomingArgBase, 1)) {
            return false;
        }
    }
    return true;
}

void InlineContext::AttachSubtree(InlineFrame frame, InlineContext children)
{
    const auto rootIndex = frames.size();
    ASSERT(!frame.parent || *frame.parent < rootIndex);
    frames.push_back(std::move(frame));
    for (auto& child : children.frames) {
        child.parent = child.parent ? rootIndex + 1 + *child.parent : rootIndex;
        frames.push_back(std::move(child));
    }
}

} // namespace Cbc
