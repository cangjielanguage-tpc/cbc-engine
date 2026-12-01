#include "runtimesupport/typeinfo_factory.h"
#include "RTInterface.h"
#include "RuntimeTypes.h"
#include "engine/engine.h"
#include "engine/field_layout.h"
#include "engine/image/flags.h"
#include "engine/image/type_kind.h"
#include "engine/method_table.h"
#include "engine/options.h"
#include "engine/resolving_output.h"
#include "engine/terms.h"
#include "interpreter/function_handle.h"
#include "interpreter/interpretation_loop.h"
#include "runtimesupport/adapters.h"
#include "runtimesupport/impl/cjnative.h"
#include "runtimesupport/impl/typeinfo_ext.h"
#include "runtimesupport/runtime.h"
#include "utils/assertion.h"
#include "utils/logger.h"
#include "utils/ostream.h"
#include "utils/rt_logger.h"
#include "utils/span.h"
#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <optional>
#include <string_view>
#include <thread>

namespace RTSupport {

// TypeInfo flags
static constexpr uint8_t HAS_REF_FIELD    = 0b00000001;
static constexpr uint8_t HAS_FINALIZER    = 0b00000010;
static constexpr uint8_t FUTURE_CLASS     = 0b00000100;
static constexpr uint8_t MUTEX_CLASS      = 0b00001000;
static constexpr uint8_t MONITOR_CLASS    = 0b00010000;
static constexpr uint8_t WAIT_QUEUE_CLASS = 0b00100000;
static constexpr uint8_t HAS_REFLECTION   = 0b01000000;
static constexpr uint8_t HAS_EXT_PART     = 0b10000000;

static constexpr std::string_view CORE_FUTURE_TYPE_NAME = "std.core:Future";

static constexpr std::string_view STD_REF_WEAK_REF_TYPE_NAME = "std.ref:WeakRef";

// Runtime-backed synchronization classes are declared as empty (or nearly
// empty) Cangjie classes, but the runtime intrinsics (`mutexInit`, `monitorInit`,
// `waitQueueInit`, `futureInit`, ...) interpret their object bodies as raw
// synchronization structs (`CJMutex`, `CJMonitor`, `CJWaitQueue`, `CJFuture`,
// see runtime `Sync.h`). The Cangjie field layout alone yields a zero/near-zero
// instance size, so neighbouring allocations would overlap the body and corrupt
// the synchronization state. The AOT compiler hard-encodes the struct size and
// the corresponding sync-class flag into the TypeInfo metadata; mirror that here.
// `MultiConditionMonitor` is not in this table: its body only holds the
// `mutex: Mutex` reference field, which the runtime reads through the first field
// of `CJMultiConditionMonitor`.
//
// `std.core:Future` is generic, and generic instantiations are named with the
// type-argument suffix (e.g. `std.core:Future<Unit>`); `isGenericPrefix` selects
// prefix matching for such names. The prefix must be followed by `<` or end the
// name, so that unrelated classes like `std.core:FutureResult` do not match.
struct SyncClassBodyOverride {
    std::string_view name;
    int64_t instanceSize;
    uint8_t flag;
    bool isGenericPrefix;
};
static constexpr SyncClassBodyOverride SYNC_CLASS_BODY_OVERRIDES[] = {
    {"std.core:Future", 160, FUTURE_CLASS, true       },
    {"std.sync:Mutex", 160, MUTEX_CLASS, false        },
    {"std.sync:Monitor", 160, MONITOR_CLASS, false    },
    {"std.sync:WaitQueue", 160, WAIT_QUEUE_CLASS, false},
};

static bool MatchesSyncClassBodyOverride(std::string_view name, SyncClassBodyOverride const& override)
{
    if (!override.isGenericPrefix) {
        return name == override.name;
    }
    return name.size() >= override.name.size()
        && name.compare(0, override.name.size(), override.name) == 0
        && (name.size() == override.name.size() || name[override.name.size()] == '<');
}

template <typename T> static T* Alloc(size_t cnt = 1) { return reinterpret_cast<T*>(std::malloc(sizeof(T) * cnt)); }

// Common allocation unit of the engine-built type infos.
struct TiWrapper {
    uint64_t magic;
    CbcTypeInfo info;
};

// The magic is never checked, it only marks the allocation as an engine-built type info (handy in heap dumps).
static constexpr uint64_t TI_WRAPPER_MAGIC = 0xfedcba0987654321;

static TiWrapper* AllocTiWrapper()
{
    auto wrapper = Alloc<TiWrapper>();
    if (wrapper != nullptr) {
        wrapper->magic = TI_WRAPPER_MAGIC;
    }
    return wrapper;
}

static std::optional<TypeInfo> QueryTypeInfoAOTByName(char const* str);
static void* QueryTypeTemplate(Engine::Session& session, char const* typeName);

static char* ConstructTypeInfoName(std::string_view str)
{
    auto size  = str.size();
    auto data  = str.data();
    char* cStr = Alloc<char>(size + 1);
    if (!cStr) {
        return nullptr;
    }

    std::memcpy(cStr, data, size);
    cStr[size] = 0;

    return cStr;
}

/// OuterTI plays the role of "class type context".
/// Example:
/// interface J<T> {
///     func foo(): Unit
/// }
/// interface I<T, K> <: J<T> {
///     func foo(): Unit {
///         // outerTI == TypeInfo[I<T, K>]
///         // Use(outerTI.typeArgs[0], outerTi.typeArgs[1])
///         Use(T, K)
///     }
/// }
/// class Foo <: I<Int64, Int64> {}
/// func use(f: Foo) {
///     // outerTI := GetMethodOuterTI(f.ti, TypeInfo[I<i64, i64>], foo_idx)
///     f.foo()
/// }
/// To use `T` and `K` type vars in `foo` an extra parameter `outerTI` will be passed,
/// which holds TypeInfo of `I<T, K>`.
///
/// These outer ti instances are stored in function table as:
/// [f0, f1, .., fn, ti0, ti1, .., tin]
union OuterTIFuncUnion {
    DYN_FuncPtr func;
    DYN_TypeInfo* typeInfo;
};

/// This class is almost 1-to-1 maps to fields of TypeInfo.
/// The builder is needed mainly to properly manage memory in case of unexpected
/// errors like resolution failures.
///
/// The main building strategy is:
/// - fill out all fields of builder;
/// - create an instance of TypeInfo and move everything to the allocated instance.
///
/// In case of errors, the fields would be freed in destructor. To avoid use-after-free,
/// after successful build, fields of builder are zeroed.
struct TypeInfoBuilder {
    char* name = nullptr;
    int8_t type;
    uint8_t flag      = 0;
    uint16_t fieldNum = 0;

    // holds uint32_t
    int64_t instanceSize  = -1;
    int64_t componentSize = -1;

    DYN_GCTib gctib { .raw = GCTIB_SIGN_BIT };
    StdGCTib* longgctib = nullptr;
    uint32_t uuid       = 0;
    uint8_t align;
    int8_t typeArgsNum                  = 0;
    uint16_t validInheritNum            = (1 << 15); // high bit means method table is not initialized
    uint32_t* fieldOffsets              = nullptr;
    DYN_FuncPtr typeTemplateOrFinalizer = nullptr;
    DYN_TypeInfo** typeArgs             = nullptr;
    DYN_TypeInfo** fields               = nullptr;

    DYN_TypeInfo* superTypeInfo = nullptr;

    DYN_ExtensionData** extDefs    = nullptr;
    OuterTIFuncUnion* flatMethods  = nullptr;
    DYN_ExtensionData* flatExtDefs = nullptr;

    Interpretation::FunctionHandle** dataMT = nullptr;

    CbcTypeInfo* typeInfo;

    bool built = false;

    std::string_view aotTypeDefName = "";
    bool isAot                      = false;
    bool needExtDefs                = false;
    bool needFields                 = false;
    bool isLambda                   = false;

    Engine::GlobalTerm term;
    Engine::Session& session;
    Engine::Term superType = Engine::Term::Predefined(Engine::TermKind::NIL);

    TypeInfoBuilder(CbcTypeInfo* typeInfo, Engine::Session& session, Engine::GlobalTerm term)
        : typeInfo(typeInfo),
          term(term),
          session(session)
    {}

    void Identify()
    {
        switch (term.GetKind()) {
            case Engine::TermKind::CANGJIE_ARRAY:
                type           = TYPE_KIND_RAWARRAY;
                needExtDefs    = false;
                needFields     = false;
                isAot          = true;
                aotTypeDefName = "RawArray";
                superType      = term.Subterm(0);
                flag           = HAS_REF_FIELD;
                gctib          = { .ptr = nullptr };
                return;
            case Engine::TermKind::VARRAY:
                type           = TYPE_KIND_VARRAY;
                isAot          = true;
                aotTypeDefName = "VArray";
                superType      = term.Subterm(0);
                return;
            case Engine::TermKind::TUPLE:
                type           = TYPE_KIND_TUPLE;
                needExtDefs    = false;
                needFields     = true;
                isAot          = true;
                aotTypeDefName = "Tuple";
                return;
            case Engine::TermKind::C_POINTER:
                type           = TYPE_KIND_CPOINTER;
                needExtDefs    = false;
                needFields     = false;
                isAot          = true;
                aotTypeDefName = "CPointer";
                superType      = term.Subterm(0);
                return;
            case Engine::TermKind::GENERIC_CONTEXT:
                type           = TYPE_KIND_STRUCT;
                needExtDefs    = false;
                needFields     = false;
                isAot          = false;
                aotTypeDefName = "GenericContext";
                return;
            default: {
            }
        }
        Engine::ClassSubstitution sub(session, term);
        auto ident     = Engine::ExtractTypeDefIdentifier(term);
        auto def       = Decode::Read(session, ident);
        aotTypeDefName = Decode::Read(session, def.GetName());

        superType = sub.Substitute(Engine::TermManager::Resolve(session, def.GetSuperType()));

        isAot = def.GetFlags().Is(Image::TypeFlag::AOT);
        switch (def.GetFlags().GetTypeKind()) {
            case Image::TypeKind::INTERFACE:
                type        = TYPE_KIND_INTERFACE;
                needExtDefs = !isAot;
                needFields  = false;
                break;
            case Image::TypeKind::RECORD:
                type        = TYPE_KIND_STRUCT;
                needExtDefs = true;
                needFields  = true;
                break;
            case Image::TypeKind::CLASS:
                type        = TYPE_KIND_CLASS;
                needExtDefs = !isAot;
                needFields  = true;
                if (aotTypeDefName == STD_REF_WEAK_REF_TYPE_NAME) {
                    type = TYPE_KIND_WEAKREF_CLASS;
                }
                break;
            case Image::TypeKind::LAMBDA:
                type        = TYPE_KIND_CLASS;
                needExtDefs = false;
                needFields  = true;
                isLambda    = true;
                break;
            case Image::TypeKind::ENUM:
                type        = TYPE_KIND_ENUM;
                needExtDefs = !isAot;
                needFields  = true;
                break;
            default: FATAL("unreachable type kind");
        }
    }

    DYN_TypeInfo* Build()
    {
        auto typeInfo = this->typeInfo;
        auto result   = &typeInfo->base;

        result->typeInfoName = name;
        result->type         = type;
        result->flag         = flag;
        result->fieldNum     = fieldNum;

        if (instanceSize != -1) {
            result->instanceSize = instanceSize;
        } else if (componentSize != -1) {
            result->componentSize = componentSize;
        } else {
            ASSERTION(false, "neither of instance or component size was set");
        }

        result->uuid            = 0;
        result->gctib           = gctib;
        result->align           = align;
        result->typeArgsNum     = typeArgsNum;
        result->validInheritNum = validInheritNum;
        result->fieldOffsets    = fieldOffsets;
        // This field is union between finalizer and type template.
        result->finalizerMethod = typeTemplateOrFinalizer;
        result->typeArgs        = typeArgs;
        result->fields          = fields;

        result->superTypeInfo = superTypeInfo;

        result->vExtensionDataStart = extDefs;
        result->mTableDesc          = nullptr;
        typeInfo->dataMT            = dataMT;

        built = true;

        Log::typeinfo.Log(Logging::Level::INFO, [&](Stream::Output& out) {
            Stream::ResolvingOutput stream(session, out);
            stream << "TypeInfo for " << term << ":\n"
                   << "\t typeInfoName: " << result->typeInfoName << "\n"
                   << "\t type: " << result->type << "\n"
                   << "\t flag: " << result->flag << "\n"
                   << "\t fieldNum: " << result->fieldNum << "\n"
                   << "\t instance(component)Size: "
                   << ((result->instanceSize != -1) ? result->instanceSize : result->componentSize) << "\n"
                   << "\t gctib: " << result->gctib.raw << "\n"
                   << "\t uuid: " << result->uuid << "\n"
                   << "\t align: " << result->align << "\n"
                   << "\t typeArgsNum: " << result->typeArgsNum << "\n"
                   << "\t validInheritNum: " << result->validInheritNum << "\n"
                   << "\t fieldOffsets: " << result->fieldOffsets << "\n"
                   << "\t finalizerMethod: " << result->finalizerMethod << "\n"
                   << "\t typeArgs: " << result->typeArgs << "\n"
                   << "\t fields: " << result->fields << "\n"
                   << "\t super/componentTypeInfo: " << result->superTypeInfo << "\n"
                   << "\t super/componentTypeName: "
                   << (result->superTypeInfo ? result->superTypeInfo->typeInfoName : "<none>") << "\n"
                   << "\t vExtensionDataStart: " << result->vExtensionDataStart << "\n"
                   << "\t mTableDesc: " << result->mTableDesc << "\n"
                   << "\t reflectOrDebugInfo: " << result->reflectOrDebugInfo;
            out.NewLine();
        });
        return result;
    }

    ~TypeInfoBuilder()
    {
        if (!built) {
            // free is no-op on nulls.
            // std::free(longgctib);
            // std::free(fieldOffsets);
            // std::free(name);
            // std::free(typeArgs);
            // std::free(fields);
            // std::free(dataMT);
            // std::free(flatExtDefs);
            // std::free(extDefs);
            // std::free(flatMethods);
            // std::free(typeInfo);
        }
    }
};

struct MethodTableMember {
    Interpretation::FunctionHandle* handle;
    DYN_FuncPtr function;
};

/// Returns pair of (handle, function) that describes member in method table.
static MethodTableMember GetTableMember(
    Engine::Session& session, Image::Identifier<Image::MethodDefinition> methodId, int entryIdx
)
{
    auto method = Decode::Read(session, methodId);
    auto flags  = method.GetFlags();

    // Entries are normally virtual methods, but a $box-adapter override is
    // patched with its exact-signature non-virtual sibling (see
    // MethodTableBuilder::AddMethod / FindExactSibling), so non-virtual
    // methods are allowed here as well.

    auto dynamicMember = [&](Interpretation::DynamicFunctionHandle* fuh) -> MethodTableMember {
        // Static virtual methods keep their slot for I2I dispatch, but fail explicitly when called from native code.
        auto function = Adapters::GetDynCallTrampoline(
            entryIdx, flags.Is(Image::MethodFlag::SRET), method->abiKind == Image::MethodAbiKind::HAS_THIS_TI
        );
        return { &fuh->base, function };
    };

    auto& manager = Interpretation::FunctionHandleManager::Of(session);
    if (flags.Is(Image::MethodFlag::ABSTRACT)) {
        return dynamicMember(manager.GetHelper(Interpretation::Helper::ThrowAbstractMethodCallError));
    } else if (flags.Is(Image::MethodFlag::AOT)) {
        // target must be present with aot flag
        auto fuh       = manager.AcquireTagged(session, methodId);
        auto staticFuh = std::get<Interpretation::StaticFunctionHandle*>(fuh);
        return { &staticFuh->base, staticFuh->function };
    } else {
        auto fuh = manager.AcquireTagged(session, methodId);
        return dynamicMember(std::get<Interpretation::DynamicFunctionHandle*>(fuh));
    }
}

static bool QuerySubterms(
    Utils::Vector<DYN_TypeInfo*>& typeInfos,
    Engine::Session& session,
    Engine::TypeInfoManager& manager,
    Engine::Term term
);

static std::optional<TypeInfo> QueryTypeInfoAOT(
    Engine::Session& session, Engine::TypeInfoManager& manager, char const* typeName, Engine::Term term
);

static constexpr uint32_t GCTIB_MAX_SHORT_OFFSET = sizeof(uintptr_t) * 62;

static std::optional<DYN_GCTib> ConstructGCTib(TypeInfoBuilder& builder, Utils::Vector<uint32_t>& refFieldOffs)
{
    if (refFieldOffs.Empty()) {
        return std::make_optional<DYN_GCTib>(DYN_GCTib { .raw = 1ul << 63 });
    }

    auto maxOffset = *std::max_element(refFieldOffs.begin(), refFieldOffs.end());
    if (Engine::useShortGCTib && maxOffset < GCTIB_MAX_SHORT_OFFSET) {
        // Fast path: maximum offset to the reference field is small. We fit it into inline bitset gctib
        uintptr_t one   = 1;
        uintptr_t gctib = one << 63;
        for (auto offs : refFieldOffs) {
            gctib |= (one << (offs / sizeof(uintptr_t)));
        }
        return std::make_optional<DYN_GCTib>(DYN_GCTib { .raw = gctib });
    } else {
        // Slow path: it doesn't fit into inline gctib. Thus we construct gctib on the heap and gctib becomes ptr
        StdGCTib* gctib;

        constexpr uint32_t refAlignment = 8;

        auto bitsPerElement = sizeof(gctib->bitmapWords[0]) * 8;
        auto maxIndex       = maxOffset / refAlignment;
        auto maskCount      = maxIndex / refAlignment + 1;
        auto allocAmount    = maskCount * sizeof(gctib->bitmapWords[0]) + sizeof(*gctib);
        gctib               = static_cast<StdGCTib*>(std::calloc(1, allocAmount));
        if (!gctib) {
            return std::nullopt;
        }
        gctib->nBitmapWords = maskCount;
        for (auto offs : refFieldOffs) {
            auto ref                  = offs / sizeof(uintptr_t);
            auto slot                 = ref / bitsPerElement;
            auto localSlot            = ref % bitsPerElement;
            gctib->bitmapWords[slot] |= (1 << localSlot);
        }
        builder.longgctib = gctib;
        return std::make_optional<DYN_GCTib>(DYN_GCTib { .ptr = gctib });
    }
}

static int64_t FakeWhereCond() { return -1; }

/// Locally-built extension data tables bound to a type info.
struct ExtensionTables {
    Interpretation::FunctionHandle** dataMT = nullptr;
    OuterTIFuncUnion* flatMethods           = nullptr;
    DYN_ExtensionData** extDefs             = nullptr;
    DYN_ExtensionData* flatExtDefs          = nullptr;
    uint16_t validInheritNum                = 0;
};

/// Builds dataMT/extDefs tables for `mt`, bound to `ownerBase` type info.
///
/// Factored out of CreateTypeInfoDyn so that type infos which are not created
/// through the factory (e.g. the preallocated builtin primitive type infos)
/// can be augmented in-place with the same table layout (see
/// AugmentBuiltinTypeInfos).
static std::optional<ExtensionTables> BuildExtensionTables(
    Engine::Session& session, Engine::TypeInfoManager& tiManager, Engine::MethodTable& mt, Engine::GlobalTerm owner,
    DYN_TypeInfo* ownerBase
)
{
    auto extDefCount = mt.ClassCount() + mt.InterfaceCount();
    auto entryCount  = mt.EntryCount();

    if (extDefCount == 0 && entryCount == 0) {
        // Nothing to install: leave the type info untouched.
        return ExtensionTables {};
    }

    // To simplify memory management here, we will preallocate "flat" arrays
    // where corresponding structures would be filled out.
    // E.g. function tables are essentionally views in the big array.

    struct FuncDesc {
        DYN_FuncPtr ptr;
        Engine::Term declaredType;
    };

    Utils::Vector<FuncDesc> funcDescs;
    funcDescs.Resize(entryCount);

    ExtensionTables tables;
    tables.validInheritNum = static_cast<uint16_t>(extDefCount);

    tables.dataMT      = Alloc<Interpretation::FunctionHandle*>(entryCount);
    tables.flatMethods = Alloc<OuterTIFuncUnion>(2 * entryCount);
    tables.extDefs     = Alloc<DYN_ExtensionData*>(extDefCount + 1);
    tables.flatExtDefs = Alloc<DYN_ExtensionData>(extDefCount);

    if (!tables.dataMT || !tables.flatMethods || !tables.extDefs || !tables.flatExtDefs) {
        return std::nullopt;
    }

    // fill out flat methods table and data method table
    int entryIdx = 0;
    for (auto entry : mt.Entries()) {
        auto tm                 = GetTableMember(session, entry.method, entryIdx);
        tables.dataMT[entryIdx] = tm.handle;
        funcDescs[entryIdx]     = FuncDesc { tm.function, entry.genericContext };
        entryIdx++;
    }

    // Fill out array of pointers to ext defs.
    for (int i = 0; i < extDefCount; i++) {
        tables.extDefs[i] = &tables.flatExtDefs[i];
    }

    tables.extDefs[extDefCount] = nullptr;

    bool resolutionFailed = false;
    auto prepareExtDef    = [&](DYN_ExtensionData& extDef, Engine::MethodSubTable const& smt) {
        // We are maintaining disjoint sub method table ranges!
        auto start      = smt.StartPos();
        auto end        = smt.EndPos();
        auto entryCount = end - start;

        // first `entryCount` slots are func ptrs, next `entryCount` slots are outer ti's.
        auto ft = &tables.flatMethods[2 * start];
        auto tt = &tables.flatMethods[2 * start + entryCount];

        for (int i = 0; i < entryCount; i++) {
            auto desc = funcDescs[start + i];
            if (auto ti = tiManager.AcquireTypeInfo(session, desc.declaredType); ti) {
                tt[i].typeInfo = UnpackTypeInfo(*ti);
            } else {
                resolutionFailed = true;
            }
            ft[i].func = desc.ptr;
        }

        // Values from cjnative runtime.
        uint8_t hasOuterTIFastPath = 0b00000001;
        uint8_t isFuncTableUpdated = 0b00000110;
        uint8_t isDirect           = 0b10000000;

        extDef.funcTable           = reinterpret_cast<DYN_FuncPtr*>(ft);
        extDef.funcTableSize       = entryCount;
        extDef.argNum              = 0;
        extDef.isInterfaceTypeInfo = 1;
        extDef.flag                = hasOuterTIFastPath | isFuncTableUpdated;
        extDef.whereCondFn         = (void*)&FakeWhereCond;

        extDef.ti = ownerBase;

        if (smt.DeclaringType() == owner) {
            extDef.flag |= isDirect;
        }

        auto interface = smt.DeclaringType();
        if (auto ti = tiManager.AcquireTypeInfo(session, interface); ti) {
            extDef.interfaceTypeInfo = UnpackTypeInfo(*ti);
        } else {
            resolutionFailed = true;
        }
    };

    // fill out ext defs
    int extDefIndex = 0;
    for (auto st : mt.Classes()) {
        prepareExtDef(tables.flatExtDefs[extDefIndex++], st);
    }

    for (auto st : mt.Interfaces()) {
        prepareExtDef(tables.flatExtDefs[extDefIndex++], st);
    }

    if (resolutionFailed) {
        return std::nullopt;
    }
    return tables;
}

// TODO: factory class, so it can hold state of other managers without recreating them.
// TODO: split function to smaller ones.
static std::optional<TypeInfo> CreateTypeInfoDyn(
    Engine::Session& session, TypeInfoManager& manager, Engine::GlobalTerm term
)
{
    auto wrapper = AllocTiWrapper();
    if (!wrapper) {
        return std::nullopt;
    }
    auto currentTypeInfo = &wrapper->info;

    TypeInfoBuilder builder(currentTypeInfo, session, term);
    {
        Stream::StringBuffer stringBuffer;
        Engine::Term(term).GetName(session, stringBuffer, /* hasDebugPrefix = */ false);

        // Not guaranteed that name is constructed in the same way as CJNative does.
        // TODO: does it matter?
        builder.name = stringBuffer.ToCString();
    }

    // Register term to allow recursive queries.
    // TODO: handle unbounded recurisive queries.
    manager.RegisterPartial(term, TypeInfo(currentTypeInfo));

    if (builder.name == nullptr) {
        return std::nullopt;
    }

    builder.Identify();

    // Generic AOT type infos are normally built by CBC to avoid recursive runtime initialization of type arguments
    // (for example, class Foo extends I<Foo>). Future<T> is an exception: the runtime owns its hidden synchronization
    // layout and must construct its type info to set the Future flag and the extended instance size.
    bool requiresRuntimeTypeInfo = term.GetLength() == 0 || CORE_FUTURE_TYPE_NAME.compare(builder.aotTypeDefName) == 0;
    if (builder.isAot && requiresRuntimeTypeInfo) {
        std::string typeName(builder.aotTypeDefName);
        return QueryTypeInfoAOT(session, manager, typeName.c_str(), term);
    }

    bool needExtDefs = builder.needExtDefs;
    bool needFields  = builder.needFields;

    auto& termManager = Engine::TermManager::Of(session);

    auto acquireTypeInfo = [&manager, &session](Engine::Term term) { return manager.AcquireTypeInfo(session, term); };

    builder.superTypeInfo = nullptr;
    Engine::ClassSubstitution substitute(session, term);
    if (builder.superType.GetKind() != Engine::TermKind::NIL) {
        if (auto super = acquireTypeInfo(builder.superType); super) {
            builder.superTypeInfo = UnpackTypeInfo(*super);
        } else {
            return std::nullopt;
        }
    }

    if (needExtDefs) { // fill out ext defs
        auto& methodTableManager = Engine::MethodTableManager::Of(session);
        auto optMT               = methodTableManager.GetMethodTable(session, term);

        if (!optMT.has_value()) {
            Log::typeinfo.Log(Logging::Level::ERROR, [&](Stream::Output& out) {
                Stream::ResolvingOutput stream(session, out);
                stream << "Failed to build method table for " << term << Stream::endl;
            });
            return std::nullopt;
        }
        auto mt = *optMT;

        auto extTables = BuildExtensionTables(session, manager, *mt, term, &currentTypeInfo->base);
        if (!extTables.has_value()) {
            return std::nullopt;
        }
        builder.dataMT          = extTables->dataMT;
        builder.flatMethods     = extTables->flatMethods;
        builder.extDefs         = extTables->extDefs;
        builder.flatExtDefs     = extTables->flatExtDefs;
        builder.validInheritNum = extTables->validInheritNum;
    } else if (builder.isLambda) {
        auto& manager = Engine::MethodTableManager::Of(session);
        auto optMT    = manager.GetMethodTable(session, term);

        if (!optMT.has_value()) {
            Log::typeinfo.Log(Logging::Level::ERROR, [&](Stream::Output& out) {
                Stream::ResolvingOutput stream(session, out);
                stream << "Failed to build method table for " << term << Stream::endl;
            });
            return std::nullopt;
        }
        auto mt = *optMT;

        // In cbc closures are represented as type definitions with two virtual methods,
        // which are represent "generic" and "instantiated" version of closure.
        // Note, that order of methods is important (first is "generic", second is "instantiated").
        // FIXME: pure generic closure
        auto entryCount = mt->EntryCount();
        builder.dataMT  = Alloc<Interpretation::FunctionHandle*>(entryCount);
        if (!builder.dataMT) {
            return std::nullopt;
        }
        for (int i = 0; i < entryCount; i++) {
            builder.dataMT[i] = (Interpretation::FunctionHandle*)0x1234567890abcdef;
        }

        // It is assumed that closures in CBC have only CBC methods (not aot compiled),
        // so we will place a function handle in data mt, which would be referenced
        // by 0/1-indexed trampolines, which would be placed as first and second fields of an object.
        int entryIdx = 0;
        for (auto entry : mt->Entries()) {
            auto tm = GetTableMember(session, entry.method, entryIdx);

            builder.dataMT[entryIdx] = tm.handle;
            entryIdx++;
        }
    }

    if (needFields) {
        auto fieldManager = Engine::FieldLayoutManager::New(session, manager);
        auto optlayout    = fieldManager->GetLayout(term);

        bool hasProperLayout = optlayout.has_value();
        if (hasProperLayout) {
            auto layout = *optlayout;
            if (!layout->desc.size.has_value()) {
                hasProperLayout = false;
            }
        }

        if (!hasProperLayout) {
            Log::typeinfo.Log(Logging::Level::ERROR, [&](Stream::Output& out) {
                Stream::ResolvingOutput stream(session, out);
                stream << "Failed to build field layout for " << term << Stream::endl;
            });
            return std::nullopt;
        }
        auto layout          = *optlayout;
        builder.align        = layout->desc.alignment;
        builder.instanceSize = layout->desc.size.value();
        builder.fieldNum     = layout->fields.Size();

        builder.fields       = Alloc<DYN_TypeInfo*>(builder.fieldNum);
        builder.fieldOffsets = Alloc<uint32_t>(builder.fieldNum);

        if (builder.fieldNum != 0 && (builder.fieldOffsets == nullptr || builder.fieldOffsets == nullptr)) {
            return std::nullopt;
        }

        Utils::Vector<uint32_t> refFieldOffs;

        auto acquireFieldTi = [&acquireTypeInfo](Engine::Term term) {
            if (term.GetKind() == Engine::TermKind::BOX) {
                // Boxed fields in AOT code are represented as
                // special TypeInfo that has `CLASS` kind and
                // the **exact same name** as TI of boxed type.
                //
                // They do not have a special kind of `Box` TI
                // that represents such fields. Instead of this,
                // they are using such a hacky solution to make
                // `TypeInfoSize` and similar routines work properly.
                // Additionally, it helps with their implementation
                // of reflection.
                //
                // It seems this behavior is not needed for execution purposes at all.
                // So we will use Object to represent such fields,
                // since we do not (and will not) support reflection using
                // TypeInfo/TypeTemplate machinery.
                return QueryTypeInfoAOTByName("std.core:Object");
            }
            return acquireTypeInfo(term);
        };

        size_t idx = 0;
        for (auto& field : layout->fields) {
            auto fieldType = field.fieldType;
            auto optOffs   = field.offset;
            if (!optOffs.has_value()) {
                return std::nullopt;
            }
            auto fieldId = idx++;
            if (auto ti = acquireFieldTi(fieldType); ti) {
                builder.fields[fieldId] = UnpackTypeInfo(*ti);
            } else {
                return std::nullopt;
            }
            builder.fieldOffsets[fieldId] = *optOffs;
            fieldManager->FillRefOffsets(fieldType, refFieldOffs, optOffs.value());
        }

        // options has insconsistent .offsets property and gctib in cjnative
        // why??
        if (term.GetKind() == Engine::TermKind::OPTION && term.IsReference()) {
            builder.flag  |= HAS_REF_FIELD;
            builder.gctib  = { .raw = (1ull << 63) | 1 };
        } else if (!refFieldOffs.Empty()) {
            builder.flag |= HAS_REF_FIELD;

            auto gctib = ConstructGCTib(builder, refFieldOffs);
            if (!gctib.has_value()) {
                return std::nullopt;
            }
            builder.gctib = *gctib;
        }

        Log::typeinfo.Log(Logging::Level::INFO, [&](Stream::Output& out) {
            Stream::ResolvingOutput stream(session, out);
            stream << "Ref offsets for " << term << ":" << Stream::endl;
            for (auto offset : refFieldOffs) {
                stream << " - " << offset << Stream::endl;
            }
            out.PrintFmt("gctib: %lx", builder.gctib.raw);
            out.NewLine();
        });
    } else if (term.GetKind() == Engine::TermKind::VARRAY) {
        auto length = Engine::VArrayTermId(term).GetNum();
        if (length > UINT16_MAX) {
            return std::nullopt;
        }
        builder.fieldNum = static_cast<uint16_t>(length);
        auto fields      = Engine::FieldLayoutManager::New(session, manager);
        auto size        = fields->GetFlatSize(term);
        if (!size) {
            return std::nullopt;
        }
        builder.align        = fields->GetFlatAlignment(term);
        builder.instanceSize = *size;
        Utils::Vector<uint32_t> offsets;
        fields->FillRefOffsets(term, offsets, 0);
        if (!offsets.Empty()) {
            builder.flag |= HAS_REF_FIELD;
            auto gctib    = ConstructGCTib(builder, offsets);
            if (!gctib) {
                return std::nullopt;
            }
            builder.gctib = *gctib;
        }
    } else if (term.GetKind() == Engine::TermKind::C_POINTER) {
        builder.fieldNum     = 0;
        builder.fields       = nullptr;
        builder.fieldOffsets = nullptr;
        builder.align        = 8;
        builder.instanceSize = 8;
    } else {
        builder.fieldNum     = 0;
        builder.fields       = nullptr;
        builder.fieldOffsets = nullptr;
        builder.align        = 1;
        builder.instanceSize = 0;
    }

    int typeArgsNum     = term.GetLength();
    builder.typeArgsNum = 0; // set type arg num to zero (so cjnative runtime won't query type templates)
    if (typeArgsNum > 0) {
        if (builder.type != TYPE_KIND_VARRAY) {
            builder.typeArgs = Alloc<DYN_TypeInfo*>(typeArgsNum);
            if (builder.typeArgs == nullptr) {
                return std::nullopt;
            }
            Utils::Vector<DYN_TypeInfo*> typeInfos;
            auto resolved = QuerySubterms(typeInfos, session, manager, term);
            if (!resolved) {
                return std::nullopt;
            }
            for (int i = 0; i < typeArgsNum; i++) {
                builder.typeArgs[i] = typeInfos[i];
            }
        }
        if (builder.isAot) {
            builder.typeArgsNum = builder.type == TYPE_KIND_VARRAY ? 0 : typeArgsNum;
            std::string name(builder.aotTypeDefName);
            auto typeTemplate = QueryTypeTemplate(session, name.c_str());

            // FIXME: use RTTypes.h
            struct TypeTemplate {
                char* name;
                int8_t type;
                int8_t flag;
                uint16_t fieldNum;
                uint16_t typeArgNum;
                uint16_t uuid;
                void** fieldFns;
                void* superFn;
                void* finalizer;
                void* info;
                void** extensionDatas;
                uint16_t validInheritNum;
            };

            auto tt = (TypeTemplate*)typeTemplate;

            if (tt->type == TYPE_KIND_TEMP_ENUM) {
                // Workaround for #159.
                // `TEMP_ENUM` tag is needed for cjnative reflection support.
                // In other cases, `TEMP_ENUM` behaves exactly as usual classes.
                ASSERT(TYPE_KIND_CLASS == builder.type);
                builder.type = TYPE_KIND_TEMP_ENUM;
            }

            if (builder.type != TYPE_KIND_TUPLE && builder.type != TYPE_KIND_VARRAY) {
                ASSERT(tt->typeArgNum == typeArgsNum);
                ASSERT(tt->type == builder.type);
                ASSERT(tt->fieldNum == builder.fieldNum);
            }

            builder.typeTemplateOrFinalizer = typeTemplate;
            builder.validInheritNum         = builder.type == TYPE_KIND_VARRAY ? (1 << 15) : tt->validInheritNum;
            builder.extDefs = builder.type == TYPE_KIND_VARRAY ? nullptr : (DYN_ExtensionData**)tt->extensionDatas;
        }
    }

    if (builder.name != nullptr) {
        std::string_view name(builder.name);
        for (auto const& override : SYNC_CLASS_BODY_OVERRIDES) {
            if (MatchesSyncClassBodyOverride(name, override)) {
                builder.instanceSize = override.instanceSize;
                builder.flag |= override.flag;
                break;
            }
        }
    }

    return TypeInfo(builder.Build());
}

static std::optional<TypeInfo> QueryTypeInfoAOTByName(char const* str)
{
    auto res = g_CJNativeInterfaceInstance.typeInfo(str);
    if (res != nullptr) {
        return TypeInfo(res);
    } else {
        return std::nullopt;
    }
}

char const* GetAotTypeName(Engine::Session& session, Engine::Term term)
{
    ASSERT(term.GetKind() == Engine::TermKind::AOT_TYPE);
    auto& manager = Engine::TermManager::Of(session);
    return manager.GetNameOfAotType(Engine::AotTermId(term)).str;
}

static void* FindTypeSymbol(Engine::Session& session, char const* typeName, char const* suffix)
{
    auto typeInfoName = std::string(typeName) + std::string(suffix);
    for (auto& fileDeps : session.GetEngine().Dependencies()) {
        auto sym = fileDeps.FindSymbol(typeInfoName.c_str());
        if (sym != nullptr) {
            return sym;
        }
    }

    return nullptr;
}

/// Find typeinfos of subterms with `nulls` on place of subterms that are not found.
/// Returns `true` if all typeinfos of subterms are found.
static bool QuerySubterms(
    Utils::Vector<DYN_TypeInfo*>& typeInfos,
    Engine::Session& session,
    Engine::TypeInfoManager& manager,
    Engine::Term term
)
{
    typeInfos.Reserve(term.GetLength());
    bool allResolved = true;
    for (auto i = 0; i < term.GetLength(); i++) {
        auto subterm = term.Subterm(i);

        Log::typeinfo.Log(Logging::Level::TRACE, [&session, &subterm](Stream::Output& out) {
            Stream::ResolvingOutput stream(session, out);
            stream << "querying param " << subterm << Stream::endl;
        });

        auto ti = manager.AcquireTypeInfo(session, subterm);
        TypeInfo info(nullptr);

        if (ti.has_value()) {
            info = *ti;
        } else {
            allResolved = false;
        }
        typeInfos.EmplaceBack((DYN_TypeInfo*)info.Raw());
    }
    return allResolved;
}

// Can return null!
static void* QueryTypeTemplate(Engine::Session& session, char const* typeName)
{
    auto typeTemplate = g_CJNativeInterfaceInstance.typeTemplate(typeName);
    if (!typeTemplate) {
        // CJNative runtime can't find typeInfo with multiple ':' in it.
        // So we need to try to find it with just dlsym.

        typeTemplate = (DYN_TypeInfo*)FindTypeSymbol(session, typeName, ".tt");
        if (typeTemplate == nullptr) {
            Log::typeinfo.Log(Logging::Level::ERROR, [&session, &typeName](Stream::Output& out) {
                Stream::ResolvingOutput stream(session, out);
                stream << "failed to query template " << typeName << Stream::endl;
            });
        }
    }
    return typeTemplate;
}

static std::optional<TypeInfo> QueryTypeInfoAOT(
    Engine::Session& session, Engine::TypeInfoManager& manager, char const* typeName, Engine::Term term
)
{
    ASSERT(!term.IsGeneric());
    if (term.GetLength() > 0) {
        Utils::Vector<DYN_TypeInfo*> infos;

        Log::typeinfo.Log(Logging::Level::TRACE, [&session, &term](Stream::Output& out) {
            Stream::ResolvingOutput stream(session, out);
            stream << "querying aot generic " << term << Stream::endl;
        });

        bool allResolved = QuerySubterms(infos, session, manager, term);
        if (!allResolved) {
            return std::nullopt;
        }

        auto typeTemplate = QueryTypeTemplate(session, typeName);
        if (!typeTemplate) {
            return std::nullopt;
        }
        auto typeInfoG = g_CJNativeInterfaceInstance.getOrCreateTypeInfo(typeTemplate, infos.Size(), infos.Data());
        return TypeInfo(typeInfoG);
    } else {
        Log::typeinfo.Log(Logging::Level::TRACE, [&session, &term](Stream::Output& out) {
            Stream::ResolvingOutput stream(session, out);
            stream << "querying " << term << Stream::endl;
        });

        auto typeInfo = g_CJNativeInterfaceInstance.typeInfo(typeName);
        if (typeInfo == nullptr) {
            // CJNative runtime can't find typeInfo with multiple ':' in it.
            // So we need to try to find it with just dlsym.

            typeInfo = (DYN_TypeInfo*)FindTypeSymbol(session, typeName, ".ti");
            if (typeInfo == nullptr) {
                Log::typeinfo.Log(Logging::Level::ERROR, [&session, &term](Stream::Output& out) {
                    Stream::ResolvingOutput stream(session, out);
                    stream << "failed to query " << term << Stream::endl;
                });
                return std::nullopt;
            }
        }
        return TypeInfo(typeInfo);
    }
}

static std::optional<TypeInfo> QueryFunctional(
    Engine::Session& session, Engine::TypeInfoManager& manager, Engine::Term term
)
{
    ASSERT(term.GetKind() == Engine::TermKind::FUNCTIONAL);
    Utils::Vector<DYN_TypeInfo*> infos;

    bool allResolved = QuerySubterms(infos, session, manager, term);
    if (!allResolved) {
        return std::nullopt;
    }

    // CBC encodes return type as last parameter, but CJNative expects it as the first.
    // TODO: maybe we should change encoding?
    auto retType = infos.Back();
    auto size    = infos.Size();
    for (size_t i = size - 1; i > 0; i--) {
        infos[i] = infos[i - 1];
    }
    infos[0] = retType;

    struct Templates {
        void* cfunc;
        void* closure;
    };

    static auto templates =
        Templates { .cfunc = QueryTypeTemplate(session, "CFunc"), .closure = QueryTypeTemplate(session, "Closure") };

    auto cfuncTypeInfo = g_CJNativeInterfaceInstance.getOrCreateTypeInfo(templates.cfunc, infos.Size(), infos.Data());
    DYN_TypeInfo* cfuncTIBox[1] = { cfuncTypeInfo };

    auto closureTypeInfo = g_CJNativeInterfaceInstance.getOrCreateTypeInfo(templates.closure, 1, cfuncTIBox);
    return TypeInfo(closureTypeInfo);
}

// Shapes of the built-in primitive type infos.
struct BuiltinTypeInfoSpec {
    Interpretation::BuiltinType typeKind;
    char const* name;
    TypeKind type;
    uint32_t instanceSize;
    uint8_t align;
    // Resolver term of the builtin. `Interpretation::BuiltinType` and
    // `Engine::TermKind` are NOT numerically aligned, so the mapping is
    // explicit (mirrors isa_rewriter.cpp ToBuiltin).
    Engine::TermKind termKind;
};

constexpr BuiltinTypeInfoSpec builtinTypeInfoSpecs[] = {
    {Interpretation::BUILTIN_UNIT,    "Unit",       TYPE_KIND_UNIT,        0,             1,           Engine::TermKind::UNIT},
    {Interpretation::BUILTIN_BOOLEAN, "Bool",       TYPE_KIND_BOOL,        1,             1,           Engine::TermKind::BOOLEAN},
    {Interpretation::BUILTIN_U8,      "UInt8",      TYPE_KIND_UINT8,       1,             1,           Engine::TermKind::U8},
    {Interpretation::BUILTIN_I8,      "Int8",       TYPE_KIND_INT8,        1,             1,           Engine::TermKind::I8},
    {Interpretation::BUILTIN_U16,     "UInt16",     TYPE_KIND_UINT16,      2,             2,           Engine::TermKind::U16},
    {Interpretation::BUILTIN_I16,     "Int16",      TYPE_KIND_INT16,       2,             2,           Engine::TermKind::I16},
    {Interpretation::BUILTIN_U32,     "UInt32",     TYPE_KIND_UINT32,      4,             4,           Engine::TermKind::U32},
    {Interpretation::BUILTIN_I32,     "Int32",      TYPE_KIND_INT32,       4,             4,           Engine::TermKind::I32},
    {Interpretation::BUILTIN_U64,     "UInt64",     TYPE_KIND_UINT64,      8,             8,           Engine::TermKind::U64},
    {Interpretation::BUILTIN_I64,     "Int64",      TYPE_KIND_INT64,       8,             8,           Engine::TermKind::I64},
    {Interpretation::BUILTIN_UADDR,   "UIntNative", TYPE_KIND_UINT_NATIVE, sizeof(void*), sizeof(void*), Engine::TermKind::UADDR},
    {Interpretation::BUILTIN_IADDR,   "IntNative",  TYPE_KIND_INT_NATIVE,  sizeof(void*), sizeof(void*), Engine::TermKind::IADDR},
    {Interpretation::BUILTIN_F16,     "Float16",    TYPE_KIND_FLOAT16,     2,             2,           Engine::TermKind::F16},
    {Interpretation::BUILTIN_F32,     "Float32",    TYPE_KIND_FLOAT32,     4,             4,           Engine::TermKind::F32},
    {Interpretation::BUILTIN_F64,     "Float64",    TYPE_KIND_FLOAT64,     8,             8,           Engine::TermKind::F64},
    {Interpretation::BUILTIN_RUNE,    "Rune",       TYPE_KIND_RUNE,        4,             4,           Engine::TermKind::UCHAR32},
    {Interpretation::BUILTIN_NOTHING, "Nothing",    TYPE_KIND_NOTHING,     0,             1,           Engine::TermKind::NOTHING},
    {Interpretation::BUILTIN_CSTRING, "CString",    TYPE_KIND_CSTRING,     sizeof(void*), sizeof(void*), Engine::TermKind::BSTRING},
};

static_assert(Interpretation::BUILTIN_COUNT == std::size(builtinTypeInfoSpecs));

static TypeInfo CreateBuiltinTypeInfo(BuiltinTypeInfoSpec const& spec)
{
    auto wrapper = AllocTiWrapper();
    if (!wrapper) {
        FATAL("failed to allocate type info for the builtin type %s", spec.name);
    }

    // Zero initialization gives the AOT std-core shape of a primitive type info:
    // flag = 0, fieldNum = 0, gctib = 0, uuid = 0, validInheritNum = 0, and null
    // fields/typeArgs/extension data/method table.
    auto info = &wrapper->info;
    *info     = CbcTypeInfo{};

    info->base.typeInfoName = spec.name;
    info->base.type         = static_cast<int8_t>(spec.type);
    info->base.instanceSize = spec.instanceSize;
    info->base.align        = spec.align;

    Log::typeinfo.Log(Logging::Level::INFO, [&spec](Stream::Output& out) {
        out.PrintFmt(
            "Builtin type info %s: type=%d instanceSize=%u align=%u", spec.name, spec.type, spec.instanceSize, spec.align
        );
        out.NewLine();
    });

    return TypeInfo(info);
}

void InitBuiltinTypeInfos()
{
    for (auto const& spec : builtinTypeInfoSpecs) {
        Interpretation::builtinTypeInfos[spec.typeKind] = CreateBuiltinTypeInfo(spec);
    }
}

/// Installs extension data built from the image `extend <builtin>` declarations
/// into the preallocated builtin type infos.
///
/// Builtin type infos are bare: they carry no extension data of their own, and
/// boxes reference them directly (NEWBOX2 bakes the type info pointer at emit
/// time), so they cannot be replaced - the tables must be installed in-place.
/// Without this, interface dispatch on a boxed builtin (e.g. calling
/// `toString()` on a boxed `Int8`) falls back to the MRT, which grafts native
/// metadata onto the bare type info and dispatches to the **native** extension
/// functions. Those read statics of the native library that are never
/// initialized in a CBC process (e.g. `std.core`'s `digits100` table), which
/// makes such calls fail at runtime.
namespace {
std::atomic<bool> g_BuiltinAugStarted = false;
std::atomic<bool> g_BuiltinAugDone    = false;
} // namespace

/// Returns true once AugmentBuiltinTypeInfos has completed (see its comment).
/// Intended as a cheap check on hot dispatch paths.
bool BuiltinTypeInfosAugmented()
{
    return g_BuiltinAugDone.load(std::memory_order_acquire);
}

void AugmentBuiltinTypeInfosOnce(Engine::Session& session)
{
    // Interface tables may retain abstract slots (methods of an interface that
    // the `extend` declaration does not implement), which are bound to the
    // ThrowAbstractMethodCallError helper. In flows where no function query
    // happened yet (e.g. the plain launcher), the helpers are not prepared at
    // this point - prepare them here (idempotent).
    Interpretation::FunctionHandleManager::Of(session).FindAndPrepareHelpers(session);

    auto& mtManager = Engine::MethodTableManager::Of(session);

    for (auto const& spec : builtinTypeInfoSpecs) {
        auto cti = reinterpret_cast<CbcTypeInfo*>(Interpretation::builtinTypeInfos[spec.typeKind].Raw());
        if (cti == nullptr) {
            continue;
        }
        if (cti->base.validInheritNum != 0) {
            // Already carries extension data - do not touch.
            continue;
        }

        auto type  = Engine::Term::Predefined(spec.termKind);
        auto optMT = mtManager.BuildTableForBuiltinType(session, type);
        if (!optMT.has_value()) {
            Log::typeinfo.Log(Logging::Level::ERROR, [&spec](Stream::Output& out) {
                out.PrintFmt("Failed to build method table for builtin type %s", spec.name);
                out.NewLine();
            });
            continue;
        }

        auto extTables = BuildExtensionTables(
            session, Engine::TypeInfoManager::Of(session), *optMT, Engine::TermManager::Of(session).Globalize(type),
            &cti->base
        );
        if (!extTables.has_value()) {
            Log::typeinfo.Log(Logging::Level::ERROR, [&spec](Stream::Output& out) {
                out.PrintFmt("Failed to build extension tables for builtin type %s", spec.name);
                out.NewLine();
            });
            continue;
        }
        if (extTables->validInheritNum == 0) {
            // No `extend <builtin>` declarations in the image: nothing to install.
            continue;
        }

        cti->base.vExtensionDataStart = extTables->extDefs;
        cti->base.validInheritNum     = extTables->validInheritNum;
        cti->dataMT                   = extTables->dataMT;
    }
}

void AugmentBuiltinTypeInfos(Engine::Session& session)
{
    // Started/done synchronization: concurrent callers (e.g. interface dispatch
    // from several threads) must not proceed until the tables are installed,
    // otherwise a dispatch could still fall back to the MRT native metadata.
    if (!g_BuiltinAugStarted.exchange(true)) {
        AugmentBuiltinTypeInfosOnce(session);
        g_BuiltinAugDone.store(true, std::memory_order_release);
    } else {
        while (!BuiltinTypeInfosAugmented()) {
            std::this_thread::yield();
        }
    }
}

std::optional<TypeInfo> CreateTypeInfo(Engine::Session& session, TypeInfoManager& manager, Engine::GlobalTerm term)
{
    Log::typeinfo.Log(Logging::Level::TRACE, [&](Stream::Output& out) {
        Stream::ResolvingOutput stream(session, out);
        stream << "start building " << term << Stream::endl;
    });

    ASSERT(!Engine::Term(term).IsGeneric());

    auto createTypeInfo = [&]() -> std::optional<TypeInfo> {
        using namespace Interpretation;
        auto termIdent = term.GetId();
        switch (termIdent.GetKind()) {
            case Engine::TermKind::UNION_ENUM:
            case Engine::TermKind::PRIMITIVE_ENUM:
            case Engine::TermKind::OPTION:
            case Engine::TermKind::TYPE:
            case Engine::TermKind::TUPLE:
            case Engine::TermKind::C_POINTER:
            case Engine::TermKind::VARRAY:
            case Engine::TermKind::CANGJIE_ARRAY:
            case Engine::TermKind::GENERIC_CONTEXT: return CreateTypeInfoDyn(session, manager, term);

            case Engine::TermKind::AOT_TYPE:
                return QueryTypeInfoAOT(session, manager, GetAotTypeName(session, term), term);

            case Engine::TermKind::FUNCTIONAL: return QueryFunctional(session, manager, term);

            case Engine::TermKind::UNIT:    return builtinTypeInfos[BUILTIN_UNIT];
            case Engine::TermKind::BOOLEAN: return builtinTypeInfos[BUILTIN_BOOLEAN];
            case Engine::TermKind::U8:      return builtinTypeInfos[BUILTIN_U8];
            case Engine::TermKind::I8:      return builtinTypeInfos[BUILTIN_I8];
            case Engine::TermKind::U16:     return builtinTypeInfos[BUILTIN_U16];
            case Engine::TermKind::I16:     return builtinTypeInfos[BUILTIN_I16];
            case Engine::TermKind::U32:     return builtinTypeInfos[BUILTIN_U32];
            case Engine::TermKind::I32:     return builtinTypeInfos[BUILTIN_I32];
            case Engine::TermKind::U64:     return builtinTypeInfos[BUILTIN_U64];
            case Engine::TermKind::I64:     return builtinTypeInfos[BUILTIN_I64];
            case Engine::TermKind::UADDR:   return builtinTypeInfos[BUILTIN_UADDR];
            case Engine::TermKind::IADDR:   return builtinTypeInfos[BUILTIN_IADDR];
            case Engine::TermKind::F16:     return builtinTypeInfos[BUILTIN_F16];
            case Engine::TermKind::F32:     return builtinTypeInfos[BUILTIN_F32];
            case Engine::TermKind::F64:     return builtinTypeInfos[BUILTIN_F64];
            case Engine::TermKind::UCHAR32: return builtinTypeInfos[BUILTIN_RUNE];
            case Engine::TermKind::BSTRING: return builtinTypeInfos[BUILTIN_CSTRING];
            case Engine::TermKind::NOTHING: return builtinTypeInfos[BUILTIN_NOTHING];

            case Engine::TermKind::PACKED_TUPLE_HACK: {
                FATAL("Should not reach here: packed tuple");
                break;
            }

            default: {
                FATAL("Not supported yet %d", termIdent.GetKind());
                break;
            }
        }
    };
    auto ti = createTypeInfo();
    Log::typeinfo.Log(Logging::Level::TRACE, [&](Stream::Output& out) {
        Stream::ResolvingOutput stream(session, out);
        if (ti.has_value()) {
            stream << "successfuly built " << term << " with " << ti->Raw() << Stream::endl;
        } else {
            stream << "failed to build " << term << Stream::endl;
        }
    });
    return ti;
}

// Native reference enums use ordinary class definitions in current CBC metadata.
static Engine::Term ReconstructReferenceEnum(
    Engine::Session& session, std::string_view name, Utils::Span<Engine::Term const> arguments
)
{
    auto type = session.GetEngine().FindType(session, name);
    if (type.has_value()) {
        auto def = Decode::Read(session, *type);
        if (!def.GetFlags().Is(Image::TypeKind::CLASS) || def->enumKind != Image::EnumKind::NOT_ENUM) {
            FATAL("Native TEMP_ENUM %.*s requires a CBC class definition", int(name.size()), name.data());
        }
        if (def->arity != arguments.Size()) {
            FATAL("Native TEMP_ENUM %.*s has incompatible CBC arity", int(name.size()), name.data());
        }
    }
    return Engine::TermManager::Of(session).NewAotTerm(session, name, arguments, true);
}

Engine::GlobalTerm ReconstructTerm(Engine::Session& session, TypeInfoManager& manager, TypeInfo ti)
{
    using namespace Engine;
    DYN_TypeInfo* typeInfo = UnpackTypeInfo(ti);

    bool isGeneric, shouldUseComponentType;
    switch (typeInfo->type) {
        case TYPE_KIND_CPOINTER:
        case TYPE_KIND_RAWARRAY:
        case TYPE_KIND_VARRAY:
            isGeneric              = true;
            shouldUseComponentType = true;
            break;
        default:
            isGeneric              = typeInfo->typeArgsNum > 0;
            shouldUseComponentType = false;
            break;
    }

    bool isRef = typeInfo->type < 0;

    switch (typeInfo->type) {
        case TYPE_KIND_FUNC:
        case TYPE_KIND_GENERIC_CUSTOM:
        case TYPE_KIND_GENERIC_TI:
        case TYPE_KIND_FOREIGN_PROXY:  FATAL("type kind %d not implemented yet", typeInfo->type);
    }

    if (isGeneric) {
        auto& termManager = TermManager::Of(session);

        struct DYN_TypeInfo* singleTypeSubterms[1];

        struct DYN_TypeInfo** subTypes;
        int argNum;
        if (shouldUseComponentType) {
            singleTypeSubterms[0] = typeInfo->componentTypeInfo;
            subTypes              = singleTypeSubterms;
            argNum                = 1;
        } else {
            subTypes = typeInfo->typeArgs;
            argNum   = typeInfo->typeArgsNum;
        }

        // TODO: do not use vectors!
        Utils::Vector<Term> subTerms;
        subTerms.Resize(argNum);
        for (int i = 0; i < argNum; i++) {
            subTerms[i] = manager.AcquireTerm(session, TypeInfo(subTypes[i]));
        }

        auto g = [&subTerms, &session, &termManager](TermId tk, bool isRef) {
            auto term = TermManager::NewTermWithId(session, tk, isRef, subTerms);
            return termManager.Globalize(term);
        };

        bool isEnum = false;

        switch (typeInfo->type) {
            case TYPE_KIND_VARRAY:   return g(VArrayTermId(typeInfo->fieldNum), false);
            case TYPE_KIND_RAWARRAY: return g(TagTermId(TermKind::CANGJIE_ARRAY), true);
            case TYPE_KIND_CPOINTER: return g(TagTermId(TermKind::C_POINTER), true);
            case TYPE_KIND_TUPLE:    return g(TagTermId(TermKind::TUPLE), true);

            case TYPE_KIND_STRUCT:
            case TYPE_KIND_INTERFACE:
            case TYPE_KIND_CLASS:
            case TYPE_KIND_WEAKREF_CLASS: break;
            case TYPE_KIND_TEMP_ENUM:     break;
            case TYPE_KIND_ENUM:          isEnum = true; break;

            default: FATAL("Unexpected type kind %d", typeInfo->type);
        }

        // treats the rest as Aot type

        // FIXME: union field
        // FIXME: explicit DYN_TypeTemplate* type
        struct TypeTemplate {
            char* name;
        };

        // TypeTemplate is stored in an union with `finalizerMethod`.
        // FIXME: proper headers from cjnative runtime side.
        auto typeTemplate = reinterpret_cast<TypeTemplate*>(typeInfo->finalizerMethod);
        auto name         = typeTemplate->name;

        Term term;
        if (typeInfo->type == TYPE_KIND_TEMP_ENUM) {
            term = ReconstructReferenceEnum(session, name, subTerms);
        } else if (isEnum) {
            term = termManager.NewEnumTerm(session, name, subTerms);
        } else {
            term = termManager.NewAotTerm(session, name, subTerms, isRef);
        }
        return termManager.Globalize(term);
    } else {
        auto g      = Term::Predefined;
        bool isEnum = false;
        switch (typeInfo->type) {
            case TYPE_KIND_NOTHING:     return g(TermKind::NOTHING);
            case TYPE_KIND_UNIT:        return g(TermKind::UNIT);
            case TYPE_KIND_BOOL:        return g(TermKind::BOOLEAN);
            case TYPE_KIND_RUNE:        return g(TermKind::UCHAR32);
            case TYPE_KIND_UINT8:       return g(TermKind::U8);
            case TYPE_KIND_UINT16:      return g(TermKind::U16);
            case TYPE_KIND_UINT32:      return g(TermKind::U32);
            case TYPE_KIND_UINT64:      return g(TermKind::U64);
            case TYPE_KIND_UINT_NATIVE: return g(TermKind::UADDR);
            case TYPE_KIND_INT8:        return g(TermKind::I8);
            case TYPE_KIND_INT16:       return g(TermKind::I16);
            case TYPE_KIND_INT32:       return g(TermKind::I32);
            case TYPE_KIND_INT64:       return g(TermKind::I64);
            case TYPE_KIND_INT_NATIVE:  return g(TermKind::IADDR);
            case TYPE_KIND_FLOAT16:     return g(TermKind::F16);
            case TYPE_KIND_FLOAT32:     return g(TermKind::F32);
            case TYPE_KIND_FLOAT64:     return g(TermKind::F64);
            case TYPE_KIND_CSTRING:     return g(TermKind::BSTRING);

            case TYPE_KIND_STRUCT:
            case TYPE_KIND_INTERFACE:
            case TYPE_KIND_CLASS:
            case TYPE_KIND_WEAKREF_CLASS: break;
            case TYPE_KIND_TEMP_ENUM:     break;
            case TYPE_KIND_ENUM:          isEnum = true; break;

            default: FATAL("Unexpected type kind %d", typeInfo->type);
        }

        // treats the rest as Aot type
        Utils::Vector<Term> noSubTerms;

        auto& termManager = TermManager::Of(session);
        auto name         = typeInfo->typeInfoName;
        Term term;

        if (typeInfo->type == TYPE_KIND_TEMP_ENUM) {
            term = ReconstructReferenceEnum(session, name, noSubTerms);
        } else if (isEnum) {
            term = termManager.NewEnumTerm(session, name, noSubTerms);
        } else {
            term = termManager.NewAotTerm(session, name, noSubTerms, isRef);
        }
        return termManager.Globalize(term);
    }
}

} // namespace RTSupport
