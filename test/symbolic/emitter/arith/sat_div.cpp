// Kleefication of test/emit_test_advanced.cpp EmitTest.SaturatingBinaryOps_Reg (rewrite-plan.md row
// #7, MERGED COMMIT ORDER step 12): the div/mod family, signed SDIV/SMOD and unsigned SUDIV/SUMOD
// (the unsigned half has no original rows -- SatArithU was never exercised by any gtest -- and joins
// this step per add-plan.md row #5 / the merged order).
//
// SatArith/SatArithU ASSERT on a zero divisor (reaching it is a compiler bug: divcheck guards the
// emitted code), so every test Assume()s the divisor away, mirroring div.cpp. The assume is uniform
// across the file because gtest replays every SUITE_INPUT row against every test of the file, and
// UINT32(y) != 0 implies INT64(y) != 0, so one form covers both the W32 and the W64 divisor view.
//
// The corners the original rows pin are the value payoff: smin / -1 saturates to smax and smin % -1
// is 0 (operations.h), both guarded before the C division so UBSan stays silent on every path. The
// oracle mirrors the engine check order (special case first, then the division).

#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000001},
    {0x0000000000000000, 0xffffffff01010101},
    {0x0000000000000000, 0x0000000000000002},
    {0x0000000000000006, 0x0000000000000002},
    {0x0000000000000007, 0x0000000000000003},
    {0x0000000000000080, 0x0000000000000003},
    {0x0000000080000000, 0xffffffffffffffff},
    {0xffffffff80000000, 0xffffffffffffffff},
    {0xffffffff80000000, 0x0000000000000001},
    {0x8000000000000000, 0xffffffffffffffff},
    {0x8000000000000000, 0x0000000000000001},
    {0xffffffff00000002, 0xffffffff00000003},
    {0x0000000080000001, 0x0000000000000002},
    {0x0000000000010000, 0x0000000000000100},
)

static uint32_t SdivOracle32(uint64_t x, uint64_t y)
{
    const int32_t l = INT32(UINT32(x));
    const int32_t r = INT32(UINT32(y));
    if (r == -1 && l == INT32_MIN) {
        return UINT32(INT32_MAX);
    }
    return UINT32(l / r);
}

static uint64_t SdivOracle64(uint64_t x, uint64_t y)
{
    const int64_t l = INT64(x);
    const int64_t r = INT64(y);
    if (r == -1 && l == INT64_MIN) {
        return UINT64(INT64_MAX);
    }
    return UINT64(l / r);
}

static uint32_t SmodOracle32(uint64_t x, uint64_t y)
{
    const int32_t l = INT32(UINT32(x));
    const int32_t r = INT32(UINT32(y));
    if (r == -1 && l == INT32_MIN) {
        return 0;
    }
    return UINT32(l % r);
}

static uint64_t SmodOracle64(uint64_t x, uint64_t y)
{
    const int64_t l = INT64(x);
    const int64_t r = INT64(y);
    if (r == -1 && l == INT64_MIN) {
        return 0;
    }
    return UINT64(l % r);
}

static uint32_t SudivOracle32(uint64_t x, uint64_t y) { return UINT32(x) / UINT32(y); }
static uint64_t SudivOracle64(uint64_t x, uint64_t y) { return x / y; }
static uint32_t SumodOracle32(uint64_t x, uint64_t y) { return UINT32(x) % UINT32(y); }
static uint64_t SumodOracle64(uint64_t x, uint64_t y) { return x % y; }

#define SAT_DIV_CASE(NAME, OP, WIDTH, MNEMONIC, FIELD, ORACLE)                                \
    GENERIC_TEST(NAME##_RegisterForm, x, y)                                                   \
    {                                                                                         \
        klee_test::Assume(UINT32(y) != 0);                                                    \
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

SAT_DIV_CASE(Satdiv32, SDIV, W32, "sdiv.32", u32, SdivOracle32);
SAT_DIV_CASE(Satdiv64, SDIV, W64, "sdiv.64", u64, SdivOracle64);
SAT_DIV_CASE(Satmod32, SMOD, W32, "smod.32", u32, SmodOracle32);
SAT_DIV_CASE(Satmod64, SMOD, W64, "smod.64", u64, SmodOracle64);
SAT_DIV_CASE(Satudiv32, SUDIV, W32, "sudiv.32", u32, SudivOracle32);
SAT_DIV_CASE(Satudiv64, SUDIV, W64, "sudiv.64", u64, SudivOracle64);
SAT_DIV_CASE(Satumod32, SUMOD, W32, "sumod.32", u32, SumodOracle32);
SAT_DIV_CASE(Satumod64, SUMOD, W64, "sumod.64", u64, SumodOracle64);

} // namespace Emitter
} // namespace Cbc
