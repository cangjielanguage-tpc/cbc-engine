#pragma once

#include "interpreter/code.h"

#include <optional>

namespace Memory {
struct Heap;
}

namespace Cbc {

struct InlinePlan;
extern bool promoteCallerSaves;

using InlineResult = std::optional<Interpretation::ExecBytecodeInfo>;

// Build the replacement caller and materialize its bytecode and literals on heap.
// Publication is handled by the caller of Rebuild.
InlineResult Rebuild(const InlinePlan& plan, Memory::Heap& heap);

} // namespace Cbc
