// Kleefication of test/emit_test_advanced.cpp EmitTest.CheckedBinaryOps_ImmShort + ImmWide
// (rewrite-plan.md rows #9/#10, MERGED COMMIT ORDER step 11): the CMUL (signed) and CUMUL
// (unsigned) imm forms at W32; the original tests cover both encodings for both ops.
//
// The symbolic-imm treatment of the other checked-imm files does not survive the solver for the
// mul family, and it is the only file of the batch that needed three measured attempts: with free
// x, with x bounded to 8 bits (the binary_imm.cpp MUL64 workaround), and with the emitter input
// shaped to the 12-bit round trip (the div_imm.cpp technique) -- every variant hung the 80s KLEE
// budget inside a handful of solver queries, because the overflow predicate multiplies a
// round-tripped (byte concat/extract chain) operand, a query shape STP makes no progress on; the
// register-form kleefications only pass because their operands are fresh register symbols. So the
// mul cases pin both operands to small concrete grids, the checked_pow_acc.cpp pattern: every path
// is concrete, hence solver-free.
//
// The grids keep the payoffs: imm in {3, 0x1000} spans the short (B4xi12rr) and wide (B11xrrri64)
// encodes, so the imm value still selects the encoding per path, and x in {1, 7, 0x40000000,
// 0x80000000} reproduces the original rows' overflow corners (0x40000000 x 3 overflows int32,
// 0x80000000 x 3 overflows uint32, 0x100000-range x 0x1000 overflows uint32 -- the wide-imm row)
// and the original success rows literally (7 x 3 = 21 short, 1 x 0x1000 = 4096 wide; the original
// wide-overflow row 0x100000 x 0x1000 is covered by the 0x40000000 / 0x80000000 x 0x1000 analogs).
// The grids are shared by both tests so every SUITE_INPUT row is legal for both; the imm TRANSPORT
// itself (12-bit sign extension, wide I64 field) is op-plumbing shared with CADD/CSUB and is
// covered symbolically by checked_imm.cpp / checked_imm2.cpp and by binary_imm.cpp's MUL64 case.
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
    {0x0000000000000001, 0x0000000000000003},
    {0x0000000000000001, 0x0000000000001000},
    {0x0000000000000007, 0x0000000000000003},
    {0x0000000000000007, 0x0000000000001000},
    {0x0000000040000000, 0x0000000000000003},
    {0x0000000040000000, 0x0000000000001000},
    {0x0000000080000000, 0x0000000000000003},
    {0x0000000080000000, 0x0000000000001000},
)

static bool IsMulOverflowOracle32(uint64_t x, uint64_t imm)
{
    const int64_t product = static_cast<int64_t>(INT32(UINT32(x))) * static_cast<int64_t>(INT32(UINT32(imm)));
    return product < INT32_MIN || product > INT32_MAX;
}
static uint32_t CmulOracle32(uint64_t x, uint64_t imm)
{
    return UINT32(static_cast<int64_t>(INT32(UINT32(x))) * static_cast<int64_t>(INT32(UINT32(imm))));
}

static bool IsUMulOverflowOracle32(uint64_t x, uint64_t imm) { return static_cast<uint64_t>(UINT32(x)) * UINT32(imm) > 0xffffffff; }
static uint32_t CumulOracle32(uint64_t x, uint64_t imm) { return UINT32(x) * UINT32(imm); }

#define CHECKED_IMM_CASE(NAME, OP, EXC, FIELD, ORACLE, IS_OVERFLOW)                            \
    GENERIC_TEST(NAME##_ImmForm, x, imm)                                                       \
    {                                                                                          \
        klee_test::Assume(x == 1 || x == 7 || x == 0x40000000 || x == 0x80000000);              \
        klee_test::Assume(imm == 3 || imm == 0x1000);                                          \
                                                                                               \
        Emitter e;                                                                             \
        e.BinaryImm(Checked::OP, Width::W32, IReg::IR1, IReg::IR2, imm);                        \
        e.Ret();                                                                               \
                                                                                               \
        auto code = e.Build(heap);                                                             \
        const auto exc = InterpretThrows(code, U64(0), U64(x));                                \
        if (IS_OVERFLOW(x, imm)) {                                                             \
            EXPECT_EQ(exc, Interpretation::Type::EXC);                                         \
        } else {                                                                               \
            EXPECT_EQ(exc, Interpretation::Type::Successful);                                  \
            EXPECT_EQ(Interpret(code, U64(0), U64(x)).FIELD, ORACLE(x, imm));                  \
        }                                                                                      \
    }

CHECKED_IMM_CASE(Cmul32, CMUL, MulOverflowException, u32, CmulOracle32, IsMulOverflowOracle32);
CHECKED_IMM_CASE(Cumul32, CUMUL, MulOverflowException, u32, CumulOracle32, IsUMulOverflowOracle32);

} // namespace Emitter
} // namespace Cbc
