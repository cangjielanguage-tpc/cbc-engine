// Kleefication of test/emit_test_advanced.cpp EmitTest.CheckedBinaryOps_Reg (rewrite-plan.md
// MERGED COMMIT ORDER step 14, add-plan.md row #6): the W8/W16 register-form checked add/sub
// pairs. The deleted CheckedBinaryOps_Reg gtest pinned CADD W8/W16 and CSUB W8 here (cadd.8
// 100+27, cadd.16 30000+1000, csub.8 5-7); those rows are restored symbolically alongside the
// wrap corners. The imm-form files already cover CADD W8/W16 in imm form only;
// Emitter::Binary(Checked, ...) encodes all four widths (CBIN8/CBIN16, no assert -- unlike Common
// Binary, which is W32/W64-only) and the interpretation loop dispatches them generically, so
// every narrow row is emittable and interpretable.
//
// WidthTraits fact (operations.h): the result is written through make(stype), which SIGN-extends
// the narrow result into .u32, so every success value is compared in .u32 (checked_imm.cpp
// CaddOracle8/16 precedent). The overflow predicates reuse the carry forms of
// basic.cpp/checked_imm.cpp over the width's unsigned view -- signed-overflow detection depends
// only on the sign bit of the wrapped 8/16-bit result.
//
// Budget (measured): CADD/CSUB fork on the overflow predicate -- 2 paths each (checked_reg2.cpp
// pattern), 4 tests = 16 terminal states; the per-state sweep over 4 tests (~170k instructions
// each) is ~11M instructions, seconds of wall clock. CDIV is split into narrow_reg_cdiv.cpp (its
// div0 + min/-1 exception branches would multiply this file by 16-25; checked_reg.cpp is the
// same split at W32/W64), and the remaining narrow checked ops (CMUL/CUADD/CUSUB/CUMUL/CLSL/
// CLSR/CASR/CPOW) would multiply past the ~320 per-file state budget on top of any of these
// sets, so they stay W32/W64-only -- the step's documented deviation. SPOW/CPOW need
// file-exclusive grids (sat_pow.cpp/checked_pow.cpp precedent) and are likewise excluded.

#include <limits>

#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000000},
    {0x0000000000000000, 0xffffffffffff8000},
    {0x0000000000000000, 0xffffffffffffff80},
    {0x0000000000000005, 0x0000000000000007},
    {0x0000000000000064, 0x000000000000001b},
    {0x0000000000000078, 0x000000000000000a},
    {0x0000000000007530, 0x00000000000003e8},
    {0x000000000000007f, 0x0000000000000001},
    {0x0000000000000080, 0x0000000000000001},
    {0x000000000000007f, 0x00000000000000ff},
    {0x0000000000000080, 0x00000000000000ff},
    {0x0000000000000080, 0x0000000000000080},
    {0x0000000000007fff, 0x0000000000000001},
    {0x0000000000008000, 0x0000000000000001},
    {0x0000000000008000, 0x000000000000ffff},
    {0x0000000000007f01, 0x00000000000001ff},
    {0x000000000000fff6, 0x0000000000000002},
    {0x00000000deadbeef00, 0x0000000000000101},
    {0xffffffffffff7fff, 0xffffffffffff0001},
    {0xffffffffffff8000, 0xffffffffffff0001},
    {0xffffffffffff8000, 0xffffffffffff8000},
    {0xffffffffffffff7f, 0xffffffffffffff01},
    {0xffffffffffffff80, 0xffffffffffffff01},
    {0xffffffffffffff80, 0xffffffffffffff80},
)

// carry form of the signed overflow predicates (mirrors basic.cpp/checked_imm.cpp; width-agnostic)
template <class T> static constexpr T SignBit() { return T(1) << (sizeof(T) * 8 - 1); }

template <class T> static bool SignedAddOverflow(T l, T r, T delta) { return ((~(l ^ r) & (l ^ delta)) & SignBit<T>()) != 0; }

template <class T> static bool SignedSubOverflow(T l, T r, T delta)
{
    constexpr T b = SignBit<T>();
    if (r == b) {
        return (l & b) == 0;
    }
    return SignedAddOverflow(l, static_cast<T>(T(0) - r), delta);
}

static bool IsAddOverflowOracle8(uint64_t x, uint64_t y) { return SignedAddOverflow(UINT8(x), UINT8(y), UINT8(UINT8(x) + UINT8(y))); }
static uint32_t CaddOracle8(uint64_t x, uint64_t y) { return UINT32(INT8(UINT8(UINT8(x) + UINT8(y)))); }
static bool IsSubOverflowOracle8(uint64_t x, uint64_t y) { return SignedSubOverflow(UINT8(x), UINT8(y), UINT8(UINT8(x) - UINT8(y))); }
static uint32_t CsubOracle8(uint64_t x, uint64_t y) { return UINT32(INT8(UINT8(UINT8(x) - UINT8(y)))); }

static bool IsAddOverflowOracle16(uint64_t x, uint64_t y) { return SignedAddOverflow(UINT16(x), UINT16(y), UINT16(UINT16(x) + UINT16(y))); }
static uint32_t CaddOracle16(uint64_t x, uint64_t y) { return UINT32(INT16(UINT16(UINT16(x) + UINT16(y)))); }
static bool IsSubOverflowOracle16(uint64_t x, uint64_t y) { return SignedSubOverflow(UINT16(x), UINT16(y), UINT16(UINT16(x) - UINT16(y))); }
static uint32_t CsubOracle16(uint64_t x, uint64_t y) { return UINT32(INT16(UINT16(UINT16(x) - UINT16(y)))); }

#define CHECKED_CASE(NAME, OP, EXC, WIDTH, MNEMONIC, ORACLE, IS_OVERFLOW)                     \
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
            EXPECT_EQ(Interpret(code, U64(0), U64(x), U64(y)).u32, ORACLE(x, y));             \
        }                                                                                     \
    }

CHECKED_CASE(Cadd8, CADD, AddOverflowException, W8, "cadd.8", CaddOracle8, IsAddOverflowOracle8);
CHECKED_CASE(Cadd16, CADD, AddOverflowException, W16, "cadd.16", CaddOracle16, IsAddOverflowOracle16);
CHECKED_CASE(Csub8, CSUB, SubOverflowException, W8, "csub.8", CsubOracle8, IsSubOverflowOracle8);
CHECKED_CASE(Csub16, CSUB, SubOverflowException, W16, "csub.16", CsubOracle16, IsSubOverflowOracle16);

} // namespace Emitter
} // namespace Cbc
