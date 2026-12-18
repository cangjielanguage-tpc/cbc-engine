// The int->int rows of the CheckedInteger suite are symbolically verified in
// test/symbolic/interpreter/casts_checked.cpp (the gtest table they replaced was removed); the FP
// rows below, PairEncodingRoundTrip and OpPairs have no symbolic counterpart and stay here. The
// int->int UncheckedInteger rows went to test/symbolic/interpreter/casts_unchecked.cpp earlier; the
// symbolic file defines the CastsCheckedSuite fixture class its SUITE_NAME derives from
// (CastsTest is a plain TEST suite, not a class).

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <string>

#include "interpreter/casts.h"

namespace {

using Interpretation::CastOp;
using Interpretation::CastPrim;
using Interpretation::CheckedCastOp;
using Interpretation::CheckedCastPrim;
using Interpretation::Type;
using CastType = Cbc::Format::CastType;
using Prim     = Interpretation::Value::Primitive;
using Cbc::Format::CheckedCasts;
using Cbc::Format::UncheckedCasts;

Prim I32(int32_t v)
{
    Prim p {};
    p.u32 = static_cast<uint32_t>(v);
    return p;
}

Prim U32(uint32_t v)
{
    Prim p {};
    p.u32 = v;
    return p;
}

Prim I64(int64_t v)
{
    Prim p {};
    p.u64 = static_cast<uint64_t>(v);
    return p;
}

Prim U64(uint64_t v)
{
    Prim p {};
    p.u64 = v;
    return p;
}

Prim F32(float v)
{
    Prim p {};
    p.f32 = v;
    return p;
}

Prim F64(double v)
{
    Prim p {};
    p.f64 = v;
    return p;
}

template <typename T> std::string OpName(T op)
{
    return std::string(op.FromTypeStr()) + "->" + std::string(op.ToTypeStr());
}

void ExpectUncheckedInt(CastOp op, Prim in, uint64_t expected)
{
    SCOPED_TRACE(OpName(op));
    EXPECT_EQ(CastPrim(op, in).u64, expected);
}

void ExpectCheckedInt(CheckedCastOp op, Prim in, uint64_t expected, Type expectedException = Type::Successful)
{
    SCOPED_TRACE(OpName(op));
    auto res = CheckedCastPrim(op, in);
    EXPECT_EQ(res.exception, expectedException);
    if (expectedException == Type::Successful) {
        EXPECT_EQ(res.value.u64, expected);
    }
}

struct UncheckedIntCase {
    CastOp op;
    Prim input;
    uint64_t expected;
};

struct CheckedIntCase {
    CheckedCastOp op;
    Prim input;
    uint64_t expected;
    Type exception;
};

} // namespace

TEST(CastsTest, UncheckedIntToFloat)
{
    struct F32Case {
        CastOp op;
        Prim input;
        float expected;
    };

    const F32Case f32Cases[] = {
        { CastOp::Make(CastType::I32, CastType::F32), I32(-42), -42.0f },
        { CastOp::Make(CastType::U32, CastType::F32), U32(42), 42.0f },
        { CastOp::Make(CastType::I64, CastType::F32), I64(-42), -42.0f },
        { CastOp::Make(CastType::U64, CastType::F32), U64(42), 42.0f },
    };
    for (const auto& c : f32Cases) {
        SCOPED_TRACE(OpName(c.op));
        EXPECT_FLOAT_EQ(CastPrim(c.op, c.input).f32, c.expected);
    }

    struct F64Case {
        CastOp op;
        Prim input;
        double expected;
    };

    const F64Case f64Cases[] = {
        { CastOp::Make(CastType::I32, CastType::F64), I32(-42), -42.0 },
        { CastOp::Make(CastType::U32, CastType::F64), U32(42), 42.0 },
        { CastOp::Make(CastType::I64, CastType::F64), I64(-42), -42.0 },
        { CastOp::Make(CastType::U64, CastType::F64), U64(42), 42.0 },
    };
    for (const auto& c : f64Cases) {
        SCOPED_TRACE(OpName(c.op));
        EXPECT_DOUBLE_EQ(CastPrim(c.op, c.input).f64, c.expected);
    }
}

TEST(CastsTest, UncheckedFloatToInt)
{
    const float nan32  = std::numeric_limits<float>::quiet_NaN();
    const double nan64 = std::numeric_limits<double>::quiet_NaN();

    const UncheckedIntCase cases[] = {
        { CastOp::Make(CastType::F32, CastType::I8), F32(42.9f), 42 },
        { CastOp::Make(CastType::F32, CastType::I8), F32(nan32), 0 },
        { CastOp::Make(CastType::F32, CastType::I8), F32(300.0f), 127 },
        { CastOp::Make(CastType::F32, CastType::I8), F32(-300.0f), 0xffffffffffffff80ULL },
        { CastOp::Make(CastType::F32, CastType::U8), F32(42.9f), 42 },
        { CastOp::Make(CastType::F32, CastType::U8), F32(-42.9f), 0 },
        { CastOp::Make(CastType::F32, CastType::U8), F32(300.0f), 255 },
        { CastOp::Make(CastType::F32, CastType::I16), F32(42.9f), 42 },
        { CastOp::Make(CastType::F32, CastType::I16), F32(40000.0f), 32767 },
        { CastOp::Make(CastType::F32, CastType::I16), F32(-40000.0f), 0xffffffffffff8000ULL },
        { CastOp::Make(CastType::F32, CastType::U16), F32(42.9f), 42 },
        { CastOp::Make(CastType::F32, CastType::U16), F32(-1.0f), 0 },
        { CastOp::Make(CastType::F32, CastType::U16), F32(70000.0f), 65535 },
        { CastOp::Make(CastType::F32, CastType::I32), F32(42.9f), 42 },
        { CastOp::Make(CastType::F32, CastType::I32), F32(3e9f), 2147483647 },
        { CastOp::Make(CastType::F32, CastType::U32), F32(42.9f), 42 },
        { CastOp::Make(CastType::F32, CastType::U32), F32(-1.0f), 0 },
        { CastOp::Make(CastType::F32, CastType::U32), F32(5e9f), 4294967295 },
        { CastOp::Make(CastType::F32, CastType::I64), F32(42.9f), 42 },
        { CastOp::Make(CastType::F32, CastType::I64), F32(-42.9f), 0xffffffffffffffd6ULL },
        { CastOp::Make(CastType::F32, CastType::U64), F32(42.9f), 42 },
        { CastOp::Make(CastType::F32, CastType::U64), F32(-1.0f), 0 },

        { CastOp::Make(CastType::F64, CastType::I8), F64(42.9), 42 },
        { CastOp::Make(CastType::F64, CastType::I8), F64(nan64), 0 },
        { CastOp::Make(CastType::F64, CastType::I8), F64(300.0), 127 },
        { CastOp::Make(CastType::F64, CastType::I8), F64(-300.0), 0xffffffffffffff80ULL },
        { CastOp::Make(CastType::F64, CastType::U8), F64(42.9), 42 },
        { CastOp::Make(CastType::F64, CastType::U8), F64(-1.0), 0 },
        { CastOp::Make(CastType::F64, CastType::U8), F64(300.0), 255 },
        { CastOp::Make(CastType::F64, CastType::I16), F64(42.9), 42 },
        { CastOp::Make(CastType::F64, CastType::I16), F64(40000.0), 32767 },
        { CastOp::Make(CastType::F64, CastType::I16), F64(-40000.0), 0xffffffffffff8000ULL },
        { CastOp::Make(CastType::F64, CastType::U16), F64(42.9), 42 },
        { CastOp::Make(CastType::F64, CastType::U16), F64(-1.0), 0 },
        { CastOp::Make(CastType::F64, CastType::U16), F64(70000.0), 65535 },
        { CastOp::Make(CastType::F64, CastType::I32), F64(42.9), 42 },
        { CastOp::Make(CastType::F64, CastType::I32), F64(3e9), 2147483647 },
        { CastOp::Make(CastType::F64, CastType::I32), F64(-3e9), 0xffffffff80000000ULL },
        { CastOp::Make(CastType::F64, CastType::U32), F64(42.9), 42 },
        { CastOp::Make(CastType::F64, CastType::U32), F64(-1.0), 0 },
        { CastOp::Make(CastType::F64, CastType::U32), F64(5e9), 4294967295 },
        { CastOp::Make(CastType::F64, CastType::I64), F64(42.9), 42 },
        { CastOp::Make(CastType::F64, CastType::I64), F64(-42.9), 0xffffffffffffffd6ULL },
        { CastOp::Make(CastType::F64, CastType::U64), F64(42.9), 42 },
        { CastOp::Make(CastType::F64, CastType::U64), F64(-1.0), 0 },
    };

    for (const auto& c : cases) {
        ExpectUncheckedInt(c.op, c.input, c.expected);
    }
}

TEST(CastsTest, UncheckedFloatToFloat)
{
    EXPECT_DOUBLE_EQ(CastPrim(CastOp::Make(CastType::F32, CastType::F64), F32(1.5f)).f64, 1.5);
    EXPECT_FLOAT_EQ(CastPrim(CastOp::Make(CastType::F64, CastType::F32), F64(1.5)).f32, 1.5f);
}

TEST(CastsTest, UncheckedIntToF16)
{
    struct Case {
        CastOp op;
        Prim input;
        uint16_t expected;
    };

    const Case cases[] = {
        { CastOp::Make(CastType::I32, CastType::F16), I32(-5), 0xc500 },
        { CastOp::Make(CastType::U32, CastType::F16), U32(1), 0x3c00 },
        { CastOp::Make(CastType::I64, CastType::F16), I64(2048), 0x6800 },
        { CastOp::Make(CastType::U64, CastType::F16), U64(65504), 0x7bff },
    };

    for (const auto& c : cases) {
        SCOPED_TRACE(OpName(c.op));
        EXPECT_EQ(Interpretation::Value::F16Bits(CastPrim(c.op, c.input)), c.expected);
    }
}

TEST(CastsTest, CheckedFloatToInt)
{
    const float nan32  = std::numeric_limits<float>::quiet_NaN();
    const float inf32  = std::numeric_limits<float>::infinity();
    const double nan64 = std::numeric_limits<double>::quiet_NaN();
    const double inf64 = std::numeric_limits<double>::infinity();

    const CheckedIntCase cases[] = {
        { CheckedCastOp::Make(CastType::F32, CastType::I8), F32(42.9f), 42, Type::Successful },
        { CheckedCastOp::Make(CastType::F32, CastType::I8), F32(127.9f), 127, Type::Successful },
        { CheckedCastOp::Make(CastType::F32, CastType::I8), F32(128.0f), 0, Type::CastOverflowI8Max },
        { CheckedCastOp::Make(CastType::F32, CastType::I8), F32(-128.9f), 0xffffffffffffff80ULL, Type::Successful },
        { CheckedCastOp::Make(CastType::F32, CastType::I8), F32(-129.0f), 0, Type::CastOverflowI8Min },
        { CheckedCastOp::Make(CastType::F32, CastType::I8), F32(nan32), 0, Type::CastOverflowInfOrNaN },
        { CheckedCastOp::Make(CastType::F32, CastType::I8), F32(inf32), 0, Type::CastOverflowInfOrNaN },
        { CheckedCastOp::Make(CastType::F32, CastType::U8), F32(42.9f), 42, Type::Successful },
        { CheckedCastOp::Make(CastType::F32, CastType::U8), F32(255.9f), 255, Type::Successful },
        { CheckedCastOp::Make(CastType::F32, CastType::U8), F32(256.0f), 0, Type::CastOverflowU8Max },
        { CheckedCastOp::Make(CastType::F32, CastType::U8), F32(-0.9f), 0, Type::Successful },
        { CheckedCastOp::Make(CastType::F32, CastType::U8), F32(-1.0f), 0, Type::CastOverflowU8Min },
        { CheckedCastOp::Make(CastType::F32, CastType::U8), F32(nan32), 0, Type::CastOverflowInfOrNaN },
        { CheckedCastOp::Make(CastType::F32, CastType::I16), F32(42.9f), 42, Type::Successful },
        { CheckedCastOp::Make(CastType::F32, CastType::I16), F32(32768.0f), 0, Type::CastOverflowI16Max },
        { CheckedCastOp::Make(CastType::F32, CastType::I16), F32(-32769.0f), 0, Type::CastOverflowI16Min },
        { CheckedCastOp::Make(CastType::F32, CastType::U16), F32(42.9f), 42, Type::Successful },
        { CheckedCastOp::Make(CastType::F32, CastType::U16), F32(65536.0f), 0, Type::CastOverflowU16Max },
        { CheckedCastOp::Make(CastType::F32, CastType::U16), F32(-1.0f), 0, Type::CastOverflowU16Min },
        { CheckedCastOp::Make(CastType::F32, CastType::I32), F32(42.9f), 42, Type::Successful },
        { CheckedCastOp::Make(CastType::F32, CastType::I32), F32(2147483648.0f), 0, Type::CastOverflowI32Max },
        { CheckedCastOp::Make(CastType::F32, CastType::I32), F32(-3e9f), 0, Type::CastOverflowI32Min },
        { CheckedCastOp::Make(CastType::F32, CastType::U32), F32(42.9f), 42, Type::Successful },
        { CheckedCastOp::Make(CastType::F32, CastType::U32), F32(4294967296.0f), 0, Type::CastOverflowU32Max },
        { CheckedCastOp::Make(CastType::F32, CastType::U32), F32(-1.0f), 0, Type::CastOverflowU32Min },
        { CheckedCastOp::Make(CastType::F32, CastType::I64), F32(42.9f), 42, Type::Successful },
        { CheckedCastOp::Make(CastType::F32, CastType::I64), F32(1e30f), 0, Type::CastOverflowI64Max },
        { CheckedCastOp::Make(CastType::F32, CastType::I64), F32(nan32), 0, Type::CastOverflowInfOrNaN },
        { CheckedCastOp::Make(CastType::F32, CastType::U64), F32(42.9f), 42, Type::Successful },
        { CheckedCastOp::Make(CastType::F32, CastType::U64), F32(1e30f), 0, Type::CastOverflowU64Max },
        { CheckedCastOp::Make(CastType::F32, CastType::U64), F32(-1.0f), 0, Type::CastOverflowU64Min },

        { CheckedCastOp::Make(CastType::F64, CastType::I8), F64(42.9), 42, Type::Successful },
        { CheckedCastOp::Make(CastType::F64, CastType::I8), F64(128.0), 0, Type::CastOverflowI8Max },
        { CheckedCastOp::Make(CastType::F64, CastType::I8), F64(-129.0), 0, Type::CastOverflowI8Min },
        { CheckedCastOp::Make(CastType::F64, CastType::I8), F64(nan64), 0, Type::CastOverflowInfOrNaN },
        { CheckedCastOp::Make(CastType::F64, CastType::U8), F64(42.9), 42, Type::Successful },
        { CheckedCastOp::Make(CastType::F64, CastType::U8), F64(256.0), 0, Type::CastOverflowU8Max },
        { CheckedCastOp::Make(CastType::F64, CastType::U8), F64(-1.0), 0, Type::CastOverflowU8Min },
        { CheckedCastOp::Make(CastType::F64, CastType::I16), F64(42.9), 42, Type::Successful },
        { CheckedCastOp::Make(CastType::F64, CastType::I16), F64(32768.0), 0, Type::CastOverflowI16Max },
        { CheckedCastOp::Make(CastType::F64, CastType::I16), F64(-32769.0), 0, Type::CastOverflowI16Min },
        { CheckedCastOp::Make(CastType::F64, CastType::U16), F64(42.9), 42, Type::Successful },
        { CheckedCastOp::Make(CastType::F64, CastType::U16), F64(65536.0), 0, Type::CastOverflowU16Max },
        { CheckedCastOp::Make(CastType::F64, CastType::U16), F64(-1.0), 0, Type::CastOverflowU16Min },
        { CheckedCastOp::Make(CastType::F64, CastType::I32), F64(42.9), 42, Type::Successful },
        { CheckedCastOp::Make(CastType::F64, CastType::I32), F64(2147483648.0), 0, Type::CastOverflowI32Max },
        { CheckedCastOp::Make(CastType::F64, CastType::I32), F64(-2147483649.0), 0, Type::CastOverflowI32Min },
        { CheckedCastOp::Make(CastType::F64, CastType::U32), F64(42.9), 42, Type::Successful },
        { CheckedCastOp::Make(CastType::F64, CastType::U32), F64(4294967296.0), 0, Type::CastOverflowU32Max },
        { CheckedCastOp::Make(CastType::F64, CastType::U32), F64(-1.0), 0, Type::CastOverflowU32Min },
        { CheckedCastOp::Make(CastType::F64, CastType::I64), F64(42.9), 42, Type::Successful },
        { CheckedCastOp::Make(CastType::F64, CastType::I64), F64(9223372036854775808.0), 0, Type::CastOverflowI64Max },
        { CheckedCastOp::Make(CastType::F64, CastType::I64), F64(-1e30), 0, Type::CastOverflowI64Min },
        { CheckedCastOp::Make(CastType::F64, CastType::U64), F64(42.9), 42, Type::Successful },
        { CheckedCastOp::Make(CastType::F64, CastType::U64), F64(18446744073709551616.0), 0, Type::CastOverflowU64Max },
        { CheckedCastOp::Make(CastType::F64, CastType::U64), F64(-1.0), 0, Type::CastOverflowU64Min },
        { CheckedCastOp::Make(CastType::F64, CastType::U64), F64(inf64), 0, Type::CastOverflowInfOrNaN },
    };

    for (const auto& c : cases) {
        ExpectCheckedInt(c.op, c.input, c.expected, c.exception);
    }
}

TEST(CastsTest, PairEncodingRoundTrip)
{
    for (size_t i = 0; i < CastOp::COUNT; ++i) {
        auto pair = UncheckedCasts::pairs[i];
        auto op   = CastOp::FromPair(pair.from, pair.to);
        ASSERT_TRUE(op.has_value());
        EXPECT_EQ(op->Raw(), i) << OpName(*op);
        EXPECT_EQ(op->FromType(), pair.from);
        EXPECT_EQ(op->ToType(), pair.to);
    }
    for (size_t i = 0; i < CheckedCastOp::COUNT; ++i) {
        auto pair = CheckedCasts::pairs[i];
        auto op   = CheckedCastOp::FromPair(pair.from, pair.to);
        ASSERT_TRUE(op.has_value());
        EXPECT_EQ(op->Raw(), i) << OpName(*op);
        EXPECT_EQ(op->FromType(), pair.from);
        EXPECT_EQ(op->ToType(), pair.to);
    }
}

TEST(CastsTest, OpPairs)
{
    EXPECT_FALSE(CastOp::FromPair(CastType::I32, CastType::U32).has_value());
    EXPECT_TRUE(CastOp::FromPair(CastType::I32, CastType::I64).has_value());
    EXPECT_TRUE(CastOp::FromPair(CastType::F64, CastType::F32).has_value());
    EXPECT_TRUE(CheckedCastOp::FromPair(CastType::I32, CastType::U8).has_value());
    EXPECT_FALSE(CheckedCastOp::FromPair(CastType::I32, CastType::I64).has_value());
    EXPECT_FALSE(CheckedCastOp::FromPair(CastType::F64, CastType::F32).has_value());

    EXPECT_FALSE(CastOp::FromPair(CastType::COUNT, CastType::I8).has_value());
}
