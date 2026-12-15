#pragma once

#include "cbc/decoder.h"
#include "ectype.h"
#include "frame.h"
#include "interpreter/function_handle.h"
#include "runtimesupport/runtime.h"
#include "int_thunk.h"
#include <cstdint>

namespace Interpretation {

struct StringStorage {
    RTSupport::TypeInfo typeInfo;
    uint64_t size;
    char string[];
};

enum BuiltinType : uint8_t {
    BUILTIN_UNIT,
    BUILTIN_BOOLEAN,
    BUILTIN_U8,
    BUILTIN_I8,
    BUILTIN_U16,
    BUILTIN_I16,
    BUILTIN_U32,
    BUILTIN_I32,
    BUILTIN_U64,
    BUILTIN_I64,
    BUILTIN_UADDR,
    BUILTIN_IADDR,
    BUILTIN_F16,
    BUILTIN_F32,
    BUILTIN_F64,
    BUILTIN_RUNE,
    BUILTIN_NOTHING,
    BUILTIN_CSTRING,
};

static constexpr auto BUILTIN_COUNT = BUILTIN_CSTRING + 1;

// Used by interpretation loop to access type infos of builtin types.
// Initialized by engine before interpretation.
extern RTSupport::TypeInfo builtinTypeInfos[BUILTIN_COUNT];

void InterpretationStart(DynamicFunctionHandle* handle, Ectype* ectype);
void InterpretationEnd(DynamicFunctionHandle* handle, Ectype* ectype);

Thunk InterpretationLoop(
    Ectype* ectype, Frame frame, RTSupport::ThreadHandle handle, Decoder::ByteReader& reader0,
#ifdef CBC_ENGINE_ENABLE_INLINER
    uintptr_t frameBot, FunctionHandle* function = nullptr
#else
    uintptr_t frameBot
#endif
);

} // namespace Interpretation
