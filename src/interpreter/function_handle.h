#pragma once

#include <atomic>
#include <memory>
#include <mutex>
#include <string_view>
#include <variant>

#include "cbc/move_resolver.h"
#include "code.h"
#include "engine/engine.h"
#include "utils/span.h"

/// Exposed flag for debugging purposes.
/// If set, `FunctionHandle` instances would store method names.
extern "C" bool engine_store_debug_names;

namespace API {
class Resolver;
} // namespace API

namespace Interpretation {

struct FunctionHandle;
struct DynamicFunctionHandle;
struct StaticFunctionHandle;

using TaggedFunctionHandle = std::variant<DynamicFunctionHandle*, StaticFunctionHandle*>;

/// The function that would be called to perform a FuH invocation from interpreted code.
using I2Call = void*;

/// The function that would be called to perform a FuH invocation from compiled code.
/// The ABI of this function is custom and only used in hand-written assembly.
using C2Call = void*;

/// Represents an instance of a function that interpreter could work with.
/// Mainly, provides two ways to work with:
/// - calling via trampoline from compiled code (exclusive for `DynamicFunctionHandle`);
/// - calling from an interpreter;
///
/// For both cases, there is a specific function pointer `I2Call`/`C2Call` to do that.
/// These functions are encapsulating the behaviour and the data behind
/// an instance of `FunctionHandle` from the "function executor" perspective.
///
/// Each instance is created in runtime and associated with corresponding `MethodDefinition`
/// which contains all the necessary information about the method.
/// Preparation of function handle (especially dynamic version) is performed lazily.
struct FunctionHandle {
};

struct CFuncInfo {
    struct Argument {
        Cbc::CbcTypeKind kind;
        Cbc::Location location;
    };

    Utils::Span<const Argument> arguments;
    Cbc::CbcTypeKind resultKind;
    Cbc::Location resultLocation; // NIL if function returns scalar
    uint32_t tailSize;
};

/// Function handle of cbc-provided function.
struct DynamicFunctionHandle {
    DynamicFunctionHandle(C2Call c2call, Image::Identifier<Image::MethodDefinition> methodDef, char* debugName)
        : c2call(c2call),
          bytecode(nullptr),
          codeAddr(c2call),
          methodDef(methodDef),
          debugName(debugName),
          lock()
    {}

    // Can not use inheritance because of standard layout rules.
    FunctionHandle base;

    /// Lazily initialized.
    /// The entry a C2 call of this method goes through: the C2 call adapter
    /// until the method is prepared, then the machine-code body of an AOT
    /// method. A cbc method keeps the adapter.
    std::atomic<C2Call> c2call;

    /// Lazily initialized.
    /// Holds the information about a frame of interpreted method and bytecode itself.
    std::atomic<ExecBytecodeInfo*> bytecode;

    /// Lazily initialized.
    /// What the trampoline of an AOT unit jumps to: the C2 call adapter until
    /// the method is prepared, then the self healing wrapper.
    std::atomic<void*> codeAddr;

    Image::Identifier<Image::MethodDefinition> const methodDef;
    char* debugName;

    std::mutex lock;
    std::atomic<CFuncInfo*> cfuncInfo { nullptr };
};

/// Whether a handle can be entered: an interpreted method has its bytecode, a
/// machine-code method has its body and the self healing wrapper published,
/// which is what tells them apart from the C2 call adapter they started as.
inline bool IsPrepared(DynamicFunctionHandle const& fuh)
{
    return fuh.bytecode.load() != nullptr || fuh.codeAddr.load() != fuh.c2call.load();
}

/// Represents AOT compiled function.
///
/// Note that not all AOT functions may be called using `StaticFunctionHandle`.
/// This kind of `FunctionHandle` is mainly needed to work with methods of
/// dynamically created `TypeInfo` in the similar way, both for cbc and aot functions.
struct StaticFunctionHandle {
    // Can not use inheritance because of standard layout rules.
    FunctionHandle base;
    void* const function;
};

struct PreparationResult {
    ExecBytecodeInfo* info;
    DynamicFunctionHandle* fuh;
    bool success;

    static PreparationResult Success(ExecBytecodeInfo* info, DynamicFunctionHandle* fuh)
    {
        return PreparationResult { info, fuh, true };
    }

    static PreparationResult Fail(ExecBytecodeInfo* info, DynamicFunctionHandle* fuh)
    {
        return PreparationResult { info, fuh, false };
    }
};

enum class Helper {
    ThrowAbstractMethodCallError,
    ThrowSymbolResolutionError,
    Count,
};

class FunctionHandleManager {
public:
    static FunctionHandleManager& Of(Engine::Engine& engine);
    static FunctionHandleManager& Of(Engine::Session& session);
    FunctionHandleManager();
    FunctionHandleManager(FunctionHandleManager&& manager);
    ~FunctionHandleManager();

    /// Acquires an FunctionHandle for given method definition.
    FunctionHandle* Acquire(Engine::Session& session, Image::Identifier<Image::MethodDefinition> methodDef);
    TaggedFunctionHandle AcquireTagged(Engine::Session& session, Image::Identifier<Image::MethodDefinition> methodDef);

    /// Performs lazy initialization of a DynamicFunctionHandle: a cbc method
    /// gets its `bytecode`, a machine-code method its body, published in both
    /// `c2call` and `codeAddr`.
    void Prepare(Engine::Session& session, DynamicFunctionHandle* fuh);

    DynamicFunctionHandle* GetHelper(Helper helper);

    void FindAndPrepareHelpers(Engine::Session& session);

    // Acquires a function pointer that could be invoked from compiled code
    // to invoke the method referenced by `fuh`.
    //
    // Note that result is neither `I2Call` nor `C2Call` and must be invoked from compiled code
    // with correspondig ABI.
    //
    // This function returns trampoline that is needed for direct call, usually for main method.
    void* GetFunctionPtrForDirectCall(TaggedFunctionHandle fuh);

private:
    class Impl;
    friend class Impl;

    void SetHelper(Helper helper, DynamicFunctionHandle* handle);

    /// Fills the slots of the call sites of the machine-code method, and
    /// publishes its body.
    void PrepareAotBody(Engine::Session& session, DynamicFunctionHandle* fuh);

    std::unique_ptr<Impl> impl;
};

} // namespace Interpretation
