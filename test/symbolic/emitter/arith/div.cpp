#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000, 0xffffffff01010101},
    {0x8000000000000000, 0xffffffffffffffff},
    {0xffffffff80000000, 0xffffffffffffffff},
)

// Division by zero is excluded intentionally: cbc-compiler does not emit it
static uint64_t UdivOracle64(uint64_t x, uint64_t y) { return x / y; }
static uint64_t UremOracle64(uint64_t x, uint64_t y) { return x % y; }
static uint32_t UdivOracle32(uint64_t x, uint64_t y) { return UINT32(x) / UINT32(y); }
static uint32_t UremOracle32(uint64_t x, uint64_t y) { return UINT32(x) % UINT32(y); }

static uint64_t SdivOracle64(uint64_t x, uint64_t y)
{
    const int64_t l = INT64(x);
    const int64_t r = INT64(y);
    if (l == INT64_MIN && r == -1) {
        return x;
    }
    return UINT64(l / r);
}

static uint64_t SremOracle64(uint64_t x, uint64_t y)
{
    const int64_t l = INT64(x);
    const int64_t r = INT64(y);
    if (l == INT64_MIN && r == -1) {
        return 0;
    }
    return UINT64(l % r);
}

static uint32_t SdivOracle32(uint64_t x, uint64_t y)
{
    const int32_t l = INT32(UINT32(x));
    const int32_t r = INT32(UINT32(y));
    if (l == INT32_MIN && r == -1) {
        return UINT32(x);
    }
    return UINT32(l / r);
}

static uint32_t SremOracle32(uint64_t x, uint64_t y)
{
    const int32_t l = INT32(UINT32(x));
    const int32_t r = INT32(UINT32(y));
    if (l == INT32_MIN && r == -1) {
        return 0;
    }
    return UINT32(l % r);
}

#define DIV_CASE(NAME, OP, WIDTH, MNEMONIC, FIELD, ORACLE)                                    \
    GENERIC_TEST(NAME##_RegisterForm, x, y)                                                   \
    {                                                                                         \
        klee_test::Assume(UINT32(y) != 0);                                                    \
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

DIV_CASE(Udiv32, UDIV, W32, "udiv.32", u32, UdivOracle32);
DIV_CASE(Udiv64, UDIV, W64, "udiv.64", u64, UdivOracle64);
DIV_CASE(Urem32, UREM, W32, "urem.32", u32, UremOracle32);
DIV_CASE(Urem64, UREM, W64, "urem.64", u64, UremOracle64);
DIV_CASE(Sdiv32, SDIV, W32, "sdiv.32", u32, SdivOracle32);
DIV_CASE(Sdiv64, SDIV, W64, "sdiv.64", u64, SdivOracle64);
DIV_CASE(Srem32, SREM, W32, "srem.32", u32, SremOracle32);
DIV_CASE(Srem64, SREM, W64, "srem.64", u64, SremOracle64);

} // namespace Emitter
} // namespace Cbc
