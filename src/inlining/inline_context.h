#pragma once

#include "cbc/offsets_index.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace Interpretation {

struct DynamicFunctionHandle;
struct ExecBytecodeInfo;

} // namespace Interpretation

namespace Cbc {

struct InlineFrame {
    uint32_t begin;
    uint32_t end;
    const Interpretation::DynamicFunctionHandle* callee;
    uint64_t calleeVersion;
    std::optional<size_t> parent; // No index means the physical frame.
    uint32_t callerCbcOffset;    // The original instruction in the logical caller.
    std::optional<uint32_t> callerSourcePos;
    InstructionOffsetsIndex offsetsIndex;
    std::vector<std::pair<uint32_t, uint32_t>> sourcePositions;
    std::vector<int32_t> iRegSaveOffsets;
    std::vector<int32_t> fRegSaveOffsets;
};

class InlineContext {
public:
    std::optional<size_t> FindOwner(uint32_t instructionPos) const;
    size_t Size() const { return frames.size(); }
    const InlineFrame& Get(size_t index) const { return frames[index]; }

    std::optional<uint32_t> FindContainingCbcOffset(
        const Interpretation::ExecBytecodeInfo& bytecode, uint32_t instructionPos
    ) const;
    std::optional<uint32_t> FindSourcePosition(const Interpretation::ExecBytecodeInfo& bytecode, uint32_t rtPos) const;
    void Relocate(const std::vector<RewrittenCodeEdit>& edits, uint32_t rtBase);
    void ShiftSaveOffsets(uint32_t frameShift);
    void AttachSubtree(InlineFrame frame, InlineContext children);

private:
    // Parents precede their children. Siblings have disjoint body ranges.
    std::vector<InlineFrame> frames;
};

} // namespace Cbc
