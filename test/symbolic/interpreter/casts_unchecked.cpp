// Kleefication of test/casts_test.cpp (rewrite-plan.md row #2, MERGED COMMIT ORDER step 3): the
// int->int rows of the `CastsTest/UncheckedInteger` suite -- `CastPrim` truncation/sign-extension for
// every int->int pair of `UncheckedCasts` (cbc/isa_rt.h) -- verified against hand-written plain-C cast
// chains (interpreter/casts.h is never used as its own oracle). The FP rows, Checked* rows,
// PairEncodingRoundTrip and OpPairs stay in test/casts_test.cpp (separate commits).
//
// One GENERIC_TEST per (from, to) pair, one symbolic uint64_t word `x` each. CastPrim is branch-free
// plain truncation, so KLEE proves the identity over the whole 64-bit domain and generates a single
// corpus row per pair; the SUITE_INPUT table seeds the ordinary-build regression with the classic
// truncation/sign-extension boundaries (all 18 original row inputs are among them). The oracle is
// total on uint64_t, so every row is a legal input for every pair-case -- no Assume needed. For W32
// sources the oracles narrow the word to 32 bits first, which is exactly what the interpreter's PrimAs
// does; rows with nonzero high halves witness that the high word is ignored.
//
// As in math.cpp: SUITE_NAME(X) derives the ordinary-build row-test fixture from the gtest class X,
// hence this dedicated fixture class for the header-only cast helpers.

#include <gtest/gtest.h>

#include "interpreter/casts.h"

#include "../../klee/headers/klee_test.h"

class CastsUncheckedSuite : public testing::Test {};

SUITE_NAME(CastsUncheckedSuite)

SUITE_INPUT(
    {0x0000000000000000},
    {0x000000000000007f},
    {0x0000000000000080},
    {0x00000000000000ff},
    {0x0000000000000100},
    {0x0000000000007fff},
    {0x0000000000008000},
    {0x000000000000ffff},
    {0x0000000000010000},
    {0x0000000012345678},
    {0x000000007fffffff},
    {0x0000000080000000},
    {0x00000000ffffffff},
    {0x0000000100000000},
    {0x123456789abcdef0},
    {0xffffffffffffff80},
    {0xffffffffffff8000},
    {0xffffffffffffffff},
)

namespace {

// One test per int->int pair of UncheckedCasts: the (from, to) pair is concrete, the input word is
// symbolic. ORACLE is a hand-written plain-C cast chain, not a call into interpreter/casts.h: narrow
// the word to the source type, then to the target type, then read the result back as uint64_t (the
// interpreter stores the result in `u64`). Targets narrower than 64 bits re-extend on the way back:
// sign-extended targets go via int64_t (e.g. `(uint64_t)(int64_t)(int8_t)src`), zero-extended targets
// via the unsigned target type itself.
#define UNCHECKED_CAST_CASE(NAME, FROM, TO, ORACLE)                                                                \
    GENERIC_TEST(NAME, x)                                                                                          \
    {                                                                                                              \
        const Interpretation::Value::Primitive in {.u64 = x};                                                      \
        const auto op = Interpretation::CastOp::Make(Interpretation::CastType::FROM, Interpretation::CastType::TO);\
        EXPECT_EQ(Interpretation::CastPrim(op, in).u64, (ORACLE));                                                 \
    }

// from I32
UNCHECKED_CAST_CASE(FromI32ToI8, I32, I8, static_cast<uint64_t>(static_cast<int64_t>(INT8(INT32(x)))))
UNCHECKED_CAST_CASE(FromI32ToU8, I32, U8, static_cast<uint64_t>(UINT8(INT32(x))))
UNCHECKED_CAST_CASE(FromI32ToI16, I32, I16, static_cast<uint64_t>(static_cast<int64_t>(INT16(INT32(x)))))
UNCHECKED_CAST_CASE(FromI32ToU16, I32, U16, static_cast<uint64_t>(UINT16(INT32(x))))
UNCHECKED_CAST_CASE(FromI32ToI64, I32, I64, static_cast<uint64_t>(INT64(INT32(x))))

// from U32
UNCHECKED_CAST_CASE(FromU32ToI8, U32, I8, static_cast<uint64_t>(static_cast<int64_t>(INT8(UINT32(x)))))
UNCHECKED_CAST_CASE(FromU32ToU8, U32, U8, static_cast<uint64_t>(UINT8(UINT32(x))))
UNCHECKED_CAST_CASE(FromU32ToI16, U32, I16, static_cast<uint64_t>(static_cast<int64_t>(INT16(UINT32(x)))))
UNCHECKED_CAST_CASE(FromU32ToU16, U32, U16, static_cast<uint64_t>(UINT16(UINT32(x))))
UNCHECKED_CAST_CASE(FromU32ToI64, U32, I64, static_cast<uint64_t>(UINT32(x)))

// from I64/U64 (narrowing to I32/U32; both 64-bit sources share the I32 oracle -- narrowing to a
// signed type consumes only the low 32 bits and forgets the source signedness)
UNCHECKED_CAST_CASE(FromI64ToI32, I64, I32, static_cast<uint64_t>(static_cast<int64_t>(INT32(x))))
UNCHECKED_CAST_CASE(FromU64ToI32, U64, I32, static_cast<uint64_t>(static_cast<int64_t>(INT32(x))))
UNCHECKED_CAST_CASE(FromU64ToU32, U64, U32, static_cast<uint64_t>(UINT32(x)))

} // namespace
