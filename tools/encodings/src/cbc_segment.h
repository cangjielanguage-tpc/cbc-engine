#ifndef CBC_SEGMENT_H
#define CBC_SEGMENT_H

#include "cbc_instructions.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct CbcSegmentStorage CbcSegmentStorage;

typedef struct {
    CbcSegmentStorage* storage;
} CbcSegment;

void cbc_segment_init(CbcSegment* segment, CbcEncoder* encoder);
void cbc_segment_clear(CbcSegment* segment);
uint32_t cbc_segment_instruction_count(CbcSegment const* segment);
Entity cbc_segment_finish(CbcSegment const* segment);

void cbc_emit_mov(CbcSegment* segment, CbcWidth integer_width, uint32_t ireg1, uint32_t ireg2);
void cbc_emit_fmov(CbcSegment* segment, CbcWidth float_width, uint32_t freg1, uint32_t freg2);
void cbc_emit_i2f(CbcSegment* segment, CbcWidth float_width, uint32_t freg1, uint32_t ireg2);
void cbc_emit_f2i(CbcSegment* segment, CbcWidth float_width, uint32_t ireg1, uint32_t freg2);
void cbc_emit_movi(CbcSegment* segment, CbcWidth integer_width, uint32_t ireg1, int64_t value2);
void cbc_emit_fmovi(CbcSegment* segment, CbcWidth float_width, uint32_t freg1, double value2);
void cbc_emit_fbin(CbcSegment* segment, CbcFbinOp fbin_op, CbcWidth float_width, uint32_t freg2, uint32_t freg3,
                   uint32_t freg4);
void cbc_emit_funary(CbcSegment* segment, CbcFunaryOp funary_op, CbcWidth float_width, uint32_t freg2, uint32_t freg3);
void cbc_emit_fpowi(CbcSegment* segment, CbcWidth float_width, uint32_t freg1, uint32_t freg2, uint32_t ireg3);
void cbc_emit_common(CbcSegment* segment, CbcCommonOp common_op, CbcWidth integer_width, uint32_t ireg2, uint32_t ireg3,
                     uint32_t ireg4);
void cbc_emit_commoni(CbcSegment* segment, CbcCommonOp common_op, CbcWidth integer_width, uint32_t ireg2,
                      uint32_t ireg3, int64_t value4);
void cbc_emit_checked(CbcSegment* segment, CbcCheckedOp checked_op, CbcWidth arithmetic_width, uint32_t ireg2,
                      uint32_t ireg3, uint32_t ireg4);
void cbc_emit_checkedi(CbcSegment* segment, CbcCheckedOp checked_op, CbcWidth arithmetic_width, uint32_t ireg2,
                       uint32_t ireg3, int64_t value4);
void cbc_emit_saturating(CbcSegment* segment, CbcSaturatingOp saturating_op, CbcWidth arithmetic_width, uint32_t ireg2,
                         uint32_t ireg3, uint32_t ireg4);
void cbc_emit_saturatingi(CbcSegment* segment, CbcSaturatingOp saturating_op, CbcWidth arithmetic_width, uint32_t ireg2,
                          uint32_t ireg3, int64_t value4);
void cbc_emit_cast_ireg_ireg(CbcSegment* segment, CbcCastType cast_from, CbcCastType cast_to, uint32_t ireg2,
                             uint32_t ireg3);
void cbc_emit_cast_freg_ireg(CbcSegment* segment, CbcCastType cast_from, CbcCastType cast_to, uint32_t freg2,
                             uint32_t ireg3);
void cbc_emit_cast_ireg_freg(CbcSegment* segment, CbcCastType cast_from, CbcCastType cast_to, uint32_t ireg2,
                             uint32_t freg3);
void cbc_emit_cast_freg_freg(CbcSegment* segment, CbcCastType cast_from, CbcCastType cast_to, uint32_t freg2,
                             uint32_t freg3);
void cbc_emit_checked_cast_ireg_ireg(CbcSegment* segment, CbcCastType cast_from, CbcCastType cast_to, uint32_t ireg2,
                                     uint32_t ireg3);
void cbc_emit_checked_cast_ireg_freg(CbcSegment* segment, CbcCastType cast_from, CbcCastType cast_to, uint32_t ireg2,
                                     uint32_t freg3);
void cbc_emit_bcc32_ireg(CbcSegment* segment, CbcBranchOp branch_op, uint32_t ireg1, uint32_t ireg2,
                         char const* target3);
void cbc_emit_bcc32_freg(CbcSegment* segment, CbcBranchOp branch_op, uint32_t freg1, uint32_t freg2,
                         char const* target3);
void cbc_emit_scc32_ireg(CbcSegment* segment, CbcBranchOp branch_op, uint32_t ireg1, uint32_t ireg2, uint32_t ireg3);
void cbc_emit_scc32_freg(CbcSegment* segment, CbcBranchOp branch_op, uint32_t ireg1, uint32_t freg2, uint32_t freg3);
void cbc_emit_bcc32i(CbcSegment* segment, CbcBranchOp branch_op, uint32_t ireg1, int64_t value2, char const* target3);
void cbc_emit_scc32i(CbcSegment* segment, CbcBranchOp branch_op, uint32_t ireg1, uint32_t ireg2, int64_t value3);
void cbc_emit_bcc64_ireg(CbcSegment* segment, CbcBranchOp branch_op, uint32_t ireg1, uint32_t ireg2,
                         char const* target3);
void cbc_emit_bcc64_freg(CbcSegment* segment, CbcBranchOp branch_op, uint32_t freg1, uint32_t freg2,
                         char const* target3);
void cbc_emit_scc64_ireg(CbcSegment* segment, CbcBranchOp branch_op, uint32_t ireg1, uint32_t ireg2, uint32_t ireg3);
void cbc_emit_scc64_freg(CbcSegment* segment, CbcBranchOp branch_op, uint32_t ireg1, uint32_t freg2, uint32_t freg3);
void cbc_emit_bcc64i(CbcSegment* segment, CbcBranchOp branch_op, uint32_t ireg1, int64_t value2, char const* target3);
void cbc_emit_scc64i(CbcSegment* segment, CbcBranchOp branch_op, uint32_t ireg1, uint32_t ireg2, int64_t value3);
void cbc_emit_bcc16(CbcSegment* segment, CbcBranchOp branch_op, uint32_t freg1, uint32_t freg2, char const* target3);
void cbc_emit_scc16(CbcSegment* segment, CbcBranchOp branch_op, uint32_t ireg1, uint32_t freg2, uint32_t freg3);
void cbc_emit_load_array_ireg(CbcSegment* segment, CbcLoadAccessKind load_access_kind, uint32_t ireg1, uint32_t ireg2,
                              uint32_t ireg3);
void cbc_emit_load_array_freg(CbcSegment* segment, CbcLoadAccessKind load_access_kind, uint32_t freg1, uint32_t ireg2,
                              uint32_t ireg3);
void cbc_emit_load_raw_memory_ireg(CbcSegment* segment, CbcLoadAccessKind load_access_kind, uint32_t ireg1,
                                   uint32_t ireg2, int64_t value3);
void cbc_emit_load_raw_memory_freg(CbcSegment* segment, CbcLoadAccessKind load_access_kind, uint32_t freg1,
                                   uint32_t ireg2, int64_t value3);
void cbc_emit_load_tail_param_ireg(CbcSegment* segment, CbcLoadAccessKind load_access_kind, uint32_t ireg1,
                                   uint32_t ireg2, int64_t value3);
void cbc_emit_load_tail_param_freg(CbcSegment* segment, CbcLoadAccessKind load_access_kind, uint32_t freg1,
                                   uint32_t ireg2, int64_t value3);
void cbc_emit_load_untyped_ireg(CbcSegment* segment, CbcLoadAccessKind load_access_kind, uint32_t ireg1,
                                uint32_t slot2);
void cbc_emit_load_untyped_freg(CbcSegment* segment, CbcLoadAccessKind load_access_kind, uint32_t freg1,
                                uint32_t slot2);
void cbc_emit_store_array_ireg(CbcSegment* segment, CbcStoreAccessKind store_access_kind, uint32_t ireg1,
                               uint32_t ireg2, uint32_t ireg3);
void cbc_emit_store_array_freg(CbcSegment* segment, CbcStoreAccessKind store_access_kind, uint32_t freg1,
                               uint32_t ireg2, uint32_t ireg3);
void cbc_emit_store_raw_memory_ireg(CbcSegment* segment, CbcStoreAccessKind store_access_kind, uint32_t ireg1,
                                    uint32_t ireg2, int64_t value3);
void cbc_emit_store_raw_memory_freg(CbcSegment* segment, CbcStoreAccessKind store_access_kind, uint32_t freg1,
                                    uint32_t ireg2, int64_t value3);
void cbc_emit_store_untyped_ireg(CbcSegment* segment, CbcStoreAccessKind store_access_kind, uint32_t ireg1,
                                 uint32_t slot2);
void cbc_emit_store_untyped_freg(CbcSegment* segment, CbcStoreAccessKind store_access_kind, uint32_t freg1,
                                 uint32_t slot2);
void cbc_emit_return_ireg(CbcSegment* segment, CbcReturnOp return_op, uint32_t ireg1);
void cbc_emit_return_freg(CbcSegment* segment, CbcReturnOp return_op, uint32_t freg1);
void cbc_emit_nop(CbcSegment* segment);
void cbc_emit_mov_ref(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1);
void cbc_emit_mov_bp_local(CbcSegment* segment, uint32_t ireg0);
void cbc_emit_mov_bp(CbcSegment* segment, uint32_t ireg0);
void cbc_emit_bind(CbcSegment* segment, char const* name);
void cbc_emit_jump(CbcSegment* segment, char const* target0);
void cbc_emit_null_check(CbcSegment* segment, uint32_t ireg0);
void cbc_emit_divisor_check(CbcSegment* segment, uint32_t ireg0);
void cbc_emit_catch(CbcSegment* segment, uint32_t ireg0);
void cbc_emit_throw(CbcSegment* segment, uint32_t ireg0);
void cbc_emit_spawn(CbcSegment* segment, uint32_t ireg0, Entity signature1);
void cbc_emit_spawn_future(CbcSegment* segment, uint32_t ireg0, Entity signature1);
void cbc_emit_new_obj(CbcSegment* segment, Entity signature0);
void cbc_emit_new_obj_generic(CbcSegment* segment, uint32_t ireg0, Entity signature1);
void cbc_emit_new_closure(CbcSegment* segment, uint32_t ireg0, Entity signature1);
void cbc_emit_new_closure_generic(CbcSegment* segment, uint32_t ireg0, Entity signature1);
void cbc_emit_load_type_info_sig(CbcSegment* segment, uint32_t ireg0, Entity signature1);
void cbc_emit_load_type_info_generic(CbcSegment* segment, uint32_t ireg0, Entity signature1);
void cbc_emit_type_arg(CbcSegment* segment, uint32_t ireg0, int64_t value1, uint32_t ireg2);
void cbc_emit_box_ireg(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, Entity signature2);
void cbc_emit_box_freg(CbcSegment* segment, uint32_t freg0, uint32_t ireg1, Entity signature2);
void cbc_emit_box_rec(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, Entity signature2);
void cbc_emit_box_typed(CbcSegment* segment, uint32_t slot0, uint32_t ireg1);
void cbc_emit_box_generic(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2);
void cbc_emit_box_typed_generic(CbcSegment* segment, uint32_t slot0, uint32_t ireg1, uint32_t ireg2);
void cbc_emit_unbox_ireg(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, Entity signature2);
void cbc_emit_unbox_freg(CbcSegment* segment, uint32_t freg0, uint32_t ireg1, Entity signature2);
void cbc_emit_unbox_rec(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, Entity signature2);
void cbc_emit_unbox_typed(CbcSegment* segment, uint32_t slot0, uint32_t ireg1);
void cbc_emit_offset(CbcSegment* segment, uint32_t ireg0, Entity field1, uint32_t ireg2);
void cbc_emit_add_offset(CbcSegment* segment, uint32_t ireg0, Entity field1, uint32_t ireg2);
void cbc_emit_tag_generic(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, Entity signature3);
void cbc_emit_payload_generic(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, Entity type_infos2,
                              Entity signature3);
void cbc_emit_new_none_generic(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, Entity signature3);
void cbc_emit_new_some_generic(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, Entity type_infos2,
                               Entity signature3);
void cbc_emit_assign_generic(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2);
void cbc_emit_instance_of_generic(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2);
void cbc_emit_call_direct(CbcSegment* segment, Entity method0, Entity arguments1);
void cbc_emit_call_virt(CbcSegment* segment, Entity method0, Entity arguments1);
void cbc_emit_call_interf(CbcSegment* segment, Entity method0, Entity arguments1);
void cbc_emit_call_interf_generic(CbcSegment* segment, Entity method0, Entity arguments1);
void cbc_emit_call_closure(CbcSegment* segment, Entity signature0, Entity arguments1);
void cbc_emit_call_closure_generic(CbcSegment* segment, Entity signature0, Entity arguments1);
void cbc_emit_prepare_record(CbcSegment* segment, uint32_t slot0);
void cbc_emit_type_size_sig(CbcSegment* segment, uint32_t ireg0, Entity signature1);
void cbc_emit_type_align_sig(CbcSegment* segment, uint32_t ireg0, Entity signature1);
void cbc_emit_type_size(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1);
void cbc_emit_type_align(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1);
void cbc_emit_load_stack_rec(CbcSegment* segment, uint32_t ireg0, uint32_t slot1);
void cbc_emit_new_array(CbcSegment* segment, Entity signature0);
void cbc_emit_new_array_generic(CbcSegment* segment, uint32_t ireg0);
void cbc_emit_load_type_info_obj(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1);
void cbc_emit_instance_of(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, Entity signature2);
void cbc_emit_gc_point(CbcSegment* segment);
void cbc_emit_init_string(CbcSegment* segment, uint32_t slot0, Entity string1);
void cbc_emit_array_length(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1);
void cbc_emit_array_index_check(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1);
void cbc_emit_store_untyped_imm(CbcSegment* segment, int64_t value0, uint32_t slot1);
void cbc_emit_bfx(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, Entity bitfield2);
void cbc_emit_atomic_load(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, Entity field2);
void cbc_emit_atomic_store(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, Entity field2);
void cbc_emit_cas(CbcSegment* segment, uint32_t ireg0, Entity location1, uint32_t ireg2, uint32_t ireg3);
void cbc_emit_lea(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, Entity field2);
void cbc_emit_lea_static(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, Entity field2);
void cbc_emit_lea_generic(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, Entity field3);
void cbc_emit_lea_box(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1);
void cbc_emit_copy(CbcSegment* segment, Entity location0, Entity location1, Entity signature2);
void cbc_emit_copy_generic(CbcSegment* segment, Entity location0, Entity location1, uint32_t ireg2);
void cbc_emit_index(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, Entity signature3);
void cbc_emit_index_generic(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, uint32_t ireg3);
void cbc_emit_const_index_generic(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, int64_t value2, uint32_t ireg3);
void cbc_emit_zero_value_ireg(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1);
void cbc_emit_zero_value_freg(CbcSegment* segment, uint32_t freg0, uint32_t ireg1);
void cbc_emit_lea_cforeign(CbcSegment* segment, uint32_t ireg0, Entity method1);
void cbc_emit_call_indirect(CbcSegment* segment, uint32_t ireg0, Entity method1, Entity arguments2);
void cbc_emit_atomic_swap(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, Entity field3);
void cbc_emit_atomic_fetch_add(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, Entity field3);
void cbc_emit_atomic_fetch_sub(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, Entity field3);
void cbc_emit_atomic_fetch_and(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, Entity field3);
void cbc_emit_atomic_fetch_or(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, Entity field3);
void cbc_emit_atomic_fetch_xor(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, Entity field3);
void cbc_emit_ld_ireg(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, Entity field2);
void cbc_emit_ld_freg(CbcSegment* segment, uint32_t freg0, uint32_t ireg1, Entity field2);
void cbc_emit_ld_static_ireg(CbcSegment* segment, uint32_t ireg0, Entity field1);
void cbc_emit_ld_static_freg(CbcSegment* segment, uint32_t freg0, Entity field1);
void cbc_emit_ld_typed_ireg(CbcSegment* segment, uint32_t ireg0, uint32_t slot1, Entity field2);
void cbc_emit_ld_typed_freg(CbcSegment* segment, uint32_t freg0, uint32_t slot1, Entity field2);
void cbc_emit_ld_derived_ireg(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, Entity field3);
void cbc_emit_ld_derived_freg(CbcSegment* segment, uint32_t freg0, uint32_t ireg1, uint32_t ireg2, Entity field3);
void cbc_emit_ld_generic_ireg(CbcSegment* segment, uint32_t ireg0, Entity location1, uint32_t ireg2, Entity field3);
void cbc_emit_ld_generic_freg(CbcSegment* segment, uint32_t freg0, Entity location1, uint32_t ireg2, Entity field3);
void cbc_emit_st_ireg(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, Entity field2);
void cbc_emit_st_freg(CbcSegment* segment, uint32_t freg0, uint32_t ireg1, Entity field2);
void cbc_emit_st_static_ireg(CbcSegment* segment, uint32_t ireg0, Entity field1);
void cbc_emit_st_static_freg(CbcSegment* segment, uint32_t freg0, Entity field1);
void cbc_emit_st_typed_ireg(CbcSegment* segment, uint32_t ireg0, uint32_t slot1, Entity field2);
void cbc_emit_st_typed_freg(CbcSegment* segment, uint32_t freg0, uint32_t slot1, Entity field2);
void cbc_emit_st_derived_ireg(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, Entity field3);
void cbc_emit_st_derived_freg(CbcSegment* segment, uint32_t freg0, uint32_t ireg1, uint32_t ireg2, Entity field3);
void cbc_emit_st_generic_ireg(CbcSegment* segment, uint32_t ireg0, Entity location1, uint32_t ireg2, Entity field3);
void cbc_emit_st_generic_freg(CbcSegment* segment, uint32_t freg0, Entity location1, uint32_t ireg2, Entity field3);
void cbc_emit_copy_local(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, Entity signature2);
void cbc_emit_copy_local_generic(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2);
void cbc_emit_copy_from_local(CbcSegment* segment, Entity location0, uint32_t ireg1, Entity signature2);
void cbc_emit_copy_from_local_generic(CbcSegment* segment, Entity location0, uint32_t ireg1, uint32_t ireg2);
void cbc_emit_copy_to_local(CbcSegment* segment, uint32_t ireg0, Entity location1, Entity signature2);
void cbc_emit_copy_to_local_generic(CbcSegment* segment, uint32_t ireg0, Entity location1, uint32_t ireg2);
void cbc_emit_copy_type_slot(CbcSegment* segment, uint32_t slot0, uint32_t slot1);
void cbc_emit_copy_type_slot_generic(CbcSegment* segment, uint32_t slot0, uint32_t slot1, uint32_t ireg2);
void cbc_emit_copy_from_type_slot(CbcSegment* segment, Entity location0, uint32_t slot1);
void cbc_emit_copy_from_type_slot_generic(CbcSegment* segment, Entity location0, uint32_t slot1, uint32_t ireg2);
void cbc_emit_copy_to_type_slot(CbcSegment* segment, uint32_t slot0, Entity location1);
void cbc_emit_copy_to_type_slot_generic(CbcSegment* segment, uint32_t slot0, Entity location1, uint32_t ireg2);

#ifdef __cplusplus
}
#endif

#endif
