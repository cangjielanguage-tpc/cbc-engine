// Kleefication of the unsigned saturating shifts (rewrite-plan.md MERGED COMMIT ORDER step 12, which
// folds add-plan.md row #5 into the SaturatingBinaryOps_Reg kleefication; the SatArithU half of
// operations.h has no original gtest rows anywhere, so this is the one new-surface file of the step).
//
// Engine semantics (operations.h): the shift amount is read through uget and clamped to [0, width-1]
// -- at W32 it is zero-extended and therefore never negative, at W64 a set top bit makes it negative
// and it clamps to 0 -- and SULSL additionally clamps the 128-bit widened product into the unsigned
// range (SULSR never needs to: a right shift cannot grow). The oracle mirrors the clamps step by
// step so the test-side and engine-side forks stay congruent for the solver, and the widened shift
// itself cannot leave its 128-bit type, which keeps UBSan silent on every path.
//
// Split from sat_shift.cpp: there the W64 shift amount comes through sget (sign-extended) and the
// result clamps into the SIGNED range -- different fork shapes must not share rows, because gtest
// replays every SUITE_INPUT row against every test of a file.

#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000000},
    {0x0000000000000000, 0x0000000000000001},
    {0x0000000000000001, 0x0000000000000005},
    {0x0000000000000001, 0x0000000000000020},
    {0x0000000000000001, 0x0000000000000040},
    {0x0000000000000002, 0x0000000000000020},
    {0x0000000000000002, 0x000000000000003f},
    {0x0000000000000002, 0x0000000080000000},
    {0x0000000000000001, 0x8000000000000000},
    {0x0000000000000001, 0xffffffffffffffff},
    {0xffffffffffffffff, 0x0000000000000020},
    {0xffffffffffffffff, 0x000000000000003f},
    {0x0000000100000000, 0x0000000000000020},
    {0x00000000ffffffff, 0x0000000000000020},
    {0x00000000ffffffff, 0x0000000100000000},
    {0x0000000080000000, 0x000000000000003f},
)

static uint32_t SulslOracle32(uint64_t x, uint64_t y)
{
    int64_t shift = static_cast<int64_t>(UINT32(y));
    if (shift < 0) {
        shift = 0;
    }
    if (shift > 31) {
        shift = 31;
    }
    const unsigned __int128 res = static_cast<unsigned __int128>(UINT32(x)) << shift;
    return UINT32(res > UINT32_MAX ? UINT32_MAX : res);
}

static uint64_t SulslOracle64(uint64_t x, uint64_t y)
{
    int64_t shift = static_cast<int64_t>(y);
    if (shift < 0) {
        shift = 0;
    }
    if (shift > 63) {
        shift = 63;
    }
    const unsigned __int128 res = static_cast<unsigned __int128>(x) << shift;
    return UINT64(res > UINT64_MAX ? UINT64_MAX : res);
}

static uint32_t SulsrOracle32(uint64_t x, uint64_t y)
{
    int64_t shift = static_cast<int64_t>(UINT32(y));
    if (shift < 0) {
        shift = 0;
    }
    if (shift > 31) {
        shift = 31;
    }
    return UINT32(x) >> shift;
}

static uint64_t SulsrOracle64(uint64_t x, uint64_t y)
{
    int64_t shift = static_cast<int64_t>(y);
    if (shift < 0) {
        shift = 0;
    }
    if (shift > 63) {
        shift = 63;
    }
    return x >> shift;
}

#define SAT_USHIFT_CASE(NAME, OP, WIDTH, MNEMONIC, FIELD, ORACLE)                             \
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

SAT_USHIFT_CASE(Sulsl32, SULSL, W32, "sulsl.32", u32, SulslOracle32);
SAT_USHIFT_CASE(Sulsl64, SULSL, W64, "sulsl.64", u64, SulslOracle64);
SAT_USHIFT_CASE(Sulsr32, SULSR, W32, "sulsr.32", u32, SulsrOracle32);
SAT_USHIFT_CASE(Sulsr64, SULSR, W64, "sulsr.64", u64, SulsrOracle64);

} // namespace Emitter
} // namespace Cbc
