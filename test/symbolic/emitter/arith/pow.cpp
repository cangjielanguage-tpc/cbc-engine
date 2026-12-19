// Kleefication of add-plan.md row #4 (MERGED COMMIT ORDER step 16): the Common::POW register
// form, W32 + W64 -- the one Common op with no test coverage. The engine (operations.h) is
// PowWrapping: exponentiation by squaring over a result=1 seed, unsigned wrap on every multiply,
// no clamp, no base fast paths -- so x^0 == 1, 0^0 == 1, 1^y == 1 and the (-1)^k parity all fall
// out of the seed, and results wrap mod 2^W. W32 runs the same uint64 squaring on zero-extended
// u32 operands and truncates, which is congruent with mod 2^32 because 2^32 divides 2^64.
//
// Shape: the verdict's symbolic base with Assume(exp <= 8) was tried first and measured WORKING
// here (unlike Checked::CPOW / Saturating::SPOW, whose overflow / range predicates hang STP on
// nonlinear base^k queries: probe run, rc=0, 81 paths, ~11s -- the wrapping form's terminal
// queries are equalities of identically-wrapping polynomials, which STP discharges). So the
// exponent bound stays and the base is fully symbolic on the exp <= 8 classes: KLEE proves the
// engine congruent with the oracle for every base, not just grid rows. Wrap-witness exponents
// (degree 21/32/41/64) sit outside the bound, where a symbolic base would hang; they are admitted
// as concrete classes by two pure-OR assumes: the exponent grid, then a base pin (2 or 3) that
// only binds outside the symbolic bound. Assumes must be flat OR chains: an Assume containing &&
// compiles a constant-false klee_assume on the feasible out-of-grid path and KLEE aborts with
// "invalid klee_assume call (provably false)" (measured while writing this file).
//
// The witness rows pin wrap and no-wrap outcomes for both widths: 2^32 and 2^64 wrap to zero
// (a saturating regression would print 0xffffffff / 0xffffffffffffffff instead), 3^21 wraps W32
// and 3^41 wraps W64 to nonzero residues, while the same rows run no-wrap in the twin width.
// The oracle is an independent naive repeat-multiply in unsigned __int128 masked to 2^W per step
// (operands < 2^W keep the product < 2^128, so nothing overflows; unsigned narrowing is mod 2^N)
// -- congruent with PowWrapping by modular arithmetic, structurally different from by-squaring.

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
    {0x0000000000000000, 0x0000000000000003},
    {0x0000000000000000, 0x0000000000000004},
    {0x0000000000000000, 0x0000000000000005},
    {0x0000000000000000, 0x0000000000000006},
    {0x0000000000000000, 0x0000000000000007},
    {0x0000000000000000, 0x0000000000000008},
    {0x0000000000000001, 0x0000000000000005},
    {0xffffffffffffffff, 0x0000000000000003},
    {0x0000000000000002, 0x0000000000000015},
    {0x0000000000000002, 0x0000000000000020},
    {0x0000000000000002, 0x0000000000000029},
    {0x0000000000000002, 0x0000000000000040},
    {0x0000000000000003, 0x0000000000000015},
    {0x0000000000000003, 0x0000000000000020},
    {0x0000000000000003, 0x0000000000000029},
    {0x0000000000000003, 0x0000000000000040},
)

static uint32_t PowOracle32(uint64_t x, uint64_t y)
{
    const unsigned __int128 base = UINT32(x);
    unsigned __int128 acc = 1;
    for (uint64_t exp = UINT32(y); exp != 0; --exp) {
        acc = static_cast<uint32_t>(acc * base);
    }
    return acc;
}

static uint64_t PowOracle64(uint64_t x, uint64_t y)
{
    const unsigned __int128 base = x;
    unsigned __int128 acc = 1;
    for (uint64_t exp = y; exp != 0; --exp) {
        acc = static_cast<uint64_t>(acc * base);
    }
    return static_cast<uint64_t>(acc);
}

#define POW_CASE(NAME, WIDTH, MNEMONIC, FIELD, ORACLE)                                       \
    GENERIC_TEST(NAME##_RegisterForm, x, y)                                                 \
    {                                                                                       \
        klee_test::Assume(y <= 8 || y == 21 || y == 32 || y == 41 || y == 64);              \
        klee_test::Assume(y <= 8 || x == 2 || x == 3);                                      \
        Emitter e;                                                                          \
        e.Binary(Common::POW, Width::WIDTH, IReg::IR1, IReg::IR1, IReg::IR2);                \
        e.Ret();                                                                            \
                                                                                            \
        auto code = e.Build(heap);                                                          \
        CHECK_DISASM(code, "0x000: " MNEMONIC " IR1 IR1 IR2", "0x003: ret");                 \
                                                                                            \
        auto res = Interpret(code, U64(x), U64(y));                                         \
        EXPECT_EQ(res.FIELD, ORACLE(x, y));                                                 \
    }

POW_CASE(Pow32, W32, "pow.32", u32, PowOracle32);
POW_CASE(Pow64, W64, "pow.64", u64, PowOracle64);

} // namespace Emitter
} // namespace Cbc
