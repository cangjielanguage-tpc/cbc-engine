#pragma once

#include <cstdint>

namespace Stream {
class Output;
}

namespace Engine {
class Session;
}

namespace Interpretation {
struct DynamicFunctionHandle;
struct ExecBytecodeInfo;
}

namespace Cbc {

constexpr uint32_t MAX_CODE_SIZE = 8 * 1024;

enum class InlineRejectionReason {
    NONE,
    RECURSION,
    MISSING_BYTECODE,
    TOO_LARGE,
    UNSUPPORTED_INSTRUCTION,
};

bool WouldInlineRecursively(
    const Interpretation::ExecBytecodeInfo& caller, uint32_t callPos, const Interpretation::ExecBytecodeInfo& callee
);

// Filter out callees that this inliner cannot handle before building the plan.
InlineRejectionReason CheckInlineEligibility(
    Engine::Session& session,
    const Interpretation::ExecBytecodeInfo& caller,
    uint32_t callPos,
    Interpretation::DynamicFunctionHandle* calleeFuh,
    Interpretation::ExecBytecodeInfo* expectedCalleeBytecode
);

Stream::Output& operator<<(Stream::Output& out, InlineRejectionReason reason);

} // namespace Cbc
