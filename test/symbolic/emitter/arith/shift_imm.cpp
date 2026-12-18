// Kleefication of test/emit_test_advanced.cpp EmitTest.BinaryOps_Imm shift rows (rewrite-plan.md row
// #8, MERGED COMMIT ORDER step 8): the LSL/LSR/ASR imm forms. They live apart from binary_imm.cpp
// because the 11 imm-form ops exceed one file's KLEE budget (every test's symbolic short-vs-wide imm
// branch doubles the state count of every later test: 2^n states for n tests), and apart from
// div_imm.cpp because its zero-divisor Assume makes SUITE_INPUT rows with imm & 0xfff == 0 illegal.
//
// The symbolic imm selects the short (B4xi12rr, imm fits signed 12 bits) vs wide (B11xrrri64) encode,
// so both encodings are covered per op; a constant CHECK_DISASM text is impossible under a symbolic
// imm, hence none.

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

// The shift contract masks the amount to the width minus one (cf. shift.cpp)
static uint64_t LslImmOracle64(uint64_t x, uint64_t imm) { return x << (imm & 63); }
static uint64_t LsrImmOracle64(uint64_t x, uint64_t imm) { return x >> (imm & 63); }
static uint64_t AsrImmOracle64(uint64_t x, uint64_t imm) { return UINT64(INT64(x) >> (imm & 63)); }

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

IMM_CASE(Lsl64, LSL, W64, u64, LslImmOracle64);
IMM_CASE(Lsr64, LSR, W64, u64, LsrImmOracle64);
IMM_CASE(Asr64, ASR, W64, u64, AsrImmOracle64);

} // namespace Emitter
} // namespace Cbc
