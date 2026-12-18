// Kleefication of test/lebencodings_test.cpp (rewrite-plan.md row #4): LEB128 encode/decode round trips
// from utils/lebencodings.h. The oracle is the round-trip property itself -- Decode*(Encode*(v)) == v
// plus the buffer-consumption symmetry (bytes written == bytes consumed, verified by comparing the two
// pointer deltas with each other, not against a re-implementation of the encoder) -- so one symbolic
// value replaces the original 37 SLEB + 30 ULEB fixed sentinel rows and covers every 64-bit input.
// The continuation-byte loops are bounded by the value at 1..10 iterations (LEB::MAX_SIZE), no path
// explosion, no manual unrolling. The original file contained nothing but those round-trip rows (no
// exact-byte/canonical-encoding checks), so it is deleted; this file is its complete replacement.
//
// As in math.cpp: SUITE_NAME(X) derives the ordinary-build row-test fixture from the gtest class X,
// hence the dedicated LebSuite fixture class defined here.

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

// v spans the full uint64_t domain, which is exactly the legal input domain of both cases: ULEB
// encodes it directly, SLEB reads it bit-preserving as INT64(v). No Assume needed -- no input value
// is outside the contract.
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
