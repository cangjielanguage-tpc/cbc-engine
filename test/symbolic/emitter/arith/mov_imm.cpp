#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000},
    {0x0000000000000008},
    {0x0100000000000000},
)

GENERIC_TEST(MovImm_RegisterForm, x)
{
    Emitter e;
    e.MovImm(Width::W64, IReg::IR1, x);
    e.Ret();

    auto code = e.Build(heap);
    auto res = Interpret(code, U64(0), U64(0));
    EXPECT_EQ(res.u64, x);
}

} // namespace Emitter
} // namespace Cbc
