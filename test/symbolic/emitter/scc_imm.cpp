// Kleefication of test/emit_test_advanced.cpp EmitTest.SSCI32 (rewrite-plan.md row #13, MERGED
// COMMIT ORDER step 15): the immediate-form set-compare scci over all 8 integer condition codes,
// both widths and the original's two immediates (0xff short-encoded, 0xff00 wide).
//
// Same packed (cc, width) operand as scc.cpp -- the low nibble is the raw ISA CC value constrained
// by Assume to the 8 integer codes (EQ=0, NE=1, LT=2, GE=3, ULT=4, UGE=5, TESTZ=14, TESTNZ=15,
// isa.h CCValue; verdict correction (a)), bit 4 selects W32 vs W64 (integer SCC asserts W32||W64
// only, correction (c)). The immediate is fully symbolic, so its VALUE selects the short
// (B4xi12rr, imm fits signed 12 bits) vs wide (B11xrrri64) encode -- the payoff of symbolizing
// this test. Both encodings transport the same operand: the short form sign-extends its 12-bit
// field (interpretation_loop.cpp), which is the identity exactly when the emitter picked it
// (IsNBitsSigned(imm, 12)), and the wide form carries the raw imm, so one width-viewed oracle
// serves both paths (checked_imm.cpp lesson).
//
// The per-CC oracle mirrors operations.h Compare<CC, width>; the imm participates through the
// width view (W32 compares UINT32(imm), W64 the full imm). The result is stored as a full .u64
// 1/0, hence res.u64 (branch.cpp's SCCImm_Wide convention).
//
// The original's wide rows pinned the B11xrrri64 disassembly via EmitTest.SCCImm_Wide in
// emit_test_simple.cpp, whose CHECK_DISASM was dropped by branch.cpp -- nothing else covers that
// text anymore, so the concrete case at the bottom keeps it verbatim.
//
// Budget: the Assume chain forks 8 ways (one per CC), doubled by the width bit and by the short vs
// wide encode branch of the symbolic imm -- 32..48 terminal states, times one for the disasm pin.

#include "../../emit_test_common.h"
#include "../../klee/headers/klee_test.h"

#include <type_traits>

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

// the 1-field row is the disasm pin's operand; 3-field rows are (ccPack, x, imm) of the original
SUITE_INPUT(
    {0x0000000000000000},
    {0x0000000000000000, 0x000000000000ffff, 0x00000000000000ff},
    {0x0000000000000001, 0x000000000000ffff, 0x00000000000000ff},
    {0x0000000000000002, 0x000000000000ffff, 0x00000000000000ff},
    {0x0000000000000003, 0x000000000000ffff, 0x00000000000000ff},
    {0x0000000000000004, 0x000000000000ffff, 0x00000000000000ff},
    {0x0000000000000005, 0x000000000000ffff, 0x00000000000000ff},
    {0x000000000000000e, 0x000000000000ffff, 0x00000000000000ff},
    {0x000000000000000f, 0x000000000000ffff, 0x00000000000000ff},
    {0x0000000000000010, 0x000000000000ffff, 0x00000000000000ff},
    {0x0000000000000011, 0x000000000000ffff, 0x00000000000000ff},
    {0x0000000000000012, 0x000000000000ffff, 0x00000000000000ff},
    {0x0000000000000013, 0x000000000000ffff, 0x00000000000000ff},
    {0x0000000000000014, 0x000000000000ffff, 0x00000000000000ff},
    {0x0000000000000015, 0x000000000000ffff, 0x00000000000000ff},
    {0x000000000000001e, 0x000000000000ffff, 0x00000000000000ff},
    {0x000000000000001f, 0x000000000000ffff, 0x00000000000000ff},
    {0x0000000000000000, 0x000000000000ffff, 0x000000000000ff00},
    {0x0000000000000001, 0x000000000000ffff, 0x000000000000ff00},
    {0x0000000000000002, 0x000000000000ffff, 0x000000000000ff00},
    {0x0000000000000003, 0x000000000000ffff, 0x000000000000ff00},
    {0x0000000000000004, 0x000000000000ffff, 0x000000000000ff00},
    {0x0000000000000005, 0x000000000000ffff, 0x000000000000ff00},
    {0x000000000000000e, 0x000000000000ffff, 0x000000000000ff00},
    {0x000000000000000f, 0x000000000000ffff, 0x000000000000ff00},
    {0x0000000000000010, 0x000000000000ffff, 0x000000000000ff00},
    {0x0000000000000011, 0x000000000000ffff, 0x000000000000ff00},
    {0x0000000000000012, 0x000000000000ffff, 0x000000000000ff00},
    {0x0000000000000013, 0x000000000000ffff, 0x000000000000ff00},
    {0x0000000000000014, 0x000000000000ffff, 0x000000000000ff00},
    {0x0000000000000015, 0x000000000000ffff, 0x000000000000ff00},
    {0x000000000000001e, 0x000000000000ffff, 0x000000000000ff00},
    {0x000000000000001f, 0x000000000000ffff, 0x000000000000ff00},
    // KLEE-generated rows: one per (cc, width, short/wide encode) terminal state; the packed
    // operand is read as low nibble + bit 4 only, so high-bit garbage in some reps is inert
    {0x0000000000000000, 0x0000000000000000, 0x0000000000000000},
    {0x0000000000000000, 0x0000000000000000, 0x0100000000000000},
    {0x0000000000000001, 0x0000000000000000, 0x0100000000000000},
    {0x0000000000000002, 0x0000000000000000, 0x0100000000000000},
    {0x0000000000000003, 0x0000000000000000, 0x0100000000000000},
    {0x0000000000000004, 0x0000000000000000, 0x0100000000000000},
    {0x0000000000000005, 0x0000000000000000, 0x0100000000000000},
    {0x000000000000000e, 0x0000000000000000, 0x0100000000000000},
    {0x000000000000000f, 0x0000000000000000, 0x0000000000000000},
    {0x000000000000000f, 0x0000000000000000, 0x0100000000000000},
    {0x0000000000000010, 0x0000000000000000, 0x0000000000000000},
    {0x0000000000000010, 0x0000000000000000, 0x0100000000000000},
    {0x0000000000000011, 0x0000000000000000, 0x0100000000000000},
    {0x0000000000000012, 0x0000000000000000, 0x0100000000000000},
    {0x0000000000000013, 0x0000000000000000, 0x0100000000000000},
    {0x0000000000000014, 0x0000000000000000, 0x0100000000000000},
    {0x0000000000000015, 0x0000000000000000, 0x0100000000000000},
    {0x000000000000001e, 0x0000000000000000, 0x0100000000000000},
    {0x000000000000001f, 0x0000000000000000, 0x0000000000000000},
    {0x000000000000001f, 0x0000000000000000, 0x0100000000000000},
    {0xffffffffffffff01, 0x0000000000000000, 0x00000000000000ff},
    {0xffffffffffffff02, 0x0000000000000000, 0x00000000000000ff},
    {0xffffffffffffff03, 0x0000000000000000, 0x00000000000000ff},
    {0xffffffffffffff04, 0x0000000000000000, 0x00000000000000ff},
    {0xffffffffffffff05, 0x0000000000000000, 0x00000000000000ff},
    {0xffffffffffffff0e, 0x0000000000000000, 0x00000000000000ff},
    {0xffffffffffffff11, 0x0000000000000000, 0x00000000000000ff},
    {0xffffffffffffff12, 0x0000000000000000, 0x00000000000000ff},
    {0xffffffffffffff13, 0x0000000000000000, 0x00000000000000ff},
    {0xffffffffffffff14, 0x0000000000000000, 0x00000000000000ff},
    {0xffffffffffffff15, 0x0000000000000000, 0x00000000000000ff},
    {0xffffffffffffff1e, 0x0000000000000000, 0x00000000000000ff},
)

// the 8 integer condition codes by raw ISA value; every other code has no integer Compare case
static bool IsIntegerCc(uint64_t ccRaw)
{
    return ccRaw == CC::EQ || ccRaw == CC::NE || ccRaw == CC::LT || ccRaw == CC::GE || ccRaw == CC::ULT ||
           ccRaw == CC::UGE || ccRaw == CC::TESTZ || ccRaw == CC::TESTNZ;
}

// mirrors Compare<CC, width> for the operand type T (operations.h): signed views for LT/GE,
// unsigned for ULT/UGE, TESTZ/TESTNZ on the AND of both operands
template <class T> static uint64_t CcHolds(CC cc, T l, T r)
{
    using S = std::make_signed_t<T>;
    if (cc == CC::EQ) { return l == r ? 1 : 0; }
    if (cc == CC::NE) { return l != r ? 1 : 0; }
    if (cc == CC::LT) { return static_cast<S>(l) < static_cast<S>(r) ? 1 : 0; }
    if (cc == CC::GE) { return static_cast<S>(l) >= static_cast<S>(r) ? 1 : 0; }
    if (cc == CC::ULT) { return l < r ? 1 : 0; }
    if (cc == CC::UGE) { return l >= r ? 1 : 0; }
    if (cc == CC::TESTZ) { return (l & r) == 0 ? 1 : 0; }
    if (cc == CC::TESTNZ) { return (l & r) != 0 ? 1 : 0; }
    return 0; // unreachable: the Assume constrains cc to the integer codes above
}

// width view selected by bit 4 of the packed operand; the decoded imm equals the imm passed to the
// emitter through both encodings, so the oracle compares against the raw imm
static uint64_t ScciOracle(uint64_t ccPack, uint64_t x, uint64_t imm)
{
    const CC cc = CC::From(UINT8(ccPack & 0x0f));
    if (((ccPack >> 4) & 1) != 0) {
        return CcHolds<uint64_t>(cc, x, imm);
    }
    return CcHolds<uint32_t>(cc, UINT32(x), UINT32(imm));
}

GENERIC_TEST(SSCI32, ccPack, x, imm)
{
    const uint64_t ccRaw = ccPack & 0x0f;
    klee_test::Assume(IsIntegerCc(ccRaw));
    const Width width = ((ccPack >> 4) & 1) ? Width::W64 : Width::W32;

    Emitter e;
    e.SCCImm(CC::From(UINT8(ccRaw)), width, IReg::IR1, IReg::IR2, imm); // dst IR1, compared reg IR2
    e.Ret();

    auto res = Interpret(e.Build(heap), U64(0), U64(x));
    EXPECT_EQ(res.u64, ScciOracle(ccPack, x, imm));
}

// The pin takes the shared ccPack row field but ignores it: cc/imm are concrete here, which is
// what makes the disassembly text constant. Both immediates miss signed 12 bits -> wide encode.
GENERIC_TEST(SSCI32_WideImmDisasm, ccPack)
{
    Emitter e;
    e.SCCImm(CC::EQ, Width::W32, IReg::IR1, IReg::IR2, 1048576);
    e.SCCImm(CC::NE, Width::W64, IReg::IR1, IReg::IR2, 1ull << 40);
    e.Ret();

    auto code = e.Build(heap);
    CHECK_DISASM(
        code,
        "0x000: scci.32 eq IR1 IR2 1048576",
        "0x00b: scci.64 ne IR1 IR2 1099511627776",
        "0x016: ret"
    );

    // the original SCCImm_Wide rows' fixed runs (dst IR1 is overwritten by the second compare)
    EXPECT_EQ(Interpret(code, U64(0), U64(1ull << 40)).u64, 0u);
    EXPECT_EQ(Interpret(code, U64(0), U64(0)).u64, 1u);
}

} // namespace Emitter
} // namespace Cbc
