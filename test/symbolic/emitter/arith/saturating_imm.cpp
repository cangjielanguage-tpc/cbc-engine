// Kleefication of test/emit_test_advanced.cpp EmitTest.SaturatingBinaryOps_Imm (rewrite-plan.md row
// #11, MERGED COMMIT ORDER step 13): the imm forms of the saturating ops whose imm participates
// linearly in the result -- SADD across all four widths and SLSL at W64. The multiply family is
// saturating_imm_mul.cpp: the SMUL short-form round trip turns the result equality into a
// multiplier-equivalence query STP cannot decide for a free operand (the div_imm.cpp lesson,
// measured while writing this file: a raw-masked-imm SMUL file times out the whole budget), so that
// file grid-Assumes the imm (checked_imm_pow.cpp technique) instead of masking it. The wide-encode
// disassembly the original pinned is kept by the concrete-imm case at the bottom of THIS file, not
// the mul file, because its single-field SUITE_INPUT row must stay legal for every test of its file
// and the mul file's grid Assume forbids rows outside the grid.
//
// Per-width imm legality: the emitter asserts the imm inside the width's signed or unsigned range
// (an out-of-range one would be silently truncated by the interpreter), and gtest replays every
// SUITE_INPUT row against every test of the file, so the imm is width-masked instead of Assumed
// (checked_imm.cpp technique): W8 -> imm & 0xff, W16 -> imm & 0xffff, W32 -> imm & 0xffffffff, W64
// unconstrained. The symbolic imm VALUE selects the short (B4xi12rr) vs wide (SBINIMM..W, 11 bytes)
// encode at W16..W64; the W8 mask proves the wide branch unreachable (which is why the original has
// no W8 wide rows). A constant CHECK_DISASM text over a symbolic imm is impossible (binary_imm.cpp
// precedent).
//
// Oracles mirror the engine (operations.h SatArith): both operands are widened to __int128 through
// the width's signed view, combined, and clamped into the target range, so the test-side and
// engine-side clamp branches fold into the same solver expressions (sat_mul.cpp shape) and the
// widened sum/shift cannot overflow, which keeps UBSan silent on every path. The W8/W16 views
// sign-extend per the WidthTraits facts documented in checked_imm.cpp: sget reads p.u32 through
// int8_t/int16_t and make() sign-extends the stype result back into .u32.
//
// No Assume: SADD/SLSL have no precondition to discharge (unlike the div/mod family, sat_div.cpp),
// so this file shares no rows with any Assume-carrying file, and the original SADD/SLSL rows are
// carried over as extra SUITE_INPUT rows to keep their clamp corners in the ordinary gtest run.
//
// Budget: the only symbolic br fork per case is the emitter's short-vs-wide encode branch (the
// clamps compile to selects); the W8 mask proves it short-only -- 2^4 + 1 = 17 terminal states,
// measured: 16 paths in ~14s for the five symbolic cases.

#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000},
    {0x0000000000000000, 0x0000000000000000},
    {0x0000000000000000, 0x0000000000000800},
    {0x0000000000000000, 0x0100000000000000},
    {0x0000000000000064, 0x0000000000000005},
    {0x000000000000007e, 0x0000000000000002},
    {0x0000000000007d00, 0x000000000000012c},
    {0x0000000000007fff, 0x000000000000012c},
    {0x0000000000000001, 0x00000000000007d0},
    {0x0000000000000001, 0x0000000000000003},
)

static uint32_t SaddOracle8(uint64_t x, uint64_t imm)
{
    const __int128 sum = static_cast<__int128>(INT8(UINT32(x))) + static_cast<__int128>(INT8(UINT8(imm)));
    return UINT32(INT8(sum < INT8_MIN ? INT8_MIN : (sum > INT8_MAX ? INT8_MAX : sum)));
}

static uint32_t SaddOracle16(uint64_t x, uint64_t imm)
{
    const __int128 sum = static_cast<__int128>(INT16(UINT32(x))) + static_cast<__int128>(INT16(UINT16(imm)));
    return UINT32(INT16(sum < INT16_MIN ? INT16_MIN : (sum > INT16_MAX ? INT16_MAX : sum)));
}

static uint32_t SaddOracle32(uint64_t x, uint64_t imm)
{
    const __int128 sum = static_cast<__int128>(INT32(UINT32(x))) + static_cast<__int128>(INT32(UINT32(imm)));
    return UINT32(INT32(sum < INT32_MIN ? INT32_MIN : (sum > INT32_MAX ? INT32_MAX : sum)));
}

static uint64_t SaddOracle64(uint64_t x, uint64_t imm)
{
    const __int128 sum = static_cast<__int128>(INT64(x)) + static_cast<__int128>(INT64(imm));
    return UINT64(INT64(sum < INT64_MIN ? INT64_MIN : (sum > INT64_MAX ? INT64_MAX : sum)));
}

static uint64_t SlslOracle64(uint64_t x, uint64_t imm)
{
    int64_t shift = INT64(imm);
    if (shift < 0) {
        shift = 0;
    }
    if (shift > 63) {
        shift = 63;
    }
    const __int128 v = static_cast<__int128>(static_cast<unsigned __int128>(INT64(x)) << shift);
    return UINT64(v < INT64_MIN ? INT64_MIN : (v > INT64_MAX ? INT64_MAX : v));
}

#define SAT_IMM_CASE(NAME, OP, WIDTH, FIELD, EIMM, ORACLE)                                     \
    GENERIC_TEST(NAME##_ImmForm, x, imm)                                                       \
    {                                                                                          \
        Emitter e;                                                                             \
        e.SatBinaryImm(Saturating::OP, Width::WIDTH, IReg::IR1, IReg::IR2, EIMM);              \
        e.Ret();                                                                               \
                                                                                               \
        auto code = e.Build(heap);                                                             \
        auto res = Interpret(code, U64(0), U64(x));                                            \
        EXPECT_EQ(res.FIELD, ORACLE(x, EIMM));                                                 \
    }

SAT_IMM_CASE(Sadd8, SADD, W8, u32, imm & 0xff, SaddOracle8);
SAT_IMM_CASE(Sadd16, SADD, W16, u32, imm & 0xffff, SaddOracle16);
SAT_IMM_CASE(Sadd32, SADD, W32, u32, imm & 0xffffffff, SaddOracle32);
SAT_IMM_CASE(Sadd64, SADD, W64, u64, imm, SaddOracle64);
SAT_IMM_CASE(Slsl64, SLSL, W64, u64, imm, SlslOracle64);

// The original pinned the wide-encode disassembly of its wide rows ("... IR2 4096", ret at 0x00b);
// that text is constant only for a concrete imm, so one case pins it: 0x1000 does not fit signed 12
// bits -> wide SBINIMM32W encode, 11 bytes, imm printed as the raw I64 value.
GENERIC_TEST(Smul32_WideImmDisasm, x)
{
    Emitter e;
    e.SatBinaryImm(Saturating::SMUL, Width::W32, IReg::IR1, IReg::IR2, 0x1000);
    e.Ret();

    auto code = e.Build(heap);
    CHECK_DISASM(code, "0x000: smul.32 IR1 IR2 4096", "0x00b: ret");
}

} // namespace Emitter
} // namespace Cbc
