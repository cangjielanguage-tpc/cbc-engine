#include <gtest/gtest.h>
#include "utils/math.h"
#include "../../klee/headers/klee_test.h"

class MathUtilsSuite : public testing::Test {};

SUITE_NAME(MathUtilsSuite)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000001},
    {0x0000000000000000, 0x0000000000000003},
    {0x0000000000000000, 0x0000000000000028},
    {0x0000000000000000, 0x0000000000000040},
)

namespace {

static void AssumeBitsDomain(uint64_t bits)
{
    klee_test::Assume(1 <= bits);
    klee_test::Assume(bits <= 64);
}

static uint32_t ClampBits(uint64_t bits, uint32_t cap)
{
    return UINT32(bits) - (UINT32(bits) - cap) * UINT32(bits > cap);
}

static bool IsNBitsOracle(uint64_t value, uint32_t bits)
{
    return (bits >= 64) | (value < (UINT64_C(1) << (bits & 63)));
}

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

static uint32_t ZeroExtendOracle32(uint64_t value, uint32_t bits) { return UINT32((value << (64 - bits)) >> (64 - bits)); }
static uint64_t ZeroExtendOracle64(uint64_t value, uint32_t bits) { return (value << (64 - bits)) >> (64 - bits); }
static uint64_t RightNBitsOracle(uint32_t bits) { return UINT64_MAX >> (64 - bits); }

static uint32_t RotateRightOracle32(uint64_t value, uint32_t n)
{
    const uint32_t word = UINT32(value);
    return (word >> n) | (word << (32 - n));
}

static uint64_t RotateRightOracle64(uint64_t value, uint32_t n) { return (value >> n) | (value << (64 - n)); }
static uint64_t BitsOracle(uint64_t value, uint32_t bits) { return (value >> (bits - 1)) & (UINT64_MAX >> (bits - 1)); }


GENERIC_TEST(Word32, value, bits)
{
    AssumeBitsDomain(bits);
    const uint32_t width = ClampBits(bits, 32);

    EXPECT_EQ(IsNBitsSignedOracle32(value, width), MathUtils::IsNBitsSigned<int32_t>(INT32(value), width));
    EXPECT_EQ(IsNBitsSignedOracle32(value, width), MathUtils::IsNBitsSigned(UINT32(value), width));
    EXPECT_EQ(MathUtils::SignExtend(UINT32(value), width), SignExtendOracle32(value, width));
    EXPECT_EQ(MathUtils::ZeroExtend(UINT32(value), width), ZeroExtendOracle32(value, width));
    EXPECT_EQ(MathUtils::RightNBits32(width), RightNBitsOracle(width));
    EXPECT_EQ(MathUtils::RightNBits32(0), 0u);
}

GENERIC_TEST(Word64, value, bits)
{
    AssumeBitsDomain(bits);

    EXPECT_EQ(MathUtils::Bits(value, UINT32(bits - 1), 63), BitsOracle(value, UINT32(bits)));
    EXPECT_EQ(MathUtils::RightNBits64(UINT32(bits)), RightNBitsOracle(UINT32(bits)));
    EXPECT_EQ(MathUtils::RightNBits64(0), 0u);
    EXPECT_EQ(IsNBitsOracle(value, UINT32(bits)), MathUtils::IsNBits(value, UINT32(bits)));
    EXPECT_EQ(IsNBitsSignedOracle64(value, UINT32(bits)), MathUtils::IsNBitsSigned(INT64(value), UINT32(bits)));
    EXPECT_EQ(IsNBitsSignedOracle64(value, UINT32(bits)), MathUtils::IsNBitsSigned(value, UINT32(bits)));
    EXPECT_EQ(MathUtils::SignExtend(value, UINT32(bits)), SignExtendOracle64(value, UINT32(bits)));
    EXPECT_EQ(MathUtils::ZeroExtend(value, UINT32(bits)), ZeroExtendOracle64(value, UINT32(bits)));
}

GENERIC_TEST(RotateRight32, value, bits)
{
    AssumeBitsDomain(bits);
    const uint32_t n = ClampBits(bits, 31);

    EXPECT_EQ(MathUtils::RotateRight32(UINT32(value), n), RotateRightOracle32(value, n));
}

GENERIC_TEST(RotateRight64, value, bits)
{
    AssumeBitsDomain(bits);
    const uint32_t n = ClampBits(bits, 63);

    EXPECT_EQ(MathUtils::RotateRight64(value, n), RotateRightOracle64(value, n));
}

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

ALIGNUP_CASE(AlignUp1  , 1)
ALIGNUP_CASE(AlignUp2  , 2)
ALIGNUP_CASE(AlignUp3  , 3)
ALIGNUP_CASE(AlignUp4  , 4)
ALIGNUP_CASE(AlignUp8  , 8)
ALIGNUP_CASE(AlignUp16 , 16)
ALIGNUP_CASE(AlignUp32 , 32)
ALIGNUP_CASE(AlignUp64 , 64)
ALIGNUP_CASE(AlignUp128, 128)

} // namespace
