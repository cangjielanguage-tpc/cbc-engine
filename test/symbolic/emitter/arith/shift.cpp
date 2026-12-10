#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000000},
)

// The shift contract masks the amount to the width minus one
// so oracles below are UB-free by construction
static uint32_t LslOracle32(uint64_t x, uint64_t y) { return UINT32(x) << (UINT32(y) & 31); }
static uint32_t LsrOracle32(uint64_t x, uint64_t y) { return UINT32(x) >> (UINT32(y) & 31); }
static uint32_t AsrOracle32(uint64_t x, uint64_t y) { return UINT32(INT32(UINT32(x)) >> (UINT32(y) & 31)); }
static uint64_t LslOracle64(uint64_t x, uint64_t y) { return x << (y & 63); }
static uint64_t LsrOracle64(uint64_t x, uint64_t y) { return x >> (y & 63); }
static uint64_t AsrOracle64(uint64_t x, uint64_t y) { return UINT64(INT64(x) >> (y & 63)); }

#define SHIFT_CASE(NAME, OP, WIDTH, MNEMONIC, FIELD, ORACLE)                                  \
    GENERIC_TEST(NAME##_RegisterForm, x, y)                                                   \
    {                                                                                         \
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

SHIFT_CASE(Lsl32, LSL, W32, "lsl.32", u32, LslOracle32);
SHIFT_CASE(Lsr32, LSR, W32, "lsr.32", u32, LsrOracle32);
SHIFT_CASE(Asr32, ASR, W32, "asr.32", u32, AsrOracle32);
SHIFT_CASE(Lsl64, LSL, W64, "lsl.64", u64, LslOracle64);
SHIFT_CASE(Lsr64, LSR, W64, "lsr.64", u64, LsrOracle64);
SHIFT_CASE(Asr64, ASR, W64, "asr.64", u64, AsrOracle64);

} // namespace Emitter
} // namespace Cbc
