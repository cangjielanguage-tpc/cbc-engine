#pragma once

#include "../../../../emit_test_common.h"
#include "../../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {

enum class WrapKind { Lsl, Lsr, Asr };

static uint64_t WrapShiftOracle(WrapKind kind, uint64_t x, uint64_t y, int bits)
{
    switch (kind) {
        case WrapKind::Lsl:
            return bits == 32 ? UINT32(UINT32(x) << (UINT32(y) & 31)) : x << (y & 63);
        case WrapKind::Lsr:
            return bits == 32 ? UINT32(UINT32(x) >> (UINT32(y) & 31)) : x >> (y & 63);
        case WrapKind::Asr:
            return bits == 32 ? UINT32(static_cast<uint32_t>(INT32(UINT32(x)) >> (UINT32(y) & 31))) :
                                UINT64(INT64(x) >> (y & 63));
    }
    __builtin_unreachable();
}

#define WRAP_SHIFT_REG_CASE(OP, KIND, NAME, WIDTH, BITS, MNEMONIC, FIELD)                        \
    GENERIC_TEST(NAME##_RegisterForm, x, y)                                                      \
    {                                                                                            \
        Emitter e;                                                                               \
        e.Binary(Common::OP, Width::WIDTH, IReg::IR1, IReg::IR1, IReg::IR2);                     \
        e.Ret();                                                                                 \
                                                                                                 \
        auto code = e.Build(heap);                                                               \
        CHECK_DISASM(code, "0x000: " MNEMONIC " IR1 IR1 IR2", "0x003: ret");                     \
                                                                                                 \
        auto res = Interpret(code, U64(x), U64(y));                                              \
        EXPECT_EQ(res.FIELD, WrapShiftOracle(WrapKind::KIND, x, y, BITS));                       \
    }

#define WRAP_SHIFT_IMM_CASE(OP, KIND, NAME, WIDTH, BITS, FIELD)                                  \
    GENERIC_TEST(NAME##_ImmForm, x, y)                                                           \
    {                                                                                            \
        Emitter e;                                                                               \
        e.BinaryImm(Common::OP, Width::WIDTH, IReg::IR1, IReg::IR1, y);                          \
        e.Ret();                                                                                 \
                                                                                                 \
        auto code = e.Build(heap);                                                               \
                                                                                                 \
        auto res = Interpret(code, U64(x), U64(0));                                              \
        EXPECT_EQ(res.FIELD, WrapShiftOracle(WrapKind::KIND, x, y, BITS));                       \
    }

} // namespace Emitter
} // namespace Cbc
