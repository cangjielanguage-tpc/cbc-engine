#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000000, 0x0000000000000000},
    {0x0000000000000000, 0x0000000000000000, 0x0000000000000001},
    {0x0000000000000000, 0x0000000000000000, 0x0000000000000040},
    {0x0000000000000000},
)

static uint64_t BfxzOracle(uint64_t value, uint8_t offset, uint8_t size)
{
    const uint64_t mask = size == 64 ? UINT64_MAX : (UINT64_C(1) << size) - 1;
    return (value >> offset) & mask;
}

static uint64_t BfxsOracle(uint64_t value, uint8_t offset, uint8_t size)
{
    if (size == 0) {
        return 0;
    }
    const uint64_t bits = BfxzOracle(value, offset, size);
    const uint64_t sign = UINT64_C(1) << (size - 1);
    return (bits ^ sign) - sign;
}

#define BFX_CASE(OP, ORACLE)                                                                  \
    GENERIC_TEST(OP, value, offset, size)                                                     \
    {                                                                                         \
        klee_test::Assume(offset < 64);                                                       \
        klee_test::Assume(size <= 64 - offset);                                               \
        Emitter e;                                                                            \
        e.OP(IReg::IR1, IReg::IR2, UINT8(offset), UINT8(size));                               \
        e.Ret();                                                                              \
        auto res = Interpret(e.Build(heap), U64(0), U64(value));                              \
        EXPECT_EQ(res.u64, ORACLE(UINT64(value), UINT8(offset), UINT8(size)));                \
    }

BFX_CASE(BFXZ, BfxzOracle)
BFX_CASE(BFXS, BfxsOracle)

// The cases above keep offset/size symbolic, so no constant disasm text is
// possible (cf. binary_imm.cpp); this case pins the BFX disasm line with a
// concrete offset/size pair instead. Extraction is straight-line for concrete
// offset/size, so the symbolic value adds no new paths.
GENERIC_TEST(BfxDisasmLine, value)
{
    Emitter e;
    e.BFXZ(IReg::IR1, IReg::IR2, UINT8(63), UINT8(1)); // widest offset, narrowest size
    e.Ret();
    auto code = e.Build(heap);
    CHECK_DISASM(code, "0x000: bfxz IR1 IR2 0x3f 0x1", "0x004: ret");
    auto res = Interpret(code, U64(0), U64(value));
    EXPECT_EQ(res.u64, BfxzOracle(value, UINT8(63), UINT8(1)));
}

} // namespace Emitter
} // namespace Cbc
