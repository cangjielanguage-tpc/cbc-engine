// Kleefication of test/emit_test_advanced.cpp EmitTest.BinaryOps_Imm (rewrite-plan.md row #8, MERGED
// COMMIT ORDER step 8): the imm forms of the wrapping Binary ops. ADD/SUB rows were kleefied earlier;
// the div/rem rows live in div_imm.cpp (their zero-divisor Assume makes this file's shared SUITE_INPUT
// rows illegal), the shift rows in shift_imm.cpp, and mul/bitwise rows extend this file. The 11 ops do
// not fit one file: under KLEE every test's symbolic short-vs-wide imm branch doubles the state count
// of every later test (2^n states for n tests), so n is capped by the solver budget.
//
// The symbolic imm selects the short (B4xi12rr, imm fits signed 12 bits) vs wide (B11xrrri64) encode,
// so both encodings are covered per op; a constant CHECK_DISASM text is impossible under a symbolic
// imm, hence none (existing precedent in this file).

#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000000},
    {0x0000000000000000, 0x0100000000000000},
)

static uint64_t AddImmOracle64(uint64_t x, uint64_t imm) { return x + imm; }
static uint32_t AddImmOracle32(uint64_t x, uint64_t imm) { return UINT32(x) + UINT32(imm); }
static uint64_t SubImmOracle64(uint64_t x, uint64_t imm) { return x - imm; }
static uint32_t SubImmOracle32(uint64_t x, uint64_t imm) { return UINT32(x) - UINT32(imm); }

static uint64_t MulImmOracle64(uint64_t x, uint64_t imm) { return x * imm; }
static uint64_t AndImmOracle64(uint64_t x, uint64_t imm) { return x & imm; }
static uint64_t OrImmOracle64(uint64_t x, uint64_t imm) { return x | imm; }
static uint64_t XorImmOracle64(uint64_t x, uint64_t imm) { return x ^ imm; }

#define IMM_CASE(NAME, OP, WIDTH, FIELD, ORACLE)                                               \
    GENERIC_TEST(NAME##_ImmForm, x, imm)                                                       \
    {                                                                                          \
        Emitter e;                                                                             \
        e.BinaryImm(Common::OP, Width::WIDTH, IReg::IR1, IReg::IR1, imm);                      \
        e.Ret();                                                                               \
                                                                                               \
        auto code = e.Build(heap);                                                             \
        auto res = Interpret(code, U64(x), U64(imm));                                          \
        EXPECT_EQ(res.FIELD, ORACLE(x, imm));                                                  \
    }

IMM_CASE(Add32, ADD, W32, u32, AddImmOracle32);
IMM_CASE(Add64, ADD, W64, u64, AddImmOracle64);
IMM_CASE(Sub32, SUB, W32, u32, SubImmOracle32);
IMM_CASE(Sub64, SUB, W64, u64, SubImmOracle64);

IMM_CASE(And64, AND, W64, u64, AndImmOracle64);
IMM_CASE(Or64,  OR,  W64, u64, OrImmOracle64);
IMM_CASE(Xor64, XOR, W64, u64, XorImmOracle64);

// mul.64 imm form: with a free 64-bit operand the short-form 12-bit imm round trip turns the final
// value equality into a multiplier-equivalence query STP cannot decide (no progress within the KLEE
// budget), so x is bounded to 8 bits; the full x space is covered by mul.cpp in register form
GENERIC_TEST(Mul64_ImmForm, x, imm)
{
    klee_test::Assume(x <= 0xff);
    Emitter e;
    e.BinaryImm(Common::MUL, Width::W64, IReg::IR1, IReg::IR1, imm);
    e.Ret();

    auto code = e.Build(heap);
    auto res = Interpret(code, U64(x), U64(imm));
    EXPECT_EQ(res.u64, MulImmOracle64(x, imm));
}

} // namespace Emitter
} // namespace Cbc
