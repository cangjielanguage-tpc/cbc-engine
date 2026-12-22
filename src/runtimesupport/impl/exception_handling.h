#pragma once

#include "RTInterface.h"
#include "interpreter/function_handle.h"

#include <stdint.h>

#ifdef CBC_ENGINE_ENABLE_INLINER
namespace Interpretation {
class Ectype;
}
#endif

namespace EHSupport {

extern "C" uint64_t engine_get_exception_handler(
#ifdef CBC_ENGINE_ENABLE_INLINER
    const Interpretation::ExecBytecodeInfo* bytecode,
    Decoder::ByteReader& reader,
    Interpretation::Ectype* ectype,
    uintptr_t frameStart
#else
    Interpretation::DynamicFunctionHandle* handle, Decoder::ByteReader& reader
#endif
);

void FrameInfoProvider(DYN_InstructionPointer ip, DYN_FramePointer fp, INT_InterpretedFrameInfo* info);

void VisitFrameDescriptionsProvider(
    INT_FunctionHandle fuh, void* pos, void* ctx, void (*callback)(void* ctx, INT_InterpretedFrameDesc* desc)
);

} // namespace EHSupport
