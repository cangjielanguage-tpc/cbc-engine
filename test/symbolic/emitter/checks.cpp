// Kleefication of test/emit_test_advanced.cpp (rewrite-plan.md rows #5 + #16, MERGED COMMIT ORDER
// step 6): the two implicit-exception check instructions, arr.ic and divcheck.
//
// Both checks are single-branch guards over 64-bit unsigned register values in the interpreter
// (NEXT_OR_THROW), so the whole input space is covered symbolically with no Assume at all:
//   - arr.ic raises IndexOutOfBoundsException unless index.u64 < length.u64. The comparison is
//     unsigned, so the negative-index corner needs no special casing: a negative index wraps to a
//     huge unsigned value and falls into the throwing half-space (the original test's -1 row).
//   - divcheck raises ArithmeticException exactly when the divisor register is zero. It is the
//     complement of the div.cpp convention: div.cpp verifies the division ops themselves under
//     Assume(y != 0) because cbc-compiler never emits a zero divisor, this test pins the guard
//     instruction that fires on exactly that excluded half-space.
//
// The SUITE_INPUT rows keep the original tests' fixed combos as ordinary-build regression samples
// (idx/len 5/10 passes, 10/3 and 0xffffffffffffffff/3 throw; divisor 0 throws). Rows are shared by
// both cases: the 2-field rows are legal divcheck inputs (field 0 != 0) and the 1-field rows are
// legal arr.ic inputs (len = 0, which the oracle expects to throw).
//
// Status expectations follow the CHECKED_CASE convention of arith/basic.cpp: InterpretThrows returns
// the implicit-exception type, Successful means the run completed (and the checked register survives).

#include "../../emit_test_common.h"
#include "../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000005, 0x000000000000000a},
    {0x000000000000000a, 0x0000000000000003},
    {0xffffffffffffffff, 0x0000000000000003},
    {0x0000000000000000},
    {0x000000000000002a},
    {0x0000000000000000, 0x0000000000000000},
    {0x0000000000000000, 0x0100000000000000},
    {0x0101010101010101},
)

// idx < len passes (the run completes and the index survives), every other unsigned pair --
// including a negative index wrapped to a huge unsigned value -- raises IndexOutOfBoundsException
GENERIC_TEST(ArrayIndexCheck, idx, len)
{
    Emitter e;
    e.ArrayIndexCheck(IReg::IR2, IReg::IR1); // length, index
    e.Ret();

    auto code = e.Build(heap);
    CHECK_DISASM(code, "0x000: arr.ic IR2 IR1", "0x002: ret");

    // IR1 carries the index, IR2 the length (cf. arr.ic idx, len in the ISA)
    const auto exc = InterpretThrows(code, U64(idx), U64(len), U64(0));
    if (idx < len) {
        EXPECT_EQ(exc, Interpretation::Type::Successful);
        EXPECT_EQ(Interpret(code, U64(idx), U64(len), U64(0)).u64, idx);
    } else {
        EXPECT_EQ(exc, Interpretation::Type::IndexOutOfBoundsException);
    }
}

// x == 0 raises ArithmeticException, any non-zero divisor passes
GENERIC_TEST(DivCheck, x)
{
    Emitter e;
    e.DivCheck(IReg::IR3);
    e.Ret();

    auto code = e.Build(heap);
    CHECK_DISASM(code, "0x000: divcheck IR3", "0x002: ret");

    const auto exc = InterpretThrows(code, U64(0), U64(0), U64(x));
    if (x == 0) {
        EXPECT_EQ(exc, Interpretation::Type::ArithmeticException);
    } else {
        EXPECT_EQ(exc, Interpretation::Type::Successful);
    }
}

} // namespace Emitter
} // namespace Cbc
