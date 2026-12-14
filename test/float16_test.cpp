#include "cbc/c_abi.h"
#include "cbc/isa_disasm_extended.h"
#include "cbc/platforms.h"
#include "emit_test_common.h"
#include "interpreter/casts.h"
#include <array>
#include <cmath>
#include <limits>

using namespace Cbc;
using namespace Cbc::Format;
using namespace Interpretation;

namespace {

uint16_t bits(Utils::Float16 value) { return Utils::Float16Bits(value); }

} // namespace

class Float16EmitTest : public EmitTest {};

TEST(Float16, BitConversions)
{
    for (uint32_t bits = 0; bits <= 0xffff; ++bits) {
        ASSERT_EQ(Utils::Float16Bits(Utils::Float16FromBits(bits)), bits);
        ASSERT_EQ(Value::F16Bits(Value::MakeF16Bits(bits)), bits);
    }
}

TEST_F(Float16EmitTest, Float16RegisterAndMemoryTransport)
{
    Cbc::Emitter::Emitter e;
    e.Mov(FReg::FR0, IReg::IR2);
    e.Mov(FReg::FR1, FReg::FR0);
    e.FMovI16(FReg::FR0, Utils::Float16 { 42 }); // overwrite the input so the reload must supply the result
    e.StoreRec(StoreAccessKind::ST_F16, FReg::FR1, IReg::IR1, 1);
    e.LoadRec(LoadAccessKind::LD_F16, FReg::FR0, IReg::IR1, 1);
    e.Mov(IReg::IR1, FReg::FR0);
    e.BFXZ(IReg::IR1, IReg::IR1, 0, 16);
    e.Ret();
    auto code = e.Build(heap);
    const uint16_t samples[] {
        bits(0.0),
        bits(-0.0),
        bits(0x1p-24),
        bits(-1.5),
        bits(65504.0),
        bits(std::numeric_limits<float>::infinity()),
        bits(-std::numeric_limits<float>::infinity()),
        0x7e55, // quiet NaN
        0xfd55, // negative signaling NaN
    };
    for (uint16_t bits : samples) {
        // the half at offset 1 overwrites bytes 1-2; 0x55/0xaa detect a missing store
        // outer bytes 0xa5/0x5a are checked below to catch writes beyond the two-byte value
        std::array<uint8_t, 4> memory { 0xa5, 0x55, 0xaa, 0x5a };
        auto result =
            Interpret(code, U64(reinterpret_cast<uintptr_t>(memory.data())), U64(0xdeadbeef00000000ULL | bits));
        ASSERT_EQ(result.u64, bits);
        ASSERT_EQ(memory[0], 0xa5);
        ASSERT_EQ(memory[3], 0x5a);
    }
}

TEST_F(Float16EmitTest, Float16ImmediateAndRounding)
{
    Cbc::Emitter::Emitter e;
    e.FMovI16(FReg::FR0, Utils::Float16 { 2048 });
    e.FMovI16(FReg::FR1, Utils::Float16 { 1 });
    // the sum 2049 rounds to 2048 by ties-to-even, so the subtraction returns zero
    e.Binary(FloatOperations::FADD, Width::W16, FReg::FR0, FReg::FR0, FReg::FR1);
    e.FMovI16(FReg::FR1, Utils::Float16 { 2048 });
    e.Binary(FloatOperations::FSUB, Width::W16, FReg::FR0, FReg::FR0, FReg::FR1);
    e.Ret();
    auto code = e.Build(heap);
    EXPECT_EQ(Value::F16Bits(InterpretFPRes(code, U64(0), U64(0))), 0);
    EXPECT_NE(Cbc::Emitter::LogCode(code).find("fadd.16 FR0 FR0 FR1"), std::string::npos);
    EXPECT_NE(Cbc::Emitter::LogCode(code).find("fmovi.16 FR0 bits=0x6800"), std::string::npos);
}

TEST_F(Float16EmitTest, UnaryMath)
{
    const struct {
        FloatMathOp op;
        uint16_t input;
        uint16_t expected;
    } cases[] {
        { FloatMathOp::SIN, 0x0000, 0x0000 },   // sin(+0) = +0
        { FloatMathOp::SIN, 0x8000, 0x8000 },   // sin(-0) = -0
        { FloatMathOp::SIN, 0x3c00, 0x3abb },   // sin(1) rounds to binary16
        { FloatMathOp::SIN, 0xbc00, 0xbabb },   // sin(-1) rounds to binary16
        { FloatMathOp::SIN, 0x0001, 0x0001 },   // sin(2^-24) rounds to the same subnormal
        { FloatMathOp::SIN, 0x7c00, 0x7e00 },   // sin(+inf) is NaN
        { FloatMathOp::SIN, 0xfc00, 0x7e00 },   // sin(-inf) is NaN
        { FloatMathOp::COS, 0x0000, 0x3c00 },   // cos(0) = 1
        { FloatMathOp::COS, 0x3c00, 0x3853 },   // cos(1) rounds to binary16
        { FloatMathOp::COS, 0xbc00, 0x3853 },   // cos(-1) = cos(1)
        { FloatMathOp::COS, 0x7c00, 0x7e00 },   // cos(+inf) is NaN
        { FloatMathOp::COS, 0xfc00, 0x7e00 },   // cos(-inf) is NaN
        { FloatMathOp::FLOOR, 0x3f00, 0x3c00 }, // floor(1.75) = 1
        { FloatMathOp::FLOOR, 0xbf00, 0xc000 }, // floor(-1.75) = -2
        { FloatMathOp::FLOOR, 0x0001, 0x0000 }, // floor(2^-24) = +0
        { FloatMathOp::FLOOR, 0x8000, 0x8000 }, // floor(-0) = -0
        { FloatMathOp::FLOOR, 0x7c00, 0x7c00 }, // floor(+inf) = +inf
        { FloatMathOp::FLOOR, 0xfc00, 0xfc00 }, // floor(-inf) = -inf
        { FloatMathOp::CEIL, 0x3f00, 0x4000 },  // ceil(1.75) = 2
        { FloatMathOp::CEIL, 0xbf00, 0xbc00 },  // ceil(-1.75) = -1
        { FloatMathOp::CEIL, 0xba00, 0x8000 },  // ceil(-0.75) = -0
        { FloatMathOp::CEIL, 0x8000, 0x8000 },  // ceil(-0) = -0
        { FloatMathOp::CEIL, 0x7c00, 0x7c00 },  // ceil(+inf) = +inf
        { FloatMathOp::CEIL, 0xfc00, 0xfc00 },  // ceil(-inf) = -inf
        { FloatMathOp::LOG, 0x3c00, 0x0000 },   // log(1) = +0
        { FloatMathOp::LOG, 0x4000, 0x398c },   // log(2) rounds to binary16
        { FloatMathOp::LOG, 0x0001, 0xcc29 },   // log(2^-24) rounds to binary16
        { FloatMathOp::LOG, 0x0000, 0xfc00 },   // log(+0) = -inf
        { FloatMathOp::LOG, 0x8000, 0xfc00 },   // log(-0) = -inf
        { FloatMathOp::LOG, 0xbc00, 0x7e00 },   // log(-1) is NaN
        { FloatMathOp::LOG, 0x7c00, 0x7c00 },   // log(+inf) = +inf
        { FloatMathOp::LOG10, 0x5640, 0x4000 }, // log10(100) = 2
        { FloatMathOp::LOG10, 0x4000, 0x34d1 }, // log10(2) rounds to binary16
        { FloatMathOp::LOG10, 0x0000, 0xfc00 }, // log10(+0) = -inf
        { FloatMathOp::LOG10, 0xbc00, 0x7e00 }, // log10(-1) is NaN
        { FloatMathOp::LOG2, 0x4800, 0x4200 },  // log2(8) = 3
        { FloatMathOp::LOG2, 0x4200, 0x3e57 },  // log2(3) rounds to binary16
        { FloatMathOp::LOG2, 0x0001, 0xce00 },  // log2(2^-24) = -24
        { FloatMathOp::LOG2, 0x0000, 0xfc00 },  // log2(+0) = -inf
        { FloatMathOp::LOG2, 0xbc00, 0x7e00 },  // log2(-1) is NaN
        { FloatMathOp::EXP, 0x3c00, 0x4170 },   // exp(1) rounds to binary16
        { FloatMathOp::EXP, 0xc900, 0x02fa },   // exp(-10) is subnormal
        { FloatMathOp::EXP, 0x0000, 0x3c00 },   // exp(0) = 1
        { FloatMathOp::EXP, 0x4a00, 0x7c00 },   // exp(12) overflows binary16
        { FloatMathOp::EXP, 0xcd00, 0x0000 },   // exp(-20) underflows binary16
        { FloatMathOp::EXP, 0x7c00, 0x7c00 },   // exp(+inf) = +inf
        { FloatMathOp::EXP, 0xfc00, 0x0000 },   // exp(-inf) = +0
        { FloatMathOp::EXP2, 0x4200, 0x4800 },  // exp2(3) = 8
        { FloatMathOp::EXP2, 0xce00, 0x0001 },  // exp2(-24) = 2^-24
        { FloatMathOp::EXP2, 0xce40, 0x0000 },  // exp2(-25) rounds to even zero
        { FloatMathOp::EXP2, 0x4c00, 0x7c00 },  // exp2(16) overflows binary16
        { FloatMathOp::EXP2, 0x7c00, 0x7c00 },  // exp2(+inf) = +inf
        { FloatMathOp::EXP2, 0xfc00, 0x0000 },  // exp2(-inf) = +0
        { FloatMathOp::TRUNC, 0x3f00, 0x3c00 }, // trunc(1.75) = 1
        { FloatMathOp::TRUNC, 0xbf00, 0xbc00 }, // trunc(-1.75) = -1
        { FloatMathOp::TRUNC, 0xba00, 0x8000 }, // trunc(-0.75) = -0
        { FloatMathOp::TRUNC, 0x8000, 0x8000 }, // trunc(-0) = -0
        { FloatMathOp::TRUNC, 0x7c00, 0x7c00 }, // trunc(+inf) = +inf
        { FloatMathOp::TRUNC, 0xfc00, 0xfc00 }, // trunc(-inf) = -inf
    };

    for (const auto& c : cases) {
        SCOPED_TRACE(::testing::Message() << c.op.ToStr() << " input bits=" << c.input);
        heap.Reset();
        Cbc::Emitter::Emitter e;
        e.FMovI16(FReg::FR1, Utils::Float16FromBits(c.input));
        e.FMathUnary(c.op, Width::W16, FReg::FR0, FReg::FR1);
        e.Ret();
        auto result = InterpretFPRes(e.Build(heap), U64(0), U64(0));
        if ((c.expected & 0x7fff) > 0x7c00) { // signless encodings above infinity are NaNs with unspecified payloads
            EXPECT_TRUE(std::isnan(static_cast<double>(result.f16)));
        } else {
            EXPECT_EQ(Value::F16Bits(result), c.expected);
        }
    }
}

TEST(Float16, NumericRoundTrips)
{
    for (uint32_t bits = 0; bits <= 0xffff; ++bits) {
        auto half = Value::MakeF16Bits(bits);
        for (auto wide : { CastType::F32, CastType::F64 }) {
            auto result =
                CastPrim(CastOp::Make(wide, CastType::F16), CastPrim(CastOp::Make(CastType::F16, wide), half));
            // signless encodings above infinity are NaNs, whose payload may change in a cast
            if ((bits & 0x7fff) > 0x7c00) {
                ASSERT_GT(Value::F16Bits(result) & 0x7fff, 0x7c00);
            } else {
                ASSERT_EQ(Value::F16Bits(result), bits);
            }
        }
    }
}

TEST(Float16, DirectDoubleCast)
{
    const auto op = CastOp::Make(CastType::F64, CastType::F16);
    for (const auto& [input, expected] : { std::pair<double, uint16_t> { 1.0004882812500002, 0x3c01 },
                                           { 1.0014648437499998, 0x3c01 },
                                           { 65504, 0x7bff },
                                           { 65520, 0x7c00 },
                                           { 0x1p-24, 1 },
                                           { 0x1p-25, 0 },
                                           { -0.0, 0x8000 },
                                           { 1.00048828125, 0x3c00 },
                                           { 1.00146484375, 0x3c02 },
                                           { 65519.99999999999, 0x7bff },
                                           { 2.980232238769532e-8, 0x0001 } }) {
        EXPECT_EQ(Value::F16Bits(CastPrim(op, F64(input))), expected);
        EXPECT_EQ(Value::F16Bits(CastPrim(op, F64(-input))), expected ^ 0x8000);
    }
}

TEST(Float16, IntegerBoundsAndCheckedCasts)
{
    for (auto to : { CastType::I8,
                     CastType::U8,
                     CastType::I16,
                     CastType::U16,
                     CastType::I32,
                     CastType::U32,
                     CastType::I64,
                     CastType::U64 }) {
        EXPECT_EQ(CastPrim(CastOp::Make(CastType::F16, to), Value::MakeF16Bits(0x7e55 /* quiet NaN */)).u64, 0);
        EXPECT_EQ(CastPrim(CastOp::Make(CastType::F16, to), Value::MakeF16Bits(0x3f00 /* 1.75 */)).u64, 1);
        EXPECT_EQ(
            CheckedCastPrim(CheckedCastOp::Make(CastType::F16, to), Value::MakeF16Bits(0x7c00 /* +inf */)).exception,
            Type::CastOverflowInfOrNaN
        );
    }
    EXPECT_EQ(CastPrim(CastOp::Make(CastType::F16, CastType::I8), Value::MakeF16Bits(0x7c00 /* +inf */)).u64, 127);
    EXPECT_EQ(
        CastPrim(CastOp::Make(CastType::F16, CastType::U16), Value::MakeF16Bits(0x7bff /* 65504.0 */)).u64, 65504
    );
    EXPECT_EQ(CastPrim(CastOp::Make(CastType::F16, CastType::U64), Value::MakeF16Bits(0xbc00 /* -1.0 */)).u64, 0);
    EXPECT_EQ(
        CastPrim(CastOp::Make(CastType::F16, CastType::I64), Value::MakeF16Bits(0xfc00 /* -inf */)).u64,
        uint64_t(INT64_MIN)
    );
}

TEST(Float16, AggregatePieceKinds)
{
    CAbiField fields[] { { 0, 2, true }, { 2, 2, true }, { 4, 2, true } };
    auto singleHalf =
        ClassifyCAbiStruct(HostTraits::C_ABI, { fields, 1 }, 2, false, HostTraits::ONLY_ONSTACK_VARARGS, 8, 8);
    ASSERT_EQ(singleHalf.passBy, CAbiPassBy::REGS);
    ASSERT_EQ(singleHalf.pieces.Size(), 1);
    EXPECT_EQ(singleHalf.pieces[0].kind, CbcTypeKind::F16);

    auto aggregate =
        ClassifyCAbiStruct(HostTraits::C_ABI, { fields, 3 }, 6, false, HostTraits::ONLY_ONSTACK_VARARGS, 8, 8);
    ASSERT_EQ(aggregate.passBy, CAbiPassBy::REGS);
    if (HostTraits::C_ABI == CAbi::SYSV) {
        ASSERT_EQ(aggregate.pieces.Size(), 1);
        EXPECT_EQ(aggregate.pieces[0].kind, CbcTypeKind::F64);
    } else {
        ASSERT_EQ(aggregate.pieces.Size(), 3);
        for (int i = 0; i < 3; ++i) {
            EXPECT_EQ(aggregate.pieces[i].offset, 2 * i);
            EXPECT_EQ(aggregate.pieces[i].kind, CbcTypeKind::F16);
        }
    }
    EXPECT_EQ(
        ClassifyCAbiStruct(HostTraits::C_ABI, { fields, 3 }, 6, false, HostTraits::ONLY_ONSTACK_VARARGS, 8, 0).passBy,
        CAbiPassBy::STACK
    );

    CAbiField integers[] { { 0, 2, false }, { 2, 2, false }, { 4, 2, false } };
    auto integerAggregate =
        ClassifyCAbiStruct(HostTraits::C_ABI, { integers, 3 }, 6, false, HostTraits::ONLY_ONSTACK_VARARGS, 8, 8);
    ASSERT_EQ(integerAggregate.passBy, CAbiPassBy::REGS);
    ASSERT_EQ(integerAggregate.pieces.Size(), 1);
    EXPECT_EQ(integerAggregate.pieces[0].kind, CbcTypeKind::I64);
}

TEST(Float16, SerializedEncodingAndDisassembly)
{
    static_assert(Opcode::Float16 == 174 && Opcode::FMov16 == 175 && Opcode::FMov16i == 176);
    static_assert(Opcode::Bcc16 == 177 && Opcode::Scc16 == 178 && Opcode::FMathUnary16 == 179);
    static_assert(LoadAccessKind::LD_F16 == 9 && StoreAccessKind::ST_F16 == 8);
    uint8_t bytes[] { 176, 2, 0x55, 0xfd, 71, 0x92 };
    Stream::StringBuffer stream;
    RawDisasm(stream, bytes, bytes + sizeof(bytes));
    EXPECT_EQ(stream.ToString(), "0: fmovi.16 FR2 bits=64853\n4: fret.W16 FR2\n");
}

TEST_F(Float16EmitTest, CheckedHalfCastsThrow)
{
    for (auto to : { CastType::I8,
                     CastType::U8,
                     CastType::I16,
                     CastType::U16,
                     CastType::I32,
                     CastType::U32,
                     CastType::I64,
                     CastType::U64 }) {
        heap.Reset();
        Cbc::Emitter::Emitter e;
        e.FMovI16(FReg::FR0, Utils::Float16FromBits(0x7e55 /* quiet NaN */));
        e.Cast(CheckedCastOp::Make(CastType::F16, to), IReg::IR1, FReg::FR0);
        e.Ret();
        EXPECT_EQ(InterpretThrows(e.Build(heap), U64(0), U64(0)), Type::CastOverflowInfOrNaN);
    }
}

TEST_F(Float16EmitTest, Float16BranchLongFixup)
{
    Cbc::Emitter::Emitter e;
    auto end = e.NewLabel();
    e.FMovI16(FReg::FR0, Utils::Float16FromBits(0x7e55 /* quiet NaN */));
    e.Bcc(CC::FNE, Width::W16, FReg::FR0, FReg::FR0, end);
    for (int i = 0; i < 2200; ++i)
        e.Mov(IReg::IR1, IReg::IR2);
    e.Bind(end);
    e.MovImm(Width::W64, IReg::IR1, 42);
    e.Ret();
    auto code = e.Build(heap);
    EXPECT_EQ(Interpret(code, U64(0), U64(0)).u64, 42);
}
