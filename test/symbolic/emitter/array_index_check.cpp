#include "../../emit_test_common.h"
#include "../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000000},
    {0x0000000000000000, 0x0100000000000000},
)

GENERIC_TEST(ArrayIndexCheck, idx, len)
{
    Emitter e;
    e.ArrayIndexCheck(IReg::IR2, IReg::IR1); // length, index
    e.Ret();

    auto code = e.Build(heap);
    CHECK_DISASM(code, "0x000: arr.ic IR2 IR1", "0x002: ret");

    // IR1 carries the index, IR2 the length (cf. arr.ic idx, len in the ISA)
    if (idx < len) {
        EXPECT_EQ(Interpret(code, U64(idx), U64(len), U64(0)).u64, idx);
    } else {
        EXPECT_EQ(InterpretThrows(code, U64(idx), U64(len), U64(0)), Interpretation::Type::IndexOutOfBoundsException);
    }
}

} // namespace Emitter
} // namespace Cbc
