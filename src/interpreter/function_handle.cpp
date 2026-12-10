#include <array>
#include <atomic>
#include <mutex>
#include <new>
#include <string>
#include <string_view>
#include <unordered_map>
#include <variant>

#include "adapters.h"
#include "cbc/isa_rewriter.h"
#include "engine/aot_units.h"
#include "engine/engine.h"
#include "engine/image/flags.h"
#include "engine/resolving_output.h"
#include "function_handle.h"
#include "interpreter/code.h"
#include "interpreter/loggers.h"
#include "resolution/resolution.h"
#include "runtimesupport/adapters.h"
#include "utils/rt_logger.h"
#include "utils/assertion.h"
#include "utils/misc.h"
#include "utils/ostream.h"

extern "C" {
bool engine_store_debug_names;
}

namespace Interpretation {

static_assert(offsetof(DynamicFunctionHandle, c2call) == FUNCTION_HANDLE_C2CALL_OFFSET);
static_assert(offsetof(DynamicFunctionHandle, bytecode) == FUNCTION_HANDLE_BYTECODE_OFFSET);
static_assert(offsetof(DynamicFunctionHandle, codeAddr) == FUNCTION_HANDLE_CODE_ADDR_OFFSET);

using namespace Engine;
using namespace Image;

class FunctionHandleManager::Impl {
public:
    using Ident = Image::Identifier<MethodDefinition>;
    std::mutex lock;
    std::unordered_map<Ident::Packed, TaggedFunctionHandle> fuhMap;
    std::array<DynamicFunctionHandle*, static_cast<size_t>(Helper::Count)> helpers;
};

FunctionHandleManager::FunctionHandleManager() : impl(std::make_unique<FunctionHandleManager::Impl>()) {}

FunctionHandleManager::~FunctionHandleManager()                               = default;
FunctionHandleManager::FunctionHandleManager(FunctionHandleManager&& manager) = default;

[[noreturn]] static void UnresolvedAotMethodCalled() { FATAL("Called unresolved AOT method"); }

[[noreturn]] static void HelperWasNotFound(std::string_view methodName)
{
    FATAL("Helper method %.*s was not found", static_cast<int>(methodName.size()), methodName.data());
}

std::pair<Helper, std::string> helperNames[] = {
    { Helper::ThrowAbstractMethodCallError, "throwAbstractMethodCallError" },
    { Helper::ThrowSymbolResolutionError, "throwSymbolResolutionError" },
};

void FunctionHandleManager::SetHelper(Helper helper, DynamicFunctionHandle* handle)
{
    impl->helpers[static_cast<size_t>(helper)] = handle;
}

DynamicFunctionHandle* FunctionHandleManager::GetHelper(Helper helper)
{
    auto handle = impl->helpers[static_cast<size_t>(helper)];
    ASSERT(handle != nullptr);
    return handle;
}

static DynamicFunctionHandle* FindAndPrepareHelper(
    Session& session, FunctionHandleManager& fhm, std::string_view methodName
)
{
    auto typeName = "$P$cbc-intrinsics";
    auto type     = session.GetEngine().FindType(session, typeName);
    UNWRAP_OPT_NORETURN(typeId, type, [&]() { HelperWasNotFound(methodName); });

    auto method = session.GetEngine().FindMethodInType(session, typeId, methodName);
    UNWRAP_OPT_NORETURN(methodId, method, [&]() { HelperWasNotFound(methodName); });

    auto taggedHandle = fhm.AcquireTagged(session, methodId);
    if (auto* dynFuh = std::get_if<DynamicFunctionHandle*>(&taggedHandle)) {
        auto fuh = *dynFuh;
        return fuh;
    } else {
        FATAL(
            "Helper method %.*s was found in AOT code instead of cbc",
            static_cast<int>(methodName.size()),
            methodName.data()
        );
    }
}

void FunctionHandleManager::FindAndPrepareHelpers(Session& session)
{
    for (const auto& [helper, methodName] : helperNames) {
        auto fuh = FindAndPrepareHelper(session, *this, methodName);
        SetHelper(helper, fuh);
    }
}

static char* MethodName(Session& session, Image::MethodDefinition methodDef)
{
    Stream::StringBuffer buf;
    Stream::ResolvingOutput out(session, buf);
    out << methodDef;
    return buf.ToCString();
}

TaggedFunctionHandle FunctionHandleManager::AcquireTagged(
    Session& session, Image::Identifier<Image::MethodDefinition> methodDef
)
{
    std::lock_guard guard(impl->lock);
    auto res = impl->fuhMap.find(methodDef.Pack());
    if (res != impl->fuhMap.end()) {
        return res->second;
    }

    auto method = Decode::Read(session, methodDef);

    LOGS_INFO(Log::preparation, session, "started to build fuh for {}", method);

    auto flags = method.GetFlags();
    ASSERTION(!flags.Is(MethodFlag::ABSTRACT), "Only methods that can be actually called can have FUH");

    auto newStaticFuh = [&]() -> StaticFunctionHandle* {
        auto& deps       = session.GetEngine().Dependencies().At(methodDef.GetFileId());
        auto& fLibs      = session.GetEngine().ForeignLibs().At(methodDef.GetFileId());
        auto linkageName = Decode::Read(session, method.LinkageName().value());
        auto target      = flags.Is(MethodFlag::FOREIGN) ? fLibs.FindSymbol(linkageName) : deps.FindSymbol(linkageName);

        if (target == nullptr) {
            LOGS_ERROR(
                Log::preparation, session, "failed to resolve aot method {}\n  linkage name: {}", method, linkageName
            );
            // TODO: put stub trampoline that throws exception
            target = reinterpret_cast<void*>(&UnresolvedAotMethodCalled);
        }

        StaticFunctionHandle fuh {
            .function = target,
        };
        auto mem = new (std::nothrow) StaticFunctionHandle(fuh);
        if (mem == nullptr) {
            FATAL("out of memory");
        }
        // public content of `mem`.
        std::atomic_thread_fence(std::memory_order_seq_cst);
        return mem;
    };

    auto newDynFuhWith = [&](Interpretation::C2Call c2Call) -> DynamicFunctionHandle* {
        char* name = nullptr;
        if (engine_store_debug_names) {
            name = MethodName(session, method);
        }

        auto mem = new (std::nothrow) DynamicFunctionHandle(c2Call, methodDef, name);
        if (mem == nullptr) {
            FATAL("out of memory");
        }
        // public content of `mem`.
        std::atomic_thread_fence(std::memory_order_seq_cst);
        return mem;
    };

    auto newDynFuh = [&]() -> DynamicFunctionHandle* {
        return newDynFuhWith(PrepareC2Call(session, methodDef));
    };

    // An AOT method starts out the same way: its C2 call adapter prepares it,
    // and preparation is what puts the body in place.
    auto fuh =
        flags.Is(MethodFlag::AOT) ? TaggedFunctionHandle(newDynFuh())
        : flags.Is(MethodFlag::CJN_AOT)
            ? TaggedFunctionHandle(newStaticFuh())
            : TaggedFunctionHandle(newDynFuh());

    impl->fuhMap.insert({ methodDef.Pack(), fuh });
    return fuh;
}

FunctionHandle* FunctionHandleManager::Acquire(Session& session, Image::Identifier<Image::MethodDefinition> methodDef)
{
    auto fuh = AcquireTagged(session, methodDef);
    if (std::holds_alternative<DynamicFunctionHandle*>(fuh)) {
        return &std::get<DynamicFunctionHandle*>(fuh)->base;
    } else {
        return &std::get<StaticFunctionHandle*>(fuh)->base;
    }
}

void FunctionHandleManager::Prepare(Session& session, DynamicFunctionHandle* fuh)
{
    std::lock_guard guard(fuh->lock);

    if (IsPrepared(*fuh)) {
        return;
    }

    auto& logger = Interpretation::Log::preparation;

    LOGS_INFO(
        logger, session, "started preparation of method (fuh={}) {}", Stream::Hex(fuh), Stream::Detailed(fuh->methodDef)
    );

    if (Decode::Read(session, fuh->methodDef).GetFlags().Is(MethodFlag::AOT)) {
        PrepareAotBody(session, fuh);
        return;
    }

    Resolution::Resolver resolver(session, fuh->methodDef);

    auto& heap    = session.GetEngine().CodeHeap();
    auto bytecode = Cbc::Rewrite(session, fuh->methodDef, heap);

    if (!bytecode.has_value()) {
        return;
    }

    auto bc = new (std::nothrow) ExecBytecodeInfo(bytecode.value());
    if (bc == nullptr)
        FATAL("Out of memory");

    // ensure `bc` content writes completes before publication.
    std::atomic_thread_fence(std::memory_order_seq_cst);
    fuh->bytecode.store(bc, std::memory_order_relaxed);
}

/// The `FunctionHandle` base of a tagged handle: what the tables identify a
/// handle by, whatever kind it is.
static void* HandleBase(TaggedFunctionHandle fuh)
{
    auto dynFuh = std::get_if<DynamicFunctionHandle*>(&fuh);
    if (dynFuh != nullptr) {
        return &(*dynFuh)->base;
    }
    return &std::get<StaticFunctionHandle*>(fuh)->base;
}

/// Writes the slots one machine-code method reads, and publishes its body.
///
/// A method is resolved the first time one of its slots is entered, and its
/// body starts right after that, so the slots its own code reaches through
/// have to be ready by then. Only those are filled: the numbering is shared
/// by the whole unit, but a method that calls into another one relies on
/// that callee resolving its own references in turn -- every call goes back
/// through the engine, which is what makes this safe.
void FunctionHandleManager::PrepareAotBody(Session& session, DynamicFunctionHandle* fuh)
{
    auto unit = Aot::FindUnit(fuh->methodDef.GetFileId());
    if (unit == nullptr || unit->file == nullptr) {
        return;
    }

    auto aot = Decode::Read(session, fuh->methodDef).GetAotCode();
    if (!aot.has_value()) {
        return;
    }

    auto body = Aot::BodyAddress(*unit, aot->defIndex);
    Resolution::Resolver resolver(session, fuh->methodDef);

    for (auto& entry : aot->funcs) {
        auto target = resolver.ResolveAotTarget(fuh->methodDef.GetFileId(), entry.refIndex);
        if (!target.has_value()) {
            continue;
        }

        auto callee = AcquireTagged(session, *target);

        // Machine code never calls a `CJN_AOT` function: the target of a slot
        // is always a dynamic handle, because only such a handle can be
        // entered through the C2 call adapter.
        if (!std::holds_alternative<DynamicFunctionHandle*>(callee)) {
            FATAL("aot: AOT code calls a CJN_AOT function");
        }

        // The stub the slot starts at, so that the call site heals into the
        // body on its own: the stub goes through the universal trampoline and
        // the handle, and the wrapper removes both for the next call.
        auto trampoline = Aot::Trampoline(*unit, entry.nativeIndex);
        if (!Aot::FillSlot(*unit, entry.nativeIndex, HandleBase(callee), trampoline)) {
            continue;
        }

        LOG_TRACE(
            RTSupport::Log::rt,
            "aot: unit \"{}\" slot {} -> reference {}",
            unit->fingerprint,
            entry.nativeIndex,
            entry.refIndex
        );
    }

    fuh->c2call.store(const_cast<char*>(body), std::memory_order_release);
    fuh->codeAddr.store(RTSupport::Adapters::SelfHealingWrapper(), std::memory_order_release);
}

void* FunctionHandleManager::GetFunctionPtrForDirectCall(TaggedFunctionHandle fuh)
{
    if (auto* staticFuh = std::get_if<StaticFunctionHandle*>(&fuh)) {
        return (*staticFuh)->function;
    } else {
        auto dynFuh = std::get<DynamicFunctionHandle*>(fuh);
        return GetDirectCallTrampoline(dynFuh);
    }
}

} // namespace Interpretation
