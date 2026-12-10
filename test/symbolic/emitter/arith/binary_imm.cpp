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

} // namespace Emitter
} // namespace Cbc
