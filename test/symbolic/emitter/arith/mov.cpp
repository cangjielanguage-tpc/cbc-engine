#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000001, 0x0000000000000000, 0x0000000000000000},
    {0x0000000000000001, 0x0000000000000000, 0x0000000000000001},
)

// symbolic coverage for "no side-effects" property of `mov dst <- src`
// prove that for every pair of regs (including self-assign) other registers are not modified
//
//    mov ri, initial(ri)
//    ...
//    mov dst <- src
//    mov r1  <- anyreg
//
//    if (anyreg == dst) assert content(r1) == content(initial(src))
//    else               assert content(r1) == content(initial(anyreg))
//
GENERIC_TEST(Mov_RegisterForm, dstN, srcN, anyN)
{
    // IRZ is readable, src in  { IRZ, IR1 ... IRLast }
    //                  any in  { IRZ, IR1 ... IRLast }
    klee_test::Assume(IReg::IRZ <= srcN);
    klee_test::Assume(srcN < IReg::COUNT);
    klee_test::Assume(IReg::IRZ <= anyN);
    klee_test::Assume(anyN < IReg::COUNT);
    // but not writable, dst in { IR1 ... IRLast }
    klee_test::Assume(IReg::IR1 <= dstN);
    klee_test::Assume(dstN < IReg::COUNT);

    const IReg d = IReg::From(UINT32(dstN));
    const IReg s = IReg::From(UINT32(srcN));
    const IReg a = IReg::From(UINT32(anyN));

    constexpr uint64_t INITIAL[IReg::COUNT] = {
      0, 111, 222, 333, 444, 555, 666, 777, 888, 999, 1110, 1221, 1332, 1443, 1554,
    };


    Emitter e;
    // IR1, IR2, IR3 intitialized by Interpret
    for (uint32_t reg = IReg::IR4; reg < IReg::COUNT; ++reg) {
        e.MovImm(Width::W64, IReg::From(reg), INITIAL[reg]);
    }

    e.Mov(d, s);
    e.Mov(IReg::IR1, a);
    e.Ret();

    auto res = Interpret(e.Build(heap), U64(INITIAL[IReg::IR1]), U64(INITIAL[IReg::IR2]), U64(INITIAL[IReg::IR3]));
    auto expected = (anyN == dstN) ? INITIAL[UINT32(srcN)] : INITIAL[anyN];
    EXPECT_EQ(res.u64, expected);
}

} // namespace Emitter
} // namespace Cbc
