// Kleefication of test/emit_test_advanced.cpp EmitTest.SaturatingBinaryOps_Reg (rewrite-plan.md
// MERGED COMMIT ORDER step 14, add-plan.md row #6): the W8/W16 register-form saturating div/mod
// family, signed SDIV/SMOD and unsigned SUDIV/SUMOD (the unsigned half has no original rows --
// SatArithU was never exercised by any gtest -- and joins this step per add-plan.md row #5). This
// is narrow_reg.cpp's div/mod half, split off because SDIV/SMOD's `right == -1 && left == smin`
// special case is the one branch KLEE's SimplifyCFG cannot fold away (the guarded division cannot
// be speculated): 3 paths per signed test, so 8 tests would multiply any clamp/shift file by 81
// and its states x sweep product past the runner's wall clock (sat_div.cpp is the same split at
// W32/W64).
//
// SatArith/SatArithU ASSERT on a zero divisor (reaching it is a compiler bug: divcheck guards the
// emitted code), so every test Assume()s the divisor away, mirroring div.cpp. The assume is
// uniform across the file because gtest replays every SUITE_INPUT row against every test of the
// file, and UINT8(y) != 0 implies every narrow divisor view is nonzero (INT8/INT16/UINT8/UINT16),
// so one form covers SDIV/SMOD/SUDIV/SUMOD at both widths.
//
// WidthTraits facts (operations.h): sget reads the .u32 register through the width's signed view
// and make() writes the result back SIGN-extended into .u32, so every result is compared in .u32.
// The oracle mirrors the engine check order (special case first, then the division), with the
// smin bound as a constexpr local -- the operations.h pattern; a constexpr function call in the
// branch materializes an extra block and deshapes the branch for the solver. The payoff rows are
// the value: smin / -1 saturates to smax and smin % -1 is 0, both guarded before the C division
// so UBSan stays silent on every path.
//
// Budget (measured): SDIV/SMOD fork 3 paths each, SUDIV/SUMOD have no branch beyond the
// Assume-discharged engine ASSERT -- 4 x 3 x 1 x 1 = 81 terminal states; the per-state sweep over
// 8 tests (~170k instructions each) puts the whole run at ~110M instructions, ~50s wall clock
// (measured on an identical-shape probe), inside the runner's limit.

#include <limits>

#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000, 0xffffffffffffff01},
    {0x0000000000000000, 0xffffffffffffffff},
    {0xffffffffffffff80, 0xffffffffffffffff},
    {0xffffffffffff8000, 0xffffffffffffffff},
    {0x0000000000000081, 0x0000000000000002},
    {0x000000000000ffff, 0x0000000000000002},
    {0x0000000000008001, 0x0000000000000003},
    {0x00000000deadbeef, 0x0000000000000101},
)

// SDIV/SMOD mirror the engine check order (operations.h): the smin / -1 special case first, then
// the division; the divisor is nonzero on every path (uniform Assume below), so UBSan stays
// silent. The guarded division cannot be speculated, so this branch is the file's one real fork
// (3 paths per test).
template <class T> static uint32_t SdivN(uint64_t x, uint64_t y)
{
    constexpr T kMin = std::numeric_limits<T>::min();
    constexpr T kMax = std::numeric_limits<T>::max();
    const T l = static_cast<T>(UINT32(x));
    const T r = static_cast<T>(UINT32(y));
    if (r == -1 && l == kMin) {
        return UINT32(kMax);
    }
    return UINT32(l / r);
}

template <class T> static uint32_t SmodN(uint64_t x, uint64_t y)
{
    constexpr T kMin = std::numeric_limits<T>::min();
    const T l = static_cast<T>(UINT32(x));
    const T r = static_cast<T>(UINT32(y));
    if (r == -1 && l == kMin) {
        return 0;
    }
    return UINT32(l % r);
}

// SUDIV/SUMOD have no branch on either side beyond the engine's zero-divisor ASSERT, which the
// uniform Assume discharges -- 1 path per test.
template <class T> static uint32_t SudivN(uint64_t x, uint64_t y) { return UINT32(static_cast<T>(UINT32(x)) / static_cast<T>(UINT32(y))); }
template <class T> static uint32_t SumodN(uint64_t x, uint64_t y) { return UINT32(static_cast<T>(UINT32(x)) % static_cast<T>(UINT32(y))); }

#define SAT_CASE(NAME, OP, WIDTH, MNEMONIC, ORACLE)                                           \
    GENERIC_TEST(NAME##_RegisterForm, x, y)                                                   \
    {                                                                                         \
        klee_test::Assume(UINT8(UINT32(y)) != 0);                                             \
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

SAT_CASE(Sdiv8,  SDIV,  W8,  "sdiv.8",  SdivN<int8_t>);
SAT_CASE(Sdiv16, SDIV,  W16, "sdiv.16", SdivN<int16_t>);
SAT_CASE(Smod8,  SMOD,  W8,  "smod.8",  SmodN<int8_t>);
SAT_CASE(Smod16, SMOD,  W16, "smod.16", SmodN<int16_t>);

SAT_CASE(Sudiv8,  SUDIV,  W8,  "sudiv.8",  SudivN<uint8_t>);
SAT_CASE(Sudiv16, SUDIV,  W16, "sudiv.16", SudivN<uint16_t>);
SAT_CASE(Sumod8,  SUMOD,  W8,  "sumod.8",  SumodN<uint8_t>);
SAT_CASE(Sumod16, SUMOD,  W16, "sumod.16", SumodN<uint16_t>);

} // namespace Emitter
} // namespace Cbc
