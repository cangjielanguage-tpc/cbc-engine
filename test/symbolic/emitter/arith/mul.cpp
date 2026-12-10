#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000000},
)

static uint64_t MulOracle64(uint64_t x, uint64_t y) { return x * y; }
static uint32_t MulOracle32(uint64_t x, uint64_t y) { return UINT32(x) * UINT32(y); }

#define MUL_CASE(NAME, OP, WIDTH, MNEMONIC, FIELD, ORACLE)                                    \
    GENERIC_TEST(NAME##_RegisterForm, x, y)                                    \
    {                                                                                         \
        Emitter e;                                                                            \
        e.Binary(Common::OP, Width::WIDTH, IReg::IR1, IReg::IR1, IReg::IR2);                  \
        e.Ret();                                                                              \
                                                                                              \
        auto code = e.Build(heap);                                                            \
        CHECK_DISASM(code, "0x000: " MNEMONIC " IR1 IR1 IR2", "0x003: ret");                  \
                                                                                              \
        auto res = Interpret(code, U64(x), U64(y));                                           \
        EXPECT_EQ(res.FIELD, ORACLE(x, y));                                                   \
    }

MUL_CASE(Mul32, MUL, W32, "mul.32", u32, MulOracle32);
MUL_CASE(Mul64, MUL, W64, "mul.64", u64, MulOracle64);

} // namespace Emitter
} // namespace Cbc
