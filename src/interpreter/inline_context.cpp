#include "inline_context.h"

namespace Interpretation {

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

void InlineContext::Relocate(
    const std::vector<Cbc::RewrittenCodeEdit>& edits, uint32_t rtBase, uint32_t refOffsetShift
)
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
        for (auto& entry : frame.sourcePositions) {
            entry.first = relocate(entry.first);
        }
        for (auto& offset : frame.refOffsets) {
            offset += refOffsetShift;
        }
    }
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

} // namespace Interpretation
