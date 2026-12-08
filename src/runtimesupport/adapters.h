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
    static void* GetDirectCallTrampoline(Interpretation::FunctionHandle* fuh);
    /// Same as `GetDirectCallTrampoline`, but returns null when the trampoline pool is exhausted.
    static void* TryGetDirectCallTrampoline(Interpretation::FunctionHandle* fuh);
    static void* GetDynCallTrampoline(int fuhIdx, bool sret, bool isStatic = false);
    static void* C2ICall(Interpretation::AbiInfo info);
    /// Entry into a compiler-emitted AOT body, used as the `c2call` of such a
    /// method's handle. Resolves the method and continues into the body.
    static void* AotEntry();
};
} // namespace RTSupport
