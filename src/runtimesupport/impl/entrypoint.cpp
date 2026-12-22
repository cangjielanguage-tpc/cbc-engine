#include "runtimesupport/impl/entrypoint.h"

#include <alloca.h>
#include <cstdarg>
#include <cstdlib>
#include <dlfcn.h>

#include <cstring>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include "RTInterface.h"
#include "asm_export.h"
#include "asm_trampolines.h"
#include "cbc/abi.h"
#include "cbc_engine.h"
#include "cbc_loader.h"
#include "cjnative.h"
#include "engine/aot_units.h"
#include "engine/decode/reader.h"
#include "engine/engine.h"
#include "engine/image/io/filesystem.h"
#include "engine/options.h"
#include "engine/resolving_output.h"
#include "interpreter/ectype.h"
#include "interpreter/function_handle.h"
#include "resolution/resolution.h"
#include "rt_interface.h"
#include "runtimesupport/adapters.h"
#include "runtimesupport/impl/rt_syms.h"
#include "runtimesupport/typeinfo_factory.h"
#include "utils/assertion.h"
#include "utils/float16.h"
#include "utils/logger.h"
#include "utils/ostream.h"
#include "utils/rt_logger.h"

DYN_CJNativeInterface g_CJNativeInterfaceInstance;

static std::mutex g_InitializationGuard;
static bool g_Loaded;
static bool g_BridgeInitialized;
static bool g_Patched;

static CbcDlsym g_Resolver {};
static bool g_HasResolver;

bool IsEngineLoaded()
{
    return g_Loaded;
}

static std::string EngineLibraryDirectory()
{
    Dl_info info {};
    if (dladdr(reinterpret_cast<void*>(&EngineLibraryDirectory), &info) == 0 || info.dli_fname == nullptr) {
        return {};
    }
    std::string_view path(info.dli_fname);
    // TODO: make search of dir fs helper if we have them/will have them
    auto separator = path.find_last_of('/');
    if (separator == std::string_view::npos) {
        return {};
    }
    return std::string(path.substr(0, separator));
}

static void LoadCbcPaths(Engine::Loader& loader, std::string const& excludedCbc)
{
    std::string_view rest(g_cbcPath);
    while (!rest.empty()) {
        auto pos = rest.find(':');
        auto dir = rest.substr(0, pos);
        if (!dir.empty()) {
            RTSupport::LoadCbcFilesFromDirectory(loader, std::string(dir), excludedCbc);
        }
        if (pos == std::string_view::npos) {
            break;
        }
        rest.remove_prefix(pos + 1);
    }
}

/// Load the provided CBC inputs without executing code or querying the runtime.
static CbcStatus LoadEngine()
{
    std::lock_guard guard(g_InitializationGuard);
    if (g_Loaded) {
        return CBC_OK;
    }

    LOG_INFO(RTSupport::Log::rt, "start engine init");

    if (!g_HasResolver) {
        LOG_ERROR(RTSupport::Log::rt, "no symbol resolver set: foreign functions and AOT symbols will not resolve");
    }

    Engine::Loader loader(g_Resolver.ctx, g_Resolver.find);

    if (!g_cbcPath.empty()) {
        LoadCbcPaths(loader, g_mainCbc);
    }

    if (!g_mainCbc.empty()) {
        auto file = IO::TryOpenFile(g_mainCbc);
        if (file.has_value()) {
            loader.Load(std::move(file.value()), g_mainCbc);
        } else {
            LOG_ERROR(RTSupport::Log::rt, "engine load: no such file or directory {}", g_mainCbc.c_str());
            return CBC_FILE_NOT_FOUND;
        }
    }

    loader.Build();

    {
        Engine::Session session(Engine::GetEngineInstance());
        Engine::Aot::BindUnits(session);
    }

    {
        Engine::Session session(Engine::GetEngineInstance());
        RTSupport::InitBuiltinTypeInfos(session);
    }

    LOG_INFO(RTSupport::Log::rt, "end engine init");

    g_Loaded = true;
    return CBC_OK;
}

static void EnsureHelpersPrepared(Engine::Session& session)
{
    auto& fuhManager = Interpretation::FunctionHandleManager::Of(session);
    fuhManager.FindAndPrepareHelpers(session);
}

static void PerformPatching()
{
    LOG_INFO(RTSupport::Log::rt, "start patching");

    auto& engine = Engine::GetEngineInstance();

    Engine::Session session(engine);

    auto& fuhManager = Interpretation::FunctionHandleManager::Of(engine);

    fuhManager.FindAndPrepareHelpers(session);

    for (auto& file : engine.Files()) {
        // TODO: list patches in CBC file header
        for (auto type : Decode::AllEntries(session, file.GetTypeIndex())) {
            auto def = Decode::Read(session, type);
            if (!def.GetFlags().Is(Image::TypeFlag::PATCH)) {
                continue;
            }

            auto pkgName = Decode::Read(session, def.GetName());
            pkgName      = pkgName.substr(3);

            LOG_INFO(RTSupport::Log::rt, "patching package {}", pkgName);

            auto patchPrefix = "$" + std::string(pkgName);

            auto patchFlagName  = patchPrefix + "$packageInit$GVF";
            auto patchClassName = std::string(pkgName) + ":" + patchPrefix + "$PackageInitPatch$GC";

            // Get patched type info
            auto ti = g_CJNativeInterfaceInstance.typeInfo(patchClassName.c_str());
            if (ti == nullptr) {
                LOG_ERROR(RTSupport::Log::rt, "patch TI not found {}", patchClassName);
                continue;
            }

            LOG_INFO(RTSupport::Log::rt, "patching ti found {}", patchClassName);

            // Corresponding extension def (TODO: check it)
            auto edef = ti->vExtensionDataStart[1];

            for (auto mdefId : Decode::AllEntries(session, def.GetMethods())) {
                auto mdef = Decode::Read(session, mdefId);

                auto idx = -1;
                if (mdef.GetFlags().Is(Image::MethodFlag::PKG_INIT)) {
                    idx = 0;
                }
                if (mdef.GetFlags().Is(Image::MethodFlag::LIT_INIT)) {
                    idx = 1;
                }

                if (idx != -1) {
                    LOGS_INFO(RTSupport::Log::rt, session, "patching funcTable[{}] with {}", idx, mdef.Name());
                    auto fuh = fuhManager.AcquireTagged(session, mdef.GetIdentifier());
                    auto ptr = fuhManager.GetFunctionPtrForDirectCall(fuh);

                    edef->funcTable[idx] = ptr;
                }
            };

            // Set patched flag
            auto& deps = engine.Dependencies();
            auto flag  = deps.FindSymbol(patchFlagName);
            if (flag == nullptr) {
                LOG_ERROR(RTSupport::Log::rt, "patching flag field not found {}", patchFlagName);
                continue;
            }

            *(bool*)flag = true;
        };
    }

    LOG_INFO(RTSupport::Log::rt, "end patching");
}

extern "C" Interpretation::Ectype* engine_fiber_data_init(DYN_CJThreadSpecificData* data)
{
    ASSERTION(*data == nullptr, "Incorrect data value: %p", *data);

    auto ectype = new Interpretation::Ectype();
    if (!ectype) {
        FATAL("Ectype allocation error");
    }

    *data = ectype;

    LOG_INFO(RTSupport::Log::rt, "fiber init, fsd: {}, ectype: {}", Stream::Hex(data), Stream::Hex(ectype));

    return ectype;
}

namespace {

static const Interpretation::CFuncInfo* GetCFuncInfo(Interpretation::DynamicFunctionHandle* fuh)
{
    if (auto* info = fuh->cfuncInfo.load(std::memory_order_acquire)) {
        return info;
    }

    std::lock_guard guard(fuh->lock);
    if (auto* info = fuh->cfuncInfo.load(std::memory_order_relaxed)) {
        return info;
    }

    using Cbc::CbcTypeKind;
    using Engine::TermKind;
    using Interpretation::CFuncInfo;
    Engine::Session session(Engine::GetEngineInstance());
    Resolution::Resolver resolver(session, fuh->methodDef);
    auto def       = Decode::Read(session, fuh->methodDef);
    auto signature = Engine::TermManager::Resolve(session, def.Signature());

    ASSERT(def->arity == 0);
    ASSERT(def->abiKind == Image::MethodAbiKind::STATIC);

    auto count = signature.GetLength() - 1;
    auto* args = static_cast<CFuncInfo::Argument*>(std::malloc(sizeof(CFuncInfo::Argument) * count));
    if (args == nullptr && count != 0) {
        FATAL("out of memory");
    }

    auto* info      = new CFuncInfo();
    info->arguments = { args, count };

    Cbc::AbiAssigner abi;
    info->resultKind     = resolver.Wrap(signature.Subterm(count)).GetKind();
    info->resultLocation = def.GetABIFlags().Is(Image::MethodRefFlag::SRET) ? abi.ConsumeSret() : Cbc::Location::Nil();

    for (uint32_t i = 0; i < count; i++) {
        auto term = signature.Subterm(i);
        auto kind = resolver.Wrap(term).GetKind();
        if (kind == CbcTypeKind::REC || term.GetKind() == TermKind::C_POINTER || term.GetKind() == TermKind::BSTRING) {
            kind = sizeof(void*) == 8 ? CbcTypeKind::U64 : CbcTypeKind::U32;
        }
        args[i] = { kind, abi.Consume(kind) };
    }

    info->tailSize = abi.MaxStackBytes();
    fuh->cfuncInfo.store(info, std::memory_order_release);
    return info;
}

CbcStatus SetTableOption(std::string_view key, std::string_view value)
{
    switch (Options::SetOption(Engine::g_tables, key, value)) {
        case Options::Table::Status::OK:
            return CBC_OK;
        case Options::Table::Status::INVALID_OPTION:
            LOG_ERROR(RTSupport::Log::rt, "invalid option {}={}", key, value);
            return CBC_INVALID_ARGUMENT;
        case Options::Table::Status::UNKNOWN_OPTION:
            LOG_ERROR(RTSupport::Log::rt, "unknown option {}={}", key, value);
            return CBC_INVALID_ARGUMENT;
    }
    return CBC_INVALID_ARGUMENT;
}

/// Splits a `key=value` token; returns false if the token is malformed.
bool SplitKeyVal(std::string_view token, std::string_view& key, std::string_view& value)
{
    auto eqPos = token.find('=');
    if (eqPos == std::string_view::npos || eqPos + 1 >= token.size()) {
        return false;
    }
    key   = token.substr(0, eqPos);
    value = token.substr(eqPos + 1);
    return true;
}

CbcStatus FillQueryResult(
    CbcFunction* rloc,
    Engine::Session& session,
    Image::Identifier<Image::MethodDefinition> methodDef,
    bool needTrampoline
)
{
    auto& engine     = Engine::GetEngineInstance();
    auto& fuhManager = Interpretation::FunctionHandleManager::Of(engine);

    auto tagged = fuhManager.AcquireTagged(session, methodDef);

    rloc->code = nullptr;
    rloc->fuh  = nullptr;

    if (auto* staticFuh = std::get_if<Interpretation::StaticFunctionHandle*>(&tagged)) {
        // AOT compiled function is directly callable, no trampoline is needed.
        rloc->code = (*staticFuh)->function;
        rloc->fuh  = reinterpret_cast<struct FunctionHandle*>(&(*staticFuh)->base);
        return CBC_OK;
    }

    auto* dynFuh = std::get<Interpretation::DynamicFunctionHandle*>(tagged);
    rloc->fuh    = reinterpret_cast<struct FunctionHandle*>(&dynFuh->base);

    if (needTrampoline) {
        auto trampoline = RTSupport::Adapters::TryGetDirectCallTrampoline(dynFuh);
        if (trampoline == nullptr) {
            LOG_ERROR(RTSupport::Log::rt, "trampoline pool exhausted for query {}", methodDef.Pack());
            return CBC_TRAMPOLINES_EXHAUSTED;
        }
        rloc->code = trampoline;
    }
    return CBC_OK;
}

/// Finds a method by the type name and the function name.
/// The type name is the full name of the enclosing type and may itself contain
/// colons (e.g. "std.core:Future"); package level functions are stored in a
/// type named after the package (e.g. "$P$<pkg name>").
std::optional<Image::Identifier<Image::MethodDefinition>> FindMethodByName(
    Engine::Session& session, std::string_view typeName, std::string_view funcName, CbcStatus* status
)
{
    auto& engine = Engine::GetEngineInstance();

    auto type = engine.FindType(session, typeName);
    if (!type.has_value()) {
        LOG_ERROR(RTSupport::Log::rt, "type not found {}", typeName);
        *status = CBC_RESOLUTION_ERROR;
        return std::nullopt;
    }

    auto typeDef = Decode::Read(session, type.value());

    int count                                                       = 0;
    std::optional<Image::Identifier<Image::MethodDefinition>> found = std::nullopt;
    for (auto m : Decode::Reader::FindBucket(session, typeDef.GetMethods(), funcName)) {
        count++;
        found = m;
    }

    if (count > 1) {
        LOG_ERROR(RTSupport::Log::rt, "ambiguous function query {}:{}", typeName, funcName);
        *status = CBC_AMBIGUOUS_RESOLUTION_ERROR;
        return std::nullopt;
    }
    if (count == 0) {
        LOG_ERROR(RTSupport::Log::rt, "function not found {}:{}", typeName, funcName);
        *status = CBC_RESOLUTION_ERROR;
        return std::nullopt;
    }

    *status = CBC_OK;
    return found;
}

} // namespace

static void N2IGetUnwind(void* fa, void* pc, void** faSaved, void** pcSaved)
{
    auto* frame = static_cast<uint8_t*>(fa);
    *faSaved    = *reinterpret_cast<void**>(frame - N2I_SAVED_FA_OFFSET);
    *pcSaved    = *reinterpret_cast<void**>(frame - N2I_SAVED_PC_OFFSET);
}

static INT_FrameKind ClassifyFrame(void* fa, void* pc)
{
    static_assert(UNWIND_STATE_NORMAL == DYN_UNWIND_NORMAL);
    static_assert(UNWIND_STATE_NATIVE == DYN_UNWIND_NATIVE);
    auto address = reinterpret_cast<uintptr_t>(pc);
    auto inRange = [address](void (*start)(), void (*end)()) {
        return reinterpret_cast<uintptr_t>(start) <= address && address < reinterpret_cast<uintptr_t>(end);
    };
    INT_FrameKind kind = INT_ILLEGAL;
    if (inRange(Asm::engine_n2i_call_pc_start, Asm::engine_n2i_call_pc_end)) {
        kind = INT_N2I;
    } else if (inRange(Asm::engine_c2i_call_pc_start, Asm::engine_c2i_call_pc_end)) {
        kind = INT_C2I;
    } else if (inRange(Asm::engine_c_abi_adapter_start, Asm::engine_c_abi_adapter_end)) {
        kind = INT_I2N;
    } else if (inRange(Asm::engine_interpreted_start, Asm::engine_interpreted_end) ||
               inRange(Asm::engine_exception_start, Asm::engine_exception_end)) {
        kind = INT_INTERPRETED;
    }
    return kind;
}

static void* GetLandingPad(void* fa, void* pc)
{
    if (fa == nullptr || ClassifyFrame(fa, pc) != INT_INTERPRETED) {
        return nullptr;
    }
    auto* reader = reinterpret_cast<Decoder::ByteReader*>(static_cast<uint8_t*>(fa) - READER_SLOT_OFFSET);
    auto* fuh = *reinterpret_cast<Interpretation::DynamicFunctionHandle**>(static_cast<uint8_t*>(fa) - FUH_SLOT_OFFSET);
    if (reader->Cursor() == fuh->bytecode.load()->code.bytecode) {
        if (pc != reinterpret_cast<void*>(&Asm::engine_after_stack_grow)) {
            return nullptr;
        }
        return reinterpret_cast<void*>(&Asm::engine_soe_landing_pad);
    }
    return reinterpret_cast<void*>(&Asm::common_landing_pad);
}

extern "C" {
/// This symbol is exported to the runtime, which would initialize engine.
CBC_EXPORT int interpreter_bridge_init(
    struct INT_InterpreterInterface* interpInterf, struct DYN_CJNativeInterface* rtInterf
);

/// Only records the unit. The call arrives from inside `dlopen`, or before
/// `main`, i.e. while `GetEngineInstance()` is still unset, so resolving
/// anything here is not possible; the tables are filled lazily, per unit,
/// when a reference into that unit is first resolved.
CBC_EXPORT void engine_register_aot_unit(CbcAotDescriptor const* descriptor, CbcAotLink* link)
{
    if (descriptor == nullptr || link == nullptr) {
        LOG_WARN(RTSupport::Log::rt, "engine_register_aot_unit: null descriptor or link");
        return;
    }
    Engine::Aot::RegisterUnit(descriptor, link);
    LOG_TRACE(
        RTSupport::Log::rt,
        "engine_register_aot_unit: unit \"{}\" at {}",
        Engine::Aot::Fingerprint(*descriptor),
        descriptor
    );
}

CBC_EXPORT CbcStatus engine_set_cbcpath(char const* cbcPath)
{
    if (cbcPath == nullptr || cbcPath[0] == '\0') {
        return CBC_INVALID_ARGUMENT;
    }
    std::lock_guard guard(g_InitializationGuard);
    if (g_Loaded) {
        return CBC_INVALID_STATE;
    }
    if (g_cbcPath.empty()) {
        g_cbcPath = cbcPath;
    } else {
        g_cbcPath += ':';
        g_cbcPath += cbcPath;
    }
    return CBC_OK;
}

CBC_EXPORT CbcStatus engine_set_main_cbc(char const* mainCbc)
{
    if (mainCbc == nullptr || mainCbc[0] == '\0') {
        return CBC_INVALID_ARGUMENT;
    }
    std::lock_guard guard(g_InitializationGuard);
    if (g_Loaded) {
        return CBC_INVALID_STATE;
    }
    g_mainCbc = mainCbc;
    return CBC_OK;
}

CBC_EXPORT CbcStatus engine_parse_options(char const* text)
{
    if (text == nullptr) {
        return CBC_OK;
    }
    std::lock_guard guard(g_InitializationGuard);

    std::string_view rest(text);
    while (!rest.empty()) {
        auto pos   = rest.find(' ');
        auto token = rest.substr(0, pos);

        if (!token.empty()) {
            std::string_view key;
            std::string_view value;
            if (!SplitKeyVal(token, key, value)) {
                LOG_ERROR(RTSupport::Log::rt, "invalid option format {}", token);
                return CBC_INVALID_ARGUMENT;
            }
            auto status = SetTableOption(key, value);
            if (status != CBC_OK) {
                return status;
            }
        }

        if (pos == std::string_view::npos) {
            break;
        }
        rest.remove_prefix(pos + 1);
    }
    return CBC_OK;
}

CBC_EXPORT CbcStatus engine_set_kv_option(char const* key, char const* value)
{
    if (key == nullptr || value == nullptr) {
        return CBC_INVALID_ARGUMENT;
    }
    std::lock_guard guard(g_InitializationGuard);
    return SetTableOption(key, value);
}

CBC_EXPORT CbcStatus engine_set_symbol_resolver(CbcDlsym dlsym)
{
    if (dlsym.find == nullptr) {
        return CBC_INVALID_ARGUMENT;
    }
    std::lock_guard guard(g_InitializationGuard);
    g_Resolver    = dlsym;
    g_HasResolver = true;
    return CBC_OK;
}

CBC_EXPORT CbcStatus engine_load() { return LoadEngine(); }

CBC_EXPORT void engine_invoke_function(FunctionHandle* handle, void* result, ...)
{
    using Cbc::CbcTypeKind;

    auto* fuh        = reinterpret_cast<Interpretation::DynamicFunctionHandle*>(handle);
    const auto* info = GetCFuncInfo(fuh);

    auto& interface = g_CJNativeInterfaceInstance;
    // Leave before touching Ectype; the carrier may change during the transition.
    bool leftSaferegion = interface.leaveSaferegion();
    auto* tls           = static_cast<RTSupport::ThreadLocalData*>(interface.getThreadLocalData());
    auto& slot   = tls->cjthread->ectype;
    auto* ectype = slot ? static_cast<Interpretation::Ectype*>(slot) : engine_fiber_data_init(&slot);
    auto* tail   = info->tailSize ? static_cast<uint8_t*>(alloca(info->tailSize)) : nullptr;

    const auto desc = Cbc::AbiAssigner::PlatformDescription::FromTraits<Cbc::HOST_PLATFORM>();
    auto put        = [&](Cbc::Location location, Interpretation::Value::Primitive value, CbcTypeKind kind) {
        if (location.Kind() == Cbc::Location::IREG) {
            ectype->Put(Cbc::IReg::From(location.IRegIdx()), value);
        } else if (location.Kind() == Cbc::Location::FREG) {
            ectype->Put(Cbc::FReg::From(location.FRegIdx()), value);
        } else {
            auto size = Cbc::StackArgSize(kind, desc.compactStackSlots);
            std::memcpy(tail + location.StackOffset(), &value, size);
        }
    };

    // Set SRET register.
    if (info->resultLocation.Kind() != Cbc::Location::NIL) {
        put(info->resultLocation,
            Interpretation::Value::Primitive { .u64 = reinterpret_cast<uintptr_t>(result) },
            CbcTypeKind::REC);
    }

    // Set argument registers.
    va_list args;
    va_start(args, result);
    for (const auto& argument : info->arguments) {
        Interpretation::Value::Primitive value { .u64 = 0 };
        switch (argument.kind) {
            case CbcTypeKind::BOOL:
            case CbcTypeKind::U8:
            case CbcTypeKind::U16:  value.u64 = va_arg(args, unsigned); break;
            case CbcTypeKind::I8:
            case CbcTypeKind::I16:  value.u64 = va_arg(args, int); break;
            case CbcTypeKind::I32:  value.u64 = va_arg(args, int32_t); break;
            case CbcTypeKind::U32:  value.u64 = va_arg(args, uint32_t); break;
            case CbcTypeKind::I64:  value.u64 = va_arg(args, int64_t); break;
            case CbcTypeKind::U64:  value.u64 = va_arg(args, uint64_t); break;
            case CbcTypeKind::F16:  value.f16 = Utils::F64toF16(va_arg(args, double)); break;
            case CbcTypeKind::F32:  value.f32 = va_arg(args, double); break;
            case CbcTypeKind::F64:  value.f64 = va_arg(args, double); break;
            default:                FATAL("Unsupported N2I argument kind: %d", argument.kind);
        }
        put(argument.location, value, argument.kind);
    }
    va_end(args);

    uint64_t results[2];
    Asm::engine_call_n2i(fuh, ectype, tls, tail, results);

    if (leftSaferegion) {
        interface.enterSaferegion(false); // The stub restored the native unwind context.
    }

    // Set result if scalar value is returned.
    if (result && info->resultLocation.Kind() == Cbc::Location::NIL && info->resultKind != CbcTypeKind::VOID) {
        auto bits = results[Cbc::IsFloat(info->resultKind) ? 1 : 0];
        std::memcpy(result, &bits, Cbc::StackArgSize(info->resultKind, true));
    }
}

CBC_EXPORT CbcStatus engine_query_function(
    CbcFunction* rloc, char const* typeName, char const* funcName, int needTrampoline
)
{
    if (rloc == nullptr || typeName == nullptr || typeName[0] == '\0' || funcName == nullptr ||
        funcName[0] == '\0') {
        return CBC_INVALID_ARGUMENT;
    }
    std::lock_guard guard(g_InitializationGuard);
    if (!g_Loaded) {
        return CBC_NOT_LOADED;
    }

    auto& engine = Engine::GetEngineInstance();
    Engine::Session session(engine);
    EnsureHelpersPrepared(session);

    CbcStatus status = CBC_OK;
    auto method = FindMethodByName(session, typeName, funcName, &status);
    if (!method.has_value()) {
        return status;
    }
    return FillQueryResult(rloc, session, method.value(), needTrampoline != 0);
}

CBC_EXPORT CbcStatus engine_query_main_function(CbcFunction* rloc)
{
    if (rloc == nullptr) {
        return CBC_INVALID_ARGUMENT;
    }
    std::lock_guard guard(g_InitializationGuard);
    if (!g_Loaded) {
        return CBC_NOT_LOADED;
    }
    if (g_mainCbc.empty()) {
        LOG_ERROR(RTSupport::Log::rt, "main cbc is not set");
        return CBC_MAIN_NOT_SET;
    }

    auto& engine = Engine::GetEngineInstance();
    Engine::Session session(engine);
    EnsureHelpersPrepared(session);

    auto main = engine.FindMain(session, g_mainCbc);
    if (!main.has_value()) {
        LOG_ERROR(RTSupport::Log::rt, "main function not found in {}", g_mainCbc);
        return CBC_RESOLUTION_ERROR;
    }
    return FillQueryResult(rloc, session, main.value(), true);
}

CBC_EXPORT CbcStatus engine_initialize_rt_staging(CbcStagingSym* symbols, int count)
{
    if (count < 0 || (count > 0 && symbols == nullptr)) {
        return CBC_INVALID_ARGUMENT;
    }
    std::lock_guard guard(g_InitializationGuard);

    for (int i = 0; i < count; i++) {
        auto& sym = symbols[i];
        if (sym.token == nullptr) {
            return CBC_INVALID_ARGUMENT;
        }
        if (std::strcmp(sym.token, READ_WEAK_REF_TOKEN) == 0) {
            if (sym.symbol == nullptr) {
                return CBC_INVALID_ARGUMENT;
            }
            RTSupport::InstallReadWeakRef(sym.symbol);
            continue;
        }
        if (std::strcmp(sym.token, IS_TUPLE_TYPE_OF_TOKEN) == 0) {
            if (sym.symbol == nullptr) {
                return CBC_INVALID_ARGUMENT;
            }
            RTSupport::InstallIsTupleTypeOf(sym.symbol);
            continue;
        }
        LOG_ERROR(RTSupport::Log::rt, "unknown staging symbol token {}", sym.token);
        return CBC_UNKNOWN_TOKEN;
    }
    return CBC_OK;
}

CBC_EXPORT CbcStatus engine_lib_initialize_builtins(CjBuiltins* builtins)
{
    if (builtins == nullptr) {
        return CBC_INVALID_ARGUMENT;
    }
    std::lock_guard guard(g_InitializationGuard);
    // Entries with a null `code` are skipped: the builtin stays unavailable and
    // executing the operation that requires it is a fatal error. Previously
    // installed builtins are not overwritten.
    RTSupport::InstallBuiltins(
        builtins->implicitThrower.code,
        builtins->futureExecute.code,
        builtins->setRuntimeCJThreadHandle.code
    );
    return CBC_OK;
}

CBC_EXPORT CbcStatus engine_apply_hotfix_patches()
{
    std::lock_guard guard(g_InitializationGuard);
    if (!g_Loaded) {
        return CBC_NOT_LOADED;
    }
    if (!g_BridgeInitialized) {
        LOG_ERROR(RTSupport::Log::rt, "hotfix patching requires the runtime to be initialized");
        return CBC_RUNTIME_NOT_INITIALIZED;
    }
    if (g_Patched) {
        return CBC_OK;
    }

    PerformPatching();
    g_Patched = true;
    return CBC_OK;
}

CBC_EXPORT int interpreter_bridge_init(
    struct INT_InterpreterInterface* interpInterf, struct DYN_CJNativeInterface* rtInterf
)
{
    static_assert(std::is_same_v<decltype(&interpreter_bridge_init), INT_InitInterpreter>);
    if (rtInterf == nullptr || rtInterf->version != DYN_CJNATIVE_INTERFACE_VERSION) {
        LOG_ERROR(
            RTSupport::Log::rt,
            "Unexpected DYN_CJNativeInterface version: expected {}, actual {}",
            DYN_CJNATIVE_INTERFACE_VERSION,
            rtInterf != nullptr ? rtInterf->version : -1
        );
        return 1;
    }

    if (rtInterf->carrierSpecificOffset != TLS_FIBER_DATA_OFFSET ||
        rtInterf->cjThreadSpecificOffset != FIBER_DATA_ECTYPE_OFFSET) {
        LOG_ERROR(
            RTSupport::Log::rt,
            "Unexpected TLS offsets: carrier expected {}, actual {}; ectype expected {}, actual {}",
            TLS_FIBER_DATA_OFFSET,
            rtInterf->carrierSpecificOffset,
            FIBER_DATA_ECTYPE_OFFSET,
            rtInterf->cjThreadSpecificOffset
        );
        return 1;
    }

    if (!RTSupport::Initialize(rtInterf)) {
        LOG_ERROR(RTSupport::Log::rt, "failed to initialize runtime symbols");
        return 1;
    }
    g_CJNativeInterfaceInstance = *rtInterf;

    interpInterf->version                  = INT_INTERPRETER_INTERFACE_VERSION;
    interpInterf->cjThreadSpecificDataSize = sizeof(Interpretation::Ectype);
    interpInterf->classifyFrame            = &ClassifyFrame;
    interpInterf->n2iGetUnwind             = &N2IGetUnwind;
    interpInterf->cjThreadOnStart          = &FiberStart;
    interpInterf->cjThreadOnDestroy        = &FiberDestroy;

    interpInterf->iterateFramesWithState   = &IterateFramesWithState;
    interpInterf->visitFrameRootsExpansion = &VisitFrameRootsExpansion;
    interpInterf->visitFrameRootsMarking   = &VisitFrameRootsMarking;
    interpInterf->visitFrameRootsAdjusting = &VisitFrameRootsAdjusting;
    interpInterf->visitGlobalRoots         = &VisitGlobalRoots;

    interpInterf->getFrameSize      = &GetFrameSize;
    interpInterf->frameInfoProvider = &FrameInfoProvider;
    interpInterf->visitFrameDescriptions = &VisitFrameDescriptionsProvider;

    interpInterf->getLandingPad = &GetLandingPad;

    Asm::engine_carrier_specific_offset  = g_CJNativeInterfaceInstance.carrierSpecificOffset;
    Asm::engine_cjthread_specific_offset = g_CJNativeInterfaceInstance.cjThreadSpecificOffset;

    Asm::engine_tls_function              = g_CJNativeInterfaceInstance.getThreadLocalData;
    Asm::engine_throw_out_of_interpreter  = g_CJNativeInterfaceInstance.throwException;
    Asm::engine_newobject_function        = g_CJNativeInterfaceInstance.objectAlloc;
    Asm::engine_newobject_pinned_function = g_CJNativeInterfaceInstance.newPinnedObject;
    Asm::engine_newarray_function         = g_CJNativeInterfaceInstance.arrayAlloc;
    Asm::engine_stack_grow_stub           = g_CJNativeInterfaceInstance.stackGrowStub;

    Asm::engine_i2n_stub = g_CJNativeInterfaceInstance.i2nStub;

    Asm::engine_get_published_unwind_context = g_CJNativeInterfaceInstance.getPublishedUnwindContext;
    Asm::engine_set_published_unwind_context = g_CJNativeInterfaceInstance.setPublishedUnwindContext;
    Asm::engine_set_stack_grow               = g_CJNativeInterfaceInstance.setStackGrow;

    g_BridgeInitialized = true;
    return 0;
}

} // extern "C"
