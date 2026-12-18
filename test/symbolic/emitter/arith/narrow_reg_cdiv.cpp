// Kleefication of test/emit_test_advanced.cpp EmitTest.CheckedBinaryOps_Reg (rewrite-plan.md
// MERGED COMMIT ORDER step 14, add-plan.md row #6): checked division CDIV at the narrow widths.
// Its W8/W16 corners (/0 -> ArithmeticException, width-min / -1 -> DivOverflowException) were
// never covered anywhere before this step. This is narrow_reg2.cpp's division half, split off
// because CDIV's two exception branches (checked_reg.cpp is the same split at W32/W64) would
// multiply the add/sub file's state count by 16-25.
//
// CDIV intentionally does NOT Assume(y != 0): unlike SDIV/SUDIV (narrow_reg_div.cpp excludes zero
// divisors because cbc-compiler does not emit them), the engine answers a zero divisor with
// ArithmeticException and width-min / -1 with DivOverflowException (operations.h Arith), and both
// corners are exactly the payoff this kleefication buys.
//
// WidthTraits fact (operations.h): the success result is written through make(stype), which
// SIGN-extends the narrow result into .u32, so it is compared in .u32. The exception oracle
// mirrors the engine check order (zero divisor first, then width-min / -1) with the smin bound as
// a constexpr local -- the operations.h pattern; a constexpr function call inside the branch
// condition would materialize an extra block and deshape the branch for the solver.
//
// Budget (measured): each CDIV test forks on the zero check and on the min / -1 conjunction --
// 4 x 4 = 16 terminal states for the file's 2 tests; the per-state sweep over 2 tests (~170k
// instructions each) is a few million instructions, seconds of wall clock.

#include <limits>

#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000000},
    {0x0000000000000000, 0xffffffffffff0101},
    {0x0000000000000000, 0xffffffffffffff01},
    {0x0000000000000005, 0x0000000000000007},
    {0x0000000000000080, 0x00000000000000ff},
    {0x0000000000000080, 0x0000000000000001},
    {0x000000000000ffff, 0x0000000000000002},
    {0xffffffffffff8000, 0xffffffffffff0101},
    {0xffffffffffff8000, 0xffffffffffffffff},
    {0xffffffffffffff80, 0xffffffffffffff01},
    {0xffffffffffffff80, 0xffffffffffffffff},
    {0x00000000deadbeef, 0x0000000000000101},
)

// Mirrors the engine check order (operations.h Arith): zero divisor first, then width-min / -1.
template <class T> static Interpretation::Type CdivExceptionN(T left, T right)
{
    constexpr T kMin = std::numeric_limits<T>::min();
    if (right == 0) {
        return Interpretation::Type::ArithmeticException;
    }
    if (left == kMin && right == -1) {
        return Interpretation::Type::DivOverflowException;
    }
    return Interpretation::Type::Successful;
}

#define CDIV_CASE(NAME, WIDTH, MNEMONIC, L, R, EXC)                                           \
    GENERIC_TEST(NAME##_RegisterForm, x, y)                                                   \
    {                                                                                         \
        Emitter e;                                                                            \
        e.Binary(Checked::CDIV, Width::WIDTH, IReg::IR1, IReg::IR2, IReg::IR3);               \
        e.Ret();                                                                              \
                                                                                              \
        auto code = e.Build(heap);                                                            \
        CHECK_DISASM(code, "0x000: " MNEMONIC " IR1 IR2 IR3", "0x003: ret");                  \
                                                                                              \
        const auto exc = InterpretThrows(code, U64(0), U64(x), U64(y));                       \
        EXPECT_EQ(exc, EXC(L, R));                                                            \
        if (EXC(L, R) == Interpretation::Type::Successful) {                                  \
            EXPECT_EQ(Interpret(code, U64(0), U64(x), U64(y)).u32, UINT32(L / R));            \
        }                                                                                     \
    }

CDIV_CASE(Cdiv8, W8, "cdiv.8", INT8(UINT32(x)), INT8(UINT32(y)), CdivExceptionN<int8_t>);
CDIV_CASE(Cdiv16, W16, "cdiv.16", INT16(UINT32(x)), INT16(UINT32(y)), CdivExceptionN<int16_t>);

} // namespace Emitter
} // namespace Cbc
