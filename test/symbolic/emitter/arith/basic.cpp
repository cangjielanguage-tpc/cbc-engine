#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000,  0x0000000000000000},
    {0x0000000000000000,  0x8000000000000000},
    {0x0000000000000000,  0xffffffff80000000},
    {0x7f00000000000000,  0x0100000000000000},
    {0x8000000000000000,  0x0100000000000000},
    {0x8000000000000000,  0x8000000000000000},
    {0xffffffff7fffffff,  0xffffffff00000001},
    {0xffffffff80000000,  0xffffffff00000001},
    {0xffffffff80000000,  0xffffffff80000000},
)

///////////////////////////
// Generic helpers
///////////////////////////

template <class T> static constexpr T SignBit() { return T(1) << (sizeof(T) * 8 - 1); }
template <class T> static constexpr T SignOf(T value) { return value >> (sizeof(T) * 8 - 1); }

template <class T> static bool SignedAddOverflow(T l, T r, T delta) { return ((~(l ^ r) & (l ^ delta)) & SignBit<T>()) != 0; }

template <class T> static bool SignedSubOverflow(T l, T r, T delta)
{
    constexpr T b = SignBit<T>();
    if (r == b) {
        return (l & b) == 0;
    }
    return SignedAddOverflow(l, T(0) - r, delta);
}

template <class T> static T SignedSaturating(T value, T l, bool overflow)
{
    const T sat = (~SignBit<T>()) ^ (T(0) - SignOf(l));
    return value ^ ((value ^ sat) & (T(0) - static_cast<T>(overflow)));
}

template <class T> static T UnsignedSaturatingSub(T l, T r) { return l >= r ? l - r : T(0); }
template <class T> static T UnsignedSaturatingAdd(T l, T r)
{
    const T sum = l + r;
    return sum | (T(0) - static_cast<T>(sum < l));
}

#define BINARY_CASE(NAME, DISASM, FIELD, ORACLE, EMIT, INTERPRET)                            \
    GENERIC_TEST(NAME##_RegisterForm, x, y)                                                  \
    {                                                                                        \
        Emitter e;                                                                           \
        EMIT;                                                                                \
        e.Ret();                                                                             \
                                                                                             \
        auto code = e.Build(heap);                                                           \
        CHECK_DISASM(code, "0x000: " DISASM, "0x003: ret");                                  \
                                                                                             \
        auto res = INTERPRET;                                                                \
        EXPECT_EQ(res.FIELD, ORACLE(x, y));                                                  \
    }

#define WRAP_CASE(NAME, OP, WIDTH, MNEMONIC, FIELD, ORACLE)                                  \
    BINARY_CASE(NAME, MNEMONIC " IR1 IR1 IR2", FIELD, ORACLE,                                \
                e.Binary(Common::OP, Width::WIDTH, IReg::IR1, IReg::IR1, IReg::IR2),         \
                Interpret(code, U64(x), U64(y)))

#define SAT_CASE(NAME, OP, WIDTH, MNEMONIC, FIELD, ORACLE)                                   \
    BINARY_CASE(NAME, MNEMONIC " IR1 IR2 IR3", FIELD, ORACLE,                                \
                e.SatBinary(Saturating::OP, Width::WIDTH, IReg::IR1, IReg::IR2, IReg::IR3),  \
                Interpret(code, U64(0), U64(x), U64(y)))

///////////////////////////
// Add/Sub
///////////////////////////

static uint32_t AddOracle32(uint64_t x, uint64_t y) { return UINT32(x) + UINT32(y); }
static uint64_t AddOracle64(uint64_t x, uint64_t y) { return x + y; }
static uint32_t SubOracle32(uint64_t x, uint64_t y) { return UINT32(x) - UINT32(y); }
static uint64_t SubOracle64(uint64_t x, uint64_t y) { return x - y; }

static bool IsAddOverflowOracle32(uint64_t x, uint64_t y) { return SignedAddOverflow(UINT32(x), UINT32(y), UINT32(x) + UINT32(y)); }
static bool IsAddOverflowOracle64(uint64_t x, uint64_t y) { return SignedAddOverflow(x, y, x + y); }
static bool IsSubOverflowOracle32(uint64_t x, uint64_t y) { return SignedSubOverflow(UINT32(x), UINT32(y), UINT32(x) - UINT32(y)); }
static bool IsSubOverflowOracle64(uint64_t x, uint64_t y) { return SignedSubOverflow(x, y, x - y); }

WRAP_CASE(Add32, ADD, W32, "add.32", u32, AddOracle32);
WRAP_CASE(Add64, ADD, W64, "add.64", u64, AddOracle64);
WRAP_CASE(Sub32, SUB, W32, "sub.32", u32, SubOracle32);
WRAP_CASE(Sub64, SUB, W64, "sub.64", u64, SubOracle64);

///////////////////////////
// SAdd/SUAdd/SSub/SUSub
///////////////////////////

static uint32_t SaddOracle32(uint64_t x, uint64_t y)  { return SignedSaturating(UINT32(x) + UINT32(y), UINT32(x), IsAddOverflowOracle32(x, y)); }
static uint64_t SaddOracle64(uint64_t x, uint64_t y)  { return SignedSaturating(x + y, x, IsAddOverflowOracle64(x, y)); }
static uint32_t SuaddOracle32(uint64_t x, uint64_t y) { return UnsignedSaturatingAdd(UINT32(x), UINT32(y)); }
static uint64_t SuaddOracle64(uint64_t x, uint64_t y) { return UnsignedSaturatingAdd(x, y); }
static uint32_t SsubOracle32(uint64_t x, uint64_t y)  { return SignedSaturating(UINT32(x) - UINT32(y), UINT32(x), IsSubOverflowOracle32(x, y)); }
static uint64_t SsubOracle64(uint64_t x, uint64_t y)  { return SignedSaturating(x - y, x, IsSubOverflowOracle64(x, y)); }
static uint32_t SusubOracle32(uint64_t x, uint64_t y) { return UnsignedSaturatingSub(UINT32(x), UINT32(y)); }
static uint64_t SusubOracle64(uint64_t x, uint64_t y) { return UnsignedSaturatingSub(x, y); }

SAT_CASE(Sadd32,  SADD,  W32, "sadd.32",  u32, SaddOracle32);
SAT_CASE(Sadd64,  SADD,  W64, "sadd.64",  u64, SaddOracle64);
SAT_CASE(Suadd32, SUADD, W32, "suadd.32", u32, SuaddOracle32);
SAT_CASE(Suadd64, SUADD, W64, "suadd.64", u64, SuaddOracle64);
SAT_CASE(Ssub32,  SSUB,  W32, "ssub.32",  u32, SsubOracle32);
SAT_CASE(Ssub64,  SSUB,  W64, "ssub.64",  u64, SsubOracle64);
SAT_CASE(Susub32, SUSUB, W32, "susub.32", u32, SusubOracle32);
SAT_CASE(Susub64, SUSUB, W64, "susub.64", u64, SusubOracle64);

///////////////////////////
// CAdd/CSub
///////////////////////////

#define CHECKED_CASE(NAME, OP, EXC, WIDTH, MNEMONIC, FIELD, ORACLE, IS_OVERFLOW)             \
    GENERIC_TEST(NAME##_RegisterForm, x, y)                                 \
    {                                                                                        \
        Emitter e;                                                                           \
        e.Binary(Checked::OP, Width::WIDTH, IReg::IR1, IReg::IR2, IReg::IR3);                \
        e.Ret();                                                                             \
                                                                                             \
        auto code = e.Build(heap);                                                           \
        CHECK_DISASM(code, "0x000: " MNEMONIC " IR1 IR2 IR3", "0x003: ret");                 \
                                                                                             \
        const auto exc = InterpretThrows(code, U64(0), U64(x), U64(y));                      \
        if (IS_OVERFLOW(x, y)) {                                                             \
            EXPECT_EQ(exc, Interpretation::Type::EXC);                                       \
        } else {                                                                             \
            EXPECT_EQ(exc, Interpretation::Type::Successful);                                \
            EXPECT_EQ(Interpret(code, U64(0), U64(x), U64(y)).FIELD, ORACLE(x, y));          \
        }                                                                                    \
    }

CHECKED_CASE(Cadd32, CADD, AddOverflowException, W32, "cadd.32", u32, AddOracle32, IsAddOverflowOracle32);
CHECKED_CASE(Cadd64, CADD, AddOverflowException, W64, "cadd.64", u64, AddOracle64, IsAddOverflowOracle64);
CHECKED_CASE(Csub32, CSUB, SubOverflowException, W32, "csub.32", u32, SubOracle32, IsSubOverflowOracle32);
CHECKED_CASE(Csub64, CSUB, SubOverflowException, W64, "csub.64", u64, SubOracle64, IsSubOverflowOracle64);

} // namespace Emitter
} // namespace Cbc
