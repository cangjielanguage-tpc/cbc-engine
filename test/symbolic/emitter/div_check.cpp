#include "../../emit_test_common.h"
#include "../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000},
    {0x0101010101010101},
)

GENERIC_TEST(DivCheck, x)
{
    Emitter e;
    e.DivCheck(IReg::IR3);
    e.Ret();

    auto code = e.Build(heap);
    CHECK_DISASM(code, "0x000: divcheck IR3", "0x002: ret");

    EXPECT_EQ(InterpretThrows(code, U64(0), U64(0), U64(x)),
              (x == 0) ? Interpretation::Type::ArithmeticException
                       : Interpretation::Type::Successful);
}

} // namespace Emitter
} // namespace Cbc
