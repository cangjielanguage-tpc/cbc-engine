// Kleefication of test/emit_test_advanced.cpp EmitTest.CheckedBinaryOps_ImmShort +
// EmitTest.CheckedBinaryOps_ImmWide (rewrite-plan.md rows #9/#10, MERGED COMMIT ORDER step 11):
// the CADD imm form across all four widths. One symbolic-imm case per width covers both original
// tests at once: the imm VALUE selects the short (B4xi12rr) vs wide (B11xrrri64) encode, and both
// encodings transport the same operand (the short form sign-extends its 12-bit field, which is the
// identity for any in-width value), so one width-masked oracle per width serves both paths.
//
// Per-width imm legality: for W8/W16/W32 the emitter asserts the imm inside the width's signed or
// unsigned range, and SUITE_INPUT rows are replayed against every test of the file in the ordinary
// build, so per-width legal ranges cannot be expressed with Assume (cf. store_frame_imm.cpp) --
// the imm is width-masked instead: W8 -> imm & 0xff (always short-encoded: the range assert makes
// the wide branch unreachable, which is why the original ImmWide test has no W8 rows), W16 ->
// imm & 0xffff, W32 -> imm & 0xffffffff, W64 unconstrained.
//
// Budget: every W16/W32/W64 case forks four ways (overflow x short/wide encode), so the CADD
// family is this file's whole KLEE budget; the remaining checked imm ops live in checked_imm2 /
// checked_imm_mul / checked_imm_shift / checked_imm_pow / checked_imm_uadd.cpp. No constant
// CHECK_DISASM text over a
// symbolic imm (binary_imm.cpp precedent); the wide-encode disassembly the original pinned is kept
// by the single concrete-imm case at the bottom.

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
    {0x7f00000000000000, 0x0100000000000000},
    {0x7fffffffffffff00, 0x0000000000000100},
    {0xffffffff7f000000, 0xffffffff01000000},
    {0xffffffff7fffff00, 0xffffffff00000100},
    {0xffffffffffff7800, 0xffffffffffff0800},
    {0xffffffffffff7f00, 0xffffffffffff0100},
    {0xffffffffffffff20, 0x0000000000000060},
)

// carry form of the signed-add overflow predicate (mirrors basic.cpp; width-agnostic)
template <class T> static constexpr T SignBit() { return T(1) << (sizeof(T) * 8 - 1); }

template <class T> static bool SignedAddOverflow(T l, T r, T delta) { return ((~(l ^ r) & (l ^ delta)) & SignBit<T>()) != 0; }

static bool IsAddOverflowOracle8(uint64_t x, uint64_t imm)
{
    return SignedAddOverflow(UINT8(x), UINT8(imm), UINT8(UINT8(x) + UINT8(imm)));
}
// the engine's W8 make() sign-extends the stype result into .u32 (WidthTraits<Width::W8>)
static uint32_t CaddOracle8(uint64_t x, uint64_t imm) { return UINT32(INT8(UINT8(UINT8(x) + UINT8(imm)))); }

static bool IsAddOverflowOracle16(uint64_t x, uint64_t imm)
{
    return SignedAddOverflow(UINT16(x), UINT16(imm), UINT16(UINT16(x) + UINT16(imm)));
}
static uint32_t CaddOracle16(uint64_t x, uint64_t imm) { return UINT32(INT16(UINT16(UINT16(x) + UINT16(imm)))); }

static bool IsAddOverflowOracle32(uint64_t x, uint64_t imm)
{
    return SignedAddOverflow(UINT32(x), UINT32(imm), UINT32(UINT32(x) + UINT32(imm)));
}
static uint32_t CaddOracle32(uint64_t x, uint64_t imm) { return UINT32(UINT32(x) + UINT32(imm)); }

static bool IsAddOverflowOracle64(uint64_t x, uint64_t imm) { return SignedAddOverflow(x, imm, x + imm); }
static uint64_t CaddOracle64(uint64_t x, uint64_t imm) { return x + imm; }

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

CHECKED_IMM_CASE(Cadd8, CADD, AddOverflowException, W8, u32, imm & 0xff, CaddOracle8, IsAddOverflowOracle8);
CHECKED_IMM_CASE(Cadd16, CADD, AddOverflowException, W16, u32, imm & 0xffff, CaddOracle16, IsAddOverflowOracle16);
CHECKED_IMM_CASE(Cadd32, CADD, AddOverflowException, W32, u32, imm & 0xffffffff, CaddOracle32, IsAddOverflowOracle32);
CHECKED_IMM_CASE(Cadd64, CADD, AddOverflowException, W64, u64, imm, CaddOracle64, IsAddOverflowOracle64);

// The original ImmWide rows pinned the wide-encode disassembly ("... IR2 4096", ret at 0x00b);
// that text is constant only for a concrete imm, so one case pins it: 0x1000 does not fit signed
// 12 bits -> wide B11xrrri64 encode, 11 bytes, imm printed as the raw I64 value.
GENERIC_TEST(Cadd32_WideImmDisasm, x)
{
    Emitter e;
    e.BinaryImm(Checked::CADD, Width::W32, IReg::IR1, IReg::IR2, 0x1000);
    e.Ret();

    auto code = e.Build(heap);
    CHECK_DISASM(code, "0x000: cadd.32 IR1 IR2 4096", "0x00b: ret");
}

} // namespace Emitter
} // namespace Cbc
