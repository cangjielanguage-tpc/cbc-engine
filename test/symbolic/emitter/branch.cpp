// Kleefication of test/emit_test_simple.cpp (rewrite-plan.md rows #15 + #14 + #22 + #23, MERGED
// COMMIT ORDER step 7): plain conditional branch, set-compare-imm, negation and a chained
// 12-bit-imm arithmetic sequence.
//
// Every oracle below is a total function of the register inputs, so the whole input space is
// covered symbolically with no Assume at all -- which is also what makes the mixed 1/2-field
// SUITE_INPUT rows legal for every case (cf. checks.cpp):
//   - bcc.32 eq IR1 IR2 skips the add when the compare holds. Compare<CC::EQ, W32> is bitwise u32
//     equality (signedness is irrelevant for EQ) and the add lands in IR1, so the result is x when
//     taken and (uint32)(x + y) when not. A taken bcc advances the reader by a symbolic delta, so
//     the next opcode fetch is a symbolic-offset read and KLEE sends the whole backing array of the
//     bytecode buffer to STP -- the shared 16 KiB test heap overflows its stack, hence this test
//     builds into its own tiny per-run LimitedHeap.
//   - scci.64 ne IR1 IR2 imm stores 1/0 as a full u64; the immediate itself is symbolic, so KLEE
//     covers both encodings: the B4xi12rr short form (imm fits signed 12 bits, decode sign-extends
//     imm12 back) and the B11xrrri64 wide form (the original's 1048576 / 1<<40 rows). The original
//     CHECK_DISASM pins the wide form only and cannot survive a symbolic imm, hence dropped (cf.
//     binary_imm.cpp).
//   - the W32 sub (negation) and add/add/sub chain keep fixed immediates, so their CHECK_DISASM
//     stays intact; per-op W32 wraps compose into a single wrap (e.g. neg 1 -> 0xffffffff).
//
// W32 results are compared via res.u32 as in the original tests: interpreter writes of a
// .u32-designated union primitive leave the upper 32 register bits indeterminate (KLEE found
// exactly this), so only the low half is defined; scci stores a .u64 value, hence res.u64.
//
// The SUITE_INPUT rows keep the original tests' fixed combos as ordinary-build regression samples;
// 1-field rows zero-fill the missing operand (bcc y = 0 falls into the not-taken half-space, scci
// imm = 0 takes the short encode).

#include "../../emit_test_common.h"
#include "../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000002, 0x0000000000000002},
    {0x0000000000000002, 0x0000000000000001},
    {0x000000000000000a},
    {0x0000000000000001},
    {0x0000000000000000, 0x0000010000000000},
    {0x0000010000000000, 0x0000010000000000},
    {0x0000000000000000},
    {0x0000000000000000, 0x0000000000000000},
    {0x0000000000000000, 0x0100000000000000},
    {0xffffffff01000000, 0xffffffff00000000},
)

// taken iff the W32 registers compare equal; the add lands in IR1 when not taken
static uint32_t BccOracle(uint64_t x, uint64_t y)
{
    const uint32_t a = UINT32(x);
    const uint32_t b = UINT32(y);
    return a == b ? a : UINT32(a + b);
}

// scci.64 ne stores the u64 compare result as a full u64 1/0
static uint64_t SccNeOracle(uint64_t x, uint64_t imm) { return x != imm ? 1 : 0; }

// W32 negation: IRZ - x wraps modulo 2^32
static uint32_t NegOracle(uint64_t x) { return UINT32(0) - UINT32(x); }

// W32 add/add/sub chain with fixed immediates: per-op wraps compose into a single wrap
static uint32_t ArithB4Oracle(uint64_t x)
{
    const uint32_t v = UINT32(x);
    return v + 255 + 65280 - 4095;
}

GENERIC_TEST(Simple_Bcc, x, y)
{
    // Own tiny buffer: see the file comment on the symbolic-offset opcode fetch after a taken bcc
    LimitedHeap<64> codeHeap;
    Emitter e;
    auto label = e.NewLabel();
    e.Bcc(CC::EQ, Width::W32, IReg::IR1, IReg::IR2, label);
    e.Add(Width::W32, IReg::IR1, IReg::IR1, IReg::IR2);
    e.Bind(label);
    e.Ret();

    auto code = e.Build(codeHeap);
    CHECK_DISASM(
        code,
        "0x000: bcc.32 eq IR1 IR2 3",
        "0x007: add.32 IR1 IR1 IR2",
        "0x00a: ret"
    );

    auto res = Interpret(code, U64(x), U64(y));
    EXPECT_EQ(res.u32, BccOracle(x, y));
}

GENERIC_TEST(SCCImm_Wide, x, imm)
{
    Emitter e;
    e.SCCImm(CC::NE, Width::W64, IReg::IR1, IReg::IR2, imm);
    e.Ret();

    auto code = e.Build(heap);

    // IR1 is the destination (overwritten), IR2 the compared register -- cf. the original run
    // Interpret(code, U64(0), U64(1ull << 40))
    auto res = Interpret(code, U64(0), U64(x));
    EXPECT_EQ(res.u64, SccNeOracle(x, imm));
}

GENERIC_TEST(Simple_Neg, x)
{
    Emitter e;
    e.Binary(Common::SUB, Width::W32, IReg::IR1, IReg::IRZ, IReg::IR2);
    e.Ret();

    auto code = e.Build(heap);
    CHECK_DISASM(code, "0x000: sub.32 IR1 IRZ IR2", "0x003: ret");

    auto res = Interpret(code, U64(0), U64(x));
    EXPECT_EQ(res.u32, NegOracle(x));
}

GENERIC_TEST(Simple_ArithB4xi12rr, x)
{
    Emitter e;
    e.AddI(Width::W32, IReg::IR1, IReg::IR2, 0xff);
    e.AddI(Width::W32, IReg::IR1, IReg::IR1, 0xff00);
    e.BinaryImm(Common::SUB, Width::W32, IReg::IR1, IReg::IR1, 0xfff);
    e.Ret();

    auto code = e.Build(heap);
    CHECK_DISASM(
        code,
        "0x000: add.32 IR1 IR2 255",
        "0x004: add.32 IR1 IR1 65280",
        "0x00f: sub.32 IR1 IR1 4095",
        "0x01a: ret"
    );

    auto res = Interpret(code, U64(0), U64(x));
    EXPECT_EQ(res.u32, ArithB4Oracle(x));
}

} // namespace Emitter
} // namespace Cbc
