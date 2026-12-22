#include "inline_eligibility.h"

#include "engine/decode/reader.h"
#include "inlining/runtime_bytecode.h"
#include "interpreter/function_handle.h"
#include "utils/ostream.h"

#include <algorithm>

namespace Cbc {

bool WouldInlineRecursively(
    const Interpretation::ExecBytecodeInfo& caller, uint32_t callPos, const Interpretation::ExecBytecodeInfo& callee
)
{
    const auto hasInlined = [&](const auto* function) {
        return std::any_of(
            callee.inlineTraceFrames.begin(),
            callee.inlineTraceFrames.end(),
            [function](const auto& frame) { return frame.function == function; }
        );
    };
    // Trace lookup takes a cursor after an instruction, not its start.
    auto owner = caller.FindInlineTraceFrame(callPos + DIRECT_CALL_2I_SIZE);
    // Allow one direct self-call in the physical body. Copying an already
    // expanded version would import another copy of the caller as well.
    if (hasInlined(caller.ownerFuh) || (owner && callee.ownerFuh == caller.ownerFuh)) {
        return true;
    }
    while (owner) {
        const auto& frame = caller.inlineTraceFrames[*owner];
        if (callee.ownerFuh == frame.function || hasInlined(frame.function)) {
            return true;
        }
        owner = frame.parent;
    }
    return false;
}

InlineRejection CheckInlineEligibility(
    Engine::Session& session,
    const Interpretation::ExecBytecodeInfo& caller,
    uint32_t callPos,
    Interpretation::DynamicFunctionHandle* calleeFuh,
    Interpretation::ExecBytecodeInfo* expectedCalleeBytecode
)
{
    if (expectedCalleeBytecode == nullptr) {
        return { InlineRejectionReason::MISSING_BYTECODE };
    }
    if (WouldInlineRecursively(caller, callPos, *expectedCalleeBytecode)) {
        return { InlineRejectionReason::RECURSION };
    }

    const auto definition = Decode::Read(session, calleeFuh->methodDef);
    const auto codeId     = definition.MethodCode();
    if (!codeId.has_value()) {
        return { InlineRejectionReason::MISSING_BYTECODE };
    }

    const auto& calleeCode = expectedCalleeBytecode->code;

    if (calleeCode.bytecodeSize > MAX_CODE_SIZE) {
        return { InlineRejectionReason::TOO_LARGE };
    }
    const auto instructions = DecodeRuntimeBytecode(calleeCode);
    if (const auto body = FindInlineBodyRejection(instructions)) {
        return { InlineRejectionReason::UNSUPPORTED_INSTRUCTION, body };
    }
    return { InlineRejectionReason::NONE };
}

Stream::Output& operator<<(Stream::Output& out, const InlineRejection& rejection)
{
    if (const auto& body = rejection.body) {
        const auto opcode = body->instruction.opcode;
        const auto offset = body->instruction.offset;
#define INLINE_OPCODE_NAME(name, encoding, format) #name,
        static constexpr const char* opcodeNames[] = { CBC_RT_OPCODES(INLINE_OPCODE_NAME) };
#undef INLINE_OPCODE_NAME
        switch (body->issue) {
            case InlineBodyIssue::Empty: return out << "callee RT body is empty";
            case InlineBodyIssue::InvalidOpcode:
                return out << "callee has unknown RT opcode " << static_cast<uint32_t>(opcode) << " at rt +" << offset;
            case InlineBodyIssue::CallerOnly:
                return out << "callee has caller-only instruction " << opcodeNames[opcode] << " at rt +" << offset;
            case InlineBodyIssue::InvalidTerminator:
                return out << "callee RT body ends with " << opcodeNames[opcode] << " at rt +" << offset
                           << "; expected RET, THROW, or THROW followed by GC_POINT";
        }
    }
    switch (rejection.reason) {
        case InlineRejectionReason::NONE:                    return out << "none";
        case InlineRejectionReason::RECURSION:               return out << "recursion";
        case InlineRejectionReason::MISSING_BYTECODE:        return out << "missing bytecode";
        case InlineRejectionReason::TOO_LARGE:               return out << "callee is too large";
        case InlineRejectionReason::UNSUPPORTED_INSTRUCTION: return out << "unsupported callee RT body";
    }
    return out << "unknown";
}

} // namespace Cbc
