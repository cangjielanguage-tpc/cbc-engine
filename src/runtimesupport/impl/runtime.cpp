#include "runtimesupport/runtime.h"
#include "RTInterface.h"
#include "RuntimeTypes.h"
#include "asm_trampolines.h"
#include "cjnative.h"
#include "engine/engine.h"
#include "engine/terms.h"
#include "engine/typeinfo_manager.h"
#include "interpreter/ectype.h"
#include "interpreter/function_handle.h"
#include "interpreter/implicit_exceptions.h"
#include "interpreter/interpretation_loop.h"
#include "runtimesupport/adapters.h"
#include "runtimesupport/impl/rt_syms.h"
#include "runtimesupport/impl/typeinfo_ext.h"
#include "runtimesupport/typeinfo_factory.h"
#include "utils/assertion.h"
#include "utils/math.h"
#include <cstddef>
#include <cstdint>

namespace RTSupport {
using Reference = Interpretation::Value::Reference;

static_assert(static_cast<int>(Interpretation::Type::SpawnException) == IMPLICIT_EXCEPTION_SPAWN);

constexpr uint32_t REF_FIELD_SIZE = sizeof(void*);

/// CBC-provided closures always have two fields reserved for function pointers to
/// generic and instantiated versions of the function. The generic version uses SRET
/// because type-variable results are returned indirectly.
struct CJClosureLayout {
    DYN_TypeInfo* header;
    void* genericFunc;
    void* instantiatedFunc;
};

static bool IsInlineGCTib(DYN_GCTib tib) { return static_cast<bool>(tib.raw & GCTIB_SIGN_BIT); }

void Execution::WriteGeneric(Reference base, uintptr_t field, Reference object, size_t size, ThreadHandle th)
{
    RTSupport::WriteGeneric(
        reinterpret_cast<DYN_ObjRef>(base.value), field, reinterpret_cast<DYN_ObjRef>(object.value), size
    );
}

Reference Execution::ReadObjectInstance(Reference base, uintptr_t field, ThreadHandle th)
{
    auto object = reinterpret_cast<DYN_ObjRef>(base.value);

    // For weakrefs valid accesses go to first field.
    // Check if the access is to the first field, and if so check if it is weakref.
    // This is needed to read through special weakref barrier.
    if (field == base.value + sizeof(DYN_TypeInfo*)) {
        if ((*reinterpret_cast<DYN_TypeInfo**>(object))->type == TYPE_KIND_WEAKREF_CLASS) {
            return Reference {
                .value = reinterpret_cast<uintptr_t>(ReadWeakRef(object, reinterpret_cast<DYN_FieldRef>(field)))
            };
        }
    }

    return Reference { .value = reinterpret_cast<uintptr_t>(
                           g_CJNativeInterfaceInstance.readInstanceField(object, reinterpret_cast<DYN_FieldRef>(field))
                       ) };
}

void Execution::WriteObjectInstance(Reference base, uintptr_t field, Reference object, ThreadHandle th)
{
    g_CJNativeInterfaceInstance.writeInstanceField(
        reinterpret_cast<DYN_ObjRef>(base.value),
        reinterpret_cast<DYN_FieldRef>(field),
        reinterpret_cast<DYN_ObjRef>(object.value)
    );
}

Reference Execution::ReadArrayElem(Reference array, uint64_t index, ThreadHandle th)
{
    return Reference { .value = reinterpret_cast<uintptr_t>(g_CJNativeInterfaceInstance.getArrayRefElement(
                           reinterpret_cast<DYN_ObjRef>(array.value), index
                       )) };
}

void Execution::WriteArrayElem(Reference array, uint64_t index, Reference object, ThreadHandle th)
{
    g_CJNativeInterfaceInstance.setArrayRefElement(
        reinterpret_cast<DYN_ObjRef>(array.value), index, reinterpret_cast<DYN_ObjRef>(object.value)
    );
}

Reference Execution::ReadObjectStatic(void* location, ThreadHandle th)
{
    return Reference { .value = reinterpret_cast<uintptr_t>(
                           g_CJNativeInterfaceInstance.readStaticField(reinterpret_cast<DYN_FieldRef>(location))
                       ) };
}

void Execution::WriteObjectStatic(void* location, Reference object, ThreadHandle th)
{
    g_CJNativeInterfaceInstance.writeStaticField(
        reinterpret_cast<DYN_FieldRef>(location), reinterpret_cast<DYN_ObjRef>(object.value)
    );
}

void Execution::ReadStaticStruct(uintptr_t dst, uintptr_t src, TypeInfo ti, ThreadHandle th)
{
    auto gctib = UnpackTypeInfo(ti)->gctib;
    auto size  = UnpackTypeInfo(ti)->instanceSize;
    if (size == 0) {
        return; // nothing to do
    }
    return g_CJNativeInterfaceInstance.readStaticStructField(dst, size, src, size, gctib);
}

void Execution::WriteStaticStruct(uintptr_t dst, uintptr_t src, TypeInfo ti, ThreadHandle th)
{
    auto gctib = UnpackTypeInfo(ti)->gctib;
    auto size  = UnpackTypeInfo(ti)->instanceSize;
    if (size == 0) {
        return; // nothing to do
    }
    return g_CJNativeInterfaceInstance.writeStaticStructField(dst, size, src, size, gctib);
}

void Execution::WriteStructField(uintptr_t src, Reference base, uintptr_t field, TypeInfo ti, ThreadHandle th)
{
    auto type = UnpackTypeInfo(ti);
    auto size = type->instanceSize;
    if (size == 0) {
        return; // nothing to do
    }
    RTSupport::WriteStructField(reinterpret_cast<DYN_ObjRef>(base.value), field, src, size, type->gctib);
}

void Execution::ReadStructField(uintptr_t dst, Reference base, uintptr_t field, TypeInfo ti, ThreadHandle th)
{
    auto type = UnpackTypeInfo(ti);
    auto size = type->instanceSize;
    if (size == 0) {
        return; // nothing to do
    }
    RTSupport::ReadStructField(dst, reinterpret_cast<DYN_ObjRef>(base.value), field, size, type->gctib);
}

void* Execution::GcPoint() { return reinterpret_cast<void*>(g_CJNativeInterfaceInstance.safePoint); }

bool Execution::IsPendingSafePoint()
{
    return g_CJNativeInterfaceInstance.isPendingSafePoint(g_CJNativeInterfaceInstance.getThreadLocalData()) != 0;
}

TypeInfo Execution::GetTypeInfo(Reference base)
{
    TypeInfo* header = reinterpret_cast<TypeInfo*>(base.value);
    return *header;
}

static char* GetDynCallTrampolinesStart() { return reinterpret_cast<char*>(&Asm::engine_trampolines_dyn_start); }

static char* GetDynCallTrampolinesEnd() { return reinterpret_cast<char*>(&Asm::engine_trampolines_dyn_static_end); }

static bool IsFunctionInRange(void* function, char* begin, char* end)
{
    auto address = reinterpret_cast<uintptr_t>(function);
    return address >= reinterpret_cast<uintptr_t>(begin) && address < reinterpret_cast<uintptr_t>(end);
}

static bool IsDynCallTrampoline(void* function)
{
    return IsFunctionInRange(function, GetDynCallTrampolinesStart(), GetDynCallTrampolinesEnd());
}

static size_t DynCallTrampolineIdx(void* trampoline)
{
    ASSERT(IsDynCallTrampoline(trampoline));

    auto funcIdx = (reinterpret_cast<size_t>(trampoline) - reinterpret_cast<size_t>(GetDynCallTrampolinesStart())) /
                   DYN_CALL_TRAMPOLINE_SIZE;
    return funcIdx % TRAMPOLINE_COUNT;
}

static Interpretation::FunctionHandle* GetDynamicCall(void* fn, CbcTypeInfo* cti)
{
    return cti->dataMT[DynCallTrampolineIdx(fn)];
}

static Interpretation::Thunk GetDynCallThunk(void* fn, TypeInfo ti)
{
    if (IsDynCallTrampoline(fn)) {
        // Fast path: it is dynamic trampoline, meaning virtual i2i call (instance/static). We just get fuh and run i2i call as usual.
        auto fuh = GetDynamicCall(fn, reinterpret_cast<CbcTypeInfo*>(ti.Raw()));
        return { Interpretation::ThunkOp::I2ICall, reinterpret_cast<void*>(fuh) };
    }

    return { Interpretation::ThunkOp::I2CCall, fn };
}

void Execution::InitializeClosure(Reference closure, bool instantiatedSret)
{
    auto closureLayout = reinterpret_cast<CJClosureLayout*>(closure.value);

    closureLayout->genericFunc      = Adapters::GetDynCallTrampoline(0, true);
    closureLayout->instantiatedFunc = Adapters::GetDynCallTrampoline(1, instantiatedSret);
}

Interpretation::Thunk Execution::GetClosureThunk(Reference base, bool isInstantiated)
{
    // Avoid cast of `base.value` to `FullLayout*` to avoid UB, which observed as:
    // "compiler can speculatively read unexisting field".
    auto offset = isInstantiated ? offsetof(CJClosureLayout, instantiatedFunc) : offsetof(CJClosureLayout, genericFunc);
    void* func  = *reinterpret_cast<void**>(base.value + offset);
    DYN_TypeInfo** header = reinterpret_cast<DYN_TypeInfo**>(base.value);
    return GetDynCallThunk(func, TypeInfo(*header));
}

Interpretation::Thunk Execution::GetVirtualThunk(Reference base, int extDefNum, int methodNum)
{
    DYN_TypeInfo** header = reinterpret_cast<DYN_TypeInfo**>(base.value);
    auto dynTypeInfo      = *header;
    auto target           = dynTypeInfo->vExtensionDataStart[extDefNum]->funcTable[methodNum];
    auto typeInfo         = TypeInfo(dynTypeInfo);
    return GetDynCallThunk(target, typeInfo);
}

/// Walks the locally-built extension data of `where` (see
/// typeinfo_factory.cpp BuildExtensionTables) looking for the `interf` slot
/// holding `methodNum`.
///
/// The MRT lookup is not used as the primary source here: when a bare type info
/// (e.g. of a builtin primitive) is registered, the MRT grafts the extension
/// metadata of the AOT library onto it, resolving interface calls to **native**
/// extension functions whose statics are never initialized in a CBC process.
/// Locally-built extension data takes precedence, and the MRT is only consulted
/// for type infos that have none (pure AOT types).
static DYN_ExtensionData const* FindCbcExtensionData(DYN_TypeInfo const* where, DYN_TypeInfo const* interf, int methodNum)
{
    auto extDefs = where->vExtensionDataStart;
    if (extDefs == nullptr) {
        return nullptr;
    }
    for (uint16_t i = 0; i < where->validInheritNum; i++) {
        auto ext = extDefs[i];
        if (ext == nullptr) {
            break;
        }
        if (ext->interfaceTypeInfo == interf && methodNum < ext->funcTableSize) {
            return ext;
        }
    }
    return nullptr;
}

TypeInfo Execution::GetMethodOuterTi(TypeInfo where, TypeInfo interf, int methodNum)
{
    if (!RTSupport::BuiltinTypeInfosAugmented()) {
        // Lazy fallback for flows where the eager augmentation (bridge init)
        // did not run. See AugmentBuiltinTypeInfos.
        Engine::Session session(Engine::GetEngineInstance());
        RTSupport::AugmentBuiltinTypeInfos(session);
    }
    auto whereTi  = UnpackTypeInfo(where);
    auto interfTi = UnpackTypeInfo(interf);
    if (auto ext = FindCbcExtensionData(whereTi, interfTi, methodNum)) {
        // Locally-built function tables have the layout [f0, .., fn, ti0, .., tn]
        // (see BuildExtensionTables): the outer TI follows the method slots.
        return TypeInfo(ext->funcTable[ext->funcTableSize + methodNum]);
    }
    return TypeInfo(g_CJNativeInterfaceInstance.getMethodOuterTI(whereTi, interfTi, methodNum));
}

Interpretation::Thunk Execution::GetInterfaceThunk(TypeInfo where, TypeInfo interf, int methodNum)
{
    if (!RTSupport::BuiltinTypeInfosAugmented()) {
        // Lazy fallback for flows where the eager augmentation (bridge init)
        // did not run. See AugmentBuiltinTypeInfos.
        Engine::Session session(Engine::GetEngineInstance());
        RTSupport::AugmentBuiltinTypeInfos(session);
    }
    auto dynTypeInfo  = UnpackTypeInfo(where);
    auto interfTi     = UnpackTypeInfo(interf);
    if (auto ext = FindCbcExtensionData(dynTypeInfo, interfTi, methodNum)) {
        auto typeInfo = TypeInfo(dynTypeInfo);
        return GetDynCallThunk(ext->funcTable[methodNum], typeInfo);
    }

    DYN_FuncPtr* table = g_CJNativeInterfaceInstance.getMTable(dynTypeInfo, interfTi);
    auto target        = table[methodNum];

    auto typeInfo = TypeInfo(dynTypeInfo);
    return GetDynCallThunk(target, typeInfo);
}

uint32_t Execution::GetFieldOffset(TypeInfo ti, int ordinal, bool adjustByHeader)
{
    auto mrtti      = UnpackTypeInfo(ti);
    auto headerOffs = adjustByHeader ? sizeof(void*) : 0;
    ASSERT(ordinal < mrtti->fieldNum);
    return mrtti->fieldOffsets[ordinal] + headerOffs;
}

bool Execution::IsInstanceOf(Reference base, TypeInfo ti)
{
    return g_CJNativeInterfaceInstance.instanceOf(reinterpret_cast<DYN_ObjRef>(base.value), UnpackTypeInfo(ti)) != 0;
}

bool Execution::IsReference(TypeInfo ti)
{
    // Reference type are encoded with negative int8_t values.
    // @see typeinfo_factory.cpp
    return UnpackTypeInfo(ti)->type < 0;
}

StructLocationKind Execution::GetStructLocationKind(Reference base, uintptr_t derived)
{
    // Order is important: first check for GLOBAL, then for LOCAL
#if defined(__x86_64__) || defined(_M_X64)
    if ((base.value & DERIVED_PTR_GLOBAL_FLAG) != 0) {
        return StructLocationKind::GLOBAL;
    }
#elif defined(__aarch64__) || defined(_M_ARM64)
    if ((derived & DERIVED_PTR_GLOBAL_FLAG) != 0) {
        ASSERT(base.value == 0xDEB);
        return StructLocationKind::GLOBAL;
    }
#endif
    if (base.value == 0) {
        return LOCAL;
    }
    return HEAP;
}

Reference Execution::GetGlobalBasePtr()
{
#if defined(__x86_64__) || defined(_M_X64)
    return Reference { .value = DERIVED_PTR_GLOBAL_FLAG };
#elif defined(__aarch64__) || defined(_M_ARM64)
    return Reference { .value = 0xDEB };
#endif
}

Reference Execution::GetLocalBasePtr() { return Reference { .value = 0 }; }

uintptr_t Execution::DerivedPtrOfGlobal(uintptr_t derived)
{
#if defined(__x86_64__) || defined(_M_X64)
    return derived;
#elif defined(__aarch64__) || defined(_M_ARM64)
    return derived | DERIVED_PTR_GLOBAL_FLAG;
#endif
}

uintptr_t Execution::UnwrapDerivedPtr(uint64_t derived, bool checked)
{
#if defined(__x86_64__) || defined(_M_X64)
    return derived;
#elif defined(__aarch64__) || defined(_M_ARM64)
    if (checked) {
        ASSERT((derived & DERIVED_PTR_GLOBAL_FLAG) > 0);
    }
    return derived & ~DERIVED_PTR_GLOBAL_FLAG;
#endif
}

Reference Execution::GetPendingException()
{
    return Reference { .value = reinterpret_cast<uintptr_t>(g_CJNativeInterfaceInstance.getPendingException()) };
}

Reference Execution::GetAndClearPendingException()
{
    return Reference { .value =
                           reinterpret_cast<uintptr_t>(g_CJNativeInterfaceInstance.getAndClearPendingException()) };
}

extern "C" Reference engine_get_and_clear_pending_exception() { return Execution::GetAndClearPendingException(); }

Reference Execution::AtomicReadRef(Reference object, uintptr_t field)
{
    return Reference { .value = reinterpret_cast<uintptr_t>(g_CJNativeInterfaceInstance.atomicReadRef(
                           reinterpret_cast<DYN_ObjRef>(object.value), reinterpret_cast<DYN_FieldRef>(field)
                       )) };
}

void Execution::AtomicWriteRef(Reference ref, Reference obj, uintptr_t field)
{
    g_CJNativeInterfaceInstance.atomicWriteRef(
        reinterpret_cast<DYN_ObjRef>(ref.value),
        reinterpret_cast<DYN_ObjRef>(obj.value),
        reinterpret_cast<DYN_FieldRef>(field)
    );
}

Reference Execution::AtomicSwapRef(Reference ref, Reference obj, uintptr_t field)
{
    return Reference { .value = reinterpret_cast<uintptr_t>(g_CJNativeInterfaceInstance.atomicSwapRef(
                           reinterpret_cast<DYN_ObjRef>(ref.value),
                           reinterpret_cast<DYN_ObjRef>(obj.value),
                           reinterpret_cast<DYN_FieldRef>(field)
                       )) };
}

bool Execution::AtomicCompareAndSwapRef(Reference oldRef, Reference newRef, Reference obj, uintptr_t field)
{
    return g_CJNativeInterfaceInstance.atomicCompareAndSwapRef(
        reinterpret_cast<DYN_ObjRef>(oldRef.value),
        reinterpret_cast<DYN_ObjRef>(newRef.value),
        reinterpret_cast<DYN_ObjRef>(obj.value),
        reinterpret_cast<DYN_FieldRef>(field)
    );
}

const char* MetaInfo::GetName(TypeInfo ti)
{
    auto mrtti = UnpackTypeInfo(ti);
    return mrtti->typeInfoName;
}

uint32_t MetaInfo::GetTypeSize(TypeInfo ti)
{
    auto mrtti = UnpackTypeInfo(ti);
    return mrtti->instanceSize;
}

uint32_t MetaInfo::GetAlignedSize(TypeInfo ti)
{
    if (IsReferenceType(ti)) {
        return sizeof(void*);
    }
    auto size      = GetTypeSize(ti);
    auto alignment = GetAlign(ti);
    return alignment != 0 ? MathUtils::AlignUp(size, alignment) : size;
}

uint8_t MetaInfo::GetAlign(TypeInfo ti)
{
    auto mrtti = UnpackTypeInfo(ti);
    return mrtti->align;
}

bool MetaInfo::IsReferenceType(TypeInfo ti)
{
    auto mrtti = UnpackTypeInfo(ti);
    return mrtti->type < 0;
}

TypeInfo MetaInfo::ByteArrayTypeInfo()
{
    auto typeName = "RawArray<UInt8>";
    auto ti       = g_CJNativeInterfaceInstance.typeInfo(typeName);
    ASSERT(ti != nullptr);

    return TypeInfo(ti);
}

TypeInfo Execution::TypeArg(TypeInfo ti, uint32_t idx)
{
    auto typeInfo = UnpackTypeInfo(ti);
    return TypeInfo(typeInfo->typeArgs[idx]);
}

TypeInfoUUID MetaInfo::GetUUID(TypeInfo ti) { return g_CJNativeInterfaceInstance.getTypeInfoUUID(UnpackTypeInfo(ti)); }

TypeInfo MetaInfo::GetElementTypeInfo(TypeInfo ti)
{
    auto typeInfo = UnpackTypeInfo(ti);
    return TypeInfo(typeInfo->componentTypeInfo);
}

TypeInfo Execution::LoadTypeInfo(Engine::GlobalTerm term, Interpretation::Ectype* ectype, void* stackSlots)
{
    // FIXME: optimize!
    auto length = term.GetLength();
    if (length > 6) {
        FATAL("not supported yet");
    }
    Engine::Session session(Engine::GetEngineInstance());
    auto& tiManager = Engine::TypeInfoManager::Of(session);
    Utils::Vector<Engine::Term> terms;
    for (int i = 0; i < length; i++) {
        auto ti = reinterpret_cast<DYN_TypeInfo*>(ectype->iregs[1 + i].primitive.u64);
        terms.PushBack(tiManager.AcquireTerm(session, TypeInfo(ti)));
    }

    Engine::ClassSubstitution sub(session, terms);
    auto type = sub.Substitute(term);

    // resolution error should be handled in rewriter.
    auto res = tiManager.AcquireTypeInfo(session, type);
    if (!res.has_value()) {
        // Without this diagnostic the failure surfaces as an obscure
        // std::bad_optional_access abort deep in a worker thread; print the
        // term and its type arguments instead.
        Stream::StringBuffer nameBuf;
        Stream::StringBuffer argBuf;
        Engine::Term(term).GetName(session, nameBuf, /* hasDebugPrefix = */ false);
        Engine::Term(terms.Back()).GetName(session, argBuf, /* hasDebugPrefix = */ false);
        FATAL("LoadTypeInfo failed: term=%s typeArg=%s", nameBuf.ToCString(), argBuf.ToCString());
    }
    return res.value();
}

static void VisitInlineGCTib(ShortGCTib tib, OffsetVisitor const& visitor)
{
    auto info =
        tib.bitmap &
        (~GCTIB_SIGN_BIT); // sign bit signalizes if its a inline or a heap version. it doesn't contain information.
    auto offset = 0;
    while (info != 0) {
        if (info & 1) {
            // indexed field contains reference. visit!
            visitor(offset);
        }
        info   >>= 1;
        offset  += REF_FIELD_SIZE;
    }
}

static void VisitBitmap(uint8_t bitmap, OffsetVisitor const& visitor, size_t offset)
{
    while (bitmap != 0) {
        if (bitmap & 1) {
            visitor(offset);
        }
        bitmap >>= 1;
        offset  += REF_FIELD_SIZE;
    }
}

static void VisitHeapedGCTib(StdGCTib const& gctib, OffsetVisitor const& visitor)
{
    auto offset = 0;
    for (uint32_t i = 0; i < gctib.nBitmapWords; i++) {
        auto bitmap = gctib.bitmapWords[i];
        VisitBitmap(bitmap, visitor, offset);
        offset += REF_FIELD_SIZE * 8;
    }
}

void TypeInfo::VisitReferenceOffsets(OffsetVisitor const& f)
{
    auto mrtti = UnpackTypeInfo(*this);
    auto gctib = mrtti->gctib;
    if (IsInlineGCTib(gctib)) {
        auto wrap = ShortGCTib { gctib.raw };
        VisitInlineGCTib(wrap, f);
    } else {
        auto stdgctib = reinterpret_cast<StdGCTib*>(gctib.ptr);
        VisitHeapedGCTib(*stdgctib, f);
    }
}

} // namespace RTSupport
