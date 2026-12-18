// Kleefication of test/casts_test.cpp (rewrite-plan.md row #1, MERGED COMMIT ORDER step 4): the
// `CastsTest/CheckedInteger` suite -- `CheckedCastPrim` for every int->int pair of `CheckedCasts`
// (cbc/isa_rt.h, 32 pairs) -- verified against a hand-written plain-C oracle (interpreter/casts.h is
// never used as its own oracle). The FP rows (CheckedFloatToInt), the Unchecked* rows,
// PairEncodingRoundTrip and OpPairs stay in test/casts_test.cpp (the int->int UncheckedInteger rows
// are already kleefied in casts_unchecked.cpp).
//
// One GENERIC_TEST drives all 32 pairs: the symbolic word `raw` selects the (from, to) pair (the
// dispatch below is macro-generated over the CheckedCasts table order), the symbolic word `x` is the
// cast input. KLEE forks per pair and then per value region, so the classic 127/128, -128/-129,
// 255/256, 0x80000000... Success<->CastOverflow boundaries of every pair fall out of symbolic
// execution instead of being enumerated. A GENERIC_TEST per pair would not complete: the per-pair
// branches are genuinely two-sided, and KLEE multiplies them across the tests into a ~3^32 path tree
// (the same effect math.cpp documents for its branch-free bits clamp) -- the selector dispatch keeps
// the per-pair subtrees disjoint, hence ~3 leaves per pair and a linear path count.
//
// The oracle narrows `x` to the source C++ type first (exactly what the interpreter's PrimAs does:
// 32-bit sources ignore the high word), widens it, then applies a hand-written two's-complement
// domain check of the target type. The result+status shape mirrors the original ExpectCheckedInt
// helper: the status is always asserted, the value only on the Successful path. The oracle is total
// on (raw, x), so every row is a legal input -- no Assume beyond the selector range. The SUITE_INPUT
// table seeds the ordinary-build regression with all the rows of the deleted ~70-entry table (pair
// index + input word) plus the KLEE-generated witnesses.
//
// As in math.cpp / casts_unchecked.cpp: SUITE_NAME(X) derives the ordinary-build row-test fixture
// from the gtest class X, hence this dedicated fixture class for the header-only cast helpers.

#include <gtest/gtest.h>

#include <cstdint>
#include <type_traits>

#include "interpreter/casts.h"

#include "../../klee/headers/klee_test.h"

class CastsCheckedSuite : public testing::Test {};

SUITE_NAME(CastsCheckedSuite)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000000},
    {0x0000000000000000, 0x000000000000007f},
    {0x0000000000000000, 0xffffffffffffffff},
    {0x0000000000000001, 0x000000000000007f},
    {0x0000000000000001, 0x0000000000000080},
    {0x0000000000000002, 0x000000000000007f},
    {0x0000000000000002, 0x0000000000000080},
    {0x0000000000000002, 0xffffffffffffff7f},
    {0x0000000000000002, 0xffffffffffffff80},
    {0x0000000000000003, 0x00000000000000ff},
    {0x0000000000000003, 0x0000000000000100},
    {0x0000000000000003, 0xffffffffffffffff},
    {0x0000000000000004, 0x0000000000007fff},
    {0x0000000000000004, 0xffffffffffffffff},
    {0x0000000000000005, 0x000000000000007f},
    {0x0000000000000005, 0x0000000000000080},
    {0x0000000000000006, 0x00000000000000ff},
    {0x0000000000000006, 0x0000000000000100},
    {0x0000000000000007, 0x0000000000007fff},
    {0x0000000000000007, 0x0000000000008000},
    {0x0000000000000008, 0x000000000000007f},
    {0x0000000000000008, 0x0000000000000080},
    {0x0000000000000008, 0xffffffffffffff7f},
    {0x0000000000000009, 0x00000000000000ff},
    {0x0000000000000009, 0x0000000000000100},
    {0x0000000000000009, 0xffffffffffffffff},
    {0x000000000000000a, 0x0000000000007fff},
    {0x000000000000000a, 0x0000000000008000},
    {0x000000000000000a, 0xffffffffffff7fff},
    {0x000000000000000b, 0x000000000000ffff},
    {0x000000000000000b, 0x0000000000010000},
    {0x000000000000000b, 0xffffffffffffffff},
    {0x000000000000000c, 0x0000000000000000},
    {0x000000000000000c, 0x000000007fffffff},
    {0x000000000000000c, 0xffffffffffffffff},
    {0x000000000000000d, 0x000000000000007f},
    {0x000000000000000d, 0x0000000000000080},
    {0x000000000000000e, 0x00000000000000ff},
    {0x000000000000000e, 0x0000000000000100},
    {0x000000000000000f, 0x0000000000007fff},
    {0x000000000000000f, 0x0000000000008000},
    {0x0000000000000010, 0x000000000000ffff},
    {0x0000000000000010, 0x0000000000010000},
    {0x0000000000000011, 0x000000007fffffff},
    {0x0000000000000011, 0x0000000080000000},
    {0x0000000000000012, 0x000000000000007f},
    {0x0000000000000012, 0x0000000000000080},
    {0x0000000000000012, 0xffffffffffffff7f},
    {0x0000000000000013, 0x00000000000000ff},
    {0x0000000000000013, 0x0000000000000100},
    {0x0000000000000013, 0xffffffffffffffff},
    {0x0000000000000014, 0x0000000000007fff},
    {0x0000000000000014, 0x0000000000008000},
    {0x0000000000000014, 0xffffffffffff7fff},
    {0x0000000000000015, 0x000000000000ffff},
    {0x0000000000000015, 0x0000000000010000},
    {0x0000000000000015, 0xffffffffffffffff},
    {0x0000000000000016, 0x000000007fffffff},
    {0x0000000000000016, 0x0000000080000000},
    {0x0000000000000016, 0xffffffff7fffffff},
    {0x0000000000000017, 0x00000000ffffffff},
    {0x0000000000000017, 0x0000000100000000},
    {0x0000000000000017, 0xffffffffffffffff},
    {0x0000000000000018, 0x0000000000000000},
    {0x0000000000000018, 0x7fffffffffffffff},
    {0x0000000000000018, 0xffffffffffffffff},
    {0x0000000000000019, 0x000000000000007f},
    {0x0000000000000019, 0x0000000000000080},
    {0x000000000000001a, 0x00000000000000ff},
    {0x000000000000001a, 0x0000000000000100},
    {0x000000000000001b, 0x0000000000007fff},
    {0x000000000000001b, 0x0000000000008000},
    {0x000000000000001c, 0x000000000000ffff},
    {0x000000000000001c, 0x0000000000010000},
    {0x000000000000001d, 0x000000007fffffff},
    {0x000000000000001d, 0x0000000080000000},
    {0x000000000000001e, 0x00000000ffffffff},
    {0x000000000000001e, 0x0000000100000000},
    {0x000000000000001f, 0x7fffffffffffffff},
    {0x000000000000001f, 0x8000000000000000},

    // KLEE-generated corpus (run_test.py): one witness per reachable path of every pair -- the
    // Success region (x = 0), the CastOverflowXXMax region (x just past the target max when the
    // source range bounds it: 128, 256, 32768, 65536, 0x80000000; the source max otherwise) and the
    // CastOverflowXXMin region (the source min: -32768, INT32_MIN, INT64_MIN).
    {0x0000000000000000, 0xffffffffffffff80},
    {0x0000000000000001, 0x0000000000000000},
    {0x0000000000000001, 0xffffffffffffff80},
    {0x0000000000000002, 0x0000000000000000},
    {0x0000000000000002, 0xffffffffffff0080},
    {0x0000000000000002, 0xffffffffffff8000},
    {0x0000000000000003, 0x0000000000000000},
    {0x0000000000000003, 0xffffffffffff0100},
    {0x0000000000000003, 0xffffffffffff8000},
    {0x0000000000000004, 0x0000000000000000},
    {0x0000000000000004, 0xffffffffffff8000},
    {0x0000000000000005, 0x0000000000000000},
    {0x0000000000000005, 0xffffffffffff0080},
    {0x0000000000000006, 0x0000000000000000},
    {0x0000000000000006, 0xffffffffffff0100},
    {0x0000000000000007, 0x0000000000000000},
    {0x0000000000000007, 0xffffffffffff8000},
    {0x0000000000000008, 0x0000000000000000},
    {0x0000000000000008, 0xffffffff00000080},
    {0x0000000000000008, 0xffffffff80000000},
    {0x0000000000000009, 0x0000000000000000},
    {0x0000000000000009, 0xffffffff00000100},
    {0x0000000000000009, 0xffffffff80000000},
    {0x000000000000000a, 0x0000000000000000},
    {0x000000000000000a, 0xffffffff00008000},
    {0x000000000000000a, 0xffffffff80000000},
    {0x000000000000000b, 0x0000000000000000},
    {0x000000000000000b, 0xffffffff00010000},
    {0x000000000000000b, 0xffffffff80000000},
    {0x000000000000000c, 0xffffffff80000000},
    {0x000000000000000d, 0x0000000000000000},
    {0x000000000000000d, 0xffffffff00000080},
    {0x000000000000000e, 0x0000000000000000},
    {0x000000000000000e, 0xffffffff00000100},
    {0x000000000000000f, 0x0000000000000000},
    {0x000000000000000f, 0xffffffff00008000},
    {0x0000000000000010, 0x0000000000000000},
    {0x0000000000000010, 0xffffffff00010000},
    {0x0000000000000011, 0x0000000000000000},
    {0x0000000000000011, 0xffffffff80000000},
    {0x0000000000000012, 0x0000000000000000},
    {0x0000000000000012, 0x8000000000000000},
    {0x0000000000000013, 0x0000000000000000},
    {0x0000000000000013, 0x8000000000000000},
    {0x0000000000000014, 0x0000000000000000},
    {0x0000000000000014, 0x8000000000000000},
    {0x0000000000000015, 0x0000000000000000},
    {0x0000000000000015, 0x8000000000000000},
    {0x0000000000000016, 0x0000000000000000},
    {0x0000000000000016, 0x8000000000000000},
    {0x0000000000000017, 0x0000000000000000},
    {0x0000000000000017, 0x8000000000000000},
    {0x0000000000000018, 0x8000000000000000},
    {0x0000000000000019, 0x0000000000000000},
    {0x0000000000000019, 0xffffffffffffffff},
    {0x000000000000001a, 0x0000000000000000},
    {0x000000000000001a, 0xffffffffffffffff},
    {0x000000000000001b, 0x0000000000000000},
    {0x000000000000001b, 0xffffffffffffffff},
    {0x000000000000001c, 0x0000000000000000},
    {0x000000000000001c, 0xffffffffffffffff},
    {0x000000000000001d, 0x0000000000000000},
    {0x000000000000001d, 0xffffffffffffffff},
    {0x000000000000001e, 0x0000000000000000},
    {0x000000000000001e, 0xffffffffffffffff},
    {0x000000000000001f, 0x0000000000000000},
    {0x000000000000001f, 0xffffffffffffffff},
)

namespace {

using Interpretation::Type;

/////////////////////////
// Oracle (hand-written from C semantics)
/////////////////////////

// Target domain of a checked cast: the closed interval [lo, hi] of representable values (hand-
// written <cstdint> limits, deliberately not std::numeric_limits) plus the two overflow exception
// tags the original CheckedInteger rows assert.
struct CheckedDomain {
    int64_t lo;
    uint64_t hi;
    Type underflow;
    Type overflow;
};

template <typename To> constexpr CheckedDomain DomainOf()
{
    if constexpr (std::is_same_v<To, int8_t>) {
        return {INT8_MIN, INT8_MAX, Type::CastOverflowI8Min, Type::CastOverflowI8Max};
    } else if constexpr (std::is_same_v<To, uint8_t>) {
        return {0, UINT8_MAX, Type::CastOverflowU8Min, Type::CastOverflowU8Max};
    } else if constexpr (std::is_same_v<To, int16_t>) {
        return {INT16_MIN, INT16_MAX, Type::CastOverflowI16Min, Type::CastOverflowI16Max};
    } else if constexpr (std::is_same_v<To, uint16_t>) {
        return {0, UINT16_MAX, Type::CastOverflowU16Min, Type::CastOverflowU16Max};
    } else if constexpr (std::is_same_v<To, int32_t>) {
        return {INT32_MIN, INT32_MAX, Type::CastOverflowI32Min, Type::CastOverflowI32Max};
    } else if constexpr (std::is_same_v<To, uint32_t>) {
        return {0, UINT32_MAX, Type::CastOverflowU32Min, Type::CastOverflowU32Max};
    } else if constexpr (std::is_same_v<To, int64_t>) {
        return {INT64_MIN, INT64_MAX, Type::CastOverflowI64Min, Type::CastOverflowI64Max};
    } else {
        return {0, UINT64_MAX, Type::CastOverflowU64Min, Type::CastOverflowU64Max};
    }
}

// Result shape of the original ExpectCheckedInt helper: the status always, the value on success.
struct OracleResult {
    Type status;
    uint64_t value;
};

// Plain C cast chain into the target type, read back through uint64_t (the interpreter stores the
// result in `u64`): signed targets re-extend with the sign, unsigned targets zero-fill. Only ever
// evaluated on the success path, where the cast is exact.
template <typename To> uint64_t OracleValue(int64_t v)
{
    return static_cast<uint64_t>(static_cast<int64_t>(static_cast<To>(v)));
}

template <typename To> uint64_t OracleValue(uint64_t v)
{
    return static_cast<uint64_t>(static_cast<To>(v));
}

// `in [lo, hi] ? { (uint64_t)target_t(src), Successful } : { 0, CastOverflowXX }` for the source
// value `src` narrowed to its own C++ type (as PrimAs does).
template <typename To, typename From> OracleResult Oracle(From src)
{
    constexpr CheckedDomain domain = DomainOf<To>();
    if constexpr (std::is_signed_v<From>) {
        const int64_t sv = static_cast<int64_t>(src);
        if (sv < domain.lo) {
            return {domain.underflow, 0};
        }
        // Exactness of the upper-bound check: signed targets have hi <= INT64_MAX (plain int64
        // compare); unsigned targets have lo == 0, so sv >= 0 here and the uint64 compare is exact
        // (vacuously false for the 64-bit target: int64_t is always representable in uint64_t).
        if constexpr (std::is_signed_v<To>) {
            if (sv > static_cast<int64_t>(domain.hi)) {
                return {domain.overflow, 0};
            }
        } else if (static_cast<uint64_t>(sv) > domain.hi) {
            return {domain.overflow, 0};
        }
        return {Type::Successful, OracleValue<To>(sv)};
    } else {
        // An unsigned source never goes below domain.lo, so the upper bound is the only check.
        const uint64_t uv = static_cast<uint64_t>(src);
        if (uv > domain.hi) {
            return {domain.overflow, 0};
        }
        return {Type::Successful, OracleValue<To>(uv)};
    }
}

/////////////////////////
// Tests
/////////////////////////

// One dispatch case per int->int pair of CheckedCasts (cbc/isa_rt.h), in table order: `raw` (the
// symbolic selector) equals the pair's opcode, so the pair is concrete inside the case while `x`
// stays symbolic. SRC narrows the word to the source C++ type (32-bit sources drop the high word,
// like PrimAs does); TARGET_T drives the hand-written domain check. The case guard is derived from
// the table itself (Make(...).Raw()), so a table reordering cannot desynchronize the dispatch.
#define CHECKED_PAIR_CASE(FROM, TO, SRC, TARGET_T)                                                               \
    {                                                                                                            \
        const auto op = Interpretation::CheckedCastOp::Make(Interpretation::CastType::FROM,                      \
                                                            Interpretation::CastType::TO);                       \
        if (raw == op.Raw()) {                                                                                   \
            const auto res = Interpretation::CheckedCastPrim(op, in);                                            \
            const auto oracle = Oracle<TARGET_T>(SRC);                                                           \
            EXPECT_EQ(res.exception, oracle.status);                                                             \
            /* the original ExpectCheckedInt pins the value on the success path only */                          \
            if (oracle.status == Type::Successful) {                                                             \
                EXPECT_EQ(res.value.u64, oracle.value);                                                          \
            }                                                                                                    \
            return;                                                                                              \
        }                                                                                                        \
    }

// CheckedCasts lists the 32 int->int pairs first; the FP-source pairs (whose rows stay in
// test/casts_test.cpp) follow, which pins the selector range.
GENERIC_TEST(CheckedIntToInt, raw, x)
{
    klee_test::Assume(
        raw < Interpretation::CheckedCastOp::Make(Interpretation::CastType::F16, Interpretation::CastType::I8).Raw());
    const Interpretation::Value::Primitive in {.u64 = x};

    // from I8
    CHECKED_PAIR_CASE(I8, U8, INT8(x), uint8_t)
    // from U8
    CHECKED_PAIR_CASE(U8, I8, UINT8(x), int8_t)
    // from I16
    CHECKED_PAIR_CASE(I16, I8, INT16(x), int8_t)
    CHECKED_PAIR_CASE(I16, U8, INT16(x), uint8_t)
    CHECKED_PAIR_CASE(I16, U16, INT16(x), uint16_t)
    // from U16
    CHECKED_PAIR_CASE(U16, I8, UINT16(x), int8_t)
    CHECKED_PAIR_CASE(U16, U8, UINT16(x), uint8_t)
    CHECKED_PAIR_CASE(U16, I16, UINT16(x), int16_t)
    // from I32
    CHECKED_PAIR_CASE(I32, I8, INT32(x), int8_t)
    CHECKED_PAIR_CASE(I32, U8, INT32(x), uint8_t)
    CHECKED_PAIR_CASE(I32, I16, INT32(x), int16_t)
    CHECKED_PAIR_CASE(I32, U16, INT32(x), uint16_t)
    CHECKED_PAIR_CASE(I32, U32, INT32(x), uint32_t)
    // from U32
    CHECKED_PAIR_CASE(U32, I8, UINT32(x), int8_t)
    CHECKED_PAIR_CASE(U32, U8, UINT32(x), uint8_t)
    CHECKED_PAIR_CASE(U32, I16, UINT32(x), int16_t)
    CHECKED_PAIR_CASE(U32, U16, UINT32(x), uint16_t)
    CHECKED_PAIR_CASE(U32, I32, UINT32(x), int32_t)
    // from I64
    CHECKED_PAIR_CASE(I64, I8, INT64(x), int8_t)
    CHECKED_PAIR_CASE(I64, U8, INT64(x), uint8_t)
    CHECKED_PAIR_CASE(I64, I16, INT64(x), int16_t)
    CHECKED_PAIR_CASE(I64, U16, INT64(x), uint16_t)
    CHECKED_PAIR_CASE(I64, I32, INT64(x), int32_t)
    CHECKED_PAIR_CASE(I64, U32, INT64(x), uint32_t)
    CHECKED_PAIR_CASE(I64, U64, INT64(x), uint64_t)
    // from U64
    CHECKED_PAIR_CASE(U64, I8, UINT64(x), int8_t)
    CHECKED_PAIR_CASE(U64, U8, UINT64(x), uint8_t)
    CHECKED_PAIR_CASE(U64, I16, UINT64(x), int16_t)
    CHECKED_PAIR_CASE(U64, U16, UINT64(x), uint16_t)
    CHECKED_PAIR_CASE(U64, I32, UINT64(x), int32_t)
    CHECKED_PAIR_CASE(U64, U32, UINT64(x), uint32_t)
    CHECKED_PAIR_CASE(U64, I64, UINT64(x), int64_t)
}

} // namespace
