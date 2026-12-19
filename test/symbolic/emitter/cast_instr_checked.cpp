// Kleefication of test/emit_test_advanced.cpp (rewrite-plan.md row #21, MERGED COMMIT ORDER step 19):
// the `EmitTest/CheckedCast_IntToInt` rows -- the `checked.cast` instruction through emitter +
// interpreter for every int->int pair of `CheckedCasts` (cbc/isa_rt.h, 32 pairs) -- verified against
// the same hand-written CheckedDomain/Oracle shapes as the function-level predecessor
// test/symbolic/interpreter/casts_checked.cpp (interpreter/casts.h is never used as its own oracle).
//
// One dispatch GENERIC_TEST drives all 32 pairs: the symbolic word `raw` selects the (from, to)
// pair (the dispatch below is macro-generated over the CheckedCasts table order, guards derived
// from the pairs' own Make(...).Raw() opcodes), the symbolic word `x` is the cast input. KLEE forks
// per pair and then per value region, so the classic 127/128, -128/-129, 255/256, 0x80000000...
// Success<->CastOverflow boundaries of every pair fall out of symbolic execution instead of being
// enumerated -- the same argument as casts_checked.cpp: a GENERIC_TEST per pair would multiply the
// genuinely two-sided per-pair branches across the tests into a ~3^32 path tree, while the selector
// dispatch keeps the per-pair subtrees disjoint. What the instruction layer adds over the
// function-level test is the checked.cast opcode encode/decode dispatch, the exception transport
// through InterpretThrows, and the register write-back on the success path -- asserted in the
// original rows' shape (value via Interpret on Success, exception tag via InterpretThrows
// otherwise). The disassembly text is not constant over a symbolic pair (scc.cpp precedent), so the
// one concrete pin at the bottom keeps the original's "checked.cast I8->U8 IR1 IR1" text.
//
// The SUITE_INPUT table seeds the ordinary-build regression with all 25 rows of the deleted
// EmitTest/CheckedCast_IntToInt table (pair opcode + input word) plus the KLEE-generated witnesses.

#include <cstdint>
#include <type_traits>

#include "../../emit_test_common.h"
#include "../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000},                         // the disasm pin's (ignored) operand
    {0x0000000000000000, 0x0000000000000064},     // the deleted table: I8->U8, 100, Successful
    {0x0000000000000000, 0x00000000000000c8},     // I8->U8, 200, CastOverflowU8Min
    {0x0000000000000001, 0x000000000000007f},     // U8->I8, 127, Successful
    {0x0000000000000001, 0x0000000000000080},     // U8->I8, 128, CastOverflowI8Max
    {0x0000000000000004, 0x0000000000007530},     // I16->U16, 30000, Successful
    {0x0000000000000004, 0x000000000000ffff},     // I16->U16, 65535, CastOverflowU16Min
    {0x0000000000000007, 0x0000000000008000},     // U16->I16, 32768, CastOverflowI16Max
    {0x0000000000000008, 0x000000000000007f},     // I32->I8, 127, Successful
    {0x0000000000000008, 0x0000000000000080},     // I32->I8, 128, CastOverflowI8Max
    {0x0000000000000008, 0xffffffffffffff7f},     // I32->I8, -129, CastOverflowI8Min
    {0x000000000000000b, 0x000000000000ffff},     // I32->U16, 65535, Successful
    {0x000000000000000b, 0x0000000000010000},     // I32->U16, 65536, CastOverflowU16Max
    {0x000000000000000c, 0x000000007fffffff},     // I32->U32, 0x7fffffff, Successful
    {0x000000000000000c, 0xffffffffffffffff},     // I32->U32, -1, CastOverflowU32Min
    {0x000000000000000e, 0x00000000000000ff},     // U32->U8, 255, Successful
    {0x000000000000000e, 0x0000000000000100},     // U32->U8, 256, CastOverflowU8Max
    {0x0000000000000011, 0x000000007fffffff},     // U32->I32, 0x7fffffff, Successful
    {0x0000000000000011, 0x0000000080000000},     // U32->I32, 0x80000000, CastOverflowI32Max
    {0x0000000000000017, 0x0000000100000000},     // I64->U32, 0x100000000, CastOverflowU32Max
    {0x0000000000000017, 0xffffffffffffffff},     // I64->U32, -1, CastOverflowU32Min
    {0x0000000000000018, 0x0000000000000000},     // I64->U64, 0, Successful
    {0x0000000000000018, 0xffffffffffffffff},     // I64->U64, -1, CastOverflowU64Min
    {0x000000000000001e, 0x0000000100000000},     // U64->U32, 0x100000000, CastOverflowU32Max
    {0x000000000000001f, 0x7fffffffffffffff},     // U64->I64, 0x7fffffffffffffff, Successful
    {0x000000000000001f, 0x8000000000000000},     // U64->I64, 0x8000000000000000, CastOverflowI64Max

    // KLEE-generated corpus (run_test.py): one witness per reachable path of every pair -- the
    // Success region (x = 0), the CastOverflowXXMax region (x just past the target max when the
    // source range bounds it: 128, 256, 32768, 65536, 0x80000000; the source max otherwise) and the
    // CastOverflowXXMin region (the source min: -128, -32768, INT32_MIN, INT64_MIN).
    {0x0000000000000000, 0x0000000000000000},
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
    {0x000000000000000c, 0x0000000000000000},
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
    {0x0000000000000012, 0x0000000000000080},
    {0x0000000000000012, 0x8000000000000000},
    {0x0000000000000013, 0x0000000000000000},
    {0x0000000000000013, 0x0000000000000100},
    {0x0000000000000013, 0x8000000000000000},
    {0x0000000000000014, 0x0000000000000000},
    {0x0000000000000014, 0x0000000000008000},
    {0x0000000000000014, 0x8000000000000000},
    {0x0000000000000015, 0x0000000000000000},
    {0x0000000000000015, 0x0000000000010000},
    {0x0000000000000015, 0x8000000000000000},
    {0x0000000000000016, 0x0000000000000000},
    {0x0000000000000016, 0x0000000080000000},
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
// Oracle (hand-written from C semantics; cf. casts_checked.cpp)
/////////////////////////

// Target domain of a checked cast: the closed interval [lo, hi] of representable values (hand-
// written <cstdint> limits, deliberately not std::numeric_limits) plus the two overflow exception
// tags the original rows assert.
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

// Result shape of the original rows: the status always, the value on success.
struct OracleResult {
    Type status;
    uint64_t value;
};

// Plain C cast chain into the target type, read back through uint64_t (the interpreter stores the
// result in `u64`). Only ever evaluated on the success path, where the cast is exact.
template <typename To> uint64_t OracleValue(int64_t v) { return UINT64(static_cast<To>(v)); }

template <typename To> uint64_t OracleValue(uint64_t v) { return UINT64(static_cast<To>(v)); }

// `src` narrowed to the source C++ type (as PrimAs does), then the hand-written domain check of the
// target: `src in [lo, hi] ? { (uint64_t)target_t(src), Successful } : { 0, CastOverflowXX }`.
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
        } else if (UINT64(sv) > domain.hi) {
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

// One dispatch case per int->int pair of CheckedCasts, in table order: `raw` (the symbolic selector)
// equals the pair's opcode, so the emitted checked.cast is concrete inside the case while `x` stays
// symbolic. SRC narrows the word to the source C++ type (32-bit sources drop the high word, like
// PrimAs does); TARGET_T drives the hand-written domain check. The case guard is derived from the
// table itself (Make(...).Raw()), so a table reordering cannot desynchronize the dispatch.
#define CHECKED_PAIR_CASE(FROM, TO, SRC, TARGET_T)                                                                  \
    if (raw == CheckedCastOp::Make(CastType::FROM, CastType::TO).Raw()) {                                           \
        Emitter e;                                                                                                  \
        e.Cast(CheckedCastOp::Make(CastType::FROM, CastType::TO), IReg::IR1, IReg::IR1);                            \
        e.Ret();                                                                                                    \
        const auto code = e.Build(heap);                                                                            \
        const auto oracle = Oracle<TARGET_T>(SRC);                                                                  \
        /* the original rows pin the value on the success path, the exception tag otherwise */                      \
        if (oracle.status == Type::Successful) {                                                                    \
            EXPECT_EQ(Interpret(code, U64(x), U64(0)).u64, oracle.value);                                           \
        } else {                                                                                                    \
            EXPECT_EQ(InterpretThrows(code, U64(x), U64(0)), oracle.status);                                        \
        }                                                                                                           \
        return;                                                                                                     \
    }

// CheckedCasts lists the 32 int->int pairs first; the FP-source pairs (whose rows stay in
// test/emit_test_advanced.cpp) follow, which pins the selector range.
GENERIC_TEST(CheckedCastIntToInt, raw, x)
{
    klee_test::Assume(raw < CheckedCastOp::Make(CastType::F16, CastType::I8).Raw());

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

// The original rows pinned the checked.cast disassembly per pair; the text is not constant over a
// symbolic pair, so one concrete case pins it (scc.cpp / checked_imm.cpp technique).
GENERIC_TEST(CheckedCastDisasm, raw)
{
    Emitter e;
    e.Cast(CheckedCastOp::Make(CastType::I8, CastType::U8), IReg::IR1, IReg::IR1);
    e.Ret();

    auto code = e.Build(heap);
    CHECK_DISASM(code, "0x000: checked.cast I8->U8 IR1 IR1", "0x003: ret");

    // the original's first row: I8->U8 of 100 passes unchanged
    EXPECT_EQ(Interpret(code, U64(100), U64(0)).u64, 100u);
}

} // namespace

} // namespace Emitter
} // namespace Cbc
