// Kleefication of test/emit_test_advanced.cpp EmitTest.CheckedBinaryOps_Reg (rewrite-plan.md row #6,
// MERGED COMMIT ORDER step 10): the CPOW accumulate-time overflow break, companion to
// checked_pow.cpp. With the base symbolic, the accumulate-time break predicate base^2 * base is
// cubic for the solver and hangs the per-file budget (measured while writing checked_pow.cpp),
// while everything this file covers is concrete and therefore free. The grid is pinned per width to
// hit the shapes the main file cannot: the accumulate-time break (1291^3 overflows int32 after
// 1291^2 survived; 2^22^3 overflows int64 after 2^22^2 survived), the second-squaring break
// (1291^4 for int32, 2^22^4 for int64), the plain squaring break, and the successes between them
// (int64 leg). The exponent stays pinned to {3, 4}: deeper chains repeat the same per-iteration
// break logic, so the tradeoff drops trajectory depth, not exception mechanics.
//
// The oracle mirrors the operations.h loop step by step: exponentiation by squaring has no
// closed-form C primitive to serve as a one-line oracle, and repeating the engine's loop with the
// same __builtin_mul_overflow calls keeps the test-side and engine-side forks congruent for the
// solver.

#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x000000000000050b, 0x0000000000000003},
    {0x000000000000050b, 0x0000000000000004},
    {0x0000000000400000, 0x0000000000000003},
    {0x0000000000400000, 0x0000000000000004},
)

struct CpowResult {
    int64_t value;
    bool    overflow;
};

template <class S, class U> static CpowResult CpowOracle(S base, U exponent)
{
    if (exponent == 0) {
        return {1, false};
    }
    S    result   = 1;
    bool overflow = false;
    while (exponent != 0) {
        if (exponent & 1) {
            if (__builtin_mul_overflow(result, base, &result)) {
                overflow = true;
                break;
            }
        }
        exponent >>= 1;
        if (exponent != 0) {
            if (__builtin_mul_overflow(base, base, &base)) {
                overflow = true;
                break;
            }
        }
    }
    return {result, overflow};
}

#define CPOW_ACC_CASE(NAME, WIDTH, MNEMONIC, FIELD, BASE, EXP, CAST)                          \
    GENERIC_TEST(NAME##_RegisterForm, x, y)                                                   \
    {                                                                                         \
        klee_test::Assume(y == 3 || y == 4);                                                  \
        klee_test::Assume(x == 1291 || x == 4194304);                                         \
        Emitter e;                                                                            \
        e.Binary(Checked::CPOW, Width::WIDTH, IReg::IR1, IReg::IR2, IReg::IR3);               \
        e.Ret();                                                                              \
                                                                                              \
        auto code = e.Build(heap);                                                            \
        CHECK_DISASM(code, "0x000: " MNEMONIC " IR1 IR2 IR3", "0x003: ret");                  \
                                                                                              \
        const auto expected = CpowOracle(BASE, EXP);                                          \
        const auto exc      = InterpretThrows(code, U64(0), U64(x), U64(y));                  \
        EXPECT_EQ(exc, expected.overflow ? Interpretation::Type::PowOverflowException         \
                                         : Interpretation::Type::Successful);                 \
        if (!expected.overflow) {                                                             \
            EXPECT_EQ(Interpret(code, U64(0), U64(x), U64(y)).FIELD, CAST(expected.value));   \
        }                                                                                     \
    }

CPOW_ACC_CASE(CpowAccBreak32, W32, "cpow.32", u32, INT32(UINT32(x)), UINT32(y), UINT32);
CPOW_ACC_CASE(CpowAccBreak64, W64, "cpow.64", u64, INT64(x), UINT64(y), UINT64);

} // namespace Emitter
} // namespace Cbc
