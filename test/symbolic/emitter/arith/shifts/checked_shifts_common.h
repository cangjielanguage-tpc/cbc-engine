#pragma once

#include "../../../../emit_test_common.h"
#include "../../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {

static int64_t Count(uint64_t y) { return INT64(y); }

enum class ShiftKind { Lsh, Rsh, Ash };

static Interpretation::Type NegativeShiftType(ShiftKind kind)
{
    switch (kind) {
        case ShiftKind::Lsh: return Interpretation::Type::LshNegativeShift;
        case ShiftKind::Rsh: return Interpretation::Type::RshNegativeShift;
        case ShiftKind::Ash: return Interpretation::Type::AshNegativeShift;
    }
    __builtin_unreachable();
}

static Interpretation::Type OverflowExceptionType(ShiftKind kind)
{
    switch (kind) {
        case ShiftKind::Lsh: return Interpretation::Type::LshOverflowException;
        case ShiftKind::Rsh: return Interpretation::Type::RshOverflowException;
        case ShiftKind::Ash: return Interpretation::Type::AshOverflowException;
    }
    __builtin_unreachable();
}

static uint64_t ShiftOracle(ShiftKind kind, uint64_t x, int64_t shift, int bits)
{
    switch (kind) {
        case ShiftKind::Lsh:
            switch (bits) {
                case 8:  return UINT8(UINT8(x) << shift);
                case 16: return UINT16(UINT16(x) << shift);
                case 32: return UINT32(UINT32(x) << shift);
                default: return x << shift;
            }
        case ShiftKind::Rsh:
            switch (bits) {
                case 8:  return UINT8(UINT8(x) >> shift);
                case 16: return UINT16(UINT16(x) >> shift);
                case 32: return UINT32(UINT32(x) >> shift);
                default: return x >> shift;
            }
        case ShiftKind::Ash:
            switch (bits) {
                case 8:  return UINT32(static_cast<uint32_t>(INT8(UINT32(x)) >> shift));
                case 16: return UINT32(static_cast<uint32_t>(INT16(UINT16(x)) >> shift));
                case 32: return UINT32(INT32(UINT32(x)) >> shift);
                default: return UINT64(INT64(x) >> shift);
            }
    }
    __builtin_unreachable();
}

static void ExpectShiftOutcome(
    ShiftKind kind, int bits, uint64_t x, int64_t shift, uint64_t result, Interpretation::Type thrown
)
{
    if (shift < 0) {
        EXPECT_EQ(thrown, NegativeShiftType(kind));
    } else if (shift >= bits) {
        EXPECT_EQ(thrown, OverflowExceptionType(kind));
    } else {
        EXPECT_EQ(thrown, Interpretation::Type::Successful);
        EXPECT_EQ(result, ShiftOracle(kind, x, shift, bits));
    }
}

#define CHECKED_SHIFT_REG_CASE(OP, KIND, NAME, WIDTH, BITS, MNEMONIC, FIELD)                     \
    GENERIC_TEST(NAME##_RegisterForm, x, y)                                                      \
    {                                                                                            \
        Emitter e;                                                                               \
        e.Binary(Checked::OP, Width::WIDTH, IReg::IR1, IReg::IR2, IReg::IR3);                    \
        e.Ret();                                                                                 \
                                                                                                 \
        auto code = e.Build(heap);                                                               \
        CHECK_DISASM(code, "0x000: " MNEMONIC " IR1 IR2 IR3", "0x003: ret");                     \
                                                                                                 \
        auto res = Interpret(code, U64(0), U64(x), U64(y));                                      \
        const auto thrown = Interpretation::LastImplicitThrow();                                 \
        ExpectShiftOutcome(ShiftKind::KIND, BITS, x, Count(y), res.FIELD, thrown);               \
    }

#define CHECKED_SHIFT_IMM_CASE(OP, KIND, NAME, WIDTH, BITS, FIELD)                               \
    GENERIC_TEST(NAME##_ImmForm, x, y)                                                           \
    {                                                                                            \
        Emitter e;                                                                               \
        e.BinaryImm(Checked::OP, Width::WIDTH, IReg::IR1, IReg::IR2, y);                         \
        e.Ret();                                                                                 \
                                                                                                 \
        auto code = e.Build(heap);                                                               \
                                                                                                 \
        auto res = Interpret(code, U64(0), U64(x));                                              \
        const auto thrown = Interpretation::LastImplicitThrow();                                 \
        ExpectShiftOutcome(ShiftKind::KIND, BITS, x, Count(y), res.FIELD, thrown);               \
    }

} // namespace Emitter
} // namespace Cbc
