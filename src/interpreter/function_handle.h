#pragma once

#include <atomic>
#ifdef CBC_ENGINE_ENABLE_INLINER
#include <cstdint>
#endif
#include <memory>
#include <mutex>
#ifdef CBC_ENGINE_ENABLE_INLINER
#include <optional>
#include <string>
#endif
#include <string_view>
#include <variant>
#ifdef CBC_ENGINE_ENABLE_INLINER
#include <vector>
#endif

#include "code.h"
#include "engine/engine.h"

/// Exposed flag for debugging purposes.
/// If set, `FunctionHandle` instances would store method names.
extern "C" bool engine_store_debug_names;

namespace API {
class Resolver;
} // namespace API

#ifdef CBC_ENGINE_ENABLE_INLINER
namespace Cbc {
struct InlinePlan;
}

#endif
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

/// Function handle of cbc-provided function.
struct DynamicFunctionHandle {
    DynamicFunctionHandle(C2Call c2call, Image::Identifier<Image::MethodDefinition> methodDef, char* debugName)
        : c2call(c2call),
          bytecode(nullptr),
          methodDef(methodDef),
          debugName(debugName),
#ifdef CBC_ENGINE_ENABLE_INLINER
          lock(),
          bytecodeVersions()
#else
          lock()
#endif
    {}

    // Can not use inheritance because of standard layout rules.
    FunctionHandle base;

    C2Call c2call;

    /// Lazily initialized.
    /// Holds the information about a frame of interpreted method and bytecode itself.
    std::atomic<ExecBytecodeInfo*> bytecode;

    Image::Identifier<Image::MethodDefinition> const methodDef;
    char* debugName;

    std::mutex lock;
#ifdef CBC_ENGINE_ENABLE_INLINER

    // Guarded by lock. Published versions stay alive for the lifetime of this handle.
    std::vector<std::unique_ptr<ExecBytecodeInfo>> bytecodeVersions;
#endif
};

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

    /// Performs lazy initialization of a DynamicFunctionHandle.
    ExecBytecodeInfo* Prepare(Engine::Session& session, DynamicFunctionHandle* fuh);

    DynamicFunctionHandle* GetHelper(Helper helper);

    void FindAndPrepareHelpers(Engine::Session& session);

#ifdef CBC_ENGINE_ENABLE_INLINER
    std::optional<uint32_t> FindInlineCallOffset(const ExecBytecodeInfo& bytecode, uint32_t instructionPos) const;

    /// Applies the runtime inline plan and publishes the resulting bytecode if the
    /// expected caller version is still current.
    ExecBytecodeInfo* RebuildAndPublish(
        Engine::Session& session, const Cbc::InlinePlan& plan, std::vector<Cbc::RewrittenCodeEdit>* edits
    );

#endif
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

    std::unique_ptr<Impl> impl;
};

#ifdef CBC_ENGINE_ENABLE_INLINER
std::string ResolveFunctionName(Engine::Session& session, const DynamicFunctionHandle& function);

#endif
} // namespace Interpretation
