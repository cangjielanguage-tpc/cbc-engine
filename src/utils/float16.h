#pragma once

#include <cstdint>
#include <cstring>
#include <limits>

namespace Utils {

using Float16 = _Float16;
static_assert(sizeof(Float16) == sizeof(uint16_t));

inline Float16 Float16FromBits(uint16_t bits)
{
    Float16 value;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

inline Float16 F64toF16(double value)
{
#if defined(__aarch64__) || defined(_M_ARM64)
    return static_cast<Float16>(value);
#else
    static_assert(sizeof(double) == sizeof(uint64_t) && std::numeric_limits<double>::is_iec559);
    uint64_t raw;
    std::memcpy(&raw, &value, sizeof(raw));

    const uint16_t sign = (raw >> 48) & 0x8000;
    const int exponent = (raw >> 52) & 0x7ff;
    const uint64_t fraction = raw & ((uint64_t{1} << 52) - 1);
    if (exponent == 0x7ff) {
        const uint16_t payload = fraction == 0 ? 0 : (fraction >> 42) | 0x200;
        return Float16FromBits(sign | 0x7c00 | payload);
    }

    const int unbiased = exponent - 1023;
    if (unbiased > 15) {
        return Float16FromBits(sign | 0x7c00);
    }
    if (unbiased < -25) {
        return Float16FromBits(sign);
    }

    const uint64_t significand = fraction | (uint64_t{1} << 52);
    const int shift = 42 + (unbiased < -14 ? -14 - unbiased : 0);
    const uint64_t truncated = significand >> shift;
    const uint64_t remainder = significand & ((uint64_t{1} << shift) - 1);
    const uint64_t halfway = uint64_t{1} << (shift - 1);
    const bool roundUp = remainder > halfway || (remainder == halfway && (truncated & 1) != 0);
    const uint16_t exponentBits = unbiased >= -14 ? (unbiased + 14) << 10 : 0;
    return Float16FromBits(sign | (exponentBits + truncated + roundUp));
#endif
}

inline uint16_t Float16Bits(Float16 value)
{
    uint16_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

} // namespace Utils
