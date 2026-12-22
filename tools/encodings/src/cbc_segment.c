#include "cbc_segment.h"

struct CbcSegmentStorage {
    CbcEncoder* encoder;
    EntityBuffer instructions;
};

void cbc_segment_init(CbcSegment* segment, CbcEncoder* encoder) {
    segment->storage = arena_zalloc(encoder->arena, sizeof(*segment->storage));
    segment->storage->encoder = encoder;
    entity_buffer_init(&segment->storage->instructions, encoder->arena);
}

void cbc_segment_clear(CbcSegment* segment) {
    entity_buffer_clear(&segment->storage->instructions);
}

uint32_t cbc_segment_instruction_count(CbcSegment const* segment) {
    return segment->storage->instructions.size;
}

static void append_instruction(CbcSegment* segment, Entity instruction) {
    entity_buffer_pushback(&segment->storage->instructions, instruction);
}

Entity cbc_segment_finish(CbcSegment const* segment) {
    Entity instructions = cbc_encode_list(segment->storage->encoder, segment->storage->instructions.arr,
                                          segment->storage->instructions.size);
    return cbc_encode_cons_segment(segment->storage->encoder, instructions);
}

void cbc_emit_mov(CbcSegment* segment, CbcWidth integer_width, uint32_t ireg1, uint32_t ireg2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_integer_width(encoder, integer_width),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_MOV, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_fmov(CbcSegment* segment, CbcWidth float_width, uint32_t freg1, uint32_t freg2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_float_width(encoder, float_width),
        cbc_encode_freg(encoder, freg1),
        cbc_encode_freg(encoder, freg2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_FMOV, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_i2f(CbcSegment* segment, CbcWidth float_width, uint32_t freg1, uint32_t ireg2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_float_width(encoder, float_width),
        cbc_encode_freg(encoder, freg1),
        cbc_encode_ireg(encoder, ireg2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_I2F, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_f2i(CbcSegment* segment, CbcWidth float_width, uint32_t ireg1, uint32_t freg2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_float_width(encoder, float_width),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_freg(encoder, freg2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_F2I, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_movi(CbcSegment* segment, CbcWidth integer_width, uint32_t ireg1, int64_t value2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_integer_width(encoder, integer_width),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_int_immediate(encoder, value2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_MOVI, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_fmovi(CbcSegment* segment, CbcWidth float_width, uint32_t freg1, double value2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_float_width(encoder, float_width),
        cbc_encode_freg(encoder, freg1),
        cbc_encode_float_immediate(encoder, value2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_FMOVI, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_fbin(CbcSegment* segment, CbcFbinOp fbin_op, CbcWidth float_width, uint32_t freg2, uint32_t freg3,
                   uint32_t freg4) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_fbin_op(encoder, fbin_op), cbc_encode_float_width(encoder, float_width),
        cbc_encode_freg(encoder, freg2),      cbc_encode_freg(encoder, freg3),
        cbc_encode_freg(encoder, freg4),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_FBIN, operands, 5);
    append_instruction(segment, instruction);
}

void cbc_emit_funary(CbcSegment* segment, CbcFunaryOp funary_op, CbcWidth float_width, uint32_t freg2, uint32_t freg3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_funary_op(encoder, funary_op),
        cbc_encode_float_width(encoder, float_width),
        cbc_encode_freg(encoder, freg2),
        cbc_encode_freg(encoder, freg3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_FUNARY, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_fpowi(CbcSegment* segment, CbcWidth float_width, uint32_t freg1, uint32_t freg2, uint32_t ireg3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_float_width(encoder, float_width),
        cbc_encode_freg(encoder, freg1),
        cbc_encode_freg(encoder, freg2),
        cbc_encode_ireg(encoder, ireg3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_FPOWI, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_common(CbcSegment* segment, CbcCommonOp common_op, CbcWidth integer_width, uint32_t ireg2, uint32_t ireg3,
                     uint32_t ireg4) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_common_op(encoder, common_op), cbc_encode_integer_width(encoder, integer_width),
        cbc_encode_ireg(encoder, ireg2),          cbc_encode_ireg(encoder, ireg3),
        cbc_encode_ireg(encoder, ireg4),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_COMMON, operands, 5);
    append_instruction(segment, instruction);
}

void cbc_emit_commoni(CbcSegment* segment, CbcCommonOp common_op, CbcWidth integer_width, uint32_t ireg2,
                      uint32_t ireg3, int64_t value4) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_common_op(encoder, common_op),  cbc_encode_integer_width(encoder, integer_width),
        cbc_encode_ireg(encoder, ireg2),           cbc_encode_ireg(encoder, ireg3),
        cbc_encode_int_immediate(encoder, value4),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_COMMONI, operands, 5);
    append_instruction(segment, instruction);
}

void cbc_emit_checked(CbcSegment* segment, CbcCheckedOp checked_op, CbcWidth arithmetic_width, uint32_t ireg2,
                      uint32_t ireg3, uint32_t ireg4) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_checked_op(encoder, checked_op),
        cbc_encode_arithmetic_width(encoder, arithmetic_width),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_ireg(encoder, ireg3),
        cbc_encode_ireg(encoder, ireg4),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_CHECKED, operands, 5);
    append_instruction(segment, instruction);
}

void cbc_emit_checkedi(CbcSegment* segment, CbcCheckedOp checked_op, CbcWidth arithmetic_width, uint32_t ireg2,
                       uint32_t ireg3, int64_t value4) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_checked_op(encoder, checked_op),
        cbc_encode_arithmetic_width(encoder, arithmetic_width),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_ireg(encoder, ireg3),
        cbc_encode_int_immediate(encoder, value4),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_CHECKEDI, operands, 5);
    append_instruction(segment, instruction);
}

void cbc_emit_saturating(CbcSegment* segment, CbcSaturatingOp saturating_op, CbcWidth arithmetic_width, uint32_t ireg2,
                         uint32_t ireg3, uint32_t ireg4) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_saturating_op(encoder, saturating_op),
        cbc_encode_arithmetic_width(encoder, arithmetic_width),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_ireg(encoder, ireg3),
        cbc_encode_ireg(encoder, ireg4),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_SATURATING, operands, 5);
    append_instruction(segment, instruction);
}

void cbc_emit_saturatingi(CbcSegment* segment, CbcSaturatingOp saturating_op, CbcWidth arithmetic_width, uint32_t ireg2,
                          uint32_t ireg3, int64_t value4) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_saturating_op(encoder, saturating_op),
        cbc_encode_arithmetic_width(encoder, arithmetic_width),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_ireg(encoder, ireg3),
        cbc_encode_int_immediate(encoder, value4),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_SATURATINGI, operands, 5);
    append_instruction(segment, instruction);
}

void cbc_emit_cast_ireg_ireg(CbcSegment* segment, CbcCastType cast_from, CbcCastType cast_to, uint32_t ireg2,
                             uint32_t ireg3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_cast_from(encoder, cast_from),
        cbc_encode_cast_to(encoder, cast_to),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_ireg(encoder, ireg3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_CAST_IREG_IREG, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_cast_freg_ireg(CbcSegment* segment, CbcCastType cast_from, CbcCastType cast_to, uint32_t freg2,
                             uint32_t ireg3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_cast_from(encoder, cast_from),
        cbc_encode_cast_to(encoder, cast_to),
        cbc_encode_freg(encoder, freg2),
        cbc_encode_ireg(encoder, ireg3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_CAST_FREG_IREG, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_cast_ireg_freg(CbcSegment* segment, CbcCastType cast_from, CbcCastType cast_to, uint32_t ireg2,
                             uint32_t freg3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_cast_from(encoder, cast_from),
        cbc_encode_cast_to(encoder, cast_to),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_freg(encoder, freg3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_CAST_IREG_FREG, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_cast_freg_freg(CbcSegment* segment, CbcCastType cast_from, CbcCastType cast_to, uint32_t freg2,
                             uint32_t freg3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_cast_from(encoder, cast_from),
        cbc_encode_cast_to(encoder, cast_to),
        cbc_encode_freg(encoder, freg2),
        cbc_encode_freg(encoder, freg3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_CAST_FREG_FREG, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_checked_cast_ireg_ireg(CbcSegment* segment, CbcCastType cast_from, CbcCastType cast_to, uint32_t ireg2,
                                     uint32_t ireg3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_cast_from(encoder, cast_from),
        cbc_encode_cast_to(encoder, cast_to),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_ireg(encoder, ireg3),
    };
    Entity instruction =
        cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_CHECKED_CAST_IREG_IREG, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_checked_cast_ireg_freg(CbcSegment* segment, CbcCastType cast_from, CbcCastType cast_to, uint32_t ireg2,
                                     uint32_t freg3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_cast_from(encoder, cast_from),
        cbc_encode_cast_to(encoder, cast_to),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_freg(encoder, freg3),
    };
    Entity instruction =
        cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_CHECKED_CAST_IREG_FREG, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_bcc32_ireg(CbcSegment* segment, CbcBranchOp branch_op, uint32_t ireg1, uint32_t ireg2,
                         char const* target3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_branch_op(encoder, branch_op),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_label(encoder, target3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_BCC32_IREG, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_bcc32_freg(CbcSegment* segment, CbcBranchOp branch_op, uint32_t freg1, uint32_t freg2,
                         char const* target3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_branch_op(encoder, branch_op),
        cbc_encode_freg(encoder, freg1),
        cbc_encode_freg(encoder, freg2),
        cbc_encode_label(encoder, target3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_BCC32_FREG, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_scc32_ireg(CbcSegment* segment, CbcBranchOp branch_op, uint32_t ireg1, uint32_t ireg2, uint32_t ireg3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_branch_op(encoder, branch_op),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_ireg(encoder, ireg3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_SCC32_IREG, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_scc32_freg(CbcSegment* segment, CbcBranchOp branch_op, uint32_t ireg1, uint32_t freg2, uint32_t freg3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_branch_op(encoder, branch_op),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_freg(encoder, freg2),
        cbc_encode_freg(encoder, freg3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_SCC32_FREG, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_bcc32i(CbcSegment* segment, CbcBranchOp branch_op, uint32_t ireg1, int64_t value2, char const* target3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_branch_op(encoder, branch_op),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_int_immediate(encoder, value2),
        cbc_encode_label(encoder, target3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_BCC32I, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_scc32i(CbcSegment* segment, CbcBranchOp branch_op, uint32_t ireg1, uint32_t ireg2, int64_t value3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_branch_op(encoder, branch_op),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_int_immediate(encoder, value3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_SCC32I, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_bcc64_ireg(CbcSegment* segment, CbcBranchOp branch_op, uint32_t ireg1, uint32_t ireg2,
                         char const* target3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_branch_op(encoder, branch_op),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_label(encoder, target3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_BCC64_IREG, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_bcc64_freg(CbcSegment* segment, CbcBranchOp branch_op, uint32_t freg1, uint32_t freg2,
                         char const* target3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_branch_op(encoder, branch_op),
        cbc_encode_freg(encoder, freg1),
        cbc_encode_freg(encoder, freg2),
        cbc_encode_label(encoder, target3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_BCC64_FREG, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_scc64_ireg(CbcSegment* segment, CbcBranchOp branch_op, uint32_t ireg1, uint32_t ireg2, uint32_t ireg3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_branch_op(encoder, branch_op),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_ireg(encoder, ireg3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_SCC64_IREG, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_scc64_freg(CbcSegment* segment, CbcBranchOp branch_op, uint32_t ireg1, uint32_t freg2, uint32_t freg3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_branch_op(encoder, branch_op),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_freg(encoder, freg2),
        cbc_encode_freg(encoder, freg3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_SCC64_FREG, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_bcc64i(CbcSegment* segment, CbcBranchOp branch_op, uint32_t ireg1, int64_t value2, char const* target3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_branch_op(encoder, branch_op),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_int_immediate(encoder, value2),
        cbc_encode_label(encoder, target3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_BCC64I, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_scc64i(CbcSegment* segment, CbcBranchOp branch_op, uint32_t ireg1, uint32_t ireg2, int64_t value3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_branch_op(encoder, branch_op),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_int_immediate(encoder, value3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_SCC64I, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_bcc16(CbcSegment* segment, CbcBranchOp branch_op, uint32_t freg1, uint32_t freg2, char const* target3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_branch_op(encoder, branch_op),
        cbc_encode_freg(encoder, freg1),
        cbc_encode_freg(encoder, freg2),
        cbc_encode_label(encoder, target3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_BCC16, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_scc16(CbcSegment* segment, CbcBranchOp branch_op, uint32_t ireg1, uint32_t freg2, uint32_t freg3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_branch_op(encoder, branch_op),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_freg(encoder, freg2),
        cbc_encode_freg(encoder, freg3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_SCC16, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_load_array_ireg(CbcSegment* segment, CbcLoadAccessKind load_access_kind, uint32_t ireg1, uint32_t ireg2,
                              uint32_t ireg3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_load_access_kind(encoder, load_access_kind),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_ireg(encoder, ireg3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_LOAD_ARRAY_IREG, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_load_array_freg(CbcSegment* segment, CbcLoadAccessKind load_access_kind, uint32_t freg1, uint32_t ireg2,
                              uint32_t ireg3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_load_access_kind(encoder, load_access_kind),
        cbc_encode_freg(encoder, freg1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_ireg(encoder, ireg3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_LOAD_ARRAY_FREG, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_load_raw_memory_ireg(CbcSegment* segment, CbcLoadAccessKind load_access_kind, uint32_t ireg1,
                                   uint32_t ireg2, int64_t value3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_load_access_kind(encoder, load_access_kind),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_int_immediate(encoder, value3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_LOAD_RAW_MEMORY_IREG, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_load_raw_memory_freg(CbcSegment* segment, CbcLoadAccessKind load_access_kind, uint32_t freg1,
                                   uint32_t ireg2, int64_t value3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_load_access_kind(encoder, load_access_kind),
        cbc_encode_freg(encoder, freg1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_int_immediate(encoder, value3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_LOAD_RAW_MEMORY_FREG, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_load_tail_param_ireg(CbcSegment* segment, CbcLoadAccessKind load_access_kind, uint32_t ireg1,
                                   uint32_t ireg2, int64_t value3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_load_access_kind(encoder, load_access_kind),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_int_immediate(encoder, value3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_LOAD_TAIL_PARAM_IREG, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_load_tail_param_freg(CbcSegment* segment, CbcLoadAccessKind load_access_kind, uint32_t freg1,
                                   uint32_t ireg2, int64_t value3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_load_access_kind(encoder, load_access_kind),
        cbc_encode_freg(encoder, freg1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_int_immediate(encoder, value3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_LOAD_TAIL_PARAM_FREG, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_load_untyped_ireg(CbcSegment* segment, CbcLoadAccessKind load_access_kind, uint32_t ireg1,
                                uint32_t slot2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_load_access_kind(encoder, load_access_kind),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_operand(encoder, CBC_OPERAND_UNTYPED_SLOT, cbc_encode_intern_inum(encoder, slot2)),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_LOAD_UNTYPED_IREG, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_load_untyped_freg(CbcSegment* segment, CbcLoadAccessKind load_access_kind, uint32_t freg1,
                                uint32_t slot2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_load_access_kind(encoder, load_access_kind),
        cbc_encode_freg(encoder, freg1),
        cbc_encode_operand(encoder, CBC_OPERAND_UNTYPED_SLOT, cbc_encode_intern_inum(encoder, slot2)),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_LOAD_UNTYPED_FREG, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_store_array_ireg(CbcSegment* segment, CbcStoreAccessKind store_access_kind, uint32_t ireg1,
                               uint32_t ireg2, uint32_t ireg3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_store_access_kind(encoder, store_access_kind),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_ireg(encoder, ireg3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_STORE_ARRAY_IREG, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_store_array_freg(CbcSegment* segment, CbcStoreAccessKind store_access_kind, uint32_t freg1,
                               uint32_t ireg2, uint32_t ireg3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_store_access_kind(encoder, store_access_kind),
        cbc_encode_freg(encoder, freg1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_ireg(encoder, ireg3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_STORE_ARRAY_FREG, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_store_raw_memory_ireg(CbcSegment* segment, CbcStoreAccessKind store_access_kind, uint32_t ireg1,
                                    uint32_t ireg2, int64_t value3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_store_access_kind(encoder, store_access_kind),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_int_immediate(encoder, value3),
    };
    Entity instruction =
        cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_STORE_RAW_MEMORY_IREG, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_store_raw_memory_freg(CbcSegment* segment, CbcStoreAccessKind store_access_kind, uint32_t freg1,
                                    uint32_t ireg2, int64_t value3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_store_access_kind(encoder, store_access_kind),
        cbc_encode_freg(encoder, freg1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_int_immediate(encoder, value3),
    };
    Entity instruction =
        cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_STORE_RAW_MEMORY_FREG, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_store_untyped_ireg(CbcSegment* segment, CbcStoreAccessKind store_access_kind, uint32_t ireg1,
                                 uint32_t slot2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_store_access_kind(encoder, store_access_kind),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_operand(encoder, CBC_OPERAND_UNTYPED_SLOT, cbc_encode_intern_inum(encoder, slot2)),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_STORE_UNTYPED_IREG, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_store_untyped_freg(CbcSegment* segment, CbcStoreAccessKind store_access_kind, uint32_t freg1,
                                 uint32_t slot2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_store_access_kind(encoder, store_access_kind),
        cbc_encode_freg(encoder, freg1),
        cbc_encode_operand(encoder, CBC_OPERAND_UNTYPED_SLOT, cbc_encode_intern_inum(encoder, slot2)),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_STORE_UNTYPED_FREG, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_return_ireg(CbcSegment* segment, CbcReturnOp return_op, uint32_t ireg1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_return_op(encoder, return_op),
        cbc_encode_ireg(encoder, ireg1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_RETURN_IREG, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_return_freg(CbcSegment* segment, CbcReturnOp return_op, uint32_t freg1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_return_op(encoder, return_op),
        cbc_encode_freg(encoder, freg1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_RETURN_FREG, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_nop(CbcSegment* segment) {
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_NOP, NULL, 0);
    append_instruction(segment, instruction);
}

void cbc_emit_mov_ref(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_MOV_REF, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_mov_bp_local(CbcSegment* segment, uint32_t ireg0) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_MOV_BP_LOCAL, operands, 1);
    append_instruction(segment, instruction);
}

void cbc_emit_mov_bp(CbcSegment* segment, uint32_t ireg0) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_MOV_BP, operands, 1);
    append_instruction(segment, instruction);
}

void cbc_emit_jump(CbcSegment* segment, char const* target0) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_label(encoder, target0),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_JUMP, operands, 1);
    append_instruction(segment, instruction);
}

void cbc_emit_null_check(CbcSegment* segment, uint32_t ireg0) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_NULL_CHECK, operands, 1);
    append_instruction(segment, instruction);
}

void cbc_emit_divisor_check(CbcSegment* segment, uint32_t ireg0) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_DIVISOR_CHECK, operands, 1);
    append_instruction(segment, instruction);
}

void cbc_emit_catch(CbcSegment* segment, uint32_t ireg0) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_CATCH, operands, 1);
    append_instruction(segment, instruction);
}

void cbc_emit_throw(CbcSegment* segment, uint32_t ireg0) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_THROW, operands, 1);
    append_instruction(segment, instruction);
}

void cbc_emit_spawn(CbcSegment* segment, uint32_t ireg0, Entity signature1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_operand(encoder, CBC_OPERAND_SIGNATURE, signature1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_SPAWN, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_spawn_future(CbcSegment* segment, uint32_t ireg0, Entity signature1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_operand(encoder, CBC_OPERAND_SIGNATURE, signature1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_SPAWN_FUTURE, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_new_obj(CbcSegment* segment, Entity signature0) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_operand(encoder, CBC_OPERAND_SIGNATURE, signature0),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_NEW_OBJ, operands, 1);
    append_instruction(segment, instruction);
}

void cbc_emit_new_obj_generic(CbcSegment* segment, uint32_t ireg0, Entity signature1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_operand(encoder, CBC_OPERAND_SIGNATURE, signature1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_NEW_OBJ_GENERIC, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_new_closure(CbcSegment* segment, uint32_t ireg0, Entity signature1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_operand(encoder, CBC_OPERAND_SIGNATURE, signature1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_NEW_CLOSURE, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_new_closure_generic(CbcSegment* segment, uint32_t ireg0, Entity signature1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_operand(encoder, CBC_OPERAND_SIGNATURE, signature1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_NEW_CLOSURE_GENERIC, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_load_type_info_sig(CbcSegment* segment, uint32_t ireg0, Entity signature1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_operand(encoder, CBC_OPERAND_SIGNATURE, signature1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_LOAD_TYPE_INFO_SIG, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_load_type_info_generic(CbcSegment* segment, uint32_t ireg0, Entity signature1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_operand(encoder, CBC_OPERAND_SIGNATURE, signature1),
    };
    Entity instruction =
        cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_LOAD_TYPE_INFO_GENERIC, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_type_arg(CbcSegment* segment, uint32_t ireg0, int64_t value1, uint32_t ireg2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_int_immediate(encoder, value1),
        cbc_encode_ireg(encoder, ireg2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_TYPE_ARG, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_box_ireg(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, Entity signature2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_operand(encoder, CBC_OPERAND_SIGNATURE, signature2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_BOX_IREG, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_box_freg(CbcSegment* segment, uint32_t freg0, uint32_t ireg1, Entity signature2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_freg(encoder, freg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_operand(encoder, CBC_OPERAND_SIGNATURE, signature2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_BOX_FREG, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_box_rec(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, Entity signature2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_operand(encoder, CBC_OPERAND_SIGNATURE, signature2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_BOX_REC, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_box_typed(CbcSegment* segment, uint32_t slot0, uint32_t ireg1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_operand(encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(encoder, slot0)),
        cbc_encode_ireg(encoder, ireg1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_BOX_TYPED, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_box_generic(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_BOX_GENERIC, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_box_typed_generic(CbcSegment* segment, uint32_t slot0, uint32_t ireg1, uint32_t ireg2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_operand(encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(encoder, slot0)),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_BOX_TYPED_GENERIC, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_unbox_ireg(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, Entity signature2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_operand(encoder, CBC_OPERAND_SIGNATURE, signature2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_UNBOX_IREG, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_unbox_freg(CbcSegment* segment, uint32_t freg0, uint32_t ireg1, Entity signature2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_freg(encoder, freg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_operand(encoder, CBC_OPERAND_SIGNATURE, signature2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_UNBOX_FREG, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_unbox_rec(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, Entity signature2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_operand(encoder, CBC_OPERAND_SIGNATURE, signature2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_UNBOX_REC, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_unbox_typed(CbcSegment* segment, uint32_t slot0, uint32_t ireg1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_operand(encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(encoder, slot0)),
        cbc_encode_ireg(encoder, ireg1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_UNBOX_TYPED, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_offset(CbcSegment* segment, uint32_t ireg0, Entity field1, uint32_t ireg2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field1),
        cbc_encode_ireg(encoder, ireg2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_OFFSET, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_add_offset(CbcSegment* segment, uint32_t ireg0, Entity field1, uint32_t ireg2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field1),
        cbc_encode_ireg(encoder, ireg2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_ADD_OFFSET, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_tag_generic(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, Entity signature3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_operand(encoder, CBC_OPERAND_SIGNATURE, signature3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_TAG_GENERIC, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_payload_generic(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, Entity type_infos2,
                              Entity signature3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_operand(encoder, CBC_OPERAND_TYPE_INFOS, type_infos2),
        cbc_encode_operand(encoder, CBC_OPERAND_SIGNATURE, signature3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_PAYLOAD_GENERIC, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_new_none_generic(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, Entity signature3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_operand(encoder, CBC_OPERAND_SIGNATURE, signature3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_NEW_NONE_GENERIC, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_new_some_generic(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, Entity type_infos2,
                               Entity signature3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_operand(encoder, CBC_OPERAND_TYPE_INFOS, type_infos2),
        cbc_encode_operand(encoder, CBC_OPERAND_SIGNATURE, signature3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_NEW_SOME_GENERIC, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_assign_generic(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_ASSIGN_GENERIC, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_instance_of_generic(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_INSTANCE_OF_GENERIC, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_call_direct(CbcSegment* segment, Entity method0, Entity arguments1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_operand(encoder, CBC_OPERAND_METHOD, method0),
        cbc_encode_operand(encoder, CBC_OPERAND_ARGUMENTS, arguments1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_CALL_DIRECT, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_call_virt(CbcSegment* segment, Entity method0, Entity arguments1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_operand(encoder, CBC_OPERAND_METHOD, method0),
        cbc_encode_operand(encoder, CBC_OPERAND_ARGUMENTS, arguments1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_CALL_VIRT, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_call_interf(CbcSegment* segment, Entity method0, Entity arguments1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_operand(encoder, CBC_OPERAND_METHOD, method0),
        cbc_encode_operand(encoder, CBC_OPERAND_ARGUMENTS, arguments1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_CALL_INTERF, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_call_interf_generic(CbcSegment* segment, Entity method0, Entity arguments1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_operand(encoder, CBC_OPERAND_METHOD, method0),
        cbc_encode_operand(encoder, CBC_OPERAND_ARGUMENTS, arguments1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_CALL_INTERF_GENERIC, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_call_closure(CbcSegment* segment, Entity signature0, Entity arguments1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_operand(encoder, CBC_OPERAND_SIGNATURE, signature0),
        cbc_encode_operand(encoder, CBC_OPERAND_ARGUMENTS, arguments1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_CALL_CLOSURE, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_call_closure_generic(CbcSegment* segment, Entity signature0, Entity arguments1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_operand(encoder, CBC_OPERAND_SIGNATURE, signature0),
        cbc_encode_operand(encoder, CBC_OPERAND_ARGUMENTS, arguments1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_CALL_CLOSURE_GENERIC, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_prepare_record(CbcSegment* segment, uint32_t slot0) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_operand(encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(encoder, slot0)),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_PREPARE_RECORD, operands, 1);
    append_instruction(segment, instruction);
}

void cbc_emit_type_size_sig(CbcSegment* segment, uint32_t ireg0, Entity signature1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_operand(encoder, CBC_OPERAND_SIGNATURE, signature1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_TYPE_SIZE_SIG, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_type_align_sig(CbcSegment* segment, uint32_t ireg0, Entity signature1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_operand(encoder, CBC_OPERAND_SIGNATURE, signature1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_TYPE_ALIGN_SIG, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_type_size(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_TYPE_SIZE, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_type_align(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_TYPE_ALIGN, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_load_stack_rec(CbcSegment* segment, uint32_t ireg0, uint32_t slot1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_operand(encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(encoder, slot1)),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_LOAD_STACK_REC, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_new_array(CbcSegment* segment, Entity signature0) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_operand(encoder, CBC_OPERAND_SIGNATURE, signature0),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_NEW_ARRAY, operands, 1);
    append_instruction(segment, instruction);
}

void cbc_emit_new_array_generic(CbcSegment* segment, uint32_t ireg0) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_NEW_ARRAY_GENERIC, operands, 1);
    append_instruction(segment, instruction);
}

void cbc_emit_load_type_info_obj(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_LOAD_TYPE_INFO_OBJ, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_instance_of(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, Entity signature2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_operand(encoder, CBC_OPERAND_SIGNATURE, signature2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_INSTANCE_OF, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_gc_point(CbcSegment* segment) {
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_GC_POINT, NULL, 0);
    append_instruction(segment, instruction);
}

void cbc_emit_init_string(CbcSegment* segment, uint32_t slot0, Entity string1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_operand(encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(encoder, slot0)),
        cbc_encode_operand(encoder, CBC_OPERAND_STRING, string1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_INIT_STRING, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_array_length(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_ARRAY_LENGTH, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_array_index_check(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_ARRAY_INDEX_CHECK, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_store_untyped_imm(CbcSegment* segment, int64_t value0, uint32_t slot1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_int_immediate(encoder, value0),
        cbc_encode_operand(encoder, CBC_OPERAND_UNTYPED_SLOT, cbc_encode_intern_inum(encoder, slot1)),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_STORE_UNTYPED_IMM, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_bfx(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, Entity bitfield2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_operand(encoder, CBC_OPERAND_BITFIELD, bitfield2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_BFX, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_atomic_load(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, Entity field2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_ATOMIC_LOAD, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_atomic_store(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, Entity field2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_ATOMIC_STORE, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_cas(CbcSegment* segment, uint32_t ireg0, Entity location1, uint32_t ireg2, uint32_t ireg3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_operand(encoder, CBC_OPERAND_LOCATION, location1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_ireg(encoder, ireg3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_CAS, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_lea(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, Entity field2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_LEA, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_lea_static(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, Entity field2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_LEA_STATIC, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_lea_generic(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, Entity field3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_LEA_GENERIC, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_lea_box(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_LEA_BOX, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_copy(CbcSegment* segment, Entity location0, Entity location1, Entity signature2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_operand(encoder, CBC_OPERAND_LOCATION, location0),
        cbc_encode_operand(encoder, CBC_OPERAND_LOCATION, location1),
        cbc_encode_operand(encoder, CBC_OPERAND_SIGNATURE, signature2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_COPY, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_copy_generic(CbcSegment* segment, Entity location0, Entity location1, uint32_t ireg2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_operand(encoder, CBC_OPERAND_LOCATION, location0),
        cbc_encode_operand(encoder, CBC_OPERAND_LOCATION, location1),
        cbc_encode_ireg(encoder, ireg2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_COPY_GENERIC, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_index(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, Entity signature3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_operand(encoder, CBC_OPERAND_SIGNATURE, signature3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_INDEX, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_index_generic(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, uint32_t ireg3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_ireg(encoder, ireg3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_INDEX_GENERIC, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_const_index_generic(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, int64_t value2, uint32_t ireg3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_int_immediate(encoder, value2),
        cbc_encode_ireg(encoder, ireg3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_CONST_INDEX_GENERIC, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_zero_value_ireg(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_ZERO_VALUE_IREG, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_zero_value_freg(CbcSegment* segment, uint32_t freg0, uint32_t ireg1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_freg(encoder, freg0),
        cbc_encode_ireg(encoder, ireg1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_ZERO_VALUE_FREG, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_lea_cforeign(CbcSegment* segment, uint32_t ireg0, Entity method1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_operand(encoder, CBC_OPERAND_METHOD, method1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_LEA_CFOREIGN, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_call_indirect(CbcSegment* segment, uint32_t ireg0, Entity method1, Entity arguments2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_operand(encoder, CBC_OPERAND_METHOD, method1),
        cbc_encode_operand(encoder, CBC_OPERAND_ARGUMENTS, arguments2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_CALL_INDIRECT, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_atomic_swap(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, Entity field3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_ATOMIC_SWAP, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_atomic_fetch_add(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, Entity field3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_ATOMIC_FETCH_ADD, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_atomic_fetch_sub(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, Entity field3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_ATOMIC_FETCH_SUB, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_atomic_fetch_and(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, Entity field3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_ATOMIC_FETCH_AND, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_atomic_fetch_or(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, Entity field3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_ATOMIC_FETCH_OR, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_atomic_fetch_xor(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, Entity field3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_ATOMIC_FETCH_XOR, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_ld_ireg(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, Entity field2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_LD_IREG, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_ld_freg(CbcSegment* segment, uint32_t freg0, uint32_t ireg1, Entity field2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_freg(encoder, freg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_LD_FREG, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_ld_static_ireg(CbcSegment* segment, uint32_t ireg0, Entity field1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_LD_STATIC_IREG, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_ld_static_freg(CbcSegment* segment, uint32_t freg0, Entity field1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_freg(encoder, freg0),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_LD_STATIC_FREG, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_ld_typed_ireg(CbcSegment* segment, uint32_t ireg0, uint32_t slot1, Entity field2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_operand(encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(encoder, slot1)),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_LD_TYPED_IREG, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_ld_typed_freg(CbcSegment* segment, uint32_t freg0, uint32_t slot1, Entity field2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_freg(encoder, freg0),
        cbc_encode_operand(encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(encoder, slot1)),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_LD_TYPED_FREG, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_ld_derived_ireg(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, Entity field3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_LD_DERIVED_IREG, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_ld_derived_freg(CbcSegment* segment, uint32_t freg0, uint32_t ireg1, uint32_t ireg2, Entity field3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_freg(encoder, freg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_LD_DERIVED_FREG, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_ld_generic_ireg(CbcSegment* segment, uint32_t ireg0, Entity location1, uint32_t ireg2, Entity field3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_operand(encoder, CBC_OPERAND_LOCATION, location1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_LD_GENERIC_IREG, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_ld_generic_freg(CbcSegment* segment, uint32_t freg0, Entity location1, uint32_t ireg2, Entity field3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_freg(encoder, freg0),
        cbc_encode_operand(encoder, CBC_OPERAND_LOCATION, location1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_LD_GENERIC_FREG, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_st_ireg(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, Entity field2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_ST_IREG, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_st_freg(CbcSegment* segment, uint32_t freg0, uint32_t ireg1, Entity field2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_freg(encoder, freg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_ST_FREG, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_st_static_ireg(CbcSegment* segment, uint32_t ireg0, Entity field1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_ST_STATIC_IREG, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_st_static_freg(CbcSegment* segment, uint32_t freg0, Entity field1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_freg(encoder, freg0),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_ST_STATIC_FREG, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_st_typed_ireg(CbcSegment* segment, uint32_t ireg0, uint32_t slot1, Entity field2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_operand(encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(encoder, slot1)),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_ST_TYPED_IREG, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_st_typed_freg(CbcSegment* segment, uint32_t freg0, uint32_t slot1, Entity field2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_freg(encoder, freg0),
        cbc_encode_operand(encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(encoder, slot1)),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_ST_TYPED_FREG, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_st_derived_ireg(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, Entity field3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_ST_DERIVED_IREG, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_st_derived_freg(CbcSegment* segment, uint32_t freg0, uint32_t ireg1, uint32_t ireg2, Entity field3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_freg(encoder, freg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_ST_DERIVED_FREG, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_st_generic_ireg(CbcSegment* segment, uint32_t ireg0, Entity location1, uint32_t ireg2, Entity field3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_operand(encoder, CBC_OPERAND_LOCATION, location1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_ST_GENERIC_IREG, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_st_generic_freg(CbcSegment* segment, uint32_t freg0, Entity location1, uint32_t ireg2, Entity field3) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_freg(encoder, freg0),
        cbc_encode_operand(encoder, CBC_OPERAND_LOCATION, location1),
        cbc_encode_ireg(encoder, ireg2),
        cbc_encode_operand(encoder, CBC_OPERAND_FIELD, field3),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_ST_GENERIC_FREG, operands, 4);
    append_instruction(segment, instruction);
}

void cbc_emit_copy_local(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, Entity signature2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_operand(encoder, CBC_OPERAND_SIGNATURE, signature2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_COPY_LOCAL, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_copy_local_generic(CbcSegment* segment, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_COPY_LOCAL_GENERIC, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_copy_from_local(CbcSegment* segment, Entity location0, uint32_t ireg1, Entity signature2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_operand(encoder, CBC_OPERAND_LOCATION, location0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_operand(encoder, CBC_OPERAND_SIGNATURE, signature2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_COPY_FROM_LOCAL, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_copy_from_local_generic(CbcSegment* segment, Entity location0, uint32_t ireg1, uint32_t ireg2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_operand(encoder, CBC_OPERAND_LOCATION, location0),
        cbc_encode_ireg(encoder, ireg1),
        cbc_encode_ireg(encoder, ireg2),
    };
    Entity instruction =
        cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_COPY_FROM_LOCAL_GENERIC, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_copy_to_local(CbcSegment* segment, uint32_t ireg0, Entity location1, Entity signature2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_operand(encoder, CBC_OPERAND_LOCATION, location1),
        cbc_encode_operand(encoder, CBC_OPERAND_SIGNATURE, signature2),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_COPY_TO_LOCAL, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_copy_to_local_generic(CbcSegment* segment, uint32_t ireg0, Entity location1, uint32_t ireg2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_ireg(encoder, ireg0),
        cbc_encode_operand(encoder, CBC_OPERAND_LOCATION, location1),
        cbc_encode_ireg(encoder, ireg2),
    };
    Entity instruction =
        cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_COPY_TO_LOCAL_GENERIC, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_copy_type_slot(CbcSegment* segment, uint32_t slot0, uint32_t slot1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_operand(encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(encoder, slot0)),
        cbc_encode_operand(encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(encoder, slot1)),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_COPY_TYPE_SLOT, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_copy_type_slot_generic(CbcSegment* segment, uint32_t slot0, uint32_t slot1, uint32_t ireg2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_operand(encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(encoder, slot0)),
        cbc_encode_operand(encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(encoder, slot1)),
        cbc_encode_ireg(encoder, ireg2),
    };
    Entity instruction =
        cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_COPY_TYPE_SLOT_GENERIC, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_copy_from_type_slot(CbcSegment* segment, Entity location0, uint32_t slot1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_operand(encoder, CBC_OPERAND_LOCATION, location0),
        cbc_encode_operand(encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(encoder, slot1)),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_COPY_FROM_TYPE_SLOT, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_copy_from_type_slot_generic(CbcSegment* segment, Entity location0, uint32_t slot1, uint32_t ireg2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_operand(encoder, CBC_OPERAND_LOCATION, location0),
        cbc_encode_operand(encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(encoder, slot1)),
        cbc_encode_ireg(encoder, ireg2),
    };
    Entity instruction =
        cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_COPY_FROM_TYPE_SLOT_GENERIC, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_copy_to_type_slot(CbcSegment* segment, uint32_t slot0, Entity location1) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_operand(encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(encoder, slot0)),
        cbc_encode_operand(encoder, CBC_OPERAND_LOCATION, location1),
    };
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_COPY_TO_TYPE_SLOT, operands, 2);
    append_instruction(segment, instruction);
}

void cbc_emit_copy_to_type_slot_generic(CbcSegment* segment, uint32_t slot0, Entity location1, uint32_t ireg2) {
    CbcEncoder* encoder = segment->storage->encoder;
    Entity operands[] = {
        cbc_encode_operand(encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(encoder, slot0)),
        cbc_encode_operand(encoder, CBC_OPERAND_LOCATION, location1),
        cbc_encode_ireg(encoder, ireg2),
    };
    Entity instruction =
        cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_COPY_TO_TYPE_SLOT_GENERIC, operands, 3);
    append_instruction(segment, instruction);
}

void cbc_emit_bind(CbcSegment* segment, char const* name) {
    Entity operand = cbc_encode_label(segment->storage->encoder, name);
    Entity instruction = cbc_encode_instruction(segment->storage->encoder, CBC_INSTR_BIND, &operand, 1);
    append_instruction(segment, instruction);
}
