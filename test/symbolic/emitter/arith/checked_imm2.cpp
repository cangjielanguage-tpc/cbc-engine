// Kleefication of test/emit_test_advanced.cpp EmitTest.CheckedBinaryOps_ImmShort +
// EmitTest.CheckedBinaryOps_ImmWide (rewrite-plan.md rows #9/#10, MERGED COMMIT ORDER step 11):
// the CSUB imm form (W32 short rows in the original ImmShort test, W64 wide rows in ImmWide -- one
// symbolic-imm case per width covers both encodings), the CUSUB W32 imm rows (same imm plumbing as
// CSUB, unsigned borrow predicate) and the CDIV W64 imm rows. Split from
// checked_imm.cpp because every W16/W32/W64 case forks four ways (overflow x short/wide encode):
// the per-file terminal-state product is capped by the solver budget, so the checked imm ops are
// spread over checked_imm / checked_imm2 / checked_imm_mul / checked_imm_shift / checked_imm_pow /
// checked_imm_uadd.
//
// CDIV: the original rows are all short-form (imm 7 / 0 / -1), so the emitter input is shaped to
// the 12-bit round trip (div_imm.cpp technique): the divisor the engine sees and the divisor the
// oracle divides by are the same expression, which keeps the quotient equivalence decidable for a
// free 64-bit dividend. Mirrors checked_reg.cpp conventions: no Assume on the divisor -- zero
// divisor (ArithmeticException) and INT64_MIN / -1 (DivOverflowException) stay reachable; both are
// payoffs this kleefication buys.
//
// No constant CHECK_DISASM over a symbolic imm (binary_imm.cpp precedent); the wide-encode text is
// pinned by the concrete-imm case in checked_imm.cpp.

#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000000},
    {0x0000000000000000, 0x0000000000000001},
    {0x0000000000000000, 0x0000000000000800},
    {0x0000000000000000, 0x0100000000000000},
    {0x0000000000000000, 0x8000000000000000},
    {0x8000000000000000, 0x0000000000000400},
    {0x8000000000000000, 0x0000000000000fff},
    {0x8000000000000000, 0x0100000000000000},
    {0x8000000000000000, 0x8000000000000000},
    {0xffffffff00000000, 0xffffffff80000000},
    {0xffffffff80000000, 0x0000000000000400},
    {0xffffffff80000000, 0xffffffff01000000},
    {0xffffffff80000000, 0xffffffff80000000},
    {0xffffffff00000000, 0x0000000000000100},
    {0xffffffff01000000, 0xffffffff01000000},
)

// carry/borrow forms of the signed overflow predicates (mirrors basic.cpp; width-agnostic)
template <class T> static constexpr T SignBit() { return T(1) << (sizeof(T) * 8 - 1); }

template <class T> static bool SignedAddOverflow(T l, T r, T delta) { return ((~(l ^ r) & (l ^ delta)) & SignBit<T>()) != 0; }

template <class T> static bool SignedSubOverflow(T l, T r, T delta)
{
    constexpr T b = SignBit<T>();
    if (r == b) {
        return (l & b) == 0;
    }
    return SignedAddOverflow(l, T(0) - r, delta);
}

static bool IsSubOverflowOracle32(uint64_t x, uint64_t imm)
{
    return SignedSubOverflow(UINT32(x), UINT32(imm), UINT32(UINT32(x) - UINT32(imm)));
}
static uint32_t CsubOracle32(uint64_t x, uint64_t imm) { return UINT32(UINT32(x) - UINT32(imm)); }

static bool IsSubOverflowOracle64(uint64_t x, uint64_t imm) { return SignedSubOverflow(x, imm, x - imm); }
static uint64_t CsubOracle64(uint64_t x, uint64_t imm) { return x - imm; }

// unsigned sub, borrow predicate shape from checked_reg2.cpp
static bool IsUSubOverflowOracle32(uint64_t x, uint64_t imm) { return UINT32(x) < UINT32(imm); }
static uint32_t CusubOracle32(uint64_t x, uint64_t imm) { return UINT32(x) - UINT32(imm); }

// Mirrors the engine check order (operations.h): zero divisor first, then INT64_MIN / -1
static Interpretation::Type CdivException64(int64_t left, int64_t right)
{
    if (right == 0) {
        return Interpretation::Type::ArithmeticException;
    }
    if (left == INT64_MIN && right == -1) {
        return Interpretation::Type::DivOverflowException;
    }
    return Interpretation::Type::Successful;
}

#define CHECKED_IMM_CASE(NAME, OP, EXC, WIDTH, FIELD, EIMM, ORACLE, IS_OVERFLOW)               \
    GENERIC_TEST(NAME##_ImmForm, x, imm)                                                       \
    {                                                                                          \
        Emitter e;                                                                             \
        e.BinaryImm(Checked::OP, Width::WIDTH, IReg::IR1, IReg::IR2, EIMM);                     \
        e.Ret();                                                                               \
                                                                                               \
        auto code = e.Build(heap);                                                             \
        const auto exc = InterpretThrows(code, U64(0), U64(x));                                \
        if (IS_OVERFLOW(x, EIMM)) {                                                            \
            EXPECT_EQ(exc, Interpretation::Type::EXC);                                         \
        } else {                                                                               \
            EXPECT_EQ(exc, Interpretation::Type::Successful);                                  \
            EXPECT_EQ(Interpret(code, U64(0), U64(x)).FIELD, ORACLE(x, EIMM));                 \
        }                                                                                      \
    }

CHECKED_IMM_CASE(Csub32, CSUB, SubOverflowException, W32, u32, imm & 0xffffffff, CsubOracle32, IsSubOverflowOracle32);
CHECKED_IMM_CASE(Csub64, CSUB, SubOverflowException, W64, u64, imm, CsubOracle64, IsSubOverflowOracle64);
CHECKED_IMM_CASE(Cusub32, CUSUB, SubOverflowException, W32, u32, imm & 0xffffffff, CusubOracle32, IsUSubOverflowOracle32);

GENERIC_TEST(Cdiv64_ImmForm, x, imm)
{
    const int64_t divisor = INT64(MathUtils::SignExtend(imm & 0xfff, 12));
    Emitter e;
    e.BinaryImm(Checked::CDIV, Width::W64, IReg::IR1, IReg::IR2, MathUtils::SignExtend(imm & 0xfff, 12));
    e.Ret();

    auto code = e.Build(heap);
    const auto exc = InterpretThrows(code, U64(0), U64(x));
    EXPECT_EQ(exc, CdivException64(INT64(x), divisor));
    if (CdivException64(INT64(x), divisor) == Interpretation::Type::Successful) {
        EXPECT_EQ(Interpret(code, U64(0), U64(x)).u64, UINT64(INT64(x) / divisor));
    }
}

} // namespace Emitter
} // namespace Cbc
