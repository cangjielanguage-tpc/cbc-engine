#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000000},
)

static uint64_t AddOracle(uint64_t x, uint64_t y) { return x + y; }

GENERIC_TEST(Add64_RegisterFormSample, x, y)
{
    Emitter e;
    e.Add(Width::W64, IReg::IR1, IReg::IR1, IReg::IR2);
    e.Ret();

    auto code = e.Build(heap);
    CHECK_DISASM(
        code,
        "0x000: add.64 IR1 IR1 IR2",
        "0x003: ret"
    );

    auto res = Interpret(code, U64(x), U64(y));
    EXPECT_EQ(res.u64, AddOracle(x, y));
}

} // namespace Emitter
} // namespace Cbc
