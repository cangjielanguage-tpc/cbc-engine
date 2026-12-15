#pragma once

#include "cbc/isa_rt.h"
#include "cbc/offsets_index.h"
#include "interpreter/code.h"
#include "interpreter/literals.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace Cbc {

namespace Emitter {
class Segment;
}

struct RuntimeInstruction {
    RT::Opcode opcode;
    uint32_t offset;
    uint32_t size;
};

struct BranchPatch {
    RT::Opcode opcode;
    RT::Opcode newOpcode;
    uint32_t offset;
    int64_t operand;
};

std::vector<RuntimeInstruction> DecodeRuntimeBytecode(const Interpretation::Code& code);

bool IsRuntimeBranch(RT::Opcode opcode);

bool FitsBranchDelta(RT::Opcode opcode, int64_t delta);

// Relocate branch positions and targets through the edits, then recompute each
// displacement from the end of the relocated instruction. Use a literal when
// required without overwriting an existing entry that may be shared.
// Return nullopt if relocation or encoding fails. The bytecode is not modified.
std::optional<std::vector<BranchPatch>> PrepareBranchPatches(
    const Interpretation::Code& code,
    const std::vector<RuntimeInstruction>& instructions,
    const std::vector<RewrittenCodeEdit>& edits,
    uint32_t literalBase,
    std::vector<Interpretation::Literal>& literals
);

// Apply prepared patches in place without changing instruction sizes.
// Update the opcode and the branch operand (a displacement or a literal index),
// preserving the other encoded fields.
void ApplyBranchPatches(uint8_t* bytecode, uint32_t bytecodeSize, const std::vector<BranchPatch>& patches);

// Check for a nonempty body ending in RET or THROW with instructions that can use the inline frame.
bool IsSupportedBody(const std::vector<RuntimeInstruction>& instructions);

struct RelocatedInlineBody {
    Utils::Vector<uint8_t> bytecode;
    std::vector<RewrittenCodeEdit> edits;
};

struct StackArgumentRelocation {
    // Arguments for real calls keep their offsets in the scratch area.
    // setupBase redirects only the setup of the call being inlined.
    uint32_t scratchSize = 0;
    uint32_t inlineShift = 0;
    uint32_t setupBase = 0;
    uint32_t sourceSize = UINT16_MAX + 1U;
    uint32_t setupSize = 0;
};

// Relocate the callee's RT bytecode to its assigned frame area and rebase its
// literal indices into the caller's merged table. Route every RET to the end
// of the relocated body, where the caller will append the inline epilogue.
// Record instruction size changes to retarget branches and relocate metadata.
// Return nullopt if a relocated branch cannot be encoded.
std::optional<RelocatedInlineBody> RelocateInlineBody(
    const Interpretation::Code& code,
    const std::vector<RuntimeInstruction>& instructions,
    uint32_t frameShift,
    uint32_t literalBase,
    std::vector<Interpretation::Literal>& literals,
    StackArgumentRelocation args = {}
);

// Rebase frame operands and ordinary literal indices, widening frame access
// instructions as needed. Return false if a stack argument operand cannot
// be encoded. Branch displacements are patched after assembly.
bool EmitRelocatedInstruction(
    Emitter::Segment& output,
    const Interpretation::Code& code,
    const RuntimeInstruction& instruction,
    uint32_t frameShift,
    uint32_t literalBase,
    StackArgumentRelocation args = {}
);

} // namespace Cbc
