// Kleefication of test/emit_test_advanced.cpp EmitTest.CheckedBinaryOps_Reg (rewrite-plan.md row #6,
// MERGED COMMIT ORDER step 10): the unsigned register-form ops CUADD, CUSUB and CUMUL, grouped in
// one file because their combined path count fits the per-file solver budget (see checked_pow.cpp
// for the cost model).
//
// The overflow predicates are hand-written in the shapes clang expands __builtin_*_overflow into
// (carry check for add/sub, high half for mul), validated against the engine builtins by a
// standalone KLEE probe; every intermediate stays within its type, which also keeps UBSan silent
// on every path.

#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000000},
    {0x0000000000000000, 0x0100000000000000},
    {0x0100000000000000, 0x0000000000000100},
    {0xff00000000000000, 0x0100000000000000},
    {0xffffffff00000000, 0xffffffff00000001},
    {0xffffffff00000002, 0xffffffff80000000},
    {0xffffffffffffffff, 0xffffffff00000001},
)

static bool IsAddOverflowOracle32(uint64_t x, uint64_t y) { return UINT32(x) + UINT32(y) < UINT32(x); }
static uint32_t CuaddOracle32(uint64_t x, uint64_t y) { return UINT32(x) + UINT32(y); }
static bool IsSubOverflowOracle32(uint64_t x, uint64_t y) { return UINT32(x) < UINT32(y); }
static uint32_t CusubOracle32(uint64_t x, uint64_t y) { return UINT32(x) - UINT32(y); }
static bool IsMulOverflowOracle32(uint64_t x, uint64_t y) { return static_cast<uint64_t>(UINT32(x)) * UINT32(y) > 0xffffffff; }
static uint32_t CumulOracle32(uint64_t x, uint64_t y) { return UINT32(x) * UINT32(y); }

static bool IsAddOverflowOracle64(uint64_t x, uint64_t y) { return x + y < x; }
static uint64_t CuaddOracle64(uint64_t x, uint64_t y) { return x + y; }
static bool IsSubOverflowOracle64(uint64_t x, uint64_t y) { return x < y; }
static uint64_t CusubOracle64(uint64_t x, uint64_t y) { return x - y; }
static bool IsMulOverflowOracle64(uint64_t x, uint64_t y) { return (static_cast<unsigned __int128>(x) * y) >> 64 != 0; }
static uint64_t CumulOracle64(uint64_t x, uint64_t y) { return x * y; }

#define CHECKED_CASE(NAME, OP, EXC, WIDTH, MNEMONIC, FIELD, ORACLE, IS_OVERFLOW)              \
    GENERIC_TEST(NAME##_RegisterForm, x, y)                                                   \
    {                                                                                         \
        Emitter e;                                                                            \
        e.Binary(Checked::OP, Width::WIDTH, IReg::IR1, IReg::IR2, IReg::IR3);                 \
        e.Ret();                                                                              \
                                                                                              \
        auto code = e.Build(heap);                                                            \
        CHECK_DISASM(code, "0x000: " MNEMONIC " IR1 IR2 IR3", "0x003: ret");                  \
                                                                                              \
        const auto exc = InterpretThrows(code, U64(0), U64(x), U64(y));                       \
        if (IS_OVERFLOW(x, y)) {                                                              \
            EXPECT_EQ(exc, Interpretation::Type::EXC);                                        \
        } else {                                                                              \
            EXPECT_EQ(exc, Interpretation::Type::Successful);                                 \
            EXPECT_EQ(Interpret(code, U64(0), U64(x), U64(y)).FIELD, ORACLE(x, y));           \
        }                                                                                     \
    }

CHECKED_CASE(Cuadd32, CUADD, AddOverflowException, W32, "cuadd.32", u32, CuaddOracle32, IsAddOverflowOracle32);
CHECKED_CASE(Cuadd64, CUADD, AddOverflowException, W64, "cuadd.64", u64, CuaddOracle64, IsAddOverflowOracle64);
CHECKED_CASE(Cusub32, CUSUB, SubOverflowException, W32, "cusub.32", u32, CusubOracle32, IsSubOverflowOracle32);
CHECKED_CASE(Cusub64, CUSUB, SubOverflowException, W64, "cusub.64", u64, CusubOracle64, IsSubOverflowOracle64);
CHECKED_CASE(Cumul32, CUMUL, MulOverflowException, W32, "cumul.32", u32, CumulOracle32, IsMulOverflowOracle32);
CHECKED_CASE(Cumul64, CUMUL, MulOverflowException, W64, "cumul.64", u64, CumulOracle64, IsMulOverflowOracle64);

} // namespace Emitter
} // namespace Cbc
