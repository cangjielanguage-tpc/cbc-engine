#ifndef CBC_ENGINE_H
#define CBC_ENGINE_H

#include <stddef.h>
#include <stdint.h>
#define CBC_EXPORT __attribute__((visibility("default"), used))

/// This file defines the C-API exposed to the cbc engine library users.
///
/// Example of a launcher initialization sequence:
///
///     // Configuration stage.
///     engine_parse_options(getenv("CBCOPT"));
///     engine_set_cbcpath("/path/to/cbc/libs");
///     engine_set_main_cbc("/path/to/app.cbc");
///
///     CbcDlsym resolver;
///     engine_preset_in_executable_resolver(&resolver);
///     engine_set_symbol_resolver(resolver);
///
///     // Load CBC image; `engine_query_function` becomes allowed.
///     engine_load();
///
///     // Runtime initialization stage: the runtime calls
///     // `interpreter_bridge_init` during `InitCJInterpreter`.
///     InitCJRuntime(&rtParams);
///     InitCJInterpreter(interpreter_bridge_init);
///     engine_preset_init_staging(resolver);
///
///     // Library initialization stage: either preset AOT builtins
///     engine_preset_cjnative_builtins(resolver);
///     // or fill `CjBuiltins` manually (e.g. from CBC queries) and call
///     // engine_lib_initialize_builtins(&builtins).
///     // This stage is mandatory and must complete before any CBC code runs.
///     // In CBC-only mode it also finalizes the builtin type infos created as
///     // placeholders by `engine_load`.
///
///     // Obtain the entrypoint and run it through the runtime task API.
///     CbcFunction main;
///     engine_query_main_function(&main);
///     void* task = RunCJTask(main.code, args);

#ifdef __cplusplus
extern "C" {
#endif

typedef enum CbcStatus {
    CBC_OK = 0,
    /// Null or malformed input parameter.
    CBC_INVALID_ARGUMENT,
    /// The call is not allowed in the current engine state, e.g. the engine is already loaded.
    CBC_INVALID_STATE,
    /// The requested term or method cannot be resolved.
    CBC_RESOLUTION_ERROR,
    /// The requested method query matches several methods.
    CBC_AMBIGUOUS_RESOLUTION_ERROR,
    /// The direct-call trampoline pool is exhausted.
    CBC_TRAMPOLINES_EXHAUSTED,
    /// The engine is not loaded; `engine_load` has not completed.
    CBC_NOT_LOADED,
    /// The main cbc is not set; `engine_set_main_cbc` was skipped.
    CBC_MAIN_NOT_SET,
    /// The runtime is not initialized; `interpreter_bridge_init` has not completed.
    CBC_RUNTIME_NOT_INITIALIZED,
    /// A cbc file does not exist or cannot be opened.
    CBC_FILE_NOT_FOUND,
    /// A symbol lookup performed through the provided resolver failed.
    CBC_SYMBOL_NOT_FOUND,
    /// A staging token is not recognized by the engine.
    CBC_UNKNOWN_TOKEN,
    /// An OS-level operation failed, e.g. `dlopen` or `dladdr`.
    CBC_PLATFORM_ERROR
} CbcStatus;

////////////////// Configuration stage. //////////////////

#define CBC_FIND_SYM_ERR_MAX_LEN 256

/// Resolve a symbol by the given `name`.
/// Return `null` in case of error and fill the buffer with a human readable error message.
typedef void* (*CbcFindSymbol)(void* ctx, char const* name, char buffer[CBC_FIND_SYM_ERR_MAX_LEN]);

typedef struct CbcDlsym {
    void* ctx;
    CbcFindSymbol find;
} CbcDlsym;

/// Set the folder where cbc libraries are contained.
/// The paths should be separated with `:` character.
///
/// Can be called repeatedly; new entries will be appended.
CBC_EXPORT CbcStatus engine_set_cbcpath(char const* cbc_path);

/// Parse an option zero-terminated string; options are separated by ` ` (space).
///
/// Note that in case of error, listed options could be partially applied.
CBC_EXPORT CbcStatus engine_parse_options(char const* text);

/// Parse a single key-value option.
CBC_EXPORT CbcStatus engine_set_kv_option(char const* key, char const* value);

/// Set the path to the main cbc that contains the `main` function.
CBC_EXPORT CbcStatus engine_set_main_cbc(char const* main_cbc);

/// Supply native lookup policy.
/// If set, the engine will use the provided function to query all symbols it requires:
/// - foreign functions;
/// - AOT compiled symbols;
///
/// The actual symbol resolution in binaries is decoupled from the cbcengine,
/// because it has many platform-specific and use-case-specific nuances.
CBC_EXPORT CbcStatus engine_set_symbol_resolver(CbcDlsym dlsym);

/// Load the provided CBC inputs without executing code or querying the runtime.
///
/// After that step, calls of `engine_query_function` are allowed.
///
/// Repeated calls are allowed and return CBC_OK without reloading.
/// Returns CBC_OK on success and CBC_FILE_NOT_FOUND if the main CBC set with
/// `engine_set_main_cbc` cannot be opened.
CBC_EXPORT CbcStatus engine_load();

////////////////// Runtime initialization stage. //////////////////

struct INT_InterpreterInterface;
struct DYN_CJNativeInterface;

/// The initialization of the interface for communication between the cbc engine and the runtime.
CBC_EXPORT int interpreter_bridge_init(
    struct INT_InterpreterInterface* interpInterf, struct DYN_CJNativeInterface* rtInterf
);

#define READ_WEAK_REF_TOKEN "ReadWeakRef:0"
#define IS_TUPLE_TYPE_OF_TOKEN "IsTupleTypeOf:0"

typedef struct {
    char const* token;
    void* symbol;
} CbcStagingSym;

/// The part of the runtime interface that has not yet become a part of the CJNativeInterface initialized above.
///
/// This interface is chosen to make staging symbols initialization as stable as possible.
/// If any breaking change would happen here, the old token would be removed and new unique token would be added.
///
/// Example:
/// ```c
/// CbcStagingSym symbols[] = {
///   { READ_WEAK_REF_TOKEN, (void*) &CJ_MCC_ReadWeakRef },
///   { IS_TUPLE_TYPE_OF_TOKEN, (void*) &CJ_MCC_IsTupleTypeOf },
///   { "SomeOldToken", (void*) &CJ_MCC_NotNeededAnymore },
/// };
/// status = engine_initialize_rt_staging(symbols, sizeof(symbols) / sizeof(symbols[0]));
/// ```
CBC_EXPORT CbcStatus engine_initialize_rt_staging(CbcStagingSym* symbols, int count);

////////////////// Engine queries. //////////////////

/// A function in cbc can be represented as a pair of:
/// - `void* code;` function pointer - actual pointer to executable data;
/// - `void* fuh;` function handle - the pointer to the runtime representation of a function used for interpretation;
///
/// Note that both components of a pair can store `null` and at least one of them is `non-null`.
///
/// If `code != null` then the function can be called from AOT compiled managed code.
/// If `fuh != null` then the function can be called directly from the interpreter without performing ABI adaptations.
typedef struct CbcFunction {
    void* code;
    struct FunctionHandle* fuh;
} CbcFunction;

/// Invoke a dynamic interpreted handle on an initialized, registered Cangjie thread.
/// Arguments follow signature order with C default promotions;
/// Structs can only be passed by value (in accordance with Cangjie ABI).
/// Result points to storage of the declared return type, or is NULL for void.
/// Escaping exceptions return to native code with an unspecified result, then rethrow at I2N.
CBC_EXPORT void engine_invoke_function(struct FunctionHandle* fuh, void* result, ...);

typedef void (*CbcCFuncWrapperAddress)(void);

typedef struct CbcCFuncWrapper {
    char const* typeName;
    char const* funcName;
    CbcCFuncWrapperAddress address;
} CbcCFuncWrapper;

/// Register native wrappers by CBC type and method name, as in engine_query_function.
/// May be called from a library constructor before engine_load completes.
/// Registration must not run concurrently with other registrations or wrapper lookup.
/// Names are borrowed and must remain valid and unchanged for the lifetime of the engine.
/// The wrapper code must remain loaded for the same lifetime.
/// A conflicting address for an already registered name is rejected.
CBC_EXPORT CbcStatus engine_register_cfunc_wrappers(CbcCFuncWrapper const* wrappers, size_t count);

/// Query the function with the given type and function names.
/// The type name is the full name of the enclosing type and may itself contain
/// colons (e.g. "std.core:Future"); package level functions are stored in a
/// type named after the package (e.g. "$P$<pkg name>").
/// If `needTrampoline` is set, the `code` part of `CbcFunction` will contain a ready-to-use trampoline.
///
/// May be called after `engine_load`. The returned function must not be
/// invoked before `engine_lib_initialize_builtins` completes.
///
/// Returns:
/// - CBC_OK on success;
/// - CBC_INVALID_ARGUMENT if `rloc` or either name is null or empty;
/// - CBC_NOT_LOADED if `engine_load` has not completed;
/// - CBC_RESOLUTION_ERROR if the type or function is not found;
/// - CBC_AMBIGUOUS_RESOLUTION_ERROR if several functions match;
/// - CBC_TRAMPOLINES_EXHAUSTED if a trampoline was requested and the pool is exhausted.
CBC_EXPORT CbcStatus engine_query_function(CbcFunction* rloc, char const* typeName, char const* funcName, int needTrampoline);

/// The special version of `engine_query_function`, where the engine itself computes the actual `name` of the queried function.
///
/// Returns:
/// - CBC_OK on success;
/// - CBC_INVALID_ARGUMENT if `rloc` is null;
/// - CBC_NOT_LOADED if `engine_load` has not completed;
/// - CBC_MAIN_NOT_SET if `engine_set_main_cbc` was not called;
/// - CBC_RESOLUTION_ERROR if the main function is not found;
/// - CBC_TRAMPOLINES_EXHAUSTED if the trampoline pool is exhausted.
CBC_EXPORT CbcStatus engine_query_main_function(CbcFunction* rloc);

////////////////// Library initialization stage. //////////////////

typedef struct CjBuiltins {
    CbcFunction implicitThrower;
    CbcFunction futureExecute;
    CbcFunction setRuntimeCJThreadHandle;
} CjBuiltins;

/// Initialize functionality and data provided by the std library for cbcengine to use.
/// Entries with a null `code` are skipped: the corresponding builtin stays unavailable
/// and executing the operation that requires it is a fatal error.
///
/// Must be called after `engine_load` and after the runtime bridge
/// (`interpreter_bridge_init`) has completed, and before any CBC code is executed.
///
/// Returns:
/// - CBC_OK on success;
/// - CBC_INVALID_ARGUMENT if `builtins` is null;
/// - CBC_NOT_LOADED if `engine_load` has not completed (CBC-only mode);
/// - CBC_RUNTIME_NOT_INITIALIZED if the runtime bridge is not initialized (CBC-only mode);
/// - CBC_RESOLUTION_ERROR if a builtin method table cannot be built in CBC-only
///   mode, e.g. due to an unresolved inherited contract collision. The program
///   cannot run in this state.
CBC_EXPORT CbcStatus engine_lib_initialize_builtins(CjBuiltins* builtins);

////////////////// Post initialization. //////////////////

/// Install a validated hotfix set at a runtime-supported startup safe point.
CBC_EXPORT CbcStatus engine_apply_hotfix_patches();

////////////////// Convenience wrappers. //////////////////

/// Initialize builtins using two native symbols from the AOT-compiled standard
/// library and the implicit exception thrower from the loaded CBC images.
///
/// Returns:
/// - CBC_OK on success;
/// - CBC_INVALID_ARGUMENT if `resolver.find` is null;
/// - CBC_SYMBOL_NOT_FOUND if either native symbol is missing or the thrower
///   query fails for any reason, including if `engine_load` has not completed;
/// - CBC_RUNTIME_NOT_INITIALIZED if the runtime bridge is not initialized (CBC-only mode);
/// - CBC_RESOLUTION_ERROR if a builtin method table cannot be built (CBC-only mode).
CBC_EXPORT CbcStatus engine_preset_cjnative_builtins(CbcDlsym resolver);

/// Initialize builtins from the loaded CBC images without using AOT libraries.
/// Missing builtins are skipped (see `engine_lib_initialize_builtins`).
///
/// Returns:
/// - CBC_OK on success, even if some builtins are missing;
/// - CBC_NOT_LOADED if `engine_load` has not completed;
/// - CBC_AMBIGUOUS_RESOLUTION_ERROR if several functions match a builtin query;
/// - CBC_TRAMPOLINES_EXHAUSTED if the trampoline pool is exhausted;
/// - CBC_RUNTIME_NOT_INITIALIZED if the runtime bridge is not initialized (CBC-only mode);
/// - CBC_RESOLUTION_ERROR if a builtin method table cannot be built (CBC-only mode).
CBC_EXPORT CbcStatus engine_preset_cbc_builtins(void);

/// Preset staging initialization that uses provided symbol resolver.
CBC_EXPORT CbcStatus engine_preset_init_staging(CbcDlsym resolver);

/// Preset resolver that performs symbol resolution in the current executable and its transitive dependencies.
CBC_EXPORT CbcStatus engine_preset_in_executable_resolver(CbcDlsym* rloc);

/// Preset resolver that performs symbol resolution in provided shared library handle.
CBC_EXPORT CbcStatus engine_preset_in_library_resolver(CbcDlsym* rloc, void *handle);

/// Preset resolver that performs symbol resolution in shared library that hosts provided symbol.
CBC_EXPORT CbcStatus engine_preset_in_host_library_resolver(CbcDlsym* rloc, void *symbolLocation);

#ifdef __cplusplus
} // extern "C"
#endif

#endif // CBC_ENGINE_H
