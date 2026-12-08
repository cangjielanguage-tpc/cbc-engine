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

void* Adapters::AotEntry() { return reinterpret_cast<void*>(&Asm::engine_aot_entry); }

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
){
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

/// Resolves a compiler-emitted method and returns the body to continue into.
///
/// Called from `engine_aot_entry` with the call's arguments still in the ABI
/// registers. Every entry comes here, because machine code calls machine code
/// only through the engine; resolving again is cheap since the slots are
/// claimed against zero, so only the first entry does the work.
extern "C" char const* engine_aot_body_entry(Interpretation::DynamicFunctionHandle* fuh)
{
    Engine::Session session(Engine::GetEngineInstance());
    Resolution::Resolver resolver(session, fuh->methodDef);
    return Resolution::PrepareAotBody(resolver, fuh->methodDef);
}

static void* GetAddressOfDirectCallTrampoline(int i)
{
    auto start = reinterpret_cast<char*>(&Asm::engine_trampolines_direct_start);
    return start + i * DIRECT_CALL_TRAMPOLINE_SIZE;
}

void* Adapters::TryGetDirectCallTrampoline(Interpretation::FunctionHandle* fuh)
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

void* Adapters::GetDirectCallTrampoline(Interpretation::FunctionHandle* fuh)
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
