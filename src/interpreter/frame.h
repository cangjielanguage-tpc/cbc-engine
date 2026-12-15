#pragma once

#ifdef CBC_ENGINE_ENABLE_INLINER
#include "asm_export.h"
#include "interpreter/code.h"

#endif
#include <stdint.h>

namespace Interpretation {

struct Frame {
    uintptr_t start;
};

#ifdef CBC_ENGINE_ENABLE_INLINER
inline ExecBytecodeInfo* GetPinnedBytecode(const void* framePointer)
{
    auto slot = reinterpret_cast<ExecBytecodeInfo* const*>(
        static_cast<const uint8_t*>(framePointer) - PINNED_BYTECODE_SLOT_OFFSET
    );
    return *slot;
}

#endif
} // namespace Interpretation
