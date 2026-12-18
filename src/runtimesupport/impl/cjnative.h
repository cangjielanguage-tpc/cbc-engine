#pragma once

#include <cstddef>
#include <cstdint>

#include "RTInterface.h"
#include "asm_export.h"

namespace RTSupport {

struct CJThread {
    uint8_t padding[FIBER_DATA_ECTYPE_OFFSET];
    DYN_CJThreadSpecificData ectype;
};

struct ThreadLocalData {
    uint8_t padding[TLS_FIBER_DATA_OFFSET];
    CJThread* cjthread;
};

static_assert(offsetof(CJThread, ectype) == FIBER_DATA_ECTYPE_OFFSET);
static_assert(offsetof(ThreadLocalData, cjthread) == TLS_FIBER_DATA_OFFSET);

} // namespace RTSupport

extern DYN_CJNativeInterface g_CJNativeInterfaceInstance;
