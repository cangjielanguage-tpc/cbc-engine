#pragma once

#include "cbc/offsets_index.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace Interpretation {

struct DynamicFunctionHandle;

struct InlineFrame {
    uint32_t begin;
    uint32_t end;
    const DynamicFunctionHandle* callee;
    uint64_t calleeVersion;
    std::optional<size_t> parent; // No index means the physical frame.
    uint32_t callerCbcOffset;    // The original instruction in the logical caller.
    std::optional<uint32_t> callerSourcePos;
    Cbc::InstructionOffsetsIndex offsetsIndex;
    std::vector<std::pair<uint32_t, uint32_t>> sourcePositions;
    Utils::Vector<uint32_t> refOffsets; // Byte offsets from the physical frame's static bottom.
};

class InlineContext {
public:
    std::optional<size_t> FindOwner(uint32_t instructionPos) const;
    size_t Size() const { return frames.size(); }
    const InlineFrame& Get(size_t index) const { return frames[index]; }

    template <typename Visitor> void VisitRefOffsets(uint32_t instructionPos, Visitor visit) const
    {
        auto owner = FindOwner(instructionPos);
        while (owner) {
            const auto& frame = Get(*owner);
            for (auto offset : frame.refOffsets) {
                visit(offset);
            }
            owner = frame.parent;
        }
    }

    void Relocate(const std::vector<Cbc::RewrittenCodeEdit>& edits, uint32_t rtBase, uint32_t refOffsetShift);
    void AttachSubtree(InlineFrame frame, InlineContext children);

private:
    // Parents precede their children. Siblings have disjoint body ranges.
    std::vector<InlineFrame> frames;
};

} // namespace Interpretation
