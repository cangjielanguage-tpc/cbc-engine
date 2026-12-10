#include "runtimesupport/adapters.h"
#include "asm_trampolines.h"
#include "interpreter/code.h"
#include "interpreter/function_handle.h"
#include "resolution/resolution.h"
#include "runtimesupport/impl/typeinfo_ext.h"
#include "utils/assertion.h"

namespace RTSupport {

void* Adapters::GenericC2ICallInstance() { return reinterpret_cast<void*>(&Asm::engine_all_regs_c2i_call); }

void* Adapters::IregOnlyC2ICallInstance() { return reinterpret_cast<void*>(&Asm::engine_iregs_only_c2i_call); }

void* Adapters::SelfHealingWrapper() { return reinterpret_cast<void*>(&Asm::engine_self_healing_wrapper); }

void* Adapters::C2ICall(Interpretation::AbiInfo info)
{
    if (info.fregParamCount > 0) {
        return Adapters::GenericC2ICallInstance();
    }
    return Adapters::IregOnlyC2ICallInstance();
}

std::mutex g_directCallFuhsMutex;
static size_t directCallFuhsCount;

/// Prepares the method whose handle `fuhSlot` holds, and stores a substitute
/// into the slot when preparation failed. The caller reads the handle from the
/// slot afterwards, because a failure replaces it with an error helper.
extern "C" void engine_prepare_fuh(Interpretation::DynamicFunctionHandle** fuhSlot)
{
    Engine::Session session(Engine::GetEngineInstance());
    auto& manager = Interpretation::FunctionHandleManager::Of(session);

    auto* fuh = *fuhSlot;
    manager.Prepare(session, fuh);
    if (Interpretation::IsPrepared(*fuh)) {
        return;
    }
    fuh    = manager.GetHelper(Interpretation::Helper::ThrowSymbolResolutionError);
    *fuhSlot = fuh;
    manager.Prepare(session, fuh);
    if (!Interpretation::IsPrepared(*fuh)) {
        FATAL("Failed to prepare the error helper");
    }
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
