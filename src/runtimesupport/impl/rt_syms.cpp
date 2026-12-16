#include "rt_syms.h"
#include "interpreter/implicit_exceptions.h"
#include "runtimesupport/impl/asm_trampolines.h"
#include <dlfcn.h>

namespace RTSupport {

DYN_WriteStructFieldFn WriteStructField;
DYN_ReadStructFieldFn ReadStructField;

DYN_WriteGenericFieldFn WriteGeneric;
DYN_ReadWeakRefFn ReadWeakRef;
DYN_IsTupleTypeOfFn IsTupleTypeOf;

bool Initialize(DYN_CJNativeInterface* interf)
{
    Asm::engine_newthread_nret_function = interf->newCJThreadNoReturn;
    Asm::engine_read_generic            = interf->readGenericField;
    Interpretation::SetImplicitThrower(Asm::engine_implicit_exception_thrower, nullptr);

    WriteGeneric     = interf->writeGenericField;
    WriteStructField = interf->writeStructField;
    ReadStructField  = interf->readStructField;
    return true;
}

void InstallReadWeakRef(void* symbol)
{
    ReadWeakRef = reinterpret_cast<DYN_ReadWeakRefFn>(symbol);
}

void InstallIsTupleTypeOf(void* symbol)
{
    IsTupleTypeOf = reinterpret_cast<DYN_IsTupleTypeOfFn>(symbol);
}

void InstallBuiltins(void* implicitThrower, void* futureExecute, void* setRuntimeCJThreadHandle)
{
    Interpretation::SetImplicitThrower(Asm::engine_implicit_exception_thrower, implicitThrower);
    Asm::engine_future_execute_function = futureExecute;
    Asm::engine_set_runtime_cjthread_handle_function = setRuntimeCJThreadHandle;
}

} // namespace RTSupport
