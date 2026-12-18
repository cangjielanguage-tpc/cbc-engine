// Kleefication of test/emit_test_advanced.cpp EmitTest.CheckedBinaryOps_ImmShort + ImmWide
// (rewrite-plan.md rows #9/#10, MERGED COMMIT ORDER step 11): the CLSL, CLSR and CASR imm forms at
// W32 -- the original tests cover both encodings for all three ops, and one symbolic-imm case per
// op covers both (the imm value selects the encode).
//
// The shift amount is the imm; masking it to 0x7fffffff keeps it non-negative by construction,
// which both satisfies the emitter's W32 width-range assert for every shared SUITE_INPUT row and
// excludes the negative-shift exceptions the register-form kleefication (checked_shift.cpp)
// excludes per the rewrite-plan row #6 oracle sketch -- without an Assume, so every row stays
// legal for every case of the file. The success-path oracles keep the & 31 mask anyway so they
// stay UB-free even if the compiler speculates them past the branch -- the mask folds on the
// success path, where the constraint already implies it (cf. checked_shift.cpp).

#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000000},
    {0x0000000000000000, 0x0000000000000020},
    {0x0000000000000000, 0x0000000000000800},
)

static bool IsLshOverflowOracle32(uint64_t x, uint64_t imm) { return INT32(UINT32(imm)) >= 32; }
static uint32_t ClslOracle32(uint64_t x, uint64_t imm) { return UINT32(x) << (INT32(UINT32(imm)) & 31); }
static bool IsRshOverflowOracle32(uint64_t x, uint64_t imm) { return INT32(UINT32(imm)) >= 32; }
static uint32_t ClsrOracle32(uint64_t x, uint64_t imm) { return UINT32(x) >> (INT32(UINT32(imm)) & 31); }
static uint32_t CasrOracle32(uint64_t x, uint64_t imm) { return UINT32(INT32(UINT32(x)) >> (INT32(UINT32(imm)) & 31)); }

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

CHECKED_IMM_CASE(Clsl32, CLSL, LshOverflowException, W32, u32, imm & 0x7fffffff, ClslOracle32, IsLshOverflowOracle32);
CHECKED_IMM_CASE(Clsr32, CLSR, RshOverflowException, W32, u32, imm & 0x7fffffff, ClsrOracle32, IsRshOverflowOracle32);
CHECKED_IMM_CASE(Casr32, CASR, AshOverflowException, W32, u32, imm & 0x7fffffff, CasrOracle32, IsRshOverflowOracle32);

} // namespace Emitter
} // namespace Cbc
