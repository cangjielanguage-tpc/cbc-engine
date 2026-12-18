// Kleefication of test/emit_test_advanced.cpp EmitTest.CheckedBinaryOps_Reg (rewrite-plan.md row #6,
// MERGED COMMIT ORDER step 10): the signed register-form ops CMUL and CDIV, grouped in one file
// because their combined path count fits the per-file solver budget (see checked_pow.cpp for the
// cost model).
//
// The CMUL overflow predicates are shaped like the __builtin_mul_overflow expansion -- widen both
// operands, multiply in the wider type, range-check -- so the test-side predicate and the
// engine-side builtin fold into the same solver expressions. The widened multiply itself cannot
// overflow, which also keeps UBSan silent on every path.
//
// CDIV intentionally does NOT Assume(y != 0): unlike UDIV/SDIV (div.cpp excludes zero divisors
// because cbc-compiler does not emit them), the engine answers a zero divisor with
// ArithmeticException and INT_MIN / -1 with DivOverflowException (operations.h), and both corners
// are exactly the payoff this kleefication buys.

#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000000},
    {0x0000000000000000, 0x0101010101010101},
    {0x0000000000000000, 0xffffffff01010101},
    {0x0100000000000000, 0x1000000000000000},
    {0x8000000000000000, 0xffffffffffffffff},
    {0xffffffff00000003, 0xffffffff80000000},
    {0xffffffff80000000, 0xffffffffffffffff},
)

static bool IsMulOverflowOracle32(uint64_t x, uint64_t y)
{
    const int64_t product = static_cast<int64_t>(INT32(UINT32(x))) * static_cast<int64_t>(INT32(UINT32(y)));
    return product < INT32_MIN || product > INT32_MAX;
}

static uint32_t CmulOracle32(uint64_t x, uint64_t y)
{
    return UINT32(static_cast<int64_t>(INT32(UINT32(x))) * static_cast<int64_t>(INT32(UINT32(y))));
}

static bool IsMulOverflowOracle64(uint64_t x, uint64_t y)
{
    const __int128 product = static_cast<__int128>(INT64(x)) * static_cast<__int128>(INT64(y));
    return product < static_cast<__int128>(INT64_MIN) || product > static_cast<__int128>(INT64_MAX);
}

static uint64_t CmulOracle64(uint64_t x, uint64_t y)
{
    return UINT64(static_cast<int64_t>(static_cast<__int128>(INT64(x)) * static_cast<__int128>(INT64(y))));
}

// Mirrors the engine check order (operations.h): zero divisor first, then INT_MIN / -1
static Interpretation::Type CdivException32(int32_t left, int32_t right)
{
    if (right == 0) {
        return Interpretation::Type::ArithmeticException;
    }
    if (left == INT32_MIN && right == -1) {
        return Interpretation::Type::DivOverflowException;
    }
    return Interpretation::Type::Successful;
}

static Interpretation::Type CdivException64(int64_t left, int64_t right)
{
    if (right == 0) {
        return Interpretation::Type::ArithmeticException;
    }
    if (left == INT64_MIN && right == -1) {
        return Interpretation::Type::DivOverflowException;
    }
    return Interpretation::Type::Successful;
}

#define CHECKED_CASE(NAME, OP, EXC, WIDTH, MNEMONIC, FIELD, ORACLE, IS_OVERFLOW)              \
    GENERIC_TEST(NAME##_RegisterForm, x, y)                                                   \
    {                                                                                         \
        Emitter e;                                                                            \
        e.Binary(Checked::OP, Width::WIDTH, IReg::IR1, IReg::IR2, IReg::IR3);                 \
        e.Ret();                                                                              \
                                                                                              \
        auto code = e.Build(heap);                                                            \
        CHECK_DISASM(code, "0x000: " MNEMONIC " IR1 IR2 IR3", "0x003: ret");                  \
                                                                                              \
        const auto exc = InterpretThrows(code, U64(0), U64(x), U64(y));                       \
        if (IS_OVERFLOW(x, y)) {                                                              \
            EXPECT_EQ(exc, Interpretation::Type::EXC);                                        \
        } else {                                                                              \
            EXPECT_EQ(exc, Interpretation::Type::Successful);                                 \
            EXPECT_EQ(Interpret(code, U64(0), U64(x), U64(y)).FIELD, ORACLE(x, y));           \
        }                                                                                     \
    }

#define CDIV_CASE(NAME, WIDTH, MNEMONIC, FIELD, L, R, EXC, CAST)                              \
    GENERIC_TEST(NAME##_RegisterForm, x, y)                                                   \
    {                                                                                         \
        Emitter e;                                                                            \
        e.Binary(Checked::CDIV, Width::WIDTH, IReg::IR1, IReg::IR2, IReg::IR3);               \
        e.Ret();                                                                              \
                                                                                              \
        auto code = e.Build(heap);                                                            \
        CHECK_DISASM(code, "0x000: " MNEMONIC " IR1 IR2 IR3", "0x003: ret");                  \
                                                                                              \
        const auto exc = InterpretThrows(code, U64(0), U64(x), U64(y));                       \
        EXPECT_EQ(exc, EXC(L, R));                                                            \
        if (EXC(L, R) == Interpretation::Type::Successful) {                                  \
            EXPECT_EQ(Interpret(code, U64(0), U64(x), U64(y)).FIELD, CAST(L / R));            \
        }                                                                                     \
    }

CHECKED_CASE(Cmul32, CMUL, MulOverflowException, W32, "cmul.32", u32, CmulOracle32, IsMulOverflowOracle32);
CHECKED_CASE(Cmul64, CMUL, MulOverflowException, W64, "cmul.64", u64, CmulOracle64, IsMulOverflowOracle64);
CDIV_CASE(Cdiv32, W32, "cdiv.32", u32, INT32(UINT32(x)), INT32(UINT32(y)), CdivException32, UINT32);
CDIV_CASE(Cdiv64, W64, "cdiv.64", u64, INT64(x), INT64(y), CdivException64, UINT64);

} // namespace Emitter
} // namespace Cbc
