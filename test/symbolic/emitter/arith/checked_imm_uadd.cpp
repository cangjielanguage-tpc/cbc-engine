// Kleefication of test/emit_test_advanced.cpp EmitTest.CheckedBinaryOps_ImmShort +
// EmitTest.CheckedBinaryOps_ImmWide (rewrite-plan.md rows #9/#10, MERGED COMMIT ORDER step 11):
// the CUADD W32 imm rows (short imm 3 and wide 4096, success and overflow each -- one
// symbolic-imm case covers both, the imm value selects the encode). Only the overflow predicate
// differs from CADD at the same width, so the imm transport itself (12-bit sign extension, wide
// I64 field) is covered symbolically by checked_imm.cpp; this file pins the unsigned carry
// predicate on top of the same plumbing.
//
// It lives in its own file because the harness runs all GENERIC_TESTs of a file sequentially in
// one flow and per-test path counts MULTIPLY across the tests of a file (checked_imm.cpp's 2 x
// 4 x 4 x 4 x 1 = 128 terminal states are its whole budget), and an Assume-free test cannot
// share a file with the grid-Assume files (checked_imm_mul / checked_imm_pow) because every
// SUITE_INPUT row is replayed against every test of the file and must satisfy every Assume.

#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000000},
    {0x0000000000000000, 0x0000000000000800},
    {0xffffffffff000000, 0xffffffff01000000},
    {0xfffffffffffff900, 0x0000000000000700},
)

// carry-check predicate shape from checked_reg2.cpp
static bool IsUAddOverflowOracle32(uint64_t x, uint64_t imm) { return UINT32(x) + UINT32(imm) < UINT32(x); }
static uint32_t CuaddOracle32(uint64_t x, uint64_t imm) { return UINT32(x) + UINT32(imm); }

GENERIC_TEST(Cuadd32_ImmForm, x, imm)
{
    Emitter e;
    e.BinaryImm(Checked::CUADD, Width::W32, IReg::IR1, IReg::IR2, imm & 0xffffffff);
    e.Ret();

    auto code = e.Build(heap);
    const auto exc = InterpretThrows(code, U64(0), U64(x));
    if (IsUAddOverflowOracle32(x, imm & 0xffffffff)) {
        EXPECT_EQ(exc, Interpretation::Type::AddOverflowException);
    } else {
        EXPECT_EQ(exc, Interpretation::Type::Successful);
        EXPECT_EQ(Interpret(code, U64(0), U64(x)).u32, CuaddOracle32(x, imm & 0xffffffff));
    }
}

} // namespace Emitter
} // namespace Cbc
