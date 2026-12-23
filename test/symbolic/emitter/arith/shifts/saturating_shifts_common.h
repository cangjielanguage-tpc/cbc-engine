#pragma once

#include "../../../../emit_test_common.h"
#include "../../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {

static int64_t SatShift(int64_t shift, int bits)
{
    if (shift < 0) {
        return 0;
    }
    return shift > bits - 1 ? bits - 1 : shift;
}

static int64_t SxValue(uint64_t x, int bits)
{
    switch (bits) {
        case 8:  return INT8(UINT32(x));
        case 16: return INT16(UINT32(x));
        case 32: return INT32(UINT32(x));
        default: return INT64(x);
    }
}

static uint64_t UxValue(uint64_t x, int bits)
{
    switch (bits) {
        case 8:  return UINT8(x);
        case 16: return UINT16(x);
        case 32: return UINT32(x);
        default: return x;
    }
}

enum class SatKind { Slsl, Sasr, Sulsl, Sulsr };

static uint64_t SatShiftOracle(SatKind kind, uint64_t x, int64_t shift, int bits)
{
    shift = SatShift(shift, bits);
    switch (kind) {
        case SatKind::Slsl: {
            const __int128 smin    = -(static_cast<__int128>(1) << (bits - 1));
            const __int128 smax    = (static_cast<__int128>(1) << (bits - 1)) - 1;
            unsigned __int128 ures = static_cast<unsigned __int128>(SxValue(x, bits)) << shift;
            __int128 res           = static_cast<__int128>(ures);
            res                    = res < smin ? smin : (res > smax ? smax : res);
            switch (bits) {
                case 8:  return UINT32(static_cast<uint32_t>(static_cast<int8_t>(res)));
                case 16: return UINT32(static_cast<uint32_t>(static_cast<int16_t>(res)));
                case 32: return UINT32(static_cast<uint32_t>(static_cast<int32_t>(res)));
                default: return UINT64(res);
            }
        }
        case SatKind::Sasr: {
            const int64_t res = SxValue(x, bits) >> shift;
            switch (bits) {
                case 8:  return UINT32(static_cast<uint32_t>(static_cast<int8_t>(res)));
                case 16: return UINT32(static_cast<uint32_t>(static_cast<int16_t>(res)));
                case 32: return UINT32(static_cast<uint32_t>(static_cast<int32_t>(res)));
                default: return UINT64(res);
            }
        }
        case SatKind::Sulsl: {
            unsigned __int128 res        = static_cast<unsigned __int128>(UxValue(x, bits)) << shift;
            const unsigned __int128 umax = bits == 64 ? UINT64_MAX : (UINT64_C(1) << bits) - 1;
            return UINT64(res > umax ? umax : res);
        }
        case SatKind::Sulsr: {
            const uint64_t v = UxValue(x, bits) >> shift;
            switch (bits) {
                case 8:  return UINT8(v);
                case 16: return UINT16(v);
                case 32: return UINT32(v);
                default: return v;
            }
        }
    }
    __builtin_unreachable();
}

#define SAT_SHIFT_REG_CASE(OP, KIND, NAME, WIDTH, BITS, MNEMONIC, FIELD)                         \
    GENERIC_TEST(NAME##_RegisterForm, x, y)                                                      \
    {                                                                                            \
        Emitter e;                                                                               \
        e.SatBinary(Saturating::OP, Width::WIDTH, IReg::IR1, IReg::IR2, IReg::IR3);              \
        e.Ret();                                                                                 \
                                                                                                 \
        auto code = e.Build(heap);                                                               \
        CHECK_DISASM(code, "0x000: " MNEMONIC " IR1 IR2 IR3", "0x003: ret");                     \
                                                                                                 \
        auto res = Interpret(code, U64(0), U64(x), U64(y));                                      \
        EXPECT_EQ(res.FIELD, SatShiftOracle(SatKind::KIND, x, INT64(y), BITS));                  \
    }

#define SAT_SHIFT_IMM_CASE(OP, KIND, NAME, WIDTH, BITS, FIELD)                                   \
    GENERIC_TEST(NAME##_ImmForm, x, y)                                                           \
    {                                                                                            \
        Emitter e;                                                                               \
        e.SatBinaryImm(Saturating::OP, Width::WIDTH, IReg::IR1, IReg::IR2, y);                   \
        e.Ret();                                                                                 \
                                                                                                 \
        auto code = e.Build(heap);                                                               \
                                                                                                 \
        auto res = Interpret(code, U64(0), U64(x));                                              \
        EXPECT_EQ(res.FIELD, SatShiftOracle(SatKind::KIND, x, INT64(y), BITS));                  \
    }

} // namespace Emitter
} // namespace Cbc
