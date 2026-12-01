#include "runtimesupport/adapters.h"
#include "asm_trampolines.h"
#include "interpreter/code.h"
#include "interpreter/function_handle.h"
#include "runtimesupport/impl/typeinfo_ext.h"
#include "utils/assertion.h"

namespace RTSupport {

void* Adapters::GenericC2ICallInstance() { return reinterpret_cast<void*>(&Asm::engine_all_regs_c2i_call); }

void* Adapters::IregOnlyC2ICallInstance() { return reinterpret_cast<void*>(&Asm::engine_iregs_only_c2i_call); }

void* Adapters::C2ICall(Interpretation::AbiInfo info)
{
    if (info.fregParamCount > 0) {
        return Adapters::GenericC2ICallInstance();
    }
    return Adapters::IregOnlyC2ICallInstance();
}

std::mutex g_directCallFuhsMutex;
static size_t directCallFuhsCount;

extern "C" Interpretation::DynamicFunctionHandle* engine_prepare_bytecode(
    Interpretation::DynamicFunctionHandle* fuh
)
{
    Engine::Session session(Engine::GetEngineInstance());
    auto& manager = Interpretation::FunctionHandleManager::Of(session);

    auto preparedBcInfo = manager.Prepare(session, fuh);
    if (preparedBcInfo != nullptr) {
        return fuh;
    }
    fuh = manager.GetHelper(Interpretation::Helper::ThrowSymbolResolutionError);
    manager.Prepare(session, fuh);
    return fuh;
}

static void* GetAddressOfDirectCallTrampoline(int i)
{
    auto start = reinterpret_cast<char*>(&Asm::engine_trampolines_direct_start);
    return start + i * DIRECT_CALL_TRAMPOLINE_SIZE;
}

void* Adapters::TryGetDirectCallTrampoline(Interpretation::DynamicFunctionHandle* fuh)
{
    std::lock_guard guard(g_directCallFuhsMutex);
    int i = 0;
    for (; i < directCallFuhsCount; i++) {
        if (Asm::engine_universal_direct_function_handles[i] == fuh) {
            return GetAddressOfDirectCallTrampoline(i);
        }
    }
    if (i == TRAMPOLINE_COUNT) {
        return nullptr;
    }
    directCallFuhsCount++;

    Asm::engine_universal_direct_function_handles[i] = fuh;
    return GetAddressOfDirectCallTrampoline(i);
}

void* Adapters::TryGetForeignCallTrampoline(Interpretation::DynamicFunctionHandle* fuh)
{
    if (Asm::engine_n2c_stub == nullptr) {
        return nullptr;
    }
    auto* direct = TryGetDirectCallTrampoline(fuh);
    if (direct == nullptr) {
        return nullptr;
    }
    // The managed and native entry tables have the same ordering and stride.
    auto offset =
        reinterpret_cast<uintptr_t>(direct) - reinterpret_cast<uintptr_t>(&Asm::engine_trampolines_direct_start);
    return reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(&Asm::engine_trampolines_foreign_start) + offset);
}

void* Adapters::GetDirectCallTrampoline(Interpretation::DynamicFunctionHandle* fuh)
{
    auto trampoline = TryGetDirectCallTrampoline(fuh);
    if (trampoline == nullptr) {
        FATAL("Too many direct call links");
    }
    return trampoline;
}

extern "C" [[noreturn]] void engine_unsupported_c2i_static_virtual_call(int slot)
{
    FATAL("Unsupported C2I static virtual call at method table slot %d", slot);
}

void* Adapters::GetDynCallTrampoline(int fuhIdx, bool sret, bool isStatic)
{
    if (isStatic) {
        auto start = reinterpret_cast<char*>(&Asm::engine_trampolines_dyn_static_start);
        return start + fuhIdx * DYN_CALL_TRAMPOLINE_SIZE;
    }
    auto start = sret ? reinterpret_cast<char*>(&Asm::engine_trampolines_dyn_sret_start)
                      : reinterpret_cast<char*>(&Asm::engine_trampolines_dyn_start);
    return start + fuhIdx * DYN_CALL_TRAMPOLINE_SIZE;
}

} // namespace RTSupport
