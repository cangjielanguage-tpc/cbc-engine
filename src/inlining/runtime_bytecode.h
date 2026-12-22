#pragma once

#include "cbc/isa_rt.h"
#include "cbc/offsets_index.h"
#include "inlining/runtime_frame.h"
#include "interpreter/code.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace Cbc {

// DIRECT_CALL_2I is encoded as a one-byte opcode followed by the callee address.
inline constexpr uint32_t DIRECT_CALL_2I_SIZE = 1 + sizeof(uint64_t);

namespace Emitter {
class Segment;
}

struct RuntimeInstruction {
    RT::Opcode opcode;
    uint32_t offset;
    uint32_t size;
};

enum class InlineBodyIssue { Empty, InvalidOpcode, CallerOnly, InvalidTerminator };

struct InlineBodyRejection {
    InlineBodyIssue issue;
    RuntimeInstruction instruction {}; // Not used for Empty.
};

// Check for a nonempty body ending in RET or THROW with instructions that can use the inline frame.
std::optional<InlineBodyRejection> FindInlineBodyRejection(const std::vector<RuntimeInstruction>& instructions);

struct BranchPatch {
    RT::Opcode opcode;
    uint32_t offset;
    uint32_t size;
    int64_t operand;
};

std::vector<RuntimeInstruction> DecodeRuntimeBytecode(const Interpretation::Code& code);

bool IsRuntimeBranch(RT::Opcode opcode);

bool FitsBranchDelta(RT::Opcode opcode, int64_t delta);

// Relocate branch positions and targets through the edits, then recompute each
// displacement from the end of the relocated instruction.
// Return nullopt if relocation or encoding fails. The bytecode is not modified.
std::optional<std::vector<BranchPatch>> PrepareBranchPatches(
    const Interpretation::Code& code,
    const std::vector<RuntimeInstruction>& instructions,
    const std::vector<RewrittenCodeEdit>& edits
);

// Apply prepared patches in place without changing instruction sizes.
// Update only the displacement, preserving the other encoded fields.
void ApplyBranchPatches(uint8_t* bytecode, uint32_t bytecodeSize, const std::vector<BranchPatch>& patches);

struct RelocatedInlineBody {
    Utils::Vector<uint8_t> bytecode;
    std::vector<RewrittenCodeEdit> edits;
};

// Relocate the callee's RT bytecode to its assigned frame area. Route every RET to the end
// of the relocated body, where the caller will append the inline epilogue.
// Record instruction size changes to retarget branches and relocate metadata.
// The callee body must have already passed FindInlineBodyRejection.
// Return nullopt if an operand or branch cannot be encoded.
std::optional<RelocatedInlineBody> RelocateInlineBody(
    const Interpretation::Code& code,
    const std::vector<RuntimeInstruction>& instructions,
    const FrameRelocation& frame
);

// Rebase frame operands, widening frame access
// instructions as needed. Return false if a frame or argument operand cannot
// be encoded. Branch displacements are patched after assembly.
bool EmitRelocatedInstruction(
    Emitter::Segment& output,
    const Interpretation::Code& code,
    const RuntimeInstruction& instruction,
    const FrameRelocation& frame
);

} // namespace Cbc
