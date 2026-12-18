// Kleefication of test/emit_test_advanced.cpp EmitTest.BinaryOps_Imm div/rem rows (rewrite-plan.md
// row #8, MERGED COMMIT ORDER step 8). Separated from binary_imm.cpp for two reasons:
//   - zero divisor: the engine HALTs on it and cbc-compiler does not emit it (cf. div.cpp), so these
//     tests Assume a non-zero divisor; that would make binary_imm.cpp's shared SUITE_INPUT rows
//     (imm & 0xfff == 0) illegal here (every row must be legal for every test of a file);
//   - solver cost: with the raw symbolic imm, the short (B4xi12rr) encode round trip (imm & 0xfff ->
//     SignExtend 12) turns the final equality into a divisor-equivalence query STP cannot decide for
//     a free 64-bit x. Shaping the emitter input and the oracle to the same 12-bit value keeps x
//     fully free while still verifying the short-form transport (field width, sign extension) and the
//     op itself. The wide (B11xrrri64) encode transport is op-agnostic and is covered by the add/sub
//     cases of binary_imm.cpp.
//
// Conventions follow div.cpp: division by zero is excluded intentionally, and the INT64_MIN / -1
// corner mirrors the engine (sdiv yields the dividend, srem yields zero).

#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000001},
    {0x8000000000000000, 0x0000000000000fff},
)

static uint64_t SdivImmOracle64(uint64_t x, uint64_t imm)
{
    const int64_t l = INT64(x);
    const int64_t r = INT64(MathUtils::SignExtend(imm & 0xfff, 12));
    if (l == INT64_MIN && r == -1) {
        return x;
    }
    return UINT64(l / r);
}

static uint64_t SremImmOracle64(uint64_t x, uint64_t imm)
{
    const int64_t l = INT64(x);
    const int64_t r = INT64(MathUtils::SignExtend(imm & 0xfff, 12));
    if (l == INT64_MIN && r == -1) {
        return 0;
    }
    return UINT64(l % r);
}

static uint64_t UdivImmOracle64(uint64_t x, uint64_t imm) { return x / MathUtils::SignExtend(imm & 0xfff, 12); }
static uint64_t UremImmOracle64(uint64_t x, uint64_t imm) { return x % MathUtils::SignExtend(imm & 0xfff, 12); }

#define IMM12_CASE(NAME, OP, ORACLE)                                                                          \
    GENERIC_TEST(NAME##_ImmForm, x, imm)                                                                      \
    {                                                                                                         \
        klee_test::Assume((imm & 0xfff) != 0);                                                                \
        Emitter e;                                                                                            \
        e.BinaryImm(Common::OP, Width::W64, IReg::IR1, IReg::IR1, MathUtils::SignExtend(imm & 0xfff, 12));    \
        e.Ret();                                                                                              \
                                                                                                              \
        auto code = e.Build(heap);                                                                            \
        auto res = Interpret(code, U64(x), U64(imm));                                                         \
        EXPECT_EQ(res.u64, ORACLE(x, imm));                                                                   \
    }

IMM12_CASE(Sdiv64, SDIV, SdivImmOracle64);
IMM12_CASE(Srem64, SREM, SremImmOracle64);
IMM12_CASE(Udiv64, UDIV, UdivImmOracle64);
IMM12_CASE(Urem64, UREM, UremImmOracle64);

} // namespace Emitter
} // namespace Cbc
