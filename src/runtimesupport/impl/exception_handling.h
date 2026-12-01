#pragma once

#include "RTInterface.h"
#include "interpreter/function_handle.h"

#include <stdint.h>

namespace Interpretation {
class Ectype;
}

namespace EHSupport {

extern "C" uint64_t engine_get_exception_handler(
    Interpretation::DynamicFunctionHandle* handle,
    Decoder::ByteReader& reader,
    Interpretation::ExecBytecodeInfo* bytecode,
    Interpretation::Ectype& ectype,
    uint8_t* frameStart
);

void FrameInfoProvider(DYN_InstructionPointer ip, DYN_FramePointer fp, INT_InterpretedFrameInfo* info);

void VisitFrameDescriptionsProvider(
    INT_FunctionHandle fuh, void* pos, void* ctx, void (*callback)(void* ctx, INT_InterpretedFrameDesc* desc)
);

} // namespace EHSupport
