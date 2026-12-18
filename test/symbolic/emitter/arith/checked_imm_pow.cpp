// Kleefication of test/emit_test_advanced.cpp EmitTest.CheckedBinaryOps_ImmShort + ImmWide
// (rewrite-plan.md rows #9/#10, MERGED COMMIT ORDER step 11): the CPOW imm form at W32, exponent =
// imm. CPOW's by-squaring loop (operations.h) forks on the exponent bits and on every
// multiply-overflow predicate per iteration: a free symbolic exponent explores a 2^bits path tree
// and a bounded-but-symbolic base hangs on the squaring chain (cost model in checked_pow.cpp /
// checked_pow_acc.cpp), so the exponent is pinned to {0, 2, 3, 0x1000} and the base to {0, 1, 2, 7}
// -- every path concrete, hence solver-free.
//
// The grid still spans both encodings (0x1000 > 0x7ff -> wide B11xrrri64; the rest -> short) and all
// the mechanics the original imm rows assert: the exponent == 0 early-out, the squaring-time
// overflow break (2^4096 overflows int32 mid-chain, like the original 0x10000^3 and 2^4096 rows),
// and the accumulate-time successes behind them -- 2^2 exercises squaring-then-accumulate and the
// literal original row 7^3 = 343 exercises accumulate-squaring-accumulate (exponent bit pattern
// 11). The accumulate-time BREAK is the
// register-form companion checked_pow_acc.cpp's territory and absent from the original imm rows.
// The grids are Assumed, not masked, because a masked exponent would stay symbolic in the loop --
// this is the one checked-imm file whose SUITE_INPUT rows must satisfy Assumes, so it shares none
// of its rows with the other checked-imm files.

#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000000},
    {0x0000000000000000, 0x0000000000000002},
    {0x0000000000000000, 0x0000000000000003},
    {0x0000000000000000, 0x0000000000001000},
    {0x0000000000000001, 0x0000000000000000},
    {0x0000000000000001, 0x0000000000000002},
    {0x0000000000000001, 0x0000000000000003},
    {0x0000000000000001, 0x0000000000001000},
    {0x0000000000000002, 0x0000000000000000},
    {0x0000000000000002, 0x0000000000000002},
    {0x0000000000000002, 0x0000000000000003},
    {0x0000000000000002, 0x0000000000001000},
    {0x0000000000000007, 0x0000000000000000},
    {0x0000000000000007, 0x0000000000000002},
    {0x0000000000000007, 0x0000000000000003},
    {0x0000000000000007, 0x0000000000001000},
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

GENERIC_TEST(Cpow32_ImmForm, x, imm)
{
    klee_test::Assume(x == 0 || x == 1 || x == 2 || x == 7);
    klee_test::Assume(imm == 0 || imm == 2 || imm == 3 || imm == 0x1000);

    Emitter e;
    e.BinaryImm(Checked::CPOW, Width::W32, IReg::IR1, IReg::IR2, imm);
    e.Ret();

    auto code = e.Build(heap);
    const auto expected = CpowOracle(INT32(UINT32(x)), UINT32(imm));
    const auto exc      = InterpretThrows(code, U64(0), U64(x));
    EXPECT_EQ(exc, expected.overflow ? Interpretation::Type::PowOverflowException
                                     : Interpretation::Type::Successful);
    if (!expected.overflow) {
        EXPECT_EQ(Interpret(code, U64(0), U64(x)).u32, UINT32(expected.value));
    }
}

} // namespace Emitter
} // namespace Cbc
