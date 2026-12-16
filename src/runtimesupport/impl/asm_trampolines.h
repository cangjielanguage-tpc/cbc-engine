#pragma once

#include "RTInterface.h"
#include "RuntimeTypes.h"
#include "asm_export.h"

#include <cstdint>
#include <stddef.h>

/// Declarations of `trampolines.S` defined symbols.

namespace Asm {
extern "C" {

extern void engine_c2i_call_pc_start();
extern void engine_c2i_call_pc_end();
extern void engine_n2i_call_pc_start();
extern void engine_n2i_call_pc_end();
extern void engine_trampolines_direct_start();
extern void engine_trampolines_dyn_start();
extern void engine_trampolines_dyn_end();
extern void engine_trampolines_dyn_sret_start();
extern void engine_trampolines_dyn_sret_end();
extern void engine_trampolines_dyn_static_start();
extern void engine_trampolines_dyn_static_end();
extern void engine_call_n2i(void* fuh, void* ectype, void* tls, void* tail, uint64_t* results);
extern void engine_iregs_only_c2i_call();
extern void engine_all_regs_c2i_call();
extern void common_landing_pad();
extern void engine_soe_landing_pad();
extern void engine_after_stack_grow();
extern void engine_interpreted_start();
extern void engine_interpreted_end();
extern void engine_exception_start();
extern void engine_exception_end();
extern void engine_c_abi_adapter();
extern void engine_c_abi_adapter_start();
extern void engine_c_abi_adapter_end();
extern void (*engine_stack_grow_stub)();
extern void (*engine_i2n_stub)();
extern void* (*engine_tls_function)();
extern bool (*engine_enter_saferegion)(bool updateUnwindContext);
extern bool (*engine_leave_saferegion)();
extern void (*engine_get_published_unwind_context)(DYN_UnwindContext* context);
extern void (*engine_set_published_unwind_context)(void* fa, void* pc, DYN_UnwindState state);
extern void (*engine_set_stack_grow)(bool enable);
extern void (*engine_implicit_exception_thrower)(int kind);
extern void* engine_future_execute_function;
extern void* engine_set_runtime_cjthread_handle_function;
extern void (*engine_throw_out_of_interpreter)(DYN_ObjRef exception);
extern void* (*engine_newobject_pinned_function)(DYN_TypeInfo*, int hasFinalizer);
extern void* (*engine_newobject_function)(DYN_TypeInfo*);
extern void* (*engine_newthread_nret_function)(void*, DYN_ObjRef, void*, DYN_TypeInfo*);
extern void* (*engine_newarray_function)(DYN_TypeInfo*, uint64_t);
extern void* engine_universal_direct_function_handles[TRAMPOLINE_COUNT];

extern DYN_ReadGenericFieldFn engine_read_generic;

extern size_t engine_carrier_specific_offset;
extern size_t engine_cjthread_specific_offset;

} // extern "C"
} // namespace Asm
