// Kleefication of test/emit_test_advanced.cpp EmitTest.CheckedBinaryOps_Reg (rewrite-plan.md row #6,
// MERGED COMMIT ORDER step 10): the CPOW register form. CPOW's by-squaring loop (operations.h)
// forks on every multiply-overflow predicate of the unrolled chain, and every forked state asks the
// solver for a model of base^k -- a nonlinear query STP answers slowly, and the cost compounds with
// the degree: the squaring-time break (base^2) stays affordable, while the accumulate-time break
// (base^3, measured while writing this file) hangs a single-width run past the per-file budget, and
// a bounded-but-symbolic exponent hangs the minimal loop body already at Assume(exp <= 4). So this
// file keeps the base symbolic and pins the exponent to {0, 2} -- the exponent == 0 early-out, the
// squaring-time overflow break and the success values behind them; the accumulate-time break is
// exercised by the companion file checked_pow_acc.cpp on a pinned grid. The tradeoff drops
// trajectory depth, not exception mechanics: deeper chains repeat the same per-iteration break
// logic.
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
    {0x0000000000000000, 0x0000000000000000},
    {0x0000000000000000, 0x0000000000000002},
    {0x00000000d5063008, 0x0000000000000002},
    {0xffffffff0000e340, 0x0000000000000002},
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

#define CPOW_CASE(NAME, WIDTH, MNEMONIC, FIELD, BASE, EXP, CAST)                              \
    GENERIC_TEST(NAME##_RegisterForm, x, y)                                                   \
    {                                                                                         \
        klee_test::Assume(y == 0 || y == 2);                                                  \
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

CPOW_CASE(Cpow32, W32, "cpow.32", u32, INT32(UINT32(x)), UINT32(y), UINT32);
CPOW_CASE(Cpow64, W64, "cpow.64", u64, INT64(x), UINT64(y), UINT64);

} // namespace Emitter
} // namespace Cbc
