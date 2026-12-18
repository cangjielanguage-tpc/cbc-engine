// The bit-twiddling helpers of utils/math.h are symbolically verified in test/symbolic/utils/math.cpp
// (IsNBits, IsNBitsSigned{I32,I64,U32,U64}, SignExtend{32,64}, ZeroExtend{32,64}, RightNBits{32,64},
// Bits, AlignUp incl. the property form); the gtest rows they replaced were removed.
// The RoundTripAndSignedRange property has no symbolic counterpart and stays here; the symbolic file
// defines the MathUtilsSuite fixture class its SUITE_NAME derives from (MathUtils is a namespace).

#include "utils/math.h"
#include <gtest/gtest.h>

#include <cstdint>

class MathUtilsSignExtend32Property : public testing::TestWithParam<uint32_t> {};

TEST_P(MathUtilsSignExtend32Property, RoundTripAndSignedRange)
{
    const uint32_t bits      = GetParam();
    const uint32_t widthMask = (bits == 32) ? 0xFFFFFFFFu : MathUtils::RightNBits32(bits);
    const uint32_t signBit   = (bits == 32) ? 0x80000000u : (1u << (bits - 1));
    auto checkValue          = [&](uint32_t value) {
        const uint32_t extended = MathUtils::SignExtend(value, bits);
        EXPECT_EQ(value, MathUtils::ZeroExtend(extended, bits)) << "value=" << value;
        if (value & signBit) {
            EXPECT_GE(extended, widthMask - signBit + 1) << "value=" << value;
        } else {
            EXPECT_LT(extended, signBit) << "value=" << value;
        }
    };
    if (bits <= 12) {
        for (uint32_t value = 0; value <= widthMask; ++value) {
            checkValue(value);
        }
    } else {
        for (uint32_t value : { 0u,
                                1u,
                                signBit - 1u,
                                signBit,
                                signBit + 1u,
                                widthMask - 1u,
                                widthMask,
                                0xA5A5A5A5u & widthMask,
                                0xDEADBEEFu & widthMask }) {
            checkValue(value & widthMask);
        }
    }
}

INSTANTIATE_TEST_SUITE_P(BitWidths, MathUtilsSignExtend32Property, testing::Range(1u, 33u));
