// Kleefication of test/emit_test_advanced.cpp EmitTest.SaturatingBinaryOps_Reg (rewrite-plan.md
// MERGED COMMIT ORDER step 14, add-plan.md row #6): the W8/W16 register-form saturating
// add/sub/mul/shift surface. The deleted SaturatingBinaryOps_Reg gtest pinned only SADD W8/W16
// here (sadd.8 120+10 -> 127, sadd.16 32767+1 -> 32767); those rows are restored symbolically and
// every other narrow row is new surface -- SatArithU<W8/W16> had zero coverage anywhere before
// this step. The imm-form files (saturating_imm.cpp, saturating_imm_mul.cpp) cover SADD/SMUL
// W8/W16 in imm form only; the register form was empty, and Emitter::SatBinary encodes all four
// widths (SBIN8/SBIN16, no assert) with the interpretation loop dispatching them generically, so
// every narrow row is emittable.
//
// WidthTraits facts the oracles rely on (operations.h): sget/uget read the .u32 register through
// the width's signed/unsigned view, and make() writes the result back SIGN-extended (stype) or
// ZERO-extended (utype) into .u32, so every narrow result is compared in .u32. The engine code is
// width-generic, so one templated oracle per op serves both widths (int8_t/uint8_t vs
// int16_t/uint16_t), mirroring the engine's own SatArith<width> templates.
//
// Cost model (measured): the clamp ternaries of both the engine and the oracle fold into select
// instructions (sat_mul.cpp/sat_shift.cpp shape: 1 path per test) only while the range bounds are
// constants. The bounds must come from constexpr locals -- the engine's own `constexpr stype smax
// = std::numeric_limits<stype>::max()` pattern (operations.h): a constexpr FUNCTION call in a
// ternary arm materializes the arm into a non-empty block, the clamp phi grows a third
// predecessor and KLEE's SimplifyCFG stops folding, so every clamp turns into a real fork
// (measured: a draft of this file with WMin<T>()/WMax<T>() calls hit 3559 states and 475M
// instructions before timing out). SUSUB needs the same care in the other direction: its ternary
// is widened through `unsigned __int128` exactly like operations.h SatArithU -- the narrow-T
// ternary shape feeds the phi's false edge straight from the branch block, which SimplifyCFG
// likewise refuses to fold (measured: 2 real forks x 2 widths = 4x the state count).
//
// Budget: 20 tests x 1 path = 20 terminal states; the per-state sweep over 20 tests (~170k
// instructions each) keeps the whole run at ~70M instructions, inside the runner's wall clock
// (the per-file states x sweep product is what costs time). SDIV/SMOD/SUDIV/SUMOD are split into
// narrow_reg_div.cpp: their smin/-1 special-case branch survives SimplifyCFG (the guarded
// division cannot be speculated) and would multiply this file's states by 81, blowing the same
// budget. No Assumes: nothing here reaches an engine ASSERT or division, unlike narrow_reg_div.cpp.
// SPOW is the one excluded arm: its pinned exponent grid makes rows file-exclusive (sat_pow.cpp
// precedent); the W32/W64 SPOW files already cover the loop.

#include <limits>

#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000000},
    {0x000000000000000a, 0x00000000000000ff},
    {0x0000000000000078, 0x000000000000000a},
    {0x000000000000007f, 0x0000000000000001},
    {0x0000000000000080, 0x0000000000000001},
    {0x000000000000007f, 0x00000000000000ff},
    {0x0000000000000080, 0x00000000000000ff},
    {0x00000000000000ff, 0x0000000000000002},
    {0x0000000000000001, 0x0000000000000008},
    {0x0000000000000001, 0x00000000000000ff},
    {0x0000000000000080, 0x0000000000000080},
    {0x0000000000007fff, 0x0000000000000001},
    {0x0000000000008000, 0x0000000000000001},
    {0x0000000000007fff, 0x000000000000ffff},
    {0x0000000000008000, 0x000000000000ffff},
    {0x000000000000ffff, 0x0000000000000002},
    {0x0000000000000001, 0x0000000000000010},
    {0x00000000deadbeef, 0x0000000000000101},
)

// Signed saturating combine (SADD/SSUB/SMUL/SLSL): both operands widened to __int128 through the
// width's signed view, combined, clamped into the signed range. Bounds are constexpr locals --
// the operations.h makeS shape, which is what keeps the ternaries foldable (see the cost model
// in the header).
template <class T> static uint32_t SaddN(uint64_t x, uint64_t y)
{
    constexpr T kMin = std::numeric_limits<T>::min();
    constexpr T kMax = std::numeric_limits<T>::max();
    const __int128 v = static_cast<__int128>(static_cast<T>(UINT32(x))) + static_cast<__int128>(static_cast<T>(UINT32(y)));
    return UINT32(static_cast<T>(v < kMin ? kMin : (v > kMax ? kMax : v)));
}

template <class T> static uint32_t SsubN(uint64_t x, uint64_t y)
{
    constexpr T kMin = std::numeric_limits<T>::min();
    constexpr T kMax = std::numeric_limits<T>::max();
    const __int128 v = static_cast<__int128>(static_cast<T>(UINT32(x))) - static_cast<__int128>(static_cast<T>(UINT32(y)));
    return UINT32(static_cast<T>(v < kMin ? kMin : (v > kMax ? kMax : v)));
}

template <class T> static uint32_t SmulN(uint64_t x, uint64_t y)
{
    constexpr T kMin = std::numeric_limits<T>::min();
    constexpr T kMax = std::numeric_limits<T>::max();
    const __int128 v = static_cast<__int128>(static_cast<T>(UINT32(x))) * static_cast<__int128>(static_cast<T>(UINT32(y)));
    return UINT32(static_cast<T>(v < kMin ? kMin : (v > kMax ? kMax : v)));
}

// SLSL/SASR/SULSL/SULSR clamp the shift amount to [0, width-1] (operations.h); the widened shift
// itself cannot leave __int128, which keeps UBSan silent on every path. The clamp if-statements
// compile to conditional stores (select) in both the engine and this oracle, so they do not fork.
template <class T> static int64_t ClampedShift(uint64_t y)
{
    int64_t shift = static_cast<int64_t>(static_cast<T>(UINT32(y)));
    if (shift < 0) {
        shift = 0;
    }
    constexpr int64_t bitWidth = sizeof(T) * 8;
    if (shift > bitWidth - 1) {
        shift = bitWidth - 1;
    }
    return shift;
}

template <class T> static uint32_t SlslN(uint64_t x, uint64_t y)
{
    constexpr T kMin = std::numeric_limits<T>::min();
    constexpr T kMax = std::numeric_limits<T>::max();
    const int64_t shift = ClampedShift<T>(y);
    const __int128 v = static_cast<__int128>(static_cast<unsigned __int128>(static_cast<T>(UINT32(x))) << shift);
    return UINT32(static_cast<T>(v < kMin ? kMin : (v > kMax ? kMax : v)));
}

template <class T> static uint32_t SasrN(uint64_t x, uint64_t y)
{
    return UINT32(static_cast<T>(static_cast<T>(UINT32(x)) >> ClampedShift<T>(y)));
}

// Unsigned saturating combine (SUADD/SUSUB/SUMUL/SULSL): widened through the unsigned view,
// clamped into the unsigned range; SUSUB floors at zero instead of wrapping, in the operations.h
// SatArithU widening (see the cost model in the header for why the widening matters).
template <class T> static uint32_t SuaddN(uint64_t x, uint64_t y)
{
    constexpr T kMax = std::numeric_limits<T>::max();
    const unsigned __int128 v = static_cast<unsigned __int128>(static_cast<T>(UINT32(x))) + static_cast<unsigned __int128>(static_cast<T>(UINT32(y)));
    return UINT32(static_cast<T>(v > kMax ? kMax : v));
}

template <class T> static uint32_t SusubN(uint64_t x, uint64_t y)
{
    const unsigned __int128 l = static_cast<unsigned __int128>(static_cast<T>(UINT32(x)));
    const unsigned __int128 r = static_cast<unsigned __int128>(static_cast<T>(UINT32(y)));
    return UINT32(static_cast<T>(l >= r ? l - r : 0));
}

template <class T> static uint32_t SumulN(uint64_t x, uint64_t y)
{
    constexpr T kMax = std::numeric_limits<T>::max();
    const unsigned __int128 v = static_cast<unsigned __int128>(static_cast<T>(UINT32(x))) * static_cast<unsigned __int128>(static_cast<T>(UINT32(y)));
    return UINT32(static_cast<T>(v > kMax ? kMax : v));
}

template <class T> static uint32_t SulslN(uint64_t x, uint64_t y)
{
    constexpr T kMax = std::numeric_limits<T>::max();
    const int64_t shift = ClampedShift<T>(y);
    const unsigned __int128 v = static_cast<unsigned __int128>(static_cast<T>(UINT32(x))) << shift;
    return UINT32(static_cast<T>(v > kMax ? kMax : v));
}

template <class T> static uint32_t SulsrN(uint64_t x, uint64_t y)
{
    return UINT32(static_cast<T>(static_cast<T>(UINT32(x)) >> ClampedShift<T>(y)));
}

#define SAT_CASE(NAME, OP, WIDTH, MNEMONIC, ORACLE)                                           \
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
        EXPECT_EQ(res.u32, ORACLE(x, y));                                                     \
    }

SAT_CASE(Sadd8,  SADD,  W8,  "sadd.8",  SaddN<int8_t>);
SAT_CASE(Sadd16, SADD,  W16, "sadd.16", SaddN<int16_t>);
SAT_CASE(Ssub8,  SSUB,  W8,  "ssub.8",  SsubN<int8_t>);
SAT_CASE(Ssub16, SSUB,  W16, "ssub.16", SsubN<int16_t>);
SAT_CASE(Smul8,  SMUL,  W8,  "smul.8",  SmulN<int8_t>);
SAT_CASE(Smul16, SMUL,  W16, "smul.16", SmulN<int16_t>);

SAT_CASE(Suadd8,  SUADD,  W8,  "suadd.8",  SuaddN<uint8_t>);
SAT_CASE(Suadd16, SUADD,  W16, "suadd.16", SuaddN<uint16_t>);
SAT_CASE(Susub8,  SUSUB,  W8,  "susub.8",  SusubN<uint8_t>);
SAT_CASE(Susub16, SUSUB,  W16, "susub.16", SusubN<uint16_t>);
SAT_CASE(Sumul8,  SUMUL,  W8,  "sumul.8",  SumulN<uint8_t>);
SAT_CASE(Sumul16, SUMUL,  W16, "sumul.16", SumulN<uint16_t>);

SAT_CASE(Slsl8,  SLSL,  W8,  "slsl.8",  SlslN<int8_t>);
SAT_CASE(Slsl16, SLSL,  W16, "slsl.16", SlslN<int16_t>);
SAT_CASE(Sasr8,  SASR,  W8,  "sasr.8",  SasrN<int8_t>);
SAT_CASE(Sasr16, SASR,  W16, "sasr.16", SasrN<int16_t>);

SAT_CASE(Sulsl8,  SULSL,  W8,  "sulsl.8",  SulslN<uint8_t>);
SAT_CASE(Sulsl16, SULSL,  W16, "sulsl.16", SulslN<uint16_t>);
SAT_CASE(Sulsr8,  SULSR,  W8,  "sulsr.8",  SulsrN<uint8_t>);
SAT_CASE(Sulsr16, SULSR,  W16, "sulsr.16", SulsrN<uint16_t>);

} // namespace Emitter
} // namespace Cbc
