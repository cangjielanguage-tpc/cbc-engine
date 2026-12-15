#pragma once

#include "inlining/inline_context.h"
#include "inlining/runtime_bytecode.h"
#include "inlining/runtime_frame.h"

#include <memory>

namespace Cbc::Inlining {

struct InlineFrameCode {
    Utils::Vector<uint8_t> entry;
    Utils::Vector<uint8_t> restore;
};

struct PreparedInlineSite {
    const Interpretation::ExecBytecodeInfo* callee;
    std::shared_ptr<const InlineContext> calleeContext;
    uint32_t oldBegin;
    uint32_t oldEnd;
    uint32_t callerCbcOffset;
    const Interpretation::StackCallSite* stackCall;
    uint32_t calleeScratchSize;
    uint32_t calleeArgumentShift;
    std::optional<uint16_t> incomingArgBase;
    InlineFramePlacement placement;
    RelocatedInlineBody body;
    InlineFrameCode frameCode;
    uint32_t bodyStart = 0; // Set by EmitBytecode in the assembled caller.
};

struct PreparedSites {
    std::vector<PreparedInlineSite> sites;
    std::vector<Interpretation::Literal> literals;
    ArgumentLayout arguments {};
};

struct AssembledBytecode {
    Utils::Vector<uint8_t> bytecode;
    std::vector<RewrittenCodeEdit> edits;
};

struct RelocatedMetadata {
    Interpretation::InlineInfo inlineInfo;
    std::vector<Interpretation::InlineTraceFrame> traceFrames;
    Interpretation::GcInfo gcInfo;
    Interpretation::StackPtrsInfo stackPtrsInfo;
    std::vector<std::pair<uint32_t, uint32_t>> bcPositionsForExceptions;
    InlineContext inlineContext;
    InstructionOffsetsIndex offsetsIndex;
    std::vector<Interpretation::StackCallSite> stackCallSites;
};

std::optional<RelocatedMetadata> RelocateMetadata(
    const Interpretation::ExecBytecodeInfo& source,
    const InlineContext& callerContext,
    const ExpandedFrameLayout& layout,
    const PreparedSites& prepared,
    const AssembledBytecode& assembled
);

} // namespace Cbc::Inlining
