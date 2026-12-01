#include "inline_eligibility.h"

#include "cbc/abi.h"
#include "engine/decode/reader.h"
#include "inlining/runtime_bytecode.h"
#include "inlining/runtime_frame.h"
#include "interpreter/function_handle.h"
#include "utils/ostream.h"

namespace Cbc {

bool HasSupportedInlineAbi(const Interpretation::ExecBytecodeInfo& callee)
{
    const auto& abi = callee.abiInfo;
    uint16_t supportedStackPtrs = 0;
    if (abi.hasTailReg) {
        supportedStackPtrs |= 1U << IReg::TAIL_REG;
    }
    if (abi.isSRet) {
        supportedStackPtrs |= 1U << AbiAssigner().ConsumeSret().IRegIdx();
    }
    return abi.derivedPairs == 0 && (abi.stackPtrParams & ~supportedStackPtrs) == 0;
}

InlineRejectionReason CheckInlineEligibility(
    Engine::Session& session,
    Interpretation::DynamicFunctionHandle* callerFuh,
    Interpretation::DynamicFunctionHandle* calleeFuh,
    Interpretation::ExecBytecodeInfo* expectedCalleeBytecode
)
{
    if (callerFuh == calleeFuh) {
        return InlineRejectionReason::RECURSION;
    }

    if (expectedCalleeBytecode == nullptr) {
        return InlineRejectionReason::MISSING_BYTECODE;
    }

    const auto definition = Decode::Read(session, calleeFuh->methodDef);
    const auto codeId     = definition.MethodCode();
    if (!codeId.has_value()) {
        return InlineRejectionReason::MISSING_BYTECODE;
    }

    const auto& calleeCode = expectedCalleeBytecode->code;

    if (calleeCode.bytecodeSize > MAX_CODE_SIZE) {
        return InlineRejectionReason::TOO_LARGE;
    }
    if (!HasSupportedInlineFrame(*expectedCalleeBytecode)) {
        return InlineRejectionReason::STACK_SLOTS;
    }
    if (!expectedCalleeBytecode->exceptionHandlers || !expectedCalleeBytecode->inlineExceptionRegions.empty()) {
        return InlineRejectionReason::EXCEPTION_REGIONS;
    }
    if (!HasSupportedInlineAbi(*expectedCalleeBytecode)) {
        return InlineRejectionReason::UNSUPPORTED_ABI;
    }
    const auto instructions = DecodeRuntimeBytecode(calleeCode);
    if (!IsSupportedBody(calleeCode, instructions)) {
        return InlineRejectionReason::UNSUPPORTED_INSTRUCTION;
    }
    if (!HasSupportedInlineGC(*expectedCalleeBytecode, instructions)) {
        return InlineRejectionReason::LIVENESS_INFO;
    }
    return InlineRejectionReason::NONE;
}

Stream::Output& operator<<(Stream::Output& out, InlineRejectionReason reason)
{
    switch (reason) {
        case InlineRejectionReason::NONE:                    return out << "none";
        case InlineRejectionReason::RECURSION:               return out << "recursion";
        case InlineRejectionReason::MISSING_BYTECODE:        return out << "missing bytecode";
        case InlineRejectionReason::TOO_LARGE:               return out << "callee is too large";
        case InlineRejectionReason::STACK_SLOTS:             return out << "callee has an unsupported frame layout";
        case InlineRejectionReason::LIVENESS_INFO:           return out << "callee has unsupported GC or stack pointer maps";
        case InlineRejectionReason::EXCEPTION_REGIONS:       return out << "callee has unsupported exception regions";
        case InlineRejectionReason::UNSUPPORTED_ABI:         return out << "callee has unsupported ABI";
        case InlineRejectionReason::UNSUPPORTED_INSTRUCTION: return out << "callee contains an unsupported instruction";
    }
    return out << "unknown";
}

} // namespace Cbc
