// Kleefication of test/emit_test_advanced.cpp EmitTest.SaturatingBinaryOps_Reg (rewrite-plan.md row
// #7, MERGED COMMIT ORDER step 12): the signed saturating shifts. Provisional engine semantics
// (operations.h): the shift amount is clamped to [0, width-1] -- negative shifts become 0, oversized
// shifts become width-1 -- and SLSL additionally clamps the 128-bit widened result into the signed
// range. The oracle mirrors both clamps step by step so the test-side and engine-side forks stay
// congruent for the solver; the widened shift itself cannot leave its 128-bit type, which keeps UBSan
// silent on every path.
//
// Unlike the checked shifts (checked_shift.cpp) there is no overflow exception to carve out and no
// negative-shift exclusion: the clamps ARE the semantics under test. SASR shares the file because its
// paths are cheap (no result clamp); the SLSL result clamp forks three ways per shift range (in
// range, saturate high, saturate low) and sets the file budget. Split from sat_ushift.cpp because
// the W64 shift amount is read through sget (sign-extended) here and uget (zero-extended, so never
// negative) there -- different fork shapes must not share rows.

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
    {0x0000000000000001, 0x8000000000000000},
    {0x0000000000000001, 0xffffffffffffffff},
    {0xfffffffffffffffe, 0x000000000000003f},
    {0xffffffffffffffff, 0x000000000000003f},
    {0x0000000080000000, 0x0000000000000020},
    {0x0000000040000001, 0x0000000000000020},
    {0x0000000000000001, 0x0000000080000000},
    {0xffffffff80000000, 0x0000000000000020},
    {0x00000000ffffffff, 0x0000000000000020},
)

static uint32_t SlslOracle32(uint64_t x, uint64_t y)
{
    int64_t shift = INT32(UINT32(y));
    if (shift < 0) {
        shift = 0;
    }
    if (shift > 31) {
        shift = 31;
    }
    const __int128 v = static_cast<__int128>(static_cast<unsigned __int128>(INT32(UINT32(x))) << shift);
    return UINT32(v < INT32_MIN ? INT32_MIN : (v > INT32_MAX ? INT32_MAX : v));
}

static uint64_t SlslOracle64(uint64_t x, uint64_t y)
{
    int64_t shift = INT64(y);
    if (shift < 0) {
        shift = 0;
    }
    if (shift > 63) {
        shift = 63;
    }
    const __int128 v = static_cast<__int128>(static_cast<unsigned __int128>(INT64(x)) << shift);
    return UINT64(v < INT64_MIN ? INT64_MIN : (v > INT64_MAX ? INT64_MAX : v));
}

static uint32_t SasrOracle32(uint64_t x, uint64_t y)
{
    int64_t shift = INT32(UINT32(y));
    if (shift < 0) {
        shift = 0;
    }
    if (shift > 31) {
        shift = 31;
    }
    return UINT32(INT32(UINT32(x)) >> shift);
}

static uint64_t SasrOracle64(uint64_t x, uint64_t y)
{
    int64_t shift = INT64(y);
    if (shift < 0) {
        shift = 0;
    }
    if (shift > 63) {
        shift = 63;
    }
    return UINT64(INT64(x) >> shift);
}

#define SAT_SHIFT_CASE(NAME, OP, WIDTH, MNEMONIC, FIELD, ORACLE)                              \
    GENERIC_TEST(NAME##_RegisterForm, x, y)                                                  \
    {                                                                                        \
        Emitter e;                                                                           \
        e.SatBinary(Saturating::OP, Width::WIDTH, IReg::IR1, IReg::IR2, IReg::IR3);          \
        e.Ret();                                                                             \
                                                                                             \
        auto code = e.Build(heap);                                                           \
        CHECK_DISASM(code, "0x000: " MNEMONIC " IR1 IR2 IR3", "0x003: ret");                 \
                                                                                             \
        auto res = Interpret(code, U64(0), U64(x), U64(y));                                  \
        EXPECT_EQ(res.FIELD, ORACLE(x, y));                                                  \
    }

SAT_SHIFT_CASE(Slsl32, SLSL, W32, "slsl.32", u32, SlslOracle32);
SAT_SHIFT_CASE(Slsl64, SLSL, W64, "slsl.64", u64, SlslOracle64);
SAT_SHIFT_CASE(Sasr32, SASR, W32, "sasr.32", u32, SasrOracle32);
SAT_SHIFT_CASE(Sasr64, SASR, W64, "sasr.64", u64, SasrOracle64);

} // namespace Emitter
} // namespace Cbc
