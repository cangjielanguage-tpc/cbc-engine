.intel_syntax noprefix

#include "asm_export.h"
#include "abi.inc"

#ifdef __APPLE__
    #define engine_prepare_fuh _engine_prepare_fuh
    #define engine_interpretation_loop _engine_interpretation_loop
    #define engine_fiber_data_init _engine_fiber_data_init
    #define engine_get_exception_handler _engine_get_exception_handler
    #define engine_get_and_clear_pending_exception _engine_get_and_clear_pending_exception
    #define engine_log_int_start _engine_log_int_start
    #define engine_log_int_end _engine_log_int_end
    #define engine_c2i_call_pc_start _engine_c2i_call_pc_start
    #define engine_c2i_call_pc_end _engine_c2i_call_pc_end
    #define engine_n2i_call_pc_start _engine_n2i_call_pc_start
    #define engine_n2i_call_pc_end _engine_n2i_call_pc_end
    #define engine_call_n2i _engine_call_n2i
    #define engine_get_published_unwind_context _engine_get_published_unwind_context
    #define engine_set_published_unwind_context _engine_set_published_unwind_context
    #define engine_set_stack_grow _engine_set_stack_grow
    #define engine_trampolines_dyn_start _engine_trampolines_dyn_start
    #define engine_trampolines_dyn_end _engine_trampolines_dyn_end
    #define engine_trampolines_dyn_sret_start _engine_trampolines_dyn_sret_start
    #define engine_trampolines_dyn_sret_end _engine_trampolines_dyn_sret_end
    #define engine_trampolines_dyn_static_start _engine_trampolines_dyn_static_start
    #define engine_trampolines_dyn_static_end _engine_trampolines_dyn_static_end
    #define engine_unsupported_c2i_static_virtual_call _engine_unsupported_c2i_static_virtual_call
    #define engine_trampolines_direct_start _engine_trampolines_direct_start
    #define engine_all_regs_c2i_call _engine_all_regs_c2i_call
    #define engine_iregs_only_c2i_call _engine_iregs_only_c2i_call
    #define engine_c_abi_adapter _engine_c_abi_adapter
    #define engine_c_abi_adapter_start _engine_c_abi_adapter_start
    #define engine_c_abi_adapter_end _engine_c_abi_adapter_end
    #define engine_newobject_pinned_function _engine_newobject_pinned_function
    #define engine_spawn_future _engine_spawn_future
    #define engine_future_execute_function _engine_future_execute_function
    #define engine_set_runtime_cjthread_handle_function _engine_set_runtime_cjthread_handle_function
    #define engine_universal_direct_function_handles _engine_universal_direct_function_handles
    #define engine_tls_function _engine_tls_function
    #define engine_read_generic _engine_read_generic
    #define engine_newobject_function _engine_newobject_function
    #define engine_newarray_function _engine_newarray_function
    #define engine_newthread_nret_function _engine_newthread_nret_function
    #define engine_carrier_specific_offset _engine_carrier_specific_offset
    #define engine_cjthread_specific_offset _engine_cjthread_specific_offset
    #define engine_throw_out_of_interpreter _engine_throw_out_of_interpreter
    #define engine_implicit_exception_thrower _engine_implicit_exception_thrower
    #define common_landing_pad _common_landing_pad
    #define engine_soe_landing_pad _engine_soe_landing_pad
    #define engine_stack_grow_stub _engine_stack_grow_stub
    #define engine_i2n_stub _engine_i2n_stub
    #define engine_after_stack_grow _engine_after_stack_grow
    #define engine_interpreted_start _engine_interpreted_start
    #define engine_interpreted_end _engine_interpreted_end
    #define engine_exception_start _engine_exception_start
    #define engine_exception_end _engine_exception_end
#endif

.macro declare_hidden sym
  .global \sym
#ifdef __APPLE__
  .private_extern \sym
#else
  .hidden \sym
#endif
.endm

.macro FUNC_START sym
#ifdef __ELF__
  .type \sym, @function
#endif
.endm

.macro FUNC_END sym
#ifdef __ELF__
  .size \sym, .-\sym
#endif
.endm

.extern engine_unsupported_c2i_static_virtual_call
.extern engine_prepare_fuh
.extern engine_interpretation_loop
.extern engine_fiber_data_init
.extern engine_get_exception_handler
.extern engine_get_and_clear_pending_exception
.extern engine_spawn_future

// exported
declare_hidden engine_c2i_call_pc_start
declare_hidden engine_c2i_call_pc_end
declare_hidden engine_n2i_call_pc_start
declare_hidden engine_n2i_call_pc_end
declare_hidden engine_trampolines_dyn_start
declare_hidden engine_trampolines_dyn_end
declare_hidden engine_trampolines_dyn_sret_start
declare_hidden engine_trampolines_dyn_sret_end
declare_hidden engine_trampolines_dyn_static_start
declare_hidden engine_trampolines_dyn_static_end
declare_hidden engine_trampolines_direct_start
declare_hidden engine_all_regs_c2i_call
declare_hidden engine_iregs_only_c2i_call
declare_hidden engine_c_abi_adapter
declare_hidden engine_c_abi_adapter_start
declare_hidden engine_c_abi_adapter_end
declare_hidden engine_universal_direct_function_handles
declare_hidden engine_c2call_self_healing
declare_hidden engine_tls_function
declare_hidden engine_read_generic
declare_hidden engine_throw_out_of_interpreter
declare_hidden engine_implicit_exception_thrower
declare_hidden engine_newobject_function
declare_hidden engine_newobject_pinned_function
declare_hidden engine_newarray_function
declare_hidden engine_newthread_nret_function
declare_hidden common_landing_pad
declare_hidden engine_soe_landing_pad
declare_hidden engine_carrier_specific_offset
declare_hidden engine_cjthread_specific_offset
declare_hidden engine_stack_grow_stub
declare_hidden engine_i2n_stub
declare_hidden engine_after_stack_grow
declare_hidden engine_interpreted_start
declare_hidden engine_interpreted_end
declare_hidden engine_exception_start
declare_hidden engine_exception_end
declare_hidden engine_future_execute_function
declare_hidden engine_set_runtime_cjthread_handle_function
declare_hidden engine_get_published_unwind_context
declare_hidden engine_set_published_unwind_context
declare_hidden engine_set_stack_grow
declare_hidden engine_call_n2i

// --- SECTION BSS ---
#ifdef __APPLE__
.section __DATA,__bss
#else
.section .bss
#endif

.balign 16
engine_universal_direct_function_handles:
  .skip 8 * TRAMPOLINE_COUNT

.balign 64
engine_tls_function:
  .skip 8
engine_throw_out_of_interpreter:
  .skip 8
engine_implicit_exception_thrower:
  .skip 8
engine_newobject_function:
  .skip 8
engine_newarray_function:
  .skip 8
engine_newthread_nret_function:
  .skip 8
engine_read_generic:
  .skip 8
engine_carrier_specific_offset:
  .skip 8
engine_cjthread_specific_offset:
  .skip 8
engine_stack_grow_stub:
  .skip 8
engine_i2n_stub:
  .skip 8
engine_future_execute_function:
  .skip 8
engine_set_runtime_cjthread_handle_function:
  .skip 8
engine_newobject_pinned_function:
  .skip 8
engine_get_published_unwind_context:
  .skip 8
engine_set_published_unwind_context:
  .skip 8
engine_set_stack_grow:
  .skip 8

// --- SECTION TEXT ---
#ifdef __APPLE__
.section __TEXT,__text,regular,pure_instructions
#else
.section .text
#endif

.balign 16
// expects: (rdi: fuh, rsi: ectype, rdx: TLS, rcx: tail, r8: result registers)
// System-V ABI; preserves all callee-saved registers, including TLS_REG.
engine_n2i_call_pc_start:
engine_call_n2i:
FUNC_START engine_call_n2i
// Frame layout (offsets from FP):
// +------------------------------------+
// | Return Address                     |
// +------------------------------------+
// | Saved Frame Pointer (Old FP)       | <-- FP
// +------------------------------------+
// | Saved unwind state                 | -0x08
// | Saved native PC                    | -0x10
// | Saved native FA                    | -0x18
// | Unused                            | -0x20
// | Saved rbx (ECTYPE_REG)             | -0x28
// | Saved r13                          | -0x30
// | Saved r14                          | -0x38
// | Saved r15 (TLS_REG)                | -0x40
// | Tail storage                       | -0x48
// | FunctionHandle                     | -0x50
// | Result registers pointer           | -0x58
// | Alignment                          | -0x60 <-- SP
// +------------------------------------+
// N2IGetUnwind uses saved FA/PC to skip native frames.
  push  rbp
  mov   rbp, rsp
  sub   rsp, 0x60

  mov   [rbp - 0x28], rbx
  mov   [rbp - 0x30], r13
  mov   [rbp - 0x38], r14
  mov   [rbp - 0x40], r15
  mov   [rbp - 0x48], rcx
  mov   [rbp - 0x50], rdi
  mov   [rbp - 0x58], r8
  mov   ECTYPE_REG, rsi
  mov   TLS_REG, rdx

  // Snapshot native context.
  lea   rdi, [rbp - N2I_SAVED_FA_OFFSET] // DYN_UnwindContext: FA, PC, state
  call  [rip + engine_get_published_unwind_context]

  // Prevent stack expansion.
  xor   edi, edi
  call  [rip + engine_set_stack_grow]

  // Update unwind context to normal.
  xor   edi, edi
  xor   esi, esi
  mov   edx, UNWIND_STATE_NORMAL
  call  [rip + engine_set_published_unwind_context]

  // Set TR from prepared tail.
  mov   rax, [rbp - 0x48]
  mov   [ECTYPE_REG + TAIL_REG_OFFS], rax

  mov   rdi, [rbp - 0x50]
  call  perform_2i_call

  // Set scalar results.
  mov   rcx, [rbp - 0x58]
  mov   rax, [ECTYPE_REG + ECTYPE_IREGS_OFFSET + ECTYPE_REG_SIZE]
  mov   [rcx], rax
  mov   rax, [ECTYPE_REG + ECTYPE_FREGS_OFFSET]
  mov   [rcx + 8], rax

  // Count down stack-growth restriction.
  mov   edi, 1
  call  [rip + engine_set_stack_grow]

.Ln2i_restore_context:
  // Restore native context before saferegion re-entry.
  mov   rdi, [rbp - N2I_SAVED_FA_OFFSET]
  mov   rsi, [rbp - N2I_SAVED_PC_OFFSET]
  mov   rdx, [rbp - 0x08]
  call  [rip + engine_set_published_unwind_context]

  mov   rbx, [rbp - 0x28]
  mov   r13, [rbp - 0x30]
  mov   r14, [rbp - 0x38]
  mov   r15, [rbp - 0x40]
  mov   rsp, rbp
  pop   rbp
  ret

.Lhandle_n2i_exception:
  // The thrower releases the restriction; the N2I return PC keeps the exception pending.
  call  [rip + engine_throw_out_of_interpreter]
  mov   rcx, [rbp - 0x58]
  mov   QWORD PTR [rcx], 0 // result is unspecified on exceptional return
  mov   QWORD PTR [rcx + 8], 0
  jmp   .Ln2i_restore_context
FUNC_END engine_call_n2i
engine_n2i_call_pc_end:

.macro push_lst regs:vararg
  .irp reg, \regs
    push \reg
  .endr
.endm

.macro pop_lst regs:vararg
  .irp reg, \regs
    pop  \reg
  .endr
.endm

.macro PUSH_REGS list_reg, stack_reg, exec_info_reg, tmp
    mov   \list_reg, QWORD PTR [\exec_info_reg + EXEC_BYTECODE_INFO_SAVED_IREGS_OFFSET]
    test  \list_reg, \list_reg
    je    .L\@iend
.L\@icopy:
    mov   \tmp, \list_reg
    and   \tmp, 15
    shr   \list_reg, 4
    mov   \tmp, QWORD PTR [ECTYPE_REG + ECTYPE_IREGS_OFFSET + ECTYPE_REG_SIZE * \tmp]
    sub   \stack_reg, ECTYPE_REG_SIZE
    mov   QWORD PTR [\stack_reg], \tmp
    test  \list_reg, \list_reg
    jne   .L\@icopy
.L\@iend:
    mov   \list_reg, QWORD PTR [\exec_info_reg + EXEC_BYTECODE_INFO_SAVED_FREGS_OFFSET]
    test  \list_reg, \list_reg
    je    .L\@fend
.L\@fcopy:
    mov   \tmp, \list_reg
    and   \tmp, 15
    shr   \list_reg, 4
    mov   \tmp, QWORD PTR [ECTYPE_REG + ECTYPE_FREGS_OFFSET + ECTYPE_REG_SIZE * \tmp]
    sub   \stack_reg, ECTYPE_REG_SIZE
    mov   QWORD PTR [\stack_reg], \tmp
    test  \list_reg, \list_reg
    jne   .L\@fcopy
.L\@fend:
.endm

.macro POP_REGS list_reg, stack_reg, exec_info_reg, tmp1, tmp2
    mov   \list_reg, QWORD PTR [\exec_info_reg + EXEC_BYTECODE_INFO_SAVED_IREGS_OFFSET]
    test  \list_reg, \list_reg
    je    .L\@iend
.L\@icopy:
    mov   \tmp2, \list_reg
    and   \tmp2, 15
    shr   \list_reg, 4
    sub   \stack_reg, ECTYPE_REG_SIZE
    mov   \tmp1, QWORD PTR [\stack_reg]
    mov   QWORD PTR [ECTYPE_REG + ECTYPE_IREGS_OFFSET + ECTYPE_REG_SIZE * \tmp2], \tmp1
    test  \list_reg, \list_reg
    jne   .L\@icopy
.L\@iend:
    mov   \list_reg, QWORD PTR [\exec_info_reg + EXEC_BYTECODE_INFO_SAVED_FREGS_OFFSET]
    test  \list_reg, \list_reg
    je    .L\@fend
.L\@fcopy:
    mov   \tmp2, \list_reg
    and   \tmp2, 15
    shr   \list_reg, 4
    sub   \stack_reg, ECTYPE_REG_SIZE
    mov   \tmp1, QWORD PTR [\stack_reg]
    mov   QWORD PTR [ECTYPE_REG + ECTYPE_FREGS_OFFSET + ECTYPE_REG_SIZE * \tmp2], \tmp1
    test  \list_reg, \list_reg
    jne   .L\@fcopy
.L\@fend:
.endm

.balign 16
// Entered through `codeAddr` of an AOT handle the call site reached through a
// slot. The universal trampoline leaves the handle in rax and the address of
// the slot in r11, and the call's arguments are still in the ABI registers.
//
// The body address is already published in `c2call`, so all that is left is to
// put it where the call site reads it: the next call goes straight into the
// body, and neither the stub, nor the trampoline, nor the handle are touched.
engine_c2call_self_healing:
FUNC_START engine_c2call_self_healing
  mov   r10, [rax + FUNCTION_HANDLE_C2CALL_OFFSET]
  mov   [r11 + AOT_SLOT_TARGET_OFFSET], r10
  jmp   r10 // the body is entered as a plain C ABI callee
FUNC_END engine_c2call_self_healing

.balign 16
engine_universal_direct_call:
  lea   r10, [rip + engine_universal_direct_function_handles]
  mov   rax, [r10 + rax * 8] // put FuH on rax
  jmp   [rax + FUNCTION_HANDLE_C2CALL_OFFSET]


.balign 16
engine_trampolines_direct_start:
.macro repeat_trampoline_direct count
  .set i, 0
  .rept \count
      mov.d32 eax, i
      jmp.d32 engine_universal_direct_call
      .set i, i + 1
  .endr
.endm
  repeat_trampoline_direct TRAMPOLINE_COUNT


.balign 16
engine_universal_dyn_call:
  mov   r10, [rdi] // get TypeInfo
  // TODO: consider tail array
  mov   r10, [r10 + TYPEINFO_DATA_MT_OFFSET] // data mt array
  mov   rax, [r10 + rax * 0x8] // put FuH on rax
  jmp   [rax + FUNCTION_HANDLE_C2CALL_OFFSET]


.balign 16
engine_universal_dyn_sret_call:
  mov   r10, [rsi] // get TypeInfo from SRET call receiver (2nd argument)
  // TODO: consider tail array
  mov   r10, [r10 + TYPEINFO_DATA_MT_OFFSET] // data mt array
  mov   rax, [r10 + rax * 0x8] // put FuH on rax
  jmp   [rax + FUNCTION_HANDLE_C2CALL_OFFSET]


.balign 16
engine_trampolines_dyn_start:
.macro repeat_trampoline_dyn count
  .set i, 0
  .rept \count
      mov.d32 eax, i
      jmp.d32 engine_universal_dyn_call
      .set i, i + 1
  .endr
.endm
  repeat_trampoline_dyn TRAMPOLINE_COUNT
engine_trampolines_dyn_end:
engine_trampolines_dyn_sret_start: // should come right after engine_trampolines_dyn_end
.macro repeat_trampoline_dyn_sret count
  .set i, 0
  .rept \count
      mov.d32 eax, i
      jmp.d32 engine_universal_dyn_sret_call
      .set i, i + 1
  .endr
.endm
  repeat_trampoline_dyn_sret TRAMPOLINE_COUNT
engine_trampolines_dyn_sret_end:

// Keep this pool adjacent to the dynamic pools: I2I dispatch decodes the slot from the address.
// Native calls fail without trying to interpret an explicit argument as an instance receiver.
engine_trampolines_dyn_static_start:
.macro repeat_trampoline_dyn_static count
  .set i, 0
  .rept \count
      mov.d32 edi, i // pass the slot to the fatal handler
      jmp.d32 engine_unsupported_c2i_static_virtual_call
      .set i, i + 1
  .endr
.endm
  repeat_trampoline_dyn_static TRAMPOLINE_COUNT
engine_trampolines_dyn_static_end:

// expects: (TLS_REG: th, rax: fuh)
// System-V abi, except r15 can be changed after context-switches
.macro engine_c2_call ireg_count freg_count
  push  rbp
  mov   rbp, rsp

  push  r15 // rbp - 0x8 -- unused
  push  r14 // rbp - 0x10
  push  r13 // rbp - 0x18
  push  r12 // rbp - 0x20
  push  rbx // rbp - 0x28

  push  rax // rbp - 0x30 : FunctionHandle that will help to scan saved regs

  // Fast path: preparation fills `bytecode` for an interpreted method, so the
  // presence of it means the method is prepared and is bytecode after all.
  cmp   QWORD PTR [rax + FUNCTION_HANDLE_BYTECODE_OFFSET], 0
  jne   .Lc2_args_preparation\@

  // Slow path: this is the first call, and it has to prepare the method. The
  // arguments are the callee's, not the stub's, so they are saved around it.
  push_lst rdi, rsi, rdx, rcx, r8, r9
  sub   rsp, 0x40
  movsd qword PTR [rsp + 0x00], xmm0
  movsd qword PTR [rsp + 0x08], xmm1
  movsd qword PTR [rsp + 0x10], xmm2
  movsd qword PTR [rsp + 0x18], xmm3
  movsd qword PTR [rsp + 0x20], xmm4
  movsd qword PTR [rsp + 0x28], xmm5
  movsd qword PTR [rsp + 0x30], xmm6
  movsd qword PTR [rsp + 0x38], xmm7

  lea   rdi, [rbp - 0x30] // the handle may be replaced, so it is passed by address
  call  engine_prepare_fuh

  movsd xmm0, qword PTR [rsp + 0x00]
  movsd xmm1, qword PTR [rsp + 0x08]
  movsd xmm2, qword PTR [rsp + 0x10]
  movsd xmm3, qword PTR [rsp + 0x18]
  movsd xmm4, qword PTR [rsp + 0x20]
  movsd xmm5, qword PTR [rsp + 0x28]
  movsd xmm6, qword PTR [rsp + 0x30]
  movsd xmm7, qword PTR [rsp + 0x38]
  add   rsp, 0x40
  pop_lst r9, r8, rcx, rdx, rsi, rdi

  mov   rax, [rbp - 0x30] // whatever the slot holds now is the handle
  cmp   QWORD PTR [rax + FUNCTION_HANDLE_BYTECODE_OFFSET], 0
  jne   .Lc2_args_preparation\@

  // A machine-code method has no bytecode to interpret: preparation published
  // its body in `c2call`, and that is entered with the arguments in place.
  mov   r11, [rax + FUNCTION_HANDLE_C2CALL_OFFSET]
  pop   rbx // remove FunctionHandle
  pop   rbx
  pop   r12
  pop   r13
  pop   r14
  pop   rbp // do not restore r15
  pop   rbp
  jmp   r11

.Lc2_args_preparation\@:
  mov   ECTYPE_REG, QWORD PTR [rip + engine_carrier_specific_offset]
  mov   r12, [TLS_REG + ECTYPE_REG]
  mov   ECTYPE_REG, QWORD PTR [rip + engine_cjthread_specific_offset]
  lea   r12, [r12 + ECTYPE_REG] // address of slot in fiber data that contains ectype addr
  mov   ECTYPE_REG, [r12]       // ectype addr

  test  ECTYPE_REG, ECTYPE_REG
  jz    .Lc2i_prepare_ectype\@

.Lc2i_emit_args\@:
  c2i_emit_iregs_abi \ireg_count
  c2i_emit_fregs_abi \freg_count

  lea   rsi, [rbp + 0x10] // skip saved rbp and retaddr
  mov   [ECTYPE_REG + TAIL_REG_OFFS], rsi // save stack parameters of caller as tail reg
  mov   rdi, rax
  call perform_2i_call

  mov   rax,  [ECTYPE_REG + ECTYPE_IREGS_OFFSET + ECTYPE_REG_SIZE]
  movq  xmm0, [ECTYPE_REG + ECTYPE_FREGS_OFFSET]

  pop   rbx // remove FunctionHandle
  pop   rbx
  pop   r12
  pop   r13
  pop   r14
  pop   rbp // do not restore r15

  pop   rbp
  ret

.Lc2i_prepare_ectype\@:
  call c2i_prepare_ectype
  jmp   .Lc2i_emit_args\@
.endm

.balign 16
c2i_prepare_ectype:
FUNC_START c2i_prepare_ectype
  // param passing registers could store real parameters of called c2i method
  mov   ECTYPE_REG, rax // temporarily store fuh on ECTYPE_REG
  push  rbp
  mov   rbp, rsp
  push_lst rdi, rsi, rdx, rcx, r8, r9

  sub   rsp, 0x40
  movsd qword PTR [rsp + 0x00], xmm0
  movsd qword PTR [rsp + 0x08], xmm1
  movsd qword PTR [rsp + 0x10], xmm2
  movsd qword PTR [rsp + 0x18], xmm3
  movsd qword PTR [rsp + 0x20], xmm4
  movsd qword PTR [rsp + 0x28], xmm5
  movsd qword PTR [rsp + 0x30], xmm6
  movsd qword PTR [rsp + 0x38], xmm7

  mov   rdi, r12
  call  engine_fiber_data_init
  xchg  ECTYPE_REG, rax

  movsd xmm0, qword PTR [rsp + 0x00]
  movsd xmm1, qword PTR [rsp + 0x08]
  movsd xmm2, qword PTR [rsp + 0x10]
  movsd xmm3, qword PTR [rsp + 0x18]
  movsd xmm4, qword PTR [rsp + 0x20]
  movsd xmm5, qword PTR [rsp + 0x28]
  movsd xmm6, qword PTR [rsp + 0x30]
  movsd xmm7, qword PTR [rsp + 0x38]
  add   rsp, 0x40

  pop_lst r9, r8, rcx, rdx, rsi, rdi
  pop   rbp
  ret
FUNC_END c2i_prepare_ectype


.balign 16
// expects: (TLS_REG: th, rax: fuh)
// System-V abi, except r15 can be changed after context-switches
// label that is used to range-check all c2i call variations
engine_c2i_call_pc_start:
engine_all_regs_c2i_call:
FUNC_START engine_all_regs_c2i_call
  engine_c2_call IREG_ABI_AMOUNT, FREG_ABI_AMOUNT
FUNC_END engine_all_regs_c2i_call

.balign 16
// variation of c2i call that only passes iregs
engine_iregs_only_c2i_call:
FUNC_START engine_iregs_only_c2i_call
  engine_c2_call IREG_ABI_AMOUNT, 0
FUNC_END engine_iregs_only_c2i_call

// label that is used to range-check all c2i call variations
engine_c2i_call_pc_end:
  ud2

.balign 16
// expects: (ECTYPE_REG: ectype, TLS_REG: th, rdi: fuh)
// preserved: TLS_REG, ECTYPE_REG, rbp
engine_interpreted_start:
perform_2i_call:
FUNC_START perform_2i_call
// The final layout of the frame is following:
// +------------------------------------+
// | Return Address                     |
// +------------------------------------+
// | Saved Frame Pointer (Old FP)       |
// +------------------------------------+ <-- FP
// | FuH (rdi)                          |
// +------------------------------------+
// | ECTYPE_REG                         |
// +------------------------------------+
// | EXTRA_REG                          |
// +------------------------------------+
// | CHECK_SUM                          |
// +------------------------------------+>\
// | Reader                             |  \
// +------------------------------------+  |-- LOCAL_SLOTS_OFFSET - CHECK_SUM_OFFSET
// | Alignment  (0 or 8)                |  /
// +------------------------------------+>/ <- SP for stack overflow check
// | Dynamic Locals (locals_size)       |
// +------------------------------------+ <-- SP
  push  rbp
  mov   rbp, rsp
  push  rdi          // rbp - 0x8 : FunctionHandle for frame scanning
  push  ECTYPE_REG   // rbp - 0x10
  push  EXTRA_REG    // rbp - 0x18
  push  rdi          // rbp - 0x20 : check sum

  // reserve slots and align stack
  sub   rsp, LOCAL_SLOTS_OFFSET - CHECK_SUM_OFFSET

  // FIXME: perform stack check here!

  // We need to support fibers with movable stacks,
  // but to do it safely we need to adjust pointers to stack.
  // It is impossible to do correctly in C/C++ frames.
  // So, we will rely on "tail calls" from C++ interpreter loop
  // to managed compiled code.
  //
  // The problem is that we can't rely on tail call optimization
  // and can't force such behaviour reliably (early 2026).
  // Instead, we will return Thunk { function, arg } from C++ code to decide
  // how to continue execution further.
  mov   rax, [rdi + FUNCTION_HANDLE_BYTECODE_OFFSET]
  test  rax, rax
  jnz   .Lhave_bytecode

  // the handle may be substituted for an error one, so it is read back from
  // the slot rather than taken from the return value.
  lea   rdi, [rbp - FUH_SLOT_OFFSET]
  call  engine_prepare_fuh

  mov   rax, [rbp - FUH_SLOT_OFFSET]
  mov   rax, [rax + FUNCTION_HANDLE_BYTECODE_OFFSET]

.Lhave_bytecode:

  mov   rsi, [rax + EXEC_BYTECODE_INFO_BYTECODE_OFFSET]

  // construct reader
#ifndef NDEBUG
  mov   r8, [rax + EXEC_BYTECODE_INFO_BYTECODE_SIZE_OFFSET]
  add   r8, rsi
  mov   [rbp - READER_SLOT_OFFSET + 0x10], r8 // end
  mov   [rbp - READER_SLOT_OFFSET + 0x8], rsi // start
#endif
  mov   [rbp - READER_SLOT_OFFSET], rsi // cursor

#ifndef NDEBUG
  inc   dword ptr [ECTYPE_REG + ECTYPE_FUNC_COUNTER_OFFSET]
  mov   rdi, [rbp - FUH_SLOT_OFFSET]
  mov   rsi, ECTYPE_REG
  call  engine_log_int_start
#endif

.Lcontinue_after_stack_expand: // just repeat stack overflow check again after stack expansion
  mov   rax, [rbp - FUH_SLOT_OFFSET] // load Function Handle
  mov   rax, [rax + FUNCTION_HANDLE_BYTECODE_OFFSET]

  // current rsp is 16-byte aligned
  mov   r8d, [rax + EXEC_BYTECODE_INFO_FRAME_SIZE_OFFSET]
  mov   rcx, [TLS_REG + TLS_STACK_BORDER_OFFSET]
  add   rcx, ADDITIONAL_STACK_SPACE
  sub   rsp, r8
  cmp   rsp, rcx
  jbe   .Lstack_overflow

  lea   rdx, [rsp + r8] // used in PUSH_REGS

// FIXME: remove it
// We are zeroing a whole frame to simplify gc handling,
// but it should be handled by compiler properly.
  mov   rsi, rdx
  mov   rdi, rsp
  xor   ecx, ecx
.Lframe_zero_loop:
  cmp   rdi, rsi
  je    .Lframe_zero_loop_end
  mov   [rdi], rcx
  add   rdi, 8
  jmp   .Lframe_zero_loop
.Lframe_zero_loop_end:

  PUSH_REGS rcx, rdx, rax, rsi

.Lrestart_interpretation:
  mov   rdi, ECTYPE_REG
  lea   rsi, [rbp - LOCAL_SLOTS_OFFSET]
  mov   rdx, TLS_REG
  lea   rcx, [rbp - READER_SLOT_OFFSET]
  mov   r8, rsp

  call  engine_interpretation_loop

  // Thunk is returned on rax: op (low byte), rdx: arg.
  // If usual return is needed, interpretation_loop returns op == None (0).
  movzx r10d, al
  mov   rdi, rdx
.Linterpreter_call:
  lea    r11, [rip + .Lthunk_ops_table]
  movsxd r10, DWORD PTR [r11 + r10*4]
  lea    r10, [r11 + r10]
  jmp    r10

.Lthunk_op_None:
.Lend_interpretation:

#ifndef NDEBUG
  mov   rdi, [rbp - FUH_SLOT_OFFSET]
  mov   rsi, ECTYPE_REG
  call  engine_log_int_end
#endif

  mov   rax, [rbp - FUH_SLOT_OFFSET]
  mov   rax, [rax + FUNCTION_HANDLE_BYTECODE_OFFSET]

  mov   edx, [rax + EXEC_BYTECODE_INFO_FRAME_SIZE_OFFSET]
  mov   r8d, edx
  add   rdx, rsp // add frame size to locate saved registers

  mov   rsi, QWORD PTR [rax + EXEC_BYTECODE_INFO_SAVED_IREGS_OFFSET]
  xor   rsi, rdx
  xor   rsi, r8

  POP_REGS rcx, rdx, rax, rsi, rdi

  mov   EXTRA_REG, [rbp - EXTRA_SAVED_REG_OFFSET]
  mov   ECTYPE_REG, [rbp - ECTYPE_REG_SAVED_SLOT_OFFSET]

  mov   rsp, rbp
  pop   rbp
  ret

.macro save_all_iregs scratch_reg
  .set _offset, 0
  .rept ECTYPE_IREGS_COUNT
    mov    \scratch_reg, [ECTYPE_REG + ECTYPE_IREGS_OFFSET + _offset]
    mov    [rsp + _offset], \scratch_reg
    .set   _offset, _offset + ECTYPE_REG_SIZE
  .endr
.endm

.macro restore_all_iregs scratch_reg
  .set _offset, 0
  .rept ECTYPE_IREGS_COUNT
    mov    \scratch_reg, [rsp + _offset]
    mov    [ECTYPE_REG + ECTYPE_IREGS_OFFSET + _offset], \scratch_reg
    .set   _offset, _offset + ECTYPE_REG_SIZE
  .endr
.endm

.Lstack_overflow:
  lea   rsp, [rsp + r8 - STACK_OVERFLOW_REGDUMP_SIZE]
  // rsp is 16-byte aligned now

  mov   [ECTYPE_REG + ECTYPE_IREGS_OFFSET + ECTYPE_REG_SIZE * ECTYPE_IACC_NUM], rsp

  save_all_iregs rdi

  // pass "adjusted size" on rax
  // TODO: investigate why it is needed
  mov   rax, 0x20
  call  [rip + engine_stack_grow_stub]
engine_after_stack_grow:
  restore_all_iregs rdi

  add   rsp, STACK_OVERFLOW_REGDUMP_SIZE
  jmp   .Lcontinue_after_stack_expand

// expects: (ECTYPE_REG: ectype, TLS_REG: th, rdi: target)
// preserved: ECTYPE_REG, rbp
// TLS_REG can be changed after context-switch
.macro i2c_call iregs_count fregs_count
  mov r10, rdi

  i2c_emit_iregs_abi \iregs_count
  i2c_emit_fregs_abi \fregs_count

  call r10

  mov  [ECTYPE_REG + ECTYPE_IREGS_OFFSET + ECTYPE_REG_SIZE], rax
  movq [ECTYPE_REG + ECTYPE_FREGS_OFFSET], xmm0

  jmp .Lrestart_interpretation
.endm

.balign 16
// expects: (ECTYPE_REG: ectype, TLS_REG: th, rdi: target)
// preserved: ECTYPE_REG, rbp
// TLS_REG can be changed after context-switch
.Lthunk_op_I2CCall:
  // jumped from .Linterpreter_call without return address to return
  i2c_call IREG_ABI_AMOUNT, FREG_ABI_AMOUNT

.balign 16
// expects: (ECTYPE_REG: ectype, TLS_REG: th, rdi: target)
// preserved: ECTYPE_REG, rbp
// TLS_REG can be changed after context-switch
// Calls the runtime I2N stub which wraps the native call into a GC-safe region.
// TODO: support structs pass-by-value
.Lthunk_op_I2NCall:
.Lengine_i2n_call:
  // jumped from .Linterpreter_call without return address to return
  mov   rax, rdi
  shr   rax, I2N_VEC_COUNT_SHIFT
  and   eax, 0xf                       // varargs vector register count
  mov   rdx, rdi
  shr   rdx, I2N_STACK_ARGS_SIZE_SHIFT // stack arguments count
  mov   rcx, rdi
  shl   rcx, 64 - I2N_VEC_COUNT_SHIFT
  shr   rcx, 64 - I2N_VEC_COUNT_SHIFT  // target C function
  mov   rdi, ECTYPE_REG                // ectype
  mov   rsi, rsp                       // stack arguments pointer
  lea   r8, [rip + engine_c_abi_adapter]
  mov   r9, TLS_REG
  call  [rip + engine_i2n_stub] // the I2N stub calls engine_c_abi_adapter
  jmp   .Lrestart_interpretation

.balign 16
// expects: (ECTYPE_REG: ectype, TLS_REG: th, rdi: fuh)
// preserved: ECTYPE_REG, rbp
// TLS_REG can be changed after context-switch
.Lthunk_op_I2ICall:
  // stack parameters are starting right at the top of the interpreted frame
  mov   [ECTYPE_REG + TAIL_REG_OFFS], rsp

  call  perform_2i_call
  jmp   .Lrestart_interpretation

.macro restore_tls // spoils volatile registers!
  call  [rip + engine_tls_function]
  mov   TLS_REG, rax
.endm

.balign 16
// expects: (ECTYPE_REG: ectype, TLS_REG: th, rdi: mask)
// preserved: ECTYPE_REG, rbp
.Lthunk_op_LoadGeneric:
  // mask is expected in form of:
  // [0..4) - dst reg
  // [4..8) - base reg
  // [8..12) - field reg
  // [12..64) - typeInfo

  mov   EXTRA_REG, rdi
  // allocate box
  shr   rdi, 12
  call  [rip + engine_newobject_function]
  mov   rdi, rax // put box as dst param of read generic

  // save box to dst reg
  mov   eax, EXTRA_REGd
  and   eax, 0xf
  mov   [ECTYPE_REG + ECTYPE_IREGS_OFFSET + 0x8 * rax], rdi

  // obj (base) param
  mov   esi, EXTRA_REGd
  shr   esi, 4
  and   esi, 0xf
  mov   rsi, [ECTYPE_REG + ECTYPE_IREGS_OFFSET + 0x8 * rsi]

  // field param
  mov   edx, EXTRA_REGd
  shr   edx, 8
  and   edx, 0xf
  mov   rdx, [ECTYPE_REG + ECTYPE_IREGS_OFFSET + 0x8 * rdx]

  // size param
  mov   rcx, [rdi] // get header
  mov   ecx, [rcx + TYPEINFO_INSTANCESIZE_OFFSET]
  // perform generic read
  call  [rip + engine_read_generic]
  jmp   .Lrestart_interpretation

.balign 16
// expects: (ECTYPE_REG: ectype, TLS_REG: th, rdi: typeInfo)
// preserved: ECTYPE_REG, rbp
// TLS_REG can be changed after context-switch
.Lthunk_op_NewObject:
  // jumped from .Linterpreter_call without return address to return
  call  [rip + engine_newobject_function]
  mov   [ECTYPE_REG + ECTYPE_IREGS_OFFSET + ECTYPE_REG_SIZE], rax
  restore_tls
  jmp   .Lrestart_interpretation

.balign 16
// expects: (ECTYPE_REG: ectype, TLS_REG: th, rdi: typeInfo)
// preserved: ECTYPE_REG, rbp
// TLS_REG can be changed after context-switch
.Lthunk_op_NewObjectPinned:
  // jumped from .Linterpreter_call without return address to return
  xor   esi, esi
  call  [rip + engine_newobject_pinned_function]
  mov   [ECTYPE_REG + ECTYPE_IREGS_OFFSET + ECTYPE_REG_SIZE], rax
  restore_tls
  jmp   .Lrestart_interpretation

.balign 16
// expects: (ECTYPE_REG: ectype, TLS_REG: th, rdi: typeInfo)
// preserved: ECTYPE_REG, rbp
// TLS_REG can be changed after context-switch
.Lthunk_op_NewObjectAcc:
  // jumped from .Linterpreter_call without return address to return
  call  [rip + engine_newobject_function]
  mov   [ECTYPE_REG + ECTYPE_IREGS_OFFSET + ECTYPE_REG_SIZE * ECTYPE_IACC_NUM], rax // move to acc register
  restore_tls
  jmp   .Lrestart_interpretation

.balign 16
// expects: (ECTYPE_REG: ectype, TLS_REG: th, rdi: typeInfo)
// preserved: ECTYPE_REG, rbp
// TLS_REG can be changed after context-switch
.Lthunk_op_NewArray:
  // jumped from .Linterpreter_call without return address to return
  mov   rsi, [ECTYPE_REG + ECTYPE_IREGS_OFFSET + 0x10]
  call  [rip + engine_newarray_function]
  mov   [ECTYPE_REG + ECTYPE_IREGS_OFFSET + ECTYPE_REG_SIZE], rax
  restore_tls
  jmp   .Lrestart_interpretation

.balign 16
// expects: (ECTYPE_REG: ectype, rdi: safe_point_f)
.Lthunk_op_GcPoint:
  call rdi
  restore_tls
  jmp  .Lrestart_interpretation

.balign 16
// expects: (ECTYPE_REG: ectype, TLS_REG: th, rdi: typeInfo)
// preserved: ECTYPE_REG, rbp
.Lthunk_op_Spawn:
  mov   rsi, [ECTYPE_REG + ECTYPE_IACC_OFFSET]
  mov   rcx, rdi
  lea   rdi, [rip + engine_fake_execute_closure]
  xor   edx, edx
  call  [rip + engine_newthread_nret_function]
  jmp  .Lrestart_interpretation

// expects: (ECTYPE_REG: ectype, TLS_REG: th)
// preserved: ECTYPE_REG, rbp
.Lthunk_op_SpawnFuture:
  mov   rdi, [ECTYPE_REG + ECTYPE_IACC_OFFSET]
  call  engine_spawn_future
  test  rdx, rdx
  jnz   .Lspawn_future_success
  mov   edi, IMPLICIT_EXCEPTION_SPAWN
  jmp   .Lengine_throw_implicit_exception
.Lspawn_future_success:
  // Thread.setRuntimeCJThreadHandle arguments:
  // rdi: sret pointer for Unit; no return storage is needed.
  // rsi: this (Thread object returned by engine_spawn_future in rax).
  // rdx: handle (CJThreadHandle already returned by engine_spawn_future in rdx).
  // rcx: outerTI (unused by this method, so pass null).
  mov   rsi, rax
  mov   rdi, rsp
  xor   ecx, ecx
  call  [rip + engine_set_runtime_cjthread_handle_function]
  jmp  .Lrestart_interpretation

// expects: (ECTYPE_REG: ectype, TLS_REG: th, rdi: exception type)
// preserved: ECTYPE_REG, rbp
// TLS_REG can be changed after context-switch
.balign 16
.Lthunk_op_ThrowImplicit:
.Lengine_throw_implicit_exception:
  // The C2I entry copies all integer argument registers. Keep the exception
  // kind in edi and pass the existing CBC values for IR2 through IR6.
  _i2c_emit_iregs_abi (IREG_ABI_AMOUNT - 1), (2 * ECTYPE_REG_SIZE), rsi, rdx, rcx, r8, r9
  // jumped from .Linterpreter_call without return address to return
  call  [rip + engine_implicit_exception_thrower]
  ud2 // should not return, as exception is thrown inside call

// TREAT SYMBOLS ABOVE AS PART OF perform_2i_call
FUNC_END perform_2i_call
engine_interpreted_end:

// Thunk dispatch table. Entry order must match the C++ ThunkOp enum in int_thunk.h.
#define THUNK_OP_ENTRY(name) .long .Lthunk_op_##name - .Lthunk_ops_table
.Lthunk_ops_table:
  THUNK_OP_ENTRY(None)
  THUNK_OP_ENTRY(I2ICall)
  THUNK_OP_ENTRY(I2CCall)
  THUNK_OP_ENTRY(NewObject)
  THUNK_OP_ENTRY(NewObjectPinned)
  THUNK_OP_ENTRY(NewObjectAcc)
  THUNK_OP_ENTRY(NewArray)
  THUNK_OP_ENTRY(LoadGeneric)
  THUNK_OP_ENTRY(GcPoint)
  THUNK_OP_ENTRY(Spawn)
  THUNK_OP_ENTRY(SpawnFuture)
  THUNK_OP_ENTRY(HandleException)
  THUNK_OP_ENTRY(ThrowImplicit)
  THUNK_OP_ENTRY(I2NCall)
#undef THUNK_OP_ENTRY
.Lthunk_ops_table_end:
.if ((.Lthunk_ops_table_end - .Lthunk_ops_table) / 4) != THUNK_OP_COUNT
  .error "thunk ops table size mismatch"
.endif

// fake execute closure function
.balign 16
engine_fake_execute_closure:
  // (rdi: sret, rsi: ()T, rdx: TypeInfo[Future[T]]
  mov   rcx, [rsi + 0x10] // get $i (instantiated) version of closure function
  mov   rdi, rsi
  jmp   rcx

// expects: (ECTYPE_REG: ectype)
// When exception is thrown from CJNative code to interpreter, execution of
// interpreter exception handling starts here
// TODO obtain exception using PostThrowException from RT interface
.balign 16
engine_exception_start:
common_landing_pad:
  call engine_get_and_clear_pending_exception
  mov rdi, rax
  jmp .Lengine_handle_exception

engine_soe_landing_pad:
  call engine_get_and_clear_pending_exception
  mov EXTRA_REG, rax
  restore_all_iregs rdi

  add   rsp, STACK_OVERFLOW_REGDUMP_SIZE
  jmp   .Lhandle_c2i_or_rethrow

// expects: (ECTYPE_REG: ectype, rdi: exception reference)
// Returns to interpretation loop with exception reference on ACC_REG
// or throws exception reference using CJNative runtime interface if there is no any exception handler in consecutive interpreter frames.
// Precondition: top frame is interpreter frame.
.balign 16
.Lthunk_op_HandleException:
.Lengine_handle_exception:
  mov   EXTRA_REG, rdi

  mov   rdi, QWORD PTR [rbp - FUH_SLOT_OFFSET]
  lea   rsi, QWORD PTR [rbp - READER_SLOT_OFFSET] // reader
  call  engine_get_exception_handler

  lea   rcx, [rip + .Lexception_handlers]
  mov   eax, [rcx + 4 * rax] // offset would be zero extended
  lea   rcx, [rcx + rax]
  jmp   rcx

.Lexception_handlers:
  .long .Lunwind_top_frame - .Lexception_handlers // EXC_HANDLER_NOT_FOUND
  .long .Lcatch_exception  - .Lexception_handlers // EXC_HANDLER_FOUND

.Lcatch_exception:
  // Handler is found, set exception object to ACC_REG and continue interpretation
  mov   QWORD PTR [ECTYPE_REG + ECTYPE_IACC_OFFSET], EXTRA_REG
  jmp   .Lrestart_interpretation

.Lunwind_top_frame:
  // Restore spilled non-volatile regs before clearing the frame
  mov   rax, QWORD PTR [rbp - FUH_SLOT_OFFSET]
  mov   rax, [rax + FUNCTION_HANDLE_BYTECODE_OFFSET]
  mov   edx, [rax + EXEC_BYTECODE_INFO_FRAME_SIZE_OFFSET]
  add   rdx, rsp // start of saved regs area

  POP_REGS rcx, rdx, rax, rsi, rdi

.Lhandle_c2i_or_rethrow:
  mov   rdi, EXTRA_REG // rdi := exception

  mov   EXTRA_REG,    [rbp - EXTRA_SAVED_REG_OFFSET]
  mov   ECTYPE_REG,   [rbp - ECTYPE_REG_SAVED_SLOT_OFFSET]

  // Clear top frame
  mov rsp, rbp
  pop rbp
  pop rsi // ret addr

.Lcheck_n2i_exception_boundary:
  lea   rax, [rip + engine_n2i_call_pc_start]
  cmp   rsi, rax
  jb    .Lcheck_c2i_exception_boundary
  lea   rax, [rip + engine_n2i_call_pc_end]
  cmp   rsi, rax
  jb    .Lhandle_n2i_exception

.Lcheck_c2i_exception_boundary:
  // Check if next method is C2I adapter
  lea   rax, [rip + engine_c2i_call_pc_start]
  cmp   rsi, rax
  jb    .Lengine_handle_exception
  lea   rax, [rip + engine_c2i_call_pc_end]
  cmp   rsi, rax
  jae   .Lengine_handle_exception

  // Unwind C2I frame and when there are no interpreter frames
  // throw exception using CJNative runtime (as it usually done in AOT code)
.Llast_interpreter_frame_unwinding:
  // Restore C2I saved regs
  pop   rbx // pop saved fuh
  pop   rbx
  pop   r12
  pop   r13
  pop   r14
  pop   rbp // pop TLD
  pop   rbp

  // Now stack has the following layout:
  //
  // |                     |
  // |         ...         |
  // | AOT func frame data |
  // |---------------------|
  // |   AOT func ret ip   |
  // |---------------------|
  //
  // So jumping to engine_throw_out_of_interpreter can be seen as call from AOT function.

  jmp   [rip + engine_throw_out_of_interpreter]
  ud2

.balign 16
// Called by the I2N stub with helper data in argument registers:
// (rdi: ectype, rsi: stack arguments pointer, rdx: stack arguments area size, rcx: target).
// Fills C argument registers from ectype, pushes stack arguments and calls the target.
// Preserved: callee-saved registers (ECTYPE_REG among them).
engine_exception_end:
engine_c_abi_adapter_start:
engine_c_abi_adapter:
  // TODO: fix I2NStub in runtime and do not construct frame here
  push  rbp
  mov   rbp, rsp

  push  ECTYPE_REG
  mov   ECTYPE_REG, rdi
  mov   r10, rcx        // target C function
  mov   r11, rsi        // stack arguments pointer

  test  dl, 8
  jnz   .Lcheck_if_there_are_stackargs
  push  rax // align stack
.Lcheck_if_there_are_stackargs:
  test  rdx, rdx
  jz    .Lprepare_regs
.Lprepare_stackargs:
  push  QWORD PTR [r11 + rdx - 8]
  sub   rdx, 8
  jnz   .Lprepare_stackargs
.Lprepare_regs:
  i2c_emit_iregs_abi IREG_PARAM_PASSING_AMOUNT
  i2c_emit_fregs_abi FREG_ABI_AMOUNT

  call  r10            // call target

  mov  [ECTYPE_REG + ECTYPE_IREGS_OFFSET + ECTYPE_REG_SIZE], rax
  mov  [ECTYPE_REG + ECTYPE_IREGS_OFFSET + ECTYPE_REG_SIZE * 2], rdx
  movq [ECTYPE_REG + ECTYPE_FREGS_OFFSET], xmm0
  movq [ECTYPE_REG + ECTYPE_FREGS_OFFSET + ECTYPE_REG_SIZE], xmm1

  lea   rsp, [rbp - 8] // clear stack args
  pop   ECTYPE_REG

  pop   rbp
  ret
engine_c_abi_adapter_end:
