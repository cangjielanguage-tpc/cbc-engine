// Kleefication of test/emit_test_advanced.cpp EmitTest.SaturatingBinaryOps_Reg (rewrite-plan.md row
// #7, MERGED COMMIT ORDER step 12): SPOW register form at W32. The engine loop (operations.h) is a
// naive repeated multiply in __int128 with a range check per iteration, so the k-th iteration hands
// the solver a degree-k polynomial. The verdict's shape -- symbolic base, bounded exponent -- was
// tried first and hangs (measured while writing this file: exp pinned to {0, 1, 2} with a free
// symbolic base times out the per-file budget on the base^2 query, the same hang checked_pow.cpp
// documents for CPOW), so per that precedent both operands are pinned to small grids -- every path
// concrete, hence solver-free. The grid keeps the verdict's corner set as concrete values: the base
// 0 / 1 / -1 fast paths (0^0 == 1, 0^k == 0, 1^k == 1, (-1)^k parity), the loop-completing success
// 2^2, and the squaring-time saturation boundary 46340^2 (fits int32) vs 46341^2 (saturates to the
// maximum). The deeper accumulate-time break and its sign-flip corner are sat_pow_acc.cpp's
// territory; the W64 twin of this file (its own squaring boundary) is sat_pow64.cpp -- one width per
// file because the grids are width-specific and file-exclusive (gtest replays every SUITE_INPUT row
// against every test of the file).
//
// The grids are Assumed, not masked, because a masked value would stay symbolic inside the loop
// (checked_imm_pow.cpp lesson). The oracle mirrors the operations.h loop step by step (same fork
// order), and every product stays within __int128 because the loop condition bounds acc before each
// multiply, which keeps UBSan silent on every path.

#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000000},
    {0x0000000000000000, 0x0000000000000001},
    {0x0000000000000000, 0x0000000000000002},
    {0x0000000000000001, 0x0000000000000000},
    {0x0000000000000001, 0x0000000000000001},
    {0x0000000000000001, 0x0000000000000002},
    {0xffffffffffffffff, 0x0000000000000000},
    {0xffffffffffffffff, 0x0000000000000001},
    {0xffffffffffffffff, 0x0000000000000002},
    {0x0000000000000002, 0x0000000000000000},
    {0x0000000000000002, 0x0000000000000001},
    {0x0000000000000002, 0x0000000000000002},
    {0x000000000000b504, 0x0000000000000000},
    {0x000000000000b504, 0x0000000000000001},
    {0x000000000000b504, 0x0000000000000002},
    {0x000000000000b505, 0x0000000000000000},
    {0x000000000000b505, 0x0000000000000001},
    {0x000000000000b505, 0x0000000000000002},
)

static uint32_t SpowOracle32(uint64_t x, uint64_t y)
{
    const int32_t base = INT32(UINT32(x));
    uint32_t exp = UINT32(y);
    if (base == 0) {
        return UINT32(exp == 0 ? 1 : 0);
    }
    if (base == 1) {
        return 1;
    }
    if (base == -1) {
        return UINT32((exp & 1) != 0 ? -1 : 1);
    }
    __int128 acc = 1;
    while (exp != 0 && acc >= INT32_MIN && acc <= INT32_MAX) {
        acc *= base;
        exp--;
    }
    if (acc < INT32_MIN || acc > INT32_MAX) {
        const bool negative = (acc < 0) != (base < 0 && (exp & 1) != 0);
        return UINT32(negative ? INT32_MIN : INT32_MAX);
    }
    return UINT32(static_cast<int32_t>(acc));
}

GENERIC_TEST(Spow32_RegisterForm, x, y)
{
    klee_test::Assume(x == 0 || x == 1 || x == 0xffffffffffffffff || x == 2 || x == 0xb504 || x == 0xb505);
    klee_test::Assume(y == 0 || y == 1 || y == 2);

    Emitter e;
    e.SatBinary(Saturating::SPOW, Width::W32, IReg::IR1, IReg::IR2, IReg::IR3);
    e.Ret();

    auto code = e.Build(heap);
    CHECK_DISASM(code, "0x000: spow.32 IR1 IR2 IR3", "0x003: ret");

    auto res = Interpret(code, U64(0), U64(x), U64(y));
    EXPECT_EQ(res.u32, SpowOracle32(x, y));
}

} // namespace Emitter
} // namespace Cbc
