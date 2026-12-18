// Kleefication of test/math_test.cpp (rewrite-plan.md row #3 + add-plan.md row #1): pure bit-twiddling
// helpers from utils/math.h verified against hand-written C-semantics oracles (math.h is never used as
// its own oracle).
//
// The suite name must be a gtest test-suite class of the ordinary build: SUITE_NAME(X) derives
// CBC_SUITE_FIXTURE from X there, and MathUtils itself is a namespace, not a class. The fixture
// class MathUtilsSuite is therefore defined right in this file (the kept property test in
// test/math_test.cpp uses its own TestWithParam fixture).
//
// Every GENERIC_TEST takes the same two operands so one SUITE_INPUT table feeds all cases in the
// ordinary gtest mode, where each row runs against every case:
//   - `bits` is the field width in [1, 64]; width-specific cases clamp it to their legal range with a
//     branch-free min (a ternary here would fork and multiply the KLEE path count across the file)
//   - `value` is the payload (full 64-bit word; the 32-bit helpers truncate it)
// A case with no use for one of the fields still declares both and leaves it unconstrained, so any row
// is a valid input for any case.
//
// Oracles avoid the math.h formulation on purpose:
//   - IsNBits* are two's-complement range checks instead of shift checks
//   - masks/extends are shift-to-the-top-and-back idioms computed in 64-bit math (no width special cases)
//   - AlignUp is verified by the "unique multiple" property form over a symbolic value at three concrete
//     alignments (the properties pin the result exactly: any window of `alignment` consecutive integers
//     contains exactly one multiple). The alignment stays concrete: STP cannot discharge
//     divisor/multiplier round-trip theorems for a symbolic alignment within the solver budget.

#include <gtest/gtest.h>

#include "utils/math.h"

#include "../../klee/headers/klee_test.h"

// SUITE_NAME(X) derives the row-test fixture from a gtest test-suite class X in the ordinary build,
// so the class must exist there. MathUtils itself is a namespace (utils/math.h), not a class, hence
// this dedicated fixture for the kleefied suite.
class MathUtilsSuite : public testing::Test {};

SUITE_NAME(MathUtilsSuite)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000001},
    {0x0000000000000000, 0x0000000000000002},
    {0x0000000000000000, 0x0000000000000003},
    {0x0000000000000000, 0x0000000000000028},
    {0x0000000000000000, 0x0000000000000020},
    {0x0000000000000000, 0x0000000000000040},
    {0x0000000080000000, 0x0000000000000001},
    {0x000000007fffffff, 0x000000000000001f},
    {0x000000007fffffff, 0x0000000000000020},
    {0x00000000deadbeef, 0x0000000000000021},
    {0x00000000fffffbff, 0x000000000000003f},
)

namespace {

/////////////////////////
// Input domains (violating an Assume means a semantic mismatch b/w test and input data)
/////////////////////////

// `bits` selects a field width in [1, 64]; width-specific cases clamp it to their legal range
static void AssumeBitsDomain(uint64_t bits)
{
    klee_test::Assume(1 <= bits);
    klee_test::Assume(bits <= 64);
}

// branch-free min(bits, cap): keeps one path per case. The (bits - cap) subtrahend wraps for
// bits <= cap, but the product with the 0/1 flag absorbs the wrap.
static uint32_t ClampBits(uint64_t bits, uint32_t cap)
{
    return UINT32(bits) - (UINT32(bits) - cap) * UINT32(bits > cap);
}

/////////////////////////
// Oracles (hand-written from C semantics)
/////////////////////////

// value fits into `bits` unsigned bits: value < 2^bits (the full 64-bit word always fits)
static bool IsNBitsOracle(uint64_t value, uint32_t bits)
{
    return (bits >= 64) | (value < (UINT64_C(1) << (bits & 63)));
}

// signed value fits into [-2^(bits-1), 2^(bits-1) - 1]: the word is either inside the non-negative
// range [0, 2^(bits-1)) or inside the two's complement negative range [2^W - 2^(bits-1), 2^W)
static bool IsNBitsSignedOracle32(uint64_t value, uint32_t bits)
{
    const uint32_t half = UINT32_C(1) << (bits - 1);
    const uint32_t word = UINT32(value);
    return (word < half) | (word >= (UINT32_C(0) - half));
}

static bool IsNBitsSignedOracle64(uint64_t value, uint32_t bits)
{
    const uint64_t half = UINT64_C(1) << (bits - 1);
    return (value < half) | (value >= (UINT64_C(0) - half));
}

// sign extension: move the field to the top of the word, arithmetic-shift it back down
static uint32_t SignExtendOracle32(uint64_t value, uint32_t bits)
{
    const uint32_t shift = 32 - bits;
    return UINT32(static_cast<uint32_t>(INT32(UINT32(value) << shift) >> shift));
}

static uint64_t SignExtendOracle64(uint64_t value, uint32_t bits)
{
    const uint64_t shift = 64 - bits;
    return UINT64(static_cast<uint64_t>(INT64(value << shift) >> shift));
}

// zero extension: move the field to the top of the word, logical-shift it back down
static uint32_t ZeroExtendOracle32(uint64_t value, uint32_t bits) { return UINT32((value << (64 - bits)) >> (64 - bits)); }

static uint64_t ZeroExtendOracle64(uint64_t value, uint32_t bits) { return (value << (64 - bits)) >> (64 - bits); }

// mask with the lowest `n` bits set (computed in 64 bits, then narrowed for the 32-bit word)
static uint32_t RightNBitsOracle32(uint32_t n) { return UINT32((UINT64_C(1) << n) - 1); }

static uint64_t RightNBitsOracle64(uint32_t n) { return n >= 64 ? UINT64_MAX : (UINT64_C(1) << n) - 1; }

// rotation: the bits dropped below wrap around and re-enter at the top
static uint32_t RotateRightOracle32(uint64_t value, uint32_t n)
{
    const uint32_t word = UINT32(value);
    return (word >> n) | (word << (32 - n));
}

static uint64_t RotateRightOracle64(uint64_t value, uint32_t n) { return (value >> n) | (value << (64 - n)); }

// bits [bits - 1, 63]: drop the low (bits - 1) bits and keep the rest; the mask keeps the `width`
// lowest bits set, computed as an all-ones right shift (width == 64 -> all ones). NOTE: the
// shift-to-the-top idiom would be a more independent formulation, but relating two different
// symbolic-shift mux chains is beyond what STP discharges within the solver budget (measured: > 10s
// per query)
static uint64_t BitsOracle(uint64_t value, uint32_t bits)
{
    const uint64_t shifted = value >> (bits - 1);
    return shifted & (UINT64_MAX >> (bits - 1));
}

/////////////////////////
// Tests
/////////////////////////

// IsNBitsSigned<int32_t> + IsNBitsSigned(uint32_t) + SignExtend<uint32_t> + ZeroExtend(uint32_t):
// all four branch on `width == 32` / the sign extension of the same word, so one (value, bits) pair
// verifies them together; widths above 32 clamp to the full word
GENERIC_TEST(Word32, value, bits)
{
    AssumeBitsDomain(bits);
    const uint32_t width = ClampBits(bits, 32);

    EXPECT_EQ(IsNBitsSignedOracle32(value, width), MathUtils::IsNBitsSigned<int32_t>(INT32(value), width));
    EXPECT_EQ(IsNBitsSignedOracle32(value, width), MathUtils::IsNBitsSigned(UINT32(value), width));
    EXPECT_EQ(MathUtils::SignExtend(UINT32(value), width), SignExtendOracle32(value, width));
    EXPECT_EQ(MathUtils::ZeroExtend(UINT32(value), width), ZeroExtendOracle32(value, width));
}

// IsNBits + IsNBitsSigned<int64_t> + IsNBitsSigned(uint64_t) + SignExtend<uint64_t> + ZeroExtend(uint64_t)
GENERIC_TEST(Word64, value, bits)
{
    AssumeBitsDomain(bits);

    EXPECT_EQ(IsNBitsOracle(value, UINT32(bits)), MathUtils::IsNBits(value, UINT32(bits)));
    EXPECT_EQ(IsNBitsSignedOracle64(value, UINT32(bits)), MathUtils::IsNBitsSigned(INT64(value), UINT32(bits)));
    EXPECT_EQ(IsNBitsSignedOracle64(value, UINT32(bits)), MathUtils::IsNBitsSigned(value, UINT32(bits)));
    EXPECT_EQ(MathUtils::SignExtend(value, UINT32(bits)), SignExtendOracle64(value, UINT32(bits)));
    EXPECT_EQ(MathUtils::ZeroExtend(value, UINT32(bits)), ZeroExtendOracle64(value, UINT32(bits)));
}

// `value` is unused here; both cases keep the two-operand row shape of the file
GENERIC_TEST(RightNBits32, value, bits)
{
    AssumeBitsDomain(bits);
    const uint32_t n = ClampBits(bits, 32);

    EXPECT_EQ(RightNBitsOracle32(n), MathUtils::RightNBits32(n));
}

GENERIC_TEST(RightNBits64, value, bits)
{
    AssumeBitsDomain(bits);
    EXPECT_EQ(RightNBitsOracle64(UINT32(bits)), MathUtils::RightNBits64(UINT32(bits)));
}

// rotate distance in [1, 32): n == 0 would shift by the full width, which is UB in RotateRight32
GENERIC_TEST(RotateRight32, value, bits)
{
    AssumeBitsDomain(bits);
    const uint32_t n = ClampBits(bits, 31);

    EXPECT_EQ(MathUtils::RotateRight32(UINT32(value), n), RotateRightOracle32(value, n));
}

// rotate distance in [1, 64): n == 0 would shift by the full width, which is UB in RotateRight64
GENERIC_TEST(RotateRight64, value, bits)
{
    AssumeBitsDomain(bits);
    const uint32_t n = ClampBits(bits, 63);

    EXPECT_EQ(MathUtils::RotateRight64(value, n), RotateRightOracle64(value, n));
}

// Bits(value, bits - 1, 63): one symbolic operand spans every [from, 63] window and therefore every
// mask width; RightNBits64 verifies the mask itself for all widths independently
GENERIC_TEST(Bits, value, bits)
{
    AssumeBitsDomain(bits);
    EXPECT_EQ(MathUtils::Bits(value, UINT32(bits - 1), 63), BitsOracle(value, UINT32(bits)));
}

// property form of the AlignUp contract (replaces the deleted MathUtilsAlignUpProperty 0..4096 gtest
// sweep) with a concrete alignment and a symbolic value: the three
// properties pin the result exactly, so idempotence is implied and not re-checked. The value domain
// stops just below the unsigned wrap of `value + alignment - 1` (the wrap region is outside the
// AlignUp contract; the original gtests never entered it either).
#define ALIGNUP_CASE(NAME, ALIGNMENT)                                                              \
    GENERIC_TEST(NAME, value, bits)                                                                \
    {                                                                                              \
        AssumeBitsDomain(bits);                                                                    \
        klee_test::Assume(value <= UINT32_MAX - (ALIGNMENT - 1));                                  \
                                                                                                   \
        const uint32_t word = UINT32(value);                                                       \
        const uint32_t aligned = MathUtils::AlignUp(word, ALIGNMENT);                              \
                                                                                                   \
        /* aligned is the unique multiple of ALIGNMENT within [value, value + ALIGNMENT) */        \
        EXPECT_EQ(0u, aligned % ALIGNMENT);                                                        \
        EXPECT_TRUE(aligned >= word);                                                              \
        EXPECT_TRUE(aligned - word < ALIGNMENT);                                                   \
    }

ALIGNUP_CASE(AlignUp1, 1)
ALIGNUP_CASE(AlignUp3, 3)
ALIGNUP_CASE(AlignUp1024, 1024)

} // namespace
