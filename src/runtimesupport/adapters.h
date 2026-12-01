#pragma once

#include "interpreter/code.h"
#include "interpreter/function_handle.h"
#include <cstdint>

// Runtime specific layer adapter.
// TODO: make it more generic for users.
namespace RTSupport {
struct Adapters {
    static void* GenericC2ICallInstance();
    static void* IregOnlyC2ICallInstance();
    static void* GetDirectCallTrampoline(Interpretation::DynamicFunctionHandle* fuh);
    /// Same as `GetDirectCallTrampoline`, but returns null when the trampoline pool is exhausted.
    static void* TryGetDirectCallTrampoline(Interpretation::DynamicFunctionHandle* fuh);
    /// Native C entry for a callback whose arguments fit in the C and managed ABI registers.
    static void* TryGetForeignCallTrampoline(Interpretation::DynamicFunctionHandle* fuh);
    static void* GetDynCallTrampoline(int fuhIdx, bool sret, bool isStatic = false);
    static void* C2ICall(Interpretation::AbiInfo info);
};
} // namespace RTSupport
