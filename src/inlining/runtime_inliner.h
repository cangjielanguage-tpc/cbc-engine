#pragma once

#include "inlining/inline_context.h"
#include "interpreter/code.h"

#include <memory>
#include <mutex>
#include <optional>
#include <unordered_map>

namespace Memory {
struct Heap;
}

namespace Cbc {

struct InlinePlan;

extern bool promoteCallerSaves;
extern int64_t maxInlineSavedRegisters;

struct RebuiltBytecode {
    Interpretation::ExecBytecodeInfo bytecode;
    InlineContext context;
    std::vector<RewrittenCodeEdit> edits;
};

class RuntimeInliner {
public:
    std::shared_ptr<const InlineContext> GetContext(const Interpretation::ExecBytecodeInfo& bytecode) const;
    void PublishContext(const Interpretation::ExecBytecodeInfo& bytecode, InlineContext context);

    // Build the replacement without publishing it.
    std::optional<RebuiltBytecode> Rebuild(const InlinePlan& plan, Memory::Heap& heap) const;

private:
    struct PublishedContext {
        const Interpretation::ExecBytecodeInfo* bytecode;
        std::shared_ptr<const InlineContext> context;
    };

    mutable std::mutex mutex;
    std::unordered_map<const Interpretation::DynamicFunctionHandle*, PublishedContext> contexts;
};

} // namespace Cbc
