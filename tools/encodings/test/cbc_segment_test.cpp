#include "cbc_segment.h"
#include "cbc_validate.h"
#include "expr_validate.h"
#include <cstdint>
#include <gtest/gtest.h>
#include <type_traits>
#include <vector>

class SegmentTest : public testing::Test {
protected:
    Arena arena {};
    CbcEncoder encoder {};
    CbcSegment segment {};

    void SetUp() override
    {
        cbc_encoder_init(&encoder, &arena);
        cbc_segment_init(&segment, &encoder);
    }

    void TearDown() override
    {
        arena_free(&arena);
    }
};

TEST_F(SegmentTest, EveryEmitterMatchesTheInstructionCatalog)
{
    Entity payload = cbc_encode_list(&encoder, nullptr, 0);
    uint32_t index = 0;
    std::vector<Entity> expected;
    {
        Entity operands[] = {
            cbc_encode_integer_width(&encoder, CBC_WIDTH_32),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
        };
        cbc_emit_mov(&segment, CBC_WIDTH_32, 2, 3);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_MOV, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_float_width(&encoder, CBC_WIDTH_16),
            cbc_encode_freg(&encoder, 2),
            cbc_encode_freg(&encoder, 3),
        };
        cbc_emit_fmov(&segment, CBC_WIDTH_16, 2, 3);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_FMOV, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_float_width(&encoder, CBC_WIDTH_16),
            cbc_encode_freg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
        };
        cbc_emit_i2f(&segment, CBC_WIDTH_16, 2, 3);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_I2F, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_float_width(&encoder, CBC_WIDTH_16),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_freg(&encoder, 3),
        };
        cbc_emit_f2i(&segment, CBC_WIDTH_16, 2, 3);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_F2I, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_integer_width(&encoder, CBC_WIDTH_32),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_int_immediate(&encoder, -7),
        };
        cbc_emit_movi(&segment, CBC_WIDTH_32, 2, -7);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_MOVI, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_float_width(&encoder, CBC_WIDTH_16),
            cbc_encode_freg(&encoder, 2),
            cbc_encode_float_immediate(&encoder, 1.5),
        };
        cbc_emit_fmovi(&segment, CBC_WIDTH_16, 2, 1.5);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_FMOVI, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_fbin_op(&encoder, CBC_FBIN_ADD),
            cbc_encode_float_width(&encoder, CBC_WIDTH_16),
            cbc_encode_freg(&encoder, 3),
            cbc_encode_freg(&encoder, 4),
            cbc_encode_freg(&encoder, 5),
        };
        cbc_emit_fbin(&segment, CBC_FBIN_ADD, CBC_WIDTH_16, 3, 4, 5);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_FBIN, operands, 5));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_funary_op(&encoder, CBC_FUNARY_NEG),
            cbc_encode_float_width(&encoder, CBC_WIDTH_16),
            cbc_encode_freg(&encoder, 3),
            cbc_encode_freg(&encoder, 4),
        };
        cbc_emit_funary(&segment, CBC_FUNARY_NEG, CBC_WIDTH_16, 3, 4);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_FUNARY, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_float_width(&encoder, CBC_WIDTH_16),
            cbc_encode_freg(&encoder, 2),
            cbc_encode_freg(&encoder, 3),
            cbc_encode_ireg(&encoder, 4),
        };
        cbc_emit_fpowi(&segment, CBC_WIDTH_16, 2, 3, 4);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_FPOWI, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_common_op(&encoder, CBC_COMMON_ADD),
            cbc_encode_integer_width(&encoder, CBC_WIDTH_32),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_ireg(&encoder, 4),
            cbc_encode_ireg(&encoder, 5),
        };
        cbc_emit_common(&segment, CBC_COMMON_ADD, CBC_WIDTH_32, 3, 4, 5);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_COMMON, operands, 5));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_common_op(&encoder, CBC_COMMON_ADD),
            cbc_encode_integer_width(&encoder, CBC_WIDTH_32),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_ireg(&encoder, 4),
            cbc_encode_int_immediate(&encoder, -7),
        };
        cbc_emit_commoni(&segment, CBC_COMMON_ADD, CBC_WIDTH_32, 3, 4, -7);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_COMMONI, operands, 5));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_checked_op(&encoder, CBC_CHECKED_ADD),
            cbc_encode_arithmetic_width(&encoder, CBC_WIDTH_8),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_ireg(&encoder, 4),
            cbc_encode_ireg(&encoder, 5),
        };
        cbc_emit_checked(&segment, CBC_CHECKED_ADD, CBC_WIDTH_8, 3, 4, 5);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_CHECKED, operands, 5));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_checked_op(&encoder, CBC_CHECKED_ADD),
            cbc_encode_arithmetic_width(&encoder, CBC_WIDTH_8),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_ireg(&encoder, 4),
            cbc_encode_int_immediate(&encoder, -7),
        };
        cbc_emit_checkedi(&segment, CBC_CHECKED_ADD, CBC_WIDTH_8, 3, 4, -7);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_CHECKEDI, operands, 5));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_saturating_op(&encoder, CBC_SATURATING_ADD),
            cbc_encode_arithmetic_width(&encoder, CBC_WIDTH_8),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_ireg(&encoder, 4),
            cbc_encode_ireg(&encoder, 5),
        };
        cbc_emit_saturating(&segment, CBC_SATURATING_ADD, CBC_WIDTH_8, 3, 4, 5);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_SATURATING, operands, 5));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_saturating_op(&encoder, CBC_SATURATING_ADD),
            cbc_encode_arithmetic_width(&encoder, CBC_WIDTH_8),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_ireg(&encoder, 4),
            cbc_encode_int_immediate(&encoder, -7),
        };
        cbc_emit_saturatingi(&segment, CBC_SATURATING_ADD, CBC_WIDTH_8, 3, 4, -7);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_SATURATINGI, operands, 5));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_cast_from(&encoder, CBC_CAST_I8),
            cbc_encode_cast_to(&encoder, CBC_CAST_I8),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_ireg(&encoder, 4),
        };
        cbc_emit_cast_ireg_ireg(&segment, CBC_CAST_I8, CBC_CAST_I8, 3, 4);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_CAST_IREG_IREG, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_cast_from(&encoder, CBC_CAST_I8),
            cbc_encode_cast_to(&encoder, CBC_CAST_I8),
            cbc_encode_freg(&encoder, 3),
            cbc_encode_ireg(&encoder, 4),
        };
        cbc_emit_cast_freg_ireg(&segment, CBC_CAST_I8, CBC_CAST_I8, 3, 4);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_CAST_FREG_IREG, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_cast_from(&encoder, CBC_CAST_I8),
            cbc_encode_cast_to(&encoder, CBC_CAST_I8),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_freg(&encoder, 4),
        };
        cbc_emit_cast_ireg_freg(&segment, CBC_CAST_I8, CBC_CAST_I8, 3, 4);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_CAST_IREG_FREG, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_cast_from(&encoder, CBC_CAST_I8),
            cbc_encode_cast_to(&encoder, CBC_CAST_I8),
            cbc_encode_freg(&encoder, 3),
            cbc_encode_freg(&encoder, 4),
        };
        cbc_emit_cast_freg_freg(&segment, CBC_CAST_I8, CBC_CAST_I8, 3, 4);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_CAST_FREG_FREG, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_cast_from(&encoder, CBC_CAST_I8),
            cbc_encode_cast_to(&encoder, CBC_CAST_I8),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_ireg(&encoder, 4),
        };
        cbc_emit_checked_cast_ireg_ireg(&segment, CBC_CAST_I8, CBC_CAST_I8, 3, 4);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_CHECKED_CAST_IREG_IREG, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_cast_from(&encoder, CBC_CAST_I8),
            cbc_encode_cast_to(&encoder, CBC_CAST_I8),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_freg(&encoder, 4),
        };
        cbc_emit_checked_cast_ireg_freg(&segment, CBC_CAST_I8, CBC_CAST_I8, 3, 4);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_CHECKED_CAST_IREG_FREG, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_branch_op(&encoder, CBC_BRANCH_EQ),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_label(&encoder, "done"),
        };
        cbc_emit_bcc32_ireg(&segment, CBC_BRANCH_EQ, 2, 3, "done");
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_BCC32_IREG, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_branch_op(&encoder, CBC_BRANCH_EQ),
            cbc_encode_freg(&encoder, 2),
            cbc_encode_freg(&encoder, 3),
            cbc_encode_label(&encoder, "done"),
        };
        cbc_emit_bcc32_freg(&segment, CBC_BRANCH_EQ, 2, 3, "done");
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_BCC32_FREG, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_branch_op(&encoder, CBC_BRANCH_EQ),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_ireg(&encoder, 4),
        };
        cbc_emit_scc32_ireg(&segment, CBC_BRANCH_EQ, 2, 3, 4);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_SCC32_IREG, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_branch_op(&encoder, CBC_BRANCH_EQ),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_freg(&encoder, 3),
            cbc_encode_freg(&encoder, 4),
        };
        cbc_emit_scc32_freg(&segment, CBC_BRANCH_EQ, 2, 3, 4);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_SCC32_FREG, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_branch_op(&encoder, CBC_BRANCH_EQ),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_int_immediate(&encoder, -7),
            cbc_encode_label(&encoder, "done"),
        };
        cbc_emit_bcc32i(&segment, CBC_BRANCH_EQ, 2, -7, "done");
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_BCC32I, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_branch_op(&encoder, CBC_BRANCH_EQ),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_int_immediate(&encoder, -7),
        };
        cbc_emit_scc32i(&segment, CBC_BRANCH_EQ, 2, 3, -7);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_SCC32I, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_branch_op(&encoder, CBC_BRANCH_EQ),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_label(&encoder, "done"),
        };
        cbc_emit_bcc64_ireg(&segment, CBC_BRANCH_EQ, 2, 3, "done");
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_BCC64_IREG, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_branch_op(&encoder, CBC_BRANCH_EQ),
            cbc_encode_freg(&encoder, 2),
            cbc_encode_freg(&encoder, 3),
            cbc_encode_label(&encoder, "done"),
        };
        cbc_emit_bcc64_freg(&segment, CBC_BRANCH_EQ, 2, 3, "done");
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_BCC64_FREG, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_branch_op(&encoder, CBC_BRANCH_EQ),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_ireg(&encoder, 4),
        };
        cbc_emit_scc64_ireg(&segment, CBC_BRANCH_EQ, 2, 3, 4);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_SCC64_IREG, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_branch_op(&encoder, CBC_BRANCH_EQ),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_freg(&encoder, 3),
            cbc_encode_freg(&encoder, 4),
        };
        cbc_emit_scc64_freg(&segment, CBC_BRANCH_EQ, 2, 3, 4);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_SCC64_FREG, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_branch_op(&encoder, CBC_BRANCH_EQ),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_int_immediate(&encoder, -7),
            cbc_encode_label(&encoder, "done"),
        };
        cbc_emit_bcc64i(&segment, CBC_BRANCH_EQ, 2, -7, "done");
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_BCC64I, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_branch_op(&encoder, CBC_BRANCH_EQ),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_int_immediate(&encoder, -7),
        };
        cbc_emit_scc64i(&segment, CBC_BRANCH_EQ, 2, 3, -7);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_SCC64I, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_branch_op(&encoder, CBC_BRANCH_EQ),
            cbc_encode_freg(&encoder, 2),
            cbc_encode_freg(&encoder, 3),
            cbc_encode_label(&encoder, "done"),
        };
        cbc_emit_bcc16(&segment, CBC_BRANCH_EQ, 2, 3, "done");
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_BCC16, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_branch_op(&encoder, CBC_BRANCH_EQ),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_freg(&encoder, 3),
            cbc_encode_freg(&encoder, 4),
        };
        cbc_emit_scc16(&segment, CBC_BRANCH_EQ, 2, 3, 4);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_SCC16, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_load_access_kind(&encoder, CBC_LOAD_U8),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_ireg(&encoder, 4),
        };
        cbc_emit_load_array_ireg(&segment, CBC_LOAD_U8, 2, 3, 4);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_LOAD_ARRAY_IREG, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_load_access_kind(&encoder, CBC_LOAD_U8),
            cbc_encode_freg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_ireg(&encoder, 4),
        };
        cbc_emit_load_array_freg(&segment, CBC_LOAD_U8, 2, 3, 4);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_LOAD_ARRAY_FREG, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_load_access_kind(&encoder, CBC_LOAD_U8),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_int_immediate(&encoder, -7),
        };
        cbc_emit_load_raw_memory_ireg(&segment, CBC_LOAD_U8, 2, 3, -7);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_LOAD_RAW_MEMORY_IREG, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_load_access_kind(&encoder, CBC_LOAD_U8),
            cbc_encode_freg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_int_immediate(&encoder, -7),
        };
        cbc_emit_load_raw_memory_freg(&segment, CBC_LOAD_U8, 2, 3, -7);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_LOAD_RAW_MEMORY_FREG, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_load_access_kind(&encoder, CBC_LOAD_U8),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_int_immediate(&encoder, -7),
        };
        cbc_emit_load_tail_param_ireg(&segment, CBC_LOAD_U8, 2, 3, -7);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_LOAD_TAIL_PARAM_IREG, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_load_access_kind(&encoder, CBC_LOAD_U8),
            cbc_encode_freg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_int_immediate(&encoder, -7),
        };
        cbc_emit_load_tail_param_freg(&segment, CBC_LOAD_U8, 2, 3, -7);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_LOAD_TAIL_PARAM_FREG, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_load_access_kind(&encoder, CBC_LOAD_U8),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_operand(&encoder, CBC_OPERAND_UNTYPED_SLOT, cbc_encode_intern_inum(&encoder, 3)),
        };
        cbc_emit_load_untyped_ireg(&segment, CBC_LOAD_U8, 2, 3);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_LOAD_UNTYPED_IREG, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_load_access_kind(&encoder, CBC_LOAD_U8),
            cbc_encode_freg(&encoder, 2),
            cbc_encode_operand(&encoder, CBC_OPERAND_UNTYPED_SLOT, cbc_encode_intern_inum(&encoder, 3)),
        };
        cbc_emit_load_untyped_freg(&segment, CBC_LOAD_U8, 2, 3);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_LOAD_UNTYPED_FREG, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_store_access_kind(&encoder, CBC_STORE_8),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_ireg(&encoder, 4),
        };
        cbc_emit_store_array_ireg(&segment, CBC_STORE_8, 2, 3, 4);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_STORE_ARRAY_IREG, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_store_access_kind(&encoder, CBC_STORE_8),
            cbc_encode_freg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_ireg(&encoder, 4),
        };
        cbc_emit_store_array_freg(&segment, CBC_STORE_8, 2, 3, 4);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_STORE_ARRAY_FREG, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_store_access_kind(&encoder, CBC_STORE_8),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_int_immediate(&encoder, -7),
        };
        cbc_emit_store_raw_memory_ireg(&segment, CBC_STORE_8, 2, 3, -7);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_STORE_RAW_MEMORY_IREG, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_store_access_kind(&encoder, CBC_STORE_8),
            cbc_encode_freg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_int_immediate(&encoder, -7),
        };
        cbc_emit_store_raw_memory_freg(&segment, CBC_STORE_8, 2, 3, -7);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_STORE_RAW_MEMORY_FREG, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_store_access_kind(&encoder, CBC_STORE_8),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_operand(&encoder, CBC_OPERAND_UNTYPED_SLOT, cbc_encode_intern_inum(&encoder, 3)),
        };
        cbc_emit_store_untyped_ireg(&segment, CBC_STORE_8, 2, 3);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_STORE_UNTYPED_IREG, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_store_access_kind(&encoder, CBC_STORE_8),
            cbc_encode_freg(&encoder, 2),
            cbc_encode_operand(&encoder, CBC_OPERAND_UNTYPED_SLOT, cbc_encode_intern_inum(&encoder, 3)),
        };
        cbc_emit_store_untyped_freg(&segment, CBC_STORE_8, 2, 3);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_STORE_UNTYPED_FREG, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_return_op(&encoder, CBC_RETURN_RET32),
            cbc_encode_ireg(&encoder, 2),
        };
        cbc_emit_return_ireg(&segment, CBC_RETURN_RET32, 2);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_RETURN_IREG, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_return_op(&encoder, CBC_RETURN_RET32),
            cbc_encode_freg(&encoder, 2),
        };
        cbc_emit_return_freg(&segment, CBC_RETURN_RET32, 2);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_RETURN_FREG, operands, 2));
        index++;
    }
    {
        cbc_emit_nop(&segment);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_NOP, nullptr, 0));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
        };
        cbc_emit_mov_ref(&segment, 1, 2);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_MOV_REF, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
        };
        cbc_emit_mov_bp_local(&segment, 1);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_MOV_BP_LOCAL, operands, 1));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
        };
        cbc_emit_mov_bp(&segment, 1);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_MOV_BP, operands, 1));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_label(&encoder, "done"),
        };
        cbc_emit_jump(&segment, "done");
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_JUMP, operands, 1));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
        };
        cbc_emit_null_check(&segment, 1);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_NULL_CHECK, operands, 1));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
        };
        cbc_emit_divisor_check(&segment, 1);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_DIVISOR_CHECK, operands, 1));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
        };
        cbc_emit_catch(&segment, 1);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_CATCH, operands, 1));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
        };
        cbc_emit_throw(&segment, 1);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_THROW, operands, 1));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_operand(&encoder, CBC_OPERAND_SIGNATURE, payload),
        };
        cbc_emit_spawn(&segment, 1, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_SPAWN, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_operand(&encoder, CBC_OPERAND_SIGNATURE, payload),
        };
        cbc_emit_spawn_future(&segment, 1, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_SPAWN_FUTURE, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_operand(&encoder, CBC_OPERAND_SIGNATURE, payload),
        };
        cbc_emit_new_obj(&segment, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_NEW_OBJ, operands, 1));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_operand(&encoder, CBC_OPERAND_SIGNATURE, payload),
        };
        cbc_emit_new_obj_generic(&segment, 1, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_NEW_OBJ_GENERIC, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_operand(&encoder, CBC_OPERAND_SIGNATURE, payload),
        };
        cbc_emit_new_closure(&segment, 1, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_NEW_CLOSURE, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_operand(&encoder, CBC_OPERAND_SIGNATURE, payload),
        };
        cbc_emit_new_closure_generic(&segment, 1, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_NEW_CLOSURE_GENERIC, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_operand(&encoder, CBC_OPERAND_SIGNATURE, payload),
        };
        cbc_emit_load_type_info_sig(&segment, 1, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_LOAD_TYPE_INFO_SIG, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_operand(&encoder, CBC_OPERAND_SIGNATURE, payload),
        };
        cbc_emit_load_type_info_generic(&segment, 1, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_LOAD_TYPE_INFO_GENERIC, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_int_immediate(&encoder, -7),
            cbc_encode_ireg(&encoder, 3),
        };
        cbc_emit_type_arg(&segment, 1, -7, 3);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_TYPE_ARG, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_operand(&encoder, CBC_OPERAND_SIGNATURE, payload),
        };
        cbc_emit_box_ireg(&segment, 1, 2, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_BOX_IREG, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_freg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_operand(&encoder, CBC_OPERAND_SIGNATURE, payload),
        };
        cbc_emit_box_freg(&segment, 1, 2, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_BOX_FREG, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_operand(&encoder, CBC_OPERAND_SIGNATURE, payload),
        };
        cbc_emit_box_rec(&segment, 1, 2, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_BOX_REC, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_operand(&encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(&encoder, 3)),
            cbc_encode_ireg(&encoder, 2),
        };
        cbc_emit_box_typed(&segment, 3, 2);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_BOX_TYPED, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
        };
        cbc_emit_box_generic(&segment, 1, 2, 3);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_BOX_GENERIC, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_operand(&encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(&encoder, 3)),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
        };
        cbc_emit_box_typed_generic(&segment, 3, 2, 3);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_BOX_TYPED_GENERIC, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_operand(&encoder, CBC_OPERAND_SIGNATURE, payload),
        };
        cbc_emit_unbox_ireg(&segment, 1, 2, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_UNBOX_IREG, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_freg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_operand(&encoder, CBC_OPERAND_SIGNATURE, payload),
        };
        cbc_emit_unbox_freg(&segment, 1, 2, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_UNBOX_FREG, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_operand(&encoder, CBC_OPERAND_SIGNATURE, payload),
        };
        cbc_emit_unbox_rec(&segment, 1, 2, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_UNBOX_REC, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_operand(&encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(&encoder, 3)),
            cbc_encode_ireg(&encoder, 2),
        };
        cbc_emit_unbox_typed(&segment, 3, 2);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_UNBOX_TYPED, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
            cbc_encode_ireg(&encoder, 3),
        };
        cbc_emit_offset(&segment, 1, payload, 3);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_OFFSET, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
            cbc_encode_ireg(&encoder, 3),
        };
        cbc_emit_add_offset(&segment, 1, payload, 3);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_ADD_OFFSET, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_operand(&encoder, CBC_OPERAND_SIGNATURE, payload),
        };
        cbc_emit_tag_generic(&segment, 1, 2, 3, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_TAG_GENERIC, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_operand(&encoder, CBC_OPERAND_TYPE_INFOS, payload),
            cbc_encode_operand(&encoder, CBC_OPERAND_SIGNATURE, payload),
        };
        cbc_emit_payload_generic(&segment, 1, 2, payload, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_PAYLOAD_GENERIC, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_operand(&encoder, CBC_OPERAND_SIGNATURE, payload),
        };
        cbc_emit_new_none_generic(&segment, 1, 2, 3, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_NEW_NONE_GENERIC, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_operand(&encoder, CBC_OPERAND_TYPE_INFOS, payload),
            cbc_encode_operand(&encoder, CBC_OPERAND_SIGNATURE, payload),
        };
        cbc_emit_new_some_generic(&segment, 1, 2, payload, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_NEW_SOME_GENERIC, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
        };
        cbc_emit_assign_generic(&segment, 1, 2, 3);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_ASSIGN_GENERIC, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
        };
        cbc_emit_instance_of_generic(&segment, 1, 2, 3);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_INSTANCE_OF_GENERIC, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_operand(&encoder, CBC_OPERAND_METHOD, payload),
            cbc_encode_operand(&encoder, CBC_OPERAND_ARGUMENTS, payload),
        };
        cbc_emit_call_direct(&segment, payload, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_CALL_DIRECT, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_operand(&encoder, CBC_OPERAND_METHOD, payload),
            cbc_encode_operand(&encoder, CBC_OPERAND_ARGUMENTS, payload),
        };
        cbc_emit_call_virt(&segment, payload, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_CALL_VIRT, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_operand(&encoder, CBC_OPERAND_METHOD, payload),
            cbc_encode_operand(&encoder, CBC_OPERAND_ARGUMENTS, payload),
        };
        cbc_emit_call_interf(&segment, payload, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_CALL_INTERF, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_operand(&encoder, CBC_OPERAND_METHOD, payload),
            cbc_encode_operand(&encoder, CBC_OPERAND_ARGUMENTS, payload),
        };
        cbc_emit_call_interf_generic(&segment, payload, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_CALL_INTERF_GENERIC, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_operand(&encoder, CBC_OPERAND_SIGNATURE, payload),
            cbc_encode_operand(&encoder, CBC_OPERAND_ARGUMENTS, payload),
        };
        cbc_emit_call_closure(&segment, payload, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_CALL_CLOSURE, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_operand(&encoder, CBC_OPERAND_SIGNATURE, payload),
            cbc_encode_operand(&encoder, CBC_OPERAND_ARGUMENTS, payload),
        };
        cbc_emit_call_closure_generic(&segment, payload, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_CALL_CLOSURE_GENERIC, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_operand(&encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(&encoder, 3)),
        };
        cbc_emit_prepare_record(&segment, 3);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_PREPARE_RECORD, operands, 1));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_operand(&encoder, CBC_OPERAND_SIGNATURE, payload),
        };
        cbc_emit_type_size_sig(&segment, 1, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_TYPE_SIZE_SIG, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_operand(&encoder, CBC_OPERAND_SIGNATURE, payload),
        };
        cbc_emit_type_align_sig(&segment, 1, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_TYPE_ALIGN_SIG, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
        };
        cbc_emit_type_size(&segment, 1, 2);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_TYPE_SIZE, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
        };
        cbc_emit_type_align(&segment, 1, 2);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_TYPE_ALIGN, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_operand(&encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(&encoder, 3)),
        };
        cbc_emit_load_stack_rec(&segment, 1, 3);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_LOAD_STACK_REC, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_operand(&encoder, CBC_OPERAND_SIGNATURE, payload),
        };
        cbc_emit_new_array(&segment, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_NEW_ARRAY, operands, 1));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
        };
        cbc_emit_new_array_generic(&segment, 1);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_NEW_ARRAY_GENERIC, operands, 1));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
        };
        cbc_emit_load_type_info_obj(&segment, 1, 2);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_LOAD_TYPE_INFO_OBJ, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_operand(&encoder, CBC_OPERAND_SIGNATURE, payload),
        };
        cbc_emit_instance_of(&segment, 1, 2, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_INSTANCE_OF, operands, 3));
        index++;
    }
    {
        cbc_emit_gc_point(&segment);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_GC_POINT, nullptr, 0));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_operand(&encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(&encoder, 3)),
            cbc_encode_operand(&encoder, CBC_OPERAND_STRING, payload),
        };
        cbc_emit_init_string(&segment, 3, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_INIT_STRING, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
        };
        cbc_emit_array_length(&segment, 1, 2);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_ARRAY_LENGTH, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
        };
        cbc_emit_array_index_check(&segment, 1, 2);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_ARRAY_INDEX_CHECK, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_int_immediate(&encoder, -7),
            cbc_encode_operand(&encoder, CBC_OPERAND_UNTYPED_SLOT, cbc_encode_intern_inum(&encoder, 3)),
        };
        cbc_emit_store_untyped_imm(&segment, -7, 3);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_STORE_UNTYPED_IMM, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_operand(&encoder, CBC_OPERAND_BITFIELD, payload),
        };
        cbc_emit_bfx(&segment, 1, 2, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_BFX, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
        };
        cbc_emit_atomic_load(&segment, 1, 2, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_ATOMIC_LOAD, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
        };
        cbc_emit_atomic_store(&segment, 1, 2, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_ATOMIC_STORE, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_operand(&encoder, CBC_OPERAND_LOCATION, payload),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_ireg(&encoder, 4),
        };
        cbc_emit_cas(&segment, 1, payload, 3, 4);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_CAS, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
        };
        cbc_emit_lea(&segment, 1, 2, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_LEA, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
        };
        cbc_emit_lea_static(&segment, 1, 2, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_LEA_STATIC, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
        };
        cbc_emit_lea_generic(&segment, 1, 2, 3, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_LEA_GENERIC, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
        };
        cbc_emit_lea_box(&segment, 1, 2);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_LEA_BOX, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_operand(&encoder, CBC_OPERAND_LOCATION, payload),
            cbc_encode_operand(&encoder, CBC_OPERAND_LOCATION, payload),
            cbc_encode_operand(&encoder, CBC_OPERAND_SIGNATURE, payload),
        };
        cbc_emit_copy(&segment, payload, payload, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_COPY, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_operand(&encoder, CBC_OPERAND_LOCATION, payload),
            cbc_encode_operand(&encoder, CBC_OPERAND_LOCATION, payload),
            cbc_encode_ireg(&encoder, 3),
        };
        cbc_emit_copy_generic(&segment, payload, payload, 3);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_COPY_GENERIC, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_operand(&encoder, CBC_OPERAND_SIGNATURE, payload),
        };
        cbc_emit_index(&segment, 1, 2, 3, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_INDEX, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_ireg(&encoder, 4),
        };
        cbc_emit_index_generic(&segment, 1, 2, 3, 4);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_INDEX_GENERIC, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_int_immediate(&encoder, -7),
            cbc_encode_ireg(&encoder, 4),
        };
        cbc_emit_const_index_generic(&segment, 1, 2, -7, 4);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_CONST_INDEX_GENERIC, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
        };
        cbc_emit_zero_value_ireg(&segment, 1, 2);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_ZERO_VALUE_IREG, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_freg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
        };
        cbc_emit_zero_value_freg(&segment, 1, 2);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_ZERO_VALUE_FREG, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_operand(&encoder, CBC_OPERAND_METHOD, payload),
        };
        cbc_emit_lea_cforeign(&segment, 1, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_LEA_CFOREIGN, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_operand(&encoder, CBC_OPERAND_METHOD, payload),
            cbc_encode_operand(&encoder, CBC_OPERAND_ARGUMENTS, payload),
        };
        cbc_emit_call_indirect(&segment, 1, payload, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_CALL_INDIRECT, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
        };
        cbc_emit_atomic_swap(&segment, 1, 2, 3, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_ATOMIC_SWAP, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
        };
        cbc_emit_atomic_fetch_add(&segment, 1, 2, 3, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_ATOMIC_FETCH_ADD, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
        };
        cbc_emit_atomic_fetch_sub(&segment, 1, 2, 3, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_ATOMIC_FETCH_SUB, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
        };
        cbc_emit_atomic_fetch_and(&segment, 1, 2, 3, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_ATOMIC_FETCH_AND, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
        };
        cbc_emit_atomic_fetch_or(&segment, 1, 2, 3, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_ATOMIC_FETCH_OR, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
        };
        cbc_emit_atomic_fetch_xor(&segment, 1, 2, 3, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_ATOMIC_FETCH_XOR, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
        };
        cbc_emit_ld_ireg(&segment, 1, 2, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_LD_IREG, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_freg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
        };
        cbc_emit_ld_freg(&segment, 1, 2, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_LD_FREG, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
        };
        cbc_emit_ld_static_ireg(&segment, 1, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_LD_STATIC_IREG, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_freg(&encoder, 1),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
        };
        cbc_emit_ld_static_freg(&segment, 1, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_LD_STATIC_FREG, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_operand(&encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(&encoder, 3)),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
        };
        cbc_emit_ld_typed_ireg(&segment, 1, 3, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_LD_TYPED_IREG, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_freg(&encoder, 1),
            cbc_encode_operand(&encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(&encoder, 3)),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
        };
        cbc_emit_ld_typed_freg(&segment, 1, 3, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_LD_TYPED_FREG, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
        };
        cbc_emit_ld_derived_ireg(&segment, 1, 2, 3, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_LD_DERIVED_IREG, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_freg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
        };
        cbc_emit_ld_derived_freg(&segment, 1, 2, 3, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_LD_DERIVED_FREG, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_operand(&encoder, CBC_OPERAND_LOCATION, payload),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
        };
        cbc_emit_ld_generic_ireg(&segment, 1, payload, 3, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_LD_GENERIC_IREG, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_freg(&encoder, 1),
            cbc_encode_operand(&encoder, CBC_OPERAND_LOCATION, payload),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
        };
        cbc_emit_ld_generic_freg(&segment, 1, payload, 3, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_LD_GENERIC_FREG, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
        };
        cbc_emit_st_ireg(&segment, 1, 2, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_ST_IREG, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_freg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
        };
        cbc_emit_st_freg(&segment, 1, 2, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_ST_FREG, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
        };
        cbc_emit_st_static_ireg(&segment, 1, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_ST_STATIC_IREG, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_freg(&encoder, 1),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
        };
        cbc_emit_st_static_freg(&segment, 1, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_ST_STATIC_FREG, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_operand(&encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(&encoder, 3)),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
        };
        cbc_emit_st_typed_ireg(&segment, 1, 3, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_ST_TYPED_IREG, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_freg(&encoder, 1),
            cbc_encode_operand(&encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(&encoder, 3)),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
        };
        cbc_emit_st_typed_freg(&segment, 1, 3, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_ST_TYPED_FREG, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
        };
        cbc_emit_st_derived_ireg(&segment, 1, 2, 3, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_ST_DERIVED_IREG, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_freg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
        };
        cbc_emit_st_derived_freg(&segment, 1, 2, 3, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_ST_DERIVED_FREG, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_operand(&encoder, CBC_OPERAND_LOCATION, payload),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
        };
        cbc_emit_st_generic_ireg(&segment, 1, payload, 3, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_ST_GENERIC_IREG, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_freg(&encoder, 1),
            cbc_encode_operand(&encoder, CBC_OPERAND_LOCATION, payload),
            cbc_encode_ireg(&encoder, 3),
            cbc_encode_operand(&encoder, CBC_OPERAND_FIELD, payload),
        };
        cbc_emit_st_generic_freg(&segment, 1, payload, 3, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_ST_GENERIC_FREG, operands, 4));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_operand(&encoder, CBC_OPERAND_SIGNATURE, payload),
        };
        cbc_emit_copy_local(&segment, 1, 2, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_COPY_LOCAL, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
        };
        cbc_emit_copy_local_generic(&segment, 1, 2, 3);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_COPY_LOCAL_GENERIC, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_operand(&encoder, CBC_OPERAND_LOCATION, payload),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_operand(&encoder, CBC_OPERAND_SIGNATURE, payload),
        };
        cbc_emit_copy_from_local(&segment, payload, 2, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_COPY_FROM_LOCAL, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_operand(&encoder, CBC_OPERAND_LOCATION, payload),
            cbc_encode_ireg(&encoder, 2),
            cbc_encode_ireg(&encoder, 3),
        };
        cbc_emit_copy_from_local_generic(&segment, payload, 2, 3);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_COPY_FROM_LOCAL_GENERIC, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_operand(&encoder, CBC_OPERAND_LOCATION, payload),
            cbc_encode_operand(&encoder, CBC_OPERAND_SIGNATURE, payload),
        };
        cbc_emit_copy_to_local(&segment, 1, payload, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_COPY_TO_LOCAL, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_ireg(&encoder, 1),
            cbc_encode_operand(&encoder, CBC_OPERAND_LOCATION, payload),
            cbc_encode_ireg(&encoder, 3),
        };
        cbc_emit_copy_to_local_generic(&segment, 1, payload, 3);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_COPY_TO_LOCAL_GENERIC, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_operand(&encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(&encoder, 3)),
            cbc_encode_operand(&encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(&encoder, 3)),
        };
        cbc_emit_copy_type_slot(&segment, 3, 3);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_COPY_TYPE_SLOT, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_operand(&encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(&encoder, 3)),
            cbc_encode_operand(&encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(&encoder, 3)),
            cbc_encode_ireg(&encoder, 3),
        };
        cbc_emit_copy_type_slot_generic(&segment, 3, 3, 3);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_COPY_TYPE_SLOT_GENERIC, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_operand(&encoder, CBC_OPERAND_LOCATION, payload),
            cbc_encode_operand(&encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(&encoder, 3)),
        };
        cbc_emit_copy_from_type_slot(&segment, payload, 3);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_COPY_FROM_TYPE_SLOT, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_operand(&encoder, CBC_OPERAND_LOCATION, payload),
            cbc_encode_operand(&encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(&encoder, 3)),
            cbc_encode_ireg(&encoder, 3),
        };
        cbc_emit_copy_from_type_slot_generic(&segment, payload, 3, 3);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_COPY_FROM_TYPE_SLOT_GENERIC, operands, 3));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_operand(&encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(&encoder, 3)),
            cbc_encode_operand(&encoder, CBC_OPERAND_LOCATION, payload),
        };
        cbc_emit_copy_to_type_slot(&segment, 3, payload);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_COPY_TO_TYPE_SLOT, operands, 2));
        index++;
    }
    {
        Entity operands[] = {
            cbc_encode_operand(&encoder, CBC_OPERAND_TYPED_SLOT, cbc_encode_intern_inum(&encoder, 3)),
            cbc_encode_operand(&encoder, CBC_OPERAND_LOCATION, payload),
            cbc_encode_ireg(&encoder, 3),
        };
        cbc_emit_copy_to_type_slot_generic(&segment, 3, payload, 3);
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_COPY_TO_TYPE_SLOT_GENERIC, operands, 3));
        index++;
    }
    {
        Entity operand = cbc_encode_label(&encoder, "done");
        cbc_emit_bind(&segment, "done");
        expected.push_back(cbc_encode_instruction(&encoder, CBC_INSTR_BIND, &operand, 1));
        index++;
    }
    EXPECT_EQ(static_cast<uint32_t>(CBC_INSTR_COUNT), index);
    EXPECT_EQ(index, cbc_segment_instruction_count(&segment));
    EXPECT_EQ(
        cbc_encode_cons_segment(&encoder, cbc_encode_list(&encoder, expected.data(), expected.size())),
        cbc_segment_finish(&segment)
    );
}

TEST_F(SegmentTest, EmptyAndRepeatedSnapshotsAreStable)
{
    Entity empty = cbc_segment_finish(&segment);
    EXPECT_EQ(0u, cbc_segment_instruction_count(&segment));
    EXPECT_EQ(cbc_encode_cons_segment(&encoder, cbc_encode_list(&encoder, nullptr, 0)), empty);
    EXPECT_EQ(empty, cbc_segment_finish(&segment));
    cbc_emit_nop(&segment);
    Entity first = cbc_segment_finish(&segment);
    EXPECT_EQ(first, cbc_segment_finish(&segment));
    cbc_segment_clear(&segment);
    EXPECT_EQ(empty, cbc_segment_finish(&segment));
    cbc_emit_gc_point(&segment);
    EXPECT_NE(first, cbc_segment_finish(&segment));
    Entity nop = cbc_encode_instruction(&encoder, CBC_INSTR_NOP, nullptr, 0);
    EXPECT_EQ(cbc_encode_cons_segment(&encoder, cbc_encode_list(&encoder, &nop, 1)), first);
}

TEST_F(SegmentTest, GrowthPreservesOrderDuplicatesAndIndependentBuilders)
{
    CbcSegment other {};
    cbc_segment_init(&other, &encoder);
    Entity expected[257];
    for (uint32_t index = 0; index < 257; index++) {
        cbc_emit_movi(&segment, CBC_WIDTH_64, 1, index % 3);
        Entity operands[] = { cbc_encode_integer_width(&encoder, CBC_WIDTH_64),
                              cbc_encode_ireg(&encoder, 1),
                              cbc_encode_int_immediate(&encoder, index % 3) };
        expected[index]   = cbc_encode_instruction(&encoder, CBC_INSTR_MOVI, operands, 3);
        EXPECT_EQ(0u, cbc_segment_instruction_count(&other));
    }
    EXPECT_EQ(expected[0], expected[3]);
    EXPECT_EQ(
        cbc_encode_cons_segment(&encoder, cbc_encode_list(&encoder, expected, 257)), cbc_segment_finish(&segment)
    );
    cbc_emit_movi(&other, CBC_WIDTH_64, 1, 0);
    EXPECT_EQ(cbc_encode_cons_segment(&encoder, cbc_encode_list(&encoder, expected, 1)), cbc_segment_finish(&other));
    EXPECT_EQ(257u, cbc_segment_instruction_count(&segment));
    EXPECT_EQ(1u, cbc_segment_instruction_count(&other));
}

TEST_F(SegmentTest, EmittedSegmentValidatesWithIndependentPasses)
{
    cbc_emit_movi(&segment, CBC_WIDTH_64, 1, INT64_MIN);
    cbc_emit_commoni(&segment, CBC_COMMON_ADD, CBC_WIDTH_64, 2, 1, INT64_MAX);
    cbc_emit_funary(&segment, CBC_FUNARY_SQRT, CBC_WIDTH_32, 0, 1);
    cbc_emit_fbin(&segment, CBC_FBIN_ADD, CBC_WIDTH_32, 0, 0, 1);
    cbc_emit_jump(&segment, "done");
    cbc_emit_nop(&segment);
    cbc_emit_bind(&segment, "done");
    cbc_emit_return_ireg(&segment, CBC_RETURN_RET64, 2);
    Entity result = cbc_segment_finish(&segment);
    EXPECT_EQ(EXPR_VALID, expr_validate(&encoder.exprs_universe, result, nullptr, nullptr, nullptr));
    EXPECT_EQ(CBC_VALID, cbc_validate(&encoder.exprs_universe, result, nullptr, nullptr));
}

TEST_F(SegmentTest, CompoundPayloadsAreWrapped)
{
    Entity values[]  = { cbc_encode_ireg(&encoder, 1), cbc_encode_freg(&encoder, 2) };
    Entity arguments = cbc_encode_list(&encoder, values, 2);
    Entity empty     = cbc_encode_list(&encoder, nullptr, 0);
    Entity signature = cbc_encode_cons_typesig(&encoder, CBC_TYPE_I32, empty);
    cbc_emit_call_closure(&segment, signature, arguments);
    Entity operands[] = { cbc_encode_operand(&encoder, CBC_OPERAND_SIGNATURE, signature),
                          cbc_encode_operand(&encoder, CBC_OPERAND_ARGUMENTS, arguments) };
    Entity expected[] = { cbc_encode_instruction(&encoder, CBC_INSTR_CALL_CLOSURE, operands, 2), 0 };
    EXPECT_EQ(cbc_encode_cons_segment(&encoder, cbc_encode_list(&encoder, expected, 1)), cbc_segment_finish(&segment));
    cbc_emit_call_interf_generic(&segment, signature, arguments);
    Entity generic[] = { cbc_encode_operand(&encoder, CBC_OPERAND_METHOD, signature),
                         cbc_encode_operand(&encoder, CBC_OPERAND_ARGUMENTS, arguments) };
    expected[1]      = cbc_encode_instruction(&encoder, CBC_INSTR_CALL_INTERF_GENERIC, generic, 2);
    EXPECT_EQ(cbc_encode_cons_segment(&encoder, cbc_encode_list(&encoder, expected, 2)), cbc_segment_finish(&segment));
}

TEST_F(SegmentTest, LabelsPermitForwardBackwardAndRepeatedReferences)
{
    cbc_emit_jump(&segment, "end");
    cbc_emit_bind(&segment, "start");
    cbc_emit_bcc32i(&segment, CBC_BRANCH_EQ, 1, 0, "end");
    cbc_emit_jump(&segment, "start");
    cbc_emit_bind(&segment, "end");
    cbc_emit_jump(&segment, "end");
    Entity root = cbc_segment_finish(&segment);
    EXPECT_EQ(EXPR_VALID, expr_validate(&encoder.exprs_universe, root, nullptr, nullptr, nullptr));
    EXPECT_EQ(CBC_VALID, cbc_validate(&encoder.exprs_universe, root, nullptr, nullptr));
}

TEST_F(SegmentTest, DuplicateBindingsAndMissingTargetsReportLabelLocations)
{
    cbc_emit_bind(&segment, "same");
    cbc_emit_bind(&segment, "same");
    cbc_emit_jump(&segment, "missing");

    struct State {
        unsigned duplicates = 0;
        unsigned missing    = 0;
    } state;

    CbcValidationVisitor visitor {};
    visitor.error = [](void* context, CbcValidationLocation const* location, CbcValidationStatus status) {
        auto* state = static_cast<State*>(context);
        EXPECT_NE(ILLEGAL_ENTITY, location->entity);
        EXPECT_NE(ILLEGAL_ENTITY, location->parent);
        EXPECT_EQ(1u, location->index);
        if (status == CBC_DUPLICATE_LABEL) {
            state->duplicates++;
        } else if (status == CBC_UNBOUND_LABEL) {
            state->missing++;
        } else {
            ADD_FAILURE() << status;
        }
    };
    Entity root = cbc_segment_finish(&segment);
    EXPECT_EQ(CBC_DUPLICATE_LABEL, cbc_validate(&encoder.exprs_universe, root, &visitor, &state));
    EXPECT_EQ(1u, state.duplicates);
    EXPECT_EQ(1u, state.missing);
}

TEST_F(SegmentTest, LabelNamesAreScopedToEachMethod)
{
    auto makeMethod = [&](char const* name, bool bind, bool jump) {
        CbcSegment body {};
        cbc_segment_init(&body, &encoder);
        if (bind) {
            cbc_emit_bind(&body, "local");
        }
        if (jump) {
            cbc_emit_jump(&body, "local");
        }
        Entity empty = cbc_encode_list(&encoder, nullptr, 0);
        Entity zero  = cbc_encode_intern_inum(&encoder, 0);
        Entity code  = cbc_encode_cons_method_code(
            &encoder, cbc_segment_finish(&body), zero, zero, zero, zero, zero, empty, empty
        );
        Entity signature = cbc_encode_cons_typesig(&encoder, CBC_TYPE_I32, empty);
        return cbc_encode_cons_method_def(
            &encoder,
            cbc_encode_intern_string(&encoder, name, 1),
            cbc_encode_intern_string(&encoder, "T", 1),
            signature,
            code,
            empty,
            cbc_none(&encoder),
            cbc_none(&encoder),
            cbc_none(&encoder),
            zero
        );
    };
    auto makeType = [&](Entity first, Entity second) {
        Entity methods[] = { first, second };
        Entity empty     = cbc_encode_list(&encoder, nullptr, 0);
        return cbc_encode_cons_type_def(
            &encoder,
            cbc_encode_intern_string(&encoder, "T", 1),
            cbc_none(&encoder),
            cbc_encode_list(&encoder, methods, 2),
            empty,
            empty,
            cbc_encode_intern_inum(&encoder, 0),
            cbc_encode_tag(&encoder, CBC_ENUM_NOT_ENUM),
            empty,
            empty
        );
    };
    Entity valid = makeType(makeMethod("a", true, true), makeMethod("b", true, true));
    EXPECT_EQ(EXPR_VALID, expr_validate(&encoder.exprs_universe, valid, nullptr, nullptr, nullptr));
    EXPECT_EQ(CBC_VALID, cbc_validate(&encoder.exprs_universe, valid, nullptr, nullptr));
    Entity invalid = makeType(makeMethod("c", true, false), makeMethod("d", false, true));
    EXPECT_EQ(CBC_UNBOUND_LABEL, cbc_validate(&encoder.exprs_universe, invalid, nullptr, nullptr));
}

TEST_F(SegmentTest, LabelOperandsRejectNumbersEmptyNamesAndWrongBindArity)
{
    Entity numeric = cbc_encode_operand(&encoder, CBC_OPERAND_LABEL, cbc_encode_intern_inum(&encoder, 3));
    EXPECT_EQ(CBC_INVALID_VALUE, cbc_validate(&encoder.exprs_universe, numeric, nullptr, nullptr));
    Entity empty = cbc_encode_label(&encoder, "");
    EXPECT_EQ(CBC_INVALID_VALUE, cbc_validate(&encoder.exprs_universe, empty, nullptr, nullptr));
    Entity malformed = cbc_encode_instruction(&encoder, CBC_INSTR_BIND, nullptr, 0);
    EXPECT_EQ(CBC_INVALID_ARITY, cbc_validate(&encoder.exprs_universe, malformed, nullptr, nullptr));
    Entity integer = cbc_encode_ireg(&encoder, 1);
    malformed      = cbc_encode_instruction(&encoder, CBC_INSTR_BIND, &integer, 1);
    EXPECT_EQ(CBC_INVALID_OPERAND, cbc_validate(&encoder.exprs_universe, malformed, nullptr, nullptr));
}

TEST_F(SegmentTest, EmissionDoesNotPerformSemanticValidation)
{
    cbc_emit_movi(&segment, CBC_WIDTH_32, 99, 0);
    Entity result = cbc_segment_finish(&segment);
    EXPECT_EQ(EXPR_VALID, expr_validate(&encoder.exprs_universe, result, nullptr, nullptr, nullptr));
    EXPECT_NE(CBC_VALID, cbc_validate(&encoder.exprs_universe, result, nullptr, nullptr));
}

TEST_F(SegmentTest, PublicEmittersReturnVoidAndCountIncludesBindings)
{
    static_assert(std::is_void_v<decltype(cbc_emit_nop(&segment))>);
    static_assert(std::is_void_v<decltype(cbc_emit_bind(&segment, "entry"))>);
    static_assert(std::is_void_v<decltype(cbc_emit_movi(&segment, CBC_WIDTH_64, 1, 0))>);
    EXPECT_EQ(0u, cbc_segment_instruction_count(&segment));
    cbc_emit_bind(&segment, "entry");
    cbc_emit_nop(&segment);
    EXPECT_EQ(2u, cbc_segment_instruction_count(&segment));
    cbc_segment_finish(&segment);
    EXPECT_EQ(2u, cbc_segment_instruction_count(&segment));
    cbc_segment_clear(&segment);
    EXPECT_EQ(0u, cbc_segment_instruction_count(&segment));
}
