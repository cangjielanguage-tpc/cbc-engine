// Kleefication of test/emit_test_advanced.cpp EmitTest.SaturatingBinaryOps_Reg (rewrite-plan.md row
// #7, MERGED COMMIT ORDER step 12): the multiply family, signed SMUL and unsigned SUMUL. The unsigned
// half has no original rows -- SatArithU was never exercised by any gtest -- and joins this step per
// add-plan.md row #5 / the merged order.
//
// SatArith widens both operands to __int128, multiplies and clamps into the target range (operations.h
// makeS), so the oracle repeats exactly that widen -> multiply -> clamp shape: the test-side and
// engine-side clamp branches fold into the same solver expressions, and the widened product itself
// cannot overflow, which keeps UBSan silent on every path.
//
// No Assumes: the clamp has no precondition to discharge, unlike the div/mod file (sat_div.cpp), so
// this file shares no rows with any Assume-carrying file -- gtest replays every SUITE_INPUT row
// against every test of a file, so a row must satisfy every Assume of the file.

#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000000},
    {0x0000000000000000, 0x0000000000000002},
    {0x0000000000000002, 0x4000000000000000},
    {0x000000000000ffff, 0x0000000000010000},
    {0x0000000080000000, 0x0000000080000000},
    {0x0000000100000000, 0x0000000100000000},
    {0x0000000040000001, 0x0000000040000001},
    {0x0000000100000000, 0xffffffffffffffff},
    {0x8000000000000000, 0x8000000000000000},
    {0xffffffff80000000, 0xffffffff80000000},
    {0xffffffff80000000, 0x0000000000000001},
    {0xffffffffffff0000, 0x0000000000010000},
)

static uint32_t SmulOracle32(uint64_t x, uint64_t y)
{
    const __int128 product = static_cast<__int128>(INT32(UINT32(x))) * static_cast<__int128>(INT32(UINT32(y)));
    return UINT32(product < INT32_MIN ? INT32_MIN : (product > INT32_MAX ? INT32_MAX : product));
}

static uint64_t SmulOracle64(uint64_t x, uint64_t y)
{
    const __int128 product = static_cast<__int128>(INT64(x)) * static_cast<__int128>(INT64(y));
    return UINT64(product < INT64_MIN ? INT64_MIN : (product > INT64_MAX ? INT64_MAX : product));
}

static uint32_t SumulOracle32(uint64_t x, uint64_t y)
{
    const unsigned __int128 product = static_cast<unsigned __int128>(UINT32(x)) * UINT32(y);
    return UINT32(product > UINT32_MAX ? UINT32_MAX : product);
}

static uint64_t SumulOracle64(uint64_t x, uint64_t y)
{
    const unsigned __int128 product = static_cast<unsigned __int128>(x) * y;
    return UINT64(product > UINT64_MAX ? UINT64_MAX : product);
}

#define SAT_CASE(NAME, OP, WIDTH, MNEMONIC, FIELD, ORACLE)                                    \
    GENERIC_TEST(NAME##_RegisterForm, x, y)                                                   \
    {                                                                                         \
        Emitter e;                                                                            \
        e.SatBinary(Saturating::OP, Width::WIDTH, IReg::IR1, IReg::IR2, IReg::IR3);           \
        e.Ret();                                                                              \
                                                                                              \
        auto code = e.Build(heap);                                                            \
        CHECK_DISASM(code, "0x000: " MNEMONIC " IR1 IR2 IR3", "0x003: ret");                  \
                                                                                              \
        auto res = Interpret(code, U64(0), U64(x), U64(y));                                   \
        EXPECT_EQ(res.FIELD, ORACLE(x, y));                                                   \
    }

SAT_CASE(Smul32, SMUL, W32, "smul.32", u32, SmulOracle32);
SAT_CASE(Smul64, SMUL, W64, "smul.64", u64, SmulOracle64);
SAT_CASE(Sumul32, SUMUL, W32, "sumul.32", u32, SumulOracle32);
SAT_CASE(Sumul64, SUMUL, W64, "sumul.64", u64, SumulOracle64);

} // namespace Emitter
} // namespace Cbc
