// Kleefication of test/emit_test_advanced.cpp EmitTest.SSC (rewrite-plan.md row #12, MERGED COMMIT
// ORDER step 15): the register-form set-compare scc over all 8 integer condition codes and both
// widths (the original's 16 fixed rows, fixed 4 vs 3 operands).
//
// The (cc, width) pair is packed into one symbolic operand: the low nibble carries the raw ISA CC
// value and bit 4 selects W32 vs W64. CC has no COUNT member and CC::From is unchecked (verdict
// correction (a)), so the nibble is constrained by Assume to exactly the 8 codes with an integer
// Compare case -- EQ=0, NE=1, LT=2, GE=3, ULT=4, UGE=5, TESTZ=14, TESTNZ=15 (isa.h CCValue);
// REQ/RNE/FEQ..FNGE would FATAL in CmpPrim. Integer reg-form SCC asserts W32||W64 only (correction
// (c)), hence the single width bit and no W8/W16 rows. x and y stay unconstrained: every oracle
// branch is decided by the values, no Assume beyond the code set is needed.
//
// The per-CC oracle mirrors operations.h Compare<CC, width> literally: EQ/NE are bitwise equality,
// LT/GE compare the signed views, ULT/UGE the unsigned ones, and TESTZ/TESTNZ test (l & r) --
// NOT "l == 0" (verdict correction (b)). scc stores the result as a full .u64 1/0, hence res.u64
// (cf. branch.cpp).
//
// The disassembly text is not constant over a symbolic cc/width, so the scc.32/scc.64 mnemonics
// are pinned by the concrete case at the bottom (checked_imm.cpp technique).
//
// Budget: the Assume chain forks 8 ways (one per CC) and the width bit doubles it -- 16 terminal
// states, times one for the concrete disasm pin.

#include "../../emit_test_common.h"
#include "../../klee/headers/klee_test.h"

#include <type_traits>

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

// the 1-field row is the disasm pin's operand; 3-field rows are (ccPack, x, y) of the original test
SUITE_INPUT(
    {0x0000000000000000},
    {0x0000000000000000, 0x0000000000000004, 0x0000000000000003},
    {0x0000000000000001, 0x0000000000000004, 0x0000000000000003},
    {0x0000000000000002, 0x0000000000000004, 0x0000000000000003},
    {0x0000000000000003, 0x0000000000000004, 0x0000000000000003},
    {0x0000000000000004, 0x0000000000000004, 0x0000000000000003},
    {0x0000000000000005, 0x0000000000000004, 0x0000000000000003},
    {0x000000000000000e, 0x0000000000000004, 0x0000000000000003},
    {0x000000000000000f, 0x0000000000000004, 0x0000000000000003},
    {0x0000000000000010, 0x0000000000000004, 0x0000000000000003},
    {0x0000000000000011, 0x0000000000000004, 0x0000000000000003},
    {0x0000000000000012, 0x0000000000000004, 0x0000000000000003},
    {0x0000000000000013, 0x0000000000000004, 0x0000000000000003},
    {0x0000000000000014, 0x0000000000000004, 0x0000000000000003},
    {0x0000000000000015, 0x0000000000000004, 0x0000000000000003},
    {0x000000000000001e, 0x0000000000000004, 0x0000000000000003},
    {0x000000000000001f, 0x0000000000000004, 0x0000000000000003},
    {0x0000000000000000, 0x0000000000000000, 0x0000000000000000},
    {0x0000000000000001, 0x0000000000000000, 0x0000000000000000},
    {0x0000000000000002, 0x0000000000000000, 0x0000000000000000},
    {0x0000000000000003, 0x0000000000000000, 0x0000000000000000},
    {0x0000000000000004, 0x0000000000000000, 0x0000000000000000},
    {0x0000000000000005, 0x0000000000000000, 0x0000000000000000},
    {0x000000000000000e, 0x0000000000000000, 0x0000000000000000},
    {0x000000000000000f, 0x0000000000000000, 0x0000000000000000},
    {0x0000000000000010, 0x0000000000000000, 0x0000000000000000},
    {0x0000000000000011, 0x0000000000000000, 0x0000000000000000},
    {0x0000000000000012, 0x0000000000000000, 0x0000000000000000},
    {0x0000000000000013, 0x0000000000000000, 0x0000000000000000},
    {0x0000000000000014, 0x0000000000000000, 0x0000000000000000},
    {0x0000000000000015, 0x0000000000000000, 0x0000000000000000},
    {0x000000000000001e, 0x0000000000000000, 0x0000000000000000},
    {0x000000000000001f, 0x0000000000000000, 0x0000000000000000},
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

// width view selected by bit 4 of the packed operand
static uint64_t SccOracle(uint64_t ccPack, uint64_t x, uint64_t y)
{
    const CC cc = CC::From(UINT8(ccPack & 0x0f));
    if (((ccPack >> 4) & 1) != 0) {
        return CcHolds<uint64_t>(cc, x, y);
    }
    return CcHolds<uint32_t>(cc, UINT32(x), UINT32(y));
}

GENERIC_TEST(SSC, ccPack, x, y)
{
    const uint64_t ccRaw = ccPack & 0x0f;
    klee_test::Assume(IsIntegerCc(ccRaw));
    const Width width = ((ccPack >> 4) & 1) ? Width::W64 : Width::W32;

    Emitter e;
    e.SCC(CC::From(UINT8(ccRaw)), width, IReg::IR1, IReg::IR1, IReg::IR2); // dst = left, cf. the original
    e.Ret();

    auto res = Interpret(e.Build(heap), U64(x), U64(y));
    EXPECT_EQ(res.u64, SccOracle(ccPack, x, y));
}

// The pin takes the shared ccPack row field but ignores it: cc/width are concrete here, which is
// what makes the disassembly text constant.
GENERIC_TEST(SSC_Disasm, ccPack)
{
    Emitter e;
    e.SCC(CC::NE, Width::W32, IReg::IR1, IReg::IR1, IReg::IR2);
    e.SCC(CC::NE, Width::W64, IReg::IR3, IReg::IR1, IReg::IR2);
    e.Ret();

    auto code = e.Build(heap);
    CHECK_DISASM(
        code,
        "0x000: scc.32 ne IR1 IR1 IR2",
        "0x003: scc.64 ne IR3 IR1 IR2",
        "0x006: ret"
    );

    // the original's fixed 4 vs 3 pair: NE holds, both widths store 1
    EXPECT_EQ(Interpret(code, U64(4), U64(3)).u64, 1u);
}

} // namespace Emitter
} // namespace Cbc
