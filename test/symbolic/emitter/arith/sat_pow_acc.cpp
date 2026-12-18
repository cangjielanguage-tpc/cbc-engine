// Kleefication of test/emit_test_advanced.cpp EmitTest.SaturatingBinaryOps_Reg (rewrite-plan.md row
// #7, MERGED COMMIT ORDER step 12): the SPOW deep-saturation companion to sat_pow.cpp. With the base
// symbolic, the k-th loop iteration hands the solver a degree-k polynomial and cubic queries already
// hang the per-file budget (measured while writing checked_pow.cpp / checked_pow_acc.cpp for CPOW),
// while everything this file covers is pinned and therefore solver-free. The grid is shared by both
// widths (mirroring checked_pow_acc.cpp) and hits the shapes the symbolic file cannot: the
// accumulate-time saturation break (1291^3 leaves int32 after 1291^2 survived; 2^22^3 leaves int64
// after 2^22^2 survived), the negative-base saturation to the minimum (-3^20 leaves the range with an
// even remaining exponent) and the sign-flip corner to the maximum (-3^21 leaves it with an odd one,
// the original 3^100 -> INT64_MAX shape). The exponent stays pinned to {20, 21}: deeper chains repeat
// the same per-iteration break logic, so the tradeoff drops trajectory depth, not semantics.
//
// The grids are Assumed, not masked, because a masked exponent would stay symbolic inside the loop
// (checked_imm_pow.cpp lesson). The oracle mirrors the operations.h loop step by step.

#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x000000000000050b, 0x0000000000000014},
    {0x000000000000050b, 0x0000000000000015},
    {0x0000000000400000, 0x0000000000000014},
    {0x0000000000400000, 0x0000000000000015},
    {0xfffffffffffffffd, 0x0000000000000014},
    {0xfffffffffffffffd, 0x0000000000000015},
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

static uint64_t SpowOracle64(uint64_t x, uint64_t y)
{
    const int64_t base = INT64(x);
    uint64_t exp = y;
    if (base == 0) {
        return UINT64(exp == 0 ? 1 : 0);
    }
    if (base == 1) {
        return 1;
    }
    if (base == -1) {
        return UINT64((exp & 1) != 0 ? -1 : 1);
    }
    __int128 acc = 1;
    while (exp != 0 && acc >= INT64_MIN && acc <= INT64_MAX) {
        acc *= base;
        exp--;
    }
    if (acc < INT64_MIN || acc > INT64_MAX) {
        const bool negative = (acc < 0) != (base < 0 && (exp & 1) != 0);
        return UINT64(negative ? INT64_MIN : INT64_MAX);
    }
    return UINT64(static_cast<int64_t>(acc));
}

#define SAT_POW_ACC_CASE(NAME, WIDTH, MNEMONIC, FIELD, ORACLE)                                \
    GENERIC_TEST(NAME##_RegisterForm, x, y)                                                   \
    {                                                                                         \
        klee_test::Assume(x == 1291 || x == 4194304 || x == 0xfffffffffffffffd);              \
        klee_test::Assume(y == 20 || y == 21);                                                \
        Emitter e;                                                                            \
        e.SatBinary(Saturating::SPOW, Width::WIDTH, IReg::IR1, IReg::IR2, IReg::IR3);         \
        e.Ret();                                                                              \
                                                                                              \
        auto code = e.Build(heap);                                                            \
        CHECK_DISASM(code, "0x000: " MNEMONIC " IR1 IR2 IR3", "0x003: ret");                  \
                                                                                              \
        auto res = Interpret(code, U64(0), U64(x), U64(y));                                   \
        EXPECT_EQ(res.FIELD, ORACLE(x, y));                                                   \
    }

SAT_POW_ACC_CASE(SpowAcc32, W32, "spow.32", u32, SpowOracle32);
SAT_POW_ACC_CASE(SpowAcc64, W64, "spow.64", u64, SpowOracle64);

} // namespace Emitter
} // namespace Cbc
