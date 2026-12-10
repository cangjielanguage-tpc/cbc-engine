#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000,  0x0000000000000000},
)

static uint32_t AndOracle32(uint64_t x, uint64_t y) { return UINT32(x) & UINT32(y); }
static uint64_t AndOracle64(uint64_t x, uint64_t y) { return x & y; }
static uint32_t OrOracle32 (uint64_t x, uint64_t y) { return UINT32(x) | UINT32(y); }
static uint64_t OrOracle64 (uint64_t x, uint64_t y) { return x | y; }
static uint32_t XorOracle32(uint64_t x, uint64_t y) { return UINT32(x) ^ UINT32(y); }
static uint64_t XorOracle64(uint64_t x, uint64_t y) { return x ^ y; }

#define BITWISE_CASE(NAME, OP, MNEMONIC, WIDTH, FIELD, ORACLE)                               \
    GENERIC_TEST(NAME##_RegisterForm, x, y)                                                  \
    {                                                                                        \
        Emitter e;                                                                           \
        e.Binary(Common::OP, Width::WIDTH, IReg::IR1, IReg::IR1, IReg::IR2);                 \
        e.Ret();                                                                             \
                                                                                             \
        auto code = e.Build(heap);                                                           \
        CHECK_DISASM(code, "0x000: " MNEMONIC " IR1 IR1 IR2", "0x003: ret");                 \
                                                                                             \
        auto res = Interpret(code, U64(x), U64(y));                                          \
        EXPECT_EQ(res.FIELD, ORACLE(x, y));                                                  \
    }

BITWISE_CASE(And32, AND, "and.32", W32, u32, AndOracle32);
BITWISE_CASE(And64, AND, "and.64", W64, u64, AndOracle64);
BITWISE_CASE(Or32,  OR,  "or.32",  W32, u32, OrOracle32);
BITWISE_CASE(Or64,  OR,  "or.64",  W64, u64, OrOracle64);
BITWISE_CASE(Xor32, XOR, "xor.32", W32, u32, XorOracle32);
BITWISE_CASE(Xor64, XOR, "xor.64", W64, u64, XorOracle64);

} // namespace Emitter
} // namespace Cbc
