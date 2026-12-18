#include <gtest/gtest.h>
#include "utils/lebencodings.h"
#include "../../klee/headers/klee_test.h"

class LebSuite : public testing::Test {};

SUITE_NAME(LebSuite)

SUITE_INPUT(
    {0x0000000000000000},
    {0x0000000000000040},
    {0x0000000000000080},
    {0x0000000000002000},
    {0x0000000000004000},
    {0x0000000000100000},
    {0x0000000000200000},
    {0x0000000008000000},
    {0x0000000010000000},
    {0x0000000400000000},
    {0x0000000800000000},
    {0x0000020000000000},
    {0x0000040000000000},
    {0x0001000000000000},
    {0x0002000000000000},
    {0x0100000000000000},
    {0x0100000000000040},
    {0x4000000000000040},
    {0x8000000000000000},
    {0x8000000000000040},
    {0xc000000000000000},
    {0xff80000000000000},
    {0xffff000000000000},
    {0xfffffe0000000000},
    {0xfffffffc00000000},
    {0xfffffffff8000000},
    {0xfffffffffff00000},
    {0xffffffffffffe000},
    {0xffffffffffffffc0},
)

namespace {

GENERIC_TEST(SLEBRoundTrip, v)
{
    const int64_t value = INT64(v);

    char buf[LEB::MAX_SIZE];
    char* encodePtr = buf;
    char* decodePtr = buf;
    LEB::EncodeSLEB(value, &encodePtr, buf + sizeof(buf));
    const int64_t decoded = LEB::DecodeSLEB(&decodePtr, buf + sizeof(buf));

    EXPECT_EQ(decoded, value);
    EXPECT_EQ(encodePtr - buf, decodePtr - buf);
}

GENERIC_TEST(ULEBRoundTrip, v)
{
    char buf[LEB::MAX_SIZE];
    char* encodePtr = buf;
    char* decodePtr = buf;
    LEB::EncodeULEB(v, &encodePtr, buf + sizeof(buf));
    const uint64_t decoded = LEB::DecodeULEB(&decodePtr, buf + sizeof(buf));

    EXPECT_EQ(decoded, v);
    EXPECT_EQ(encodePtr - buf, decodePtr - buf);
}

} // namespace
