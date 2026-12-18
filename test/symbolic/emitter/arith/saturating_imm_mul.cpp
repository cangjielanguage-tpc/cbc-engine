// Kleefication of test/emit_test_advanced.cpp EmitTest.SaturatingBinaryOps_Imm (rewrite-plan.md row
// #11, MERGED COMMIT ORDER step 13): the SMUL imm family at the widths the original covers, W16
// through W64 -- W8 has no wide immediates (the emitter asserts the imm inside the width's range,
// cf. the original comment) and no SMUL rows at all, so none are invented here (verdict row 11).
// Split from saturating_imm.cpp (SADD/SLSL) because the SMUL short-form round trip turns the result
// equality into a multiplier-equivalence query STP cannot decide for a free operand: the emitter
// input SignExtend(imm & 0xfff, 12) and the oracle's raw imm are different-looking factors of a
// symbolic 128-bit product (the div_imm.cpp lesson -- measured while writing this file: the
// width-masked-imm variant of this file times out the whole budget on the first product query).
//
// The imm is therefore pinned to a grid per checked_imm_pow.cpp -- {5, 0x1000}, the short vs wide
// encode witnesses (0x1000 is the original's own wide-row value) -- so every path multiplies by a
// concrete constant and stays solver-free, while the operand x stays fully free: the in-range vs
// saturate fork of the clamp (operations.h makeS) is decided by x. The grid is Assumed, not masked,
// because a masked imm would stay symbolic inside the widened product. Mirrors sat_mul.cpp: the
// oracle repeats the engine's widen -> multiply -> clamp shape so the test-side and engine-side
// clamp branches fold into the same solver expressions, and the widened product itself cannot
// overflow, which keeps UBSan silent on every path. The W16 views sign-extend per the WidthTraits
// facts documented in checked_imm.cpp (sget reads p.u32 through int16_t; make() sign-extends the
// stype result back into .u32).
//
// The grid makes the SUITE_INPUT rows file-exclusive: gtest replays every row against every test of
// the file, and the Assume fails for any imm outside {5, 0x1000}, so no row of saturating_imm.cpp
// (whose imm takes arbitrary masked values) can be shared with this file. The original's two SMUL
// corner rows are carried over to keep them in the ordinary gtest run; the in-range 1 * 4096 = 4096
// row doubles as the W16/W64 wide-encode witness and 0x100000 * 0x1000 saturates W32 to INT32_MAX.
//
// Budget: every case forks two ways on the grid (short vs wide encode witness); the clamps compile
// to selects -- 2^3 = 8 terminal states, measured: 8 paths in ~9s.

#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000005},
    {0x0000000000000000, 0x0000000000001000},
    {0x0000000000000001, 0x0000000000001000},
    {0x0000000000100000, 0x0000000000001000},
)

static uint32_t SmulOracle16(uint64_t x, uint64_t imm)
{
    const __int128 product = static_cast<__int128>(INT16(UINT32(x))) * static_cast<__int128>(INT16(UINT16(imm)));
    return UINT32(INT16(product < INT16_MIN ? INT16_MIN : (product > INT16_MAX ? INT16_MAX : product)));
}

static uint32_t SmulOracle32(uint64_t x, uint64_t imm)
{
    const __int128 product = static_cast<__int128>(INT32(UINT32(x))) * static_cast<__int128>(INT32(UINT32(imm)));
    return UINT32(INT32(product < INT32_MIN ? INT32_MIN : (product > INT32_MAX ? INT32_MAX : product)));
}

static uint64_t SmulOracle64(uint64_t x, uint64_t imm)
{
    const __int128 product = static_cast<__int128>(INT64(x)) * static_cast<__int128>(INT64(imm));
    return UINT64(INT64(product < INT64_MIN ? INT64_MIN : (product > INT64_MAX ? INT64_MAX : product)));
}

#define SAT_IMM_CASE(NAME, OP, WIDTH, FIELD, EIMM, ORACLE)                                     \
    GENERIC_TEST(NAME##_ImmForm, x, imm)                                                       \
    {                                                                                          \
        klee_test::Assume(imm == 5 || imm == 0x1000);                                          \
        Emitter e;                                                                             \
        e.SatBinaryImm(Saturating::OP, Width::WIDTH, IReg::IR1, IReg::IR2, EIMM);              \
        e.Ret();                                                                               \
                                                                                               \
        auto code = e.Build(heap);                                                             \
        auto res = Interpret(code, U64(0), U64(x));                                            \
        EXPECT_EQ(res.FIELD, ORACLE(x, EIMM));                                                 \
    }

SAT_IMM_CASE(Smul16, SMUL, W16, u32, imm, SmulOracle16);
SAT_IMM_CASE(Smul32, SMUL, W32, u32, imm, SmulOracle32);
SAT_IMM_CASE(Smul64, SMUL, W64, u64, imm, SmulOracle64);

} // namespace Emitter
} // namespace Cbc
