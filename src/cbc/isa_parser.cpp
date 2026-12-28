#include <cstdint>

#include "engine/terms.h"
#include "isa.h"
#include "isa_opcodes.h"
#include "isa_parser.h"
#include "utils/assertion.h"
#include "utils/math.h"

namespace Cbc {

using namespace Format;

class Value {
public:
    Value(uint64_t value) : value(value) {}

    inline operator int64_t() { return static_cast<int64_t>(value); }

    inline operator int32_t()
    {
        ASSERT(MathUtils::IsNBitsSigned(value, 32));
        return static_cast<int32_t>(value);
    }

    inline operator int16_t()
    {
        ASSERT(MathUtils::IsNBitsSigned(value, 16));
        return static_cast<int16_t>(value);
    }

    inline operator int8_t()
    {
        ASSERT(MathUtils::IsNBitsSigned(value, 8));
        return static_cast<int8_t>(value);
    }

    inline operator uint64_t() { return value; }

    inline operator uint32_t()
    {
        ASSERT(MathUtils::IsNBits(value, 32));
        return static_cast<uint32_t>(value);
    }

    inline operator uint16_t()
    {
        ASSERT(MathUtils::IsNBits(value, 16));
        return static_cast<uint16_t>(value);
    }

    inline operator double()
    {
        double mem;
        static_assert(sizeof(mem) == 8);
        std::memcpy(&mem, &value, sizeof(mem));
        return mem;
    }

    inline operator float()
    {
        ASSERT(MathUtils::IsNBits(value, 32));
        float mem;
        static_assert(sizeof(mem) == 4);
        std::memcpy(&mem, &value, sizeof(mem));
        return mem;
    }

    inline operator uint8_t()
    {
        ASSERT(MathUtils::IsNBits(value, 8));
        return static_cast<uint8_t>(value);
    }

    inline operator bool()
    {
        ASSERT(MathUtils::IsNBits(value, 1));
        return static_cast<bool>(value);
    }

    inline operator Engine::TermKind()
    {
        ASSERT(value < Engine::FIRST_NON_PRIMITIVE);
        return static_cast<Engine::TermKind>(value);
    }

    inline operator IReg() { return IReg::From(*this); }

    inline operator FReg() { return FReg::From(*this); }

    inline operator CC() { return CC::From(*this); }

    inline operator LoadAccessKind() { return LoadAccessKind::From(*this); }

    inline operator StoreAccessKind() { return StoreAccessKind::From(*this); }

    inline operator Common() { return Common::From(*this); }

    inline operator Checked() { return Checked::From(*this); }

    inline operator Saturating() { return Saturating::From(*this); }

    inline operator RegSymGroup() { return RegSymGroup::From(*this); }

    inline operator RegGroup() { return RegGroup::From(*this); }

    inline operator Width()
    {
        ASSERT(MathUtils::IsNBits(value, 8));
        return Width::From(*this);
    }

private:
    uint64_t value;
};

template <typename... Ts> struct ByteReaderM;
template <typename... Ts> struct ByteReaderHalf;

template <typename... Ts> struct ByteReaderM {
public:
    Decoder::FatByteReader& reader;
    std::tuple<Ts...> data;

    ByteReaderM(Decoder::FatByteReader& rreader) : reader(rreader), data() {}

    ByteReaderM(Decoder::FatByteReader& rreader, std::tuple<Ts...>&& base) : reader(rreader), data(std::move(base)) {}

    ByteReaderM(const ByteReaderM<Ts...>&)                   = delete;
    ByteReaderM<Ts...>& operator=(const ByteReaderM<Ts...>&) = delete;

    auto ReadU4() && -> decltype(auto)
    {
        auto val      = reader.Read8();
        auto new_data = std::tuple_cat(data, std::make_tuple(Value(static_cast<uint8_t>((val >> 4) & 0xF))));
        return ByteReaderHalf<Ts..., Value>(reader, val & 0xF, std::move(new_data));
    }

    auto ReadU4Skip4() && -> decltype(auto)
    {
        auto val      = reader.Read8();
        auto new_data = std::tuple_cat(data, std::make_tuple(Value(static_cast<uint8_t>((val & 0xF)))));
        return ByteReaderM<Ts..., Value>(reader, std::move(new_data));
    }

    auto ReadU8() && -> decltype(auto)
    {
        auto val      = Value(reader.Read8());
        auto new_data = std::tuple_cat(data, std::make_tuple(val));
        return ByteReaderM<Ts..., Value>(reader, std::move(new_data));
    }

    auto ReadU16() && -> decltype(auto)
    {
        auto val      = Value(reader.Read16());
        auto new_data = std::tuple_cat(data, std::make_tuple(val));
        return ByteReaderM<Ts..., Value>(reader, std::move(new_data));
    }

    auto ReadU32() && -> decltype(auto)
    {
        auto val      = Value(reader.Read32());
        auto new_data = std::tuple_cat(data, std::make_tuple(val));
        return ByteReaderM<Ts..., Value>(reader, std::move(new_data));
    }

    auto ReadU64() && -> decltype(auto)
    {
        auto val      = Value(reader.Read64());
        auto new_data = std::tuple_cat(data, std::make_tuple(val));
        return ByteReaderM<Ts..., Value>(reader, std::move(new_data));
    }

    auto ReadS8() && -> decltype(auto)
    {
        auto val      = Value(MathUtils::SignExtend((uint64_t)reader.Read8(), 8));
        auto new_data = std::tuple_cat(data, std::make_tuple(val));
        return ByteReaderM<Ts..., Value>(reader, std::move(new_data));
    }

    auto ReadS16() && -> decltype(auto)
    {
        auto val      = Value(MathUtils::SignExtend((uint64_t)reader.Read16(), 16));
        auto new_data = std::tuple_cat(data, std::make_tuple(val));
        return ByteReaderM<Ts..., Value>(reader, std::move(new_data));
    }

    auto ReadS32() && -> decltype(auto)
    {
        auto val      = Value(MathUtils::SignExtend((uint64_t)reader.Read32(), 32));
        auto new_data = std::tuple_cat(data, std::make_tuple(val));
        return ByteReaderM<Ts..., Value>(reader, std::move(new_data));
    }

    auto ReadSLEB() && -> decltype(auto)
    {
        auto val      = Value(reader.ReadSLEB());
        auto new_data = std::tuple_cat(data, std::make_tuple(val));
        return ByteReaderM<Ts..., Value>(reader, std::move(new_data));
    }

    auto ReadULEB() && -> decltype(auto)
    {
        auto val      = Value(reader.ReadULEB());
        auto new_data = std::tuple_cat(data, std::make_tuple(val));
        return ByteReaderM<Ts..., Value>(reader, std::move(new_data));
    }

    auto Get() && -> decltype(auto) { return std::move(data); }
};

template <typename... Ts> struct ByteReaderHalf {
public:
    Decoder::FatByteReader& reader;
    uint8_t last;
    std::tuple<Ts...> data;

    ByteReaderHalf(Decoder::FatByteReader& rreader) : reader(rreader) {}

    ByteReaderHalf(Decoder::FatByteReader& rreader, uint8_t alast, std::tuple<Ts...>&& base)
        : reader(rreader),
          last(std::move(alast)),
          data(std::move(base))
    {}

    ByteReaderHalf(const ByteReaderHalf<Ts...>&)                   = delete;
    ByteReaderHalf<Ts...>& operator=(const ByteReaderHalf<Ts...>&) = delete;

    auto ReadU4() && -> decltype(auto)
    {
        auto new_data = std::tuple_cat(data, std::make_tuple(Value(last)));
        return ByteReaderM<Ts..., Value>(reader, std::move(new_data));
    }

    auto Get() && -> decltype(auto) { return std::move(data); }
};

struct IsaParserImpl {
    using ParseFunction = void (*)(IsaParser&);

#define PARSE_ONE_CASES(opc, func)                                                                                     \
    case Opcode::opc: func(parser); break;

    static void ParseOne(IsaParser& parser)
    {
        int w    = 0; // branch offsets are wide or not.
        auto opc = parser.reader.Read8();
        if (opc == Opcode::WidePrefix) {
            w   = 1;
            opc = parser.reader.Read8();
        }
        switch (opc) {
            ISA_OPCODES(PARSE_ONE_CASES)
        }
    }

    static int64_t MergeLowHi(uint8_t low4, int64_t hi)
    {
        return static_cast<int64_t>(static_cast<uint64_t>(hi) << 4) | low4;
    }

    static Width width64Or32(bool w64) { return w64 ? Width::W64 : Width::W32; }

    template <Width::Value width, CC::Value cc> static void BranchSpecializedDefault(IsaParser& parser)
    {
        auto [lhs, rhs, offset] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadS16().Get();
        parser.Bcc(width, cc, lhs, rhs, offset);
    }

    template <Width::Value width, CC::Value cc> static void BranchSpecializedWide(IsaParser& parser)
    {
        auto [lhs, rhs, offset] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadS32().Get();
        parser.Bcc(width, cc, lhs, rhs, offset);
    }

    template <Width::Value width> static void BranchGenericDefault(IsaParser& parser)
    {
        auto [cc, lhs, rhs, lowOffset, hiOffset] =
            ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().ReadS16().Get();
        ASSERT(width != Width::W16 || Format::CC(cc).IsFloatingPoint());
        parser.Bcc(width, cc, lhs, rhs, MergeLowHi(lowOffset, hiOffset));
    }

    template <Width::Value width> static void BranchGenericWide(IsaParser& parser)
    {
        auto [cc, lhs, rhs, lowOffset, hiOffset] =
            ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().ReadS32().Get();
        ASSERT(width != Width::W16 || Format::CC(cc).IsFloatingPoint());
        parser.Bcc(width, cc, lhs, rhs, MergeLowHi(lowOffset, hiOffset));
    }

    template <Width::Value width> static void BranchImmDefault(IsaParser& parser)
    {
        auto [cc, lhs, imm, offset] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadSLEB().ReadS16().Get();
        parser.BccImm(width, cc, lhs, imm, offset);
    }

    template <Width::Value width> static void BranchImmWide(IsaParser& parser)
    {
        auto [cc, lhs, imm, offset] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadSLEB().ReadS32().Get();
        parser.BccImm(width, cc, lhs, imm, offset);
    }

    static void Nop(IsaParser& parser) { parser.Nop(); }

    static void JumpDefault(IsaParser& parser)
    {
        auto [offset] = ByteReaderM(parser.reader).ReadS16().Get();
        parser.Jump(offset);
    }

    static void JumpWide(IsaParser& parser)
    {
        auto [offset] = ByteReaderM(parser.reader).ReadS32().Get();
        parser.Jump(offset);
    }

    template <Width::Value width> static void Mov(IsaParser& parser)
    {
        auto [dst, src] = ByteReaderM(parser.reader).ReadU4().ReadU4().Get();
        parser.Mov(width, dst, src);
    }

    template <Width::Value width> static void FMov(IsaParser& parser)
    {
        auto [dst, src] = ByteReaderM(parser.reader).ReadU4().ReadU4().Get();
        parser.FMov(width, dst, src);
    }

    static void MovRef(IsaParser& parser)
    {
        auto [dst, src] = ByteReaderM(parser.reader).ReadU4().ReadU4().Get();
        parser.MovRef(dst, src);
    }

    template <Width::Value width> static void MovImm(IsaParser& parser)
    {
        auto [dst, low4, hibits] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadSLEB().Get();
        parser.MovImm(width, dst, static_cast<uint64_t>(MergeLowHi(low4, hibits)));
    }

    static void MovBasePtr(IsaParser& parser)
    {
        auto [dst, local] = ByteReaderM(parser.reader).ReadU4().ReadU4().Get();
        parser.MovBasePtr(dst, local);
    }

    static void BFX(IsaParser& parser)
    {
        auto [dst, src, byte1, byte2] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU8().ReadU8().Get();

        uint8_t b1  = static_cast<uint8_t>(byte1);
        auto res64  = b1 & 0b10000000;
        auto arg64  = b1 & 0b01000000;
        auto offset = b1 & 0b00111111;

        uint8_t b2 = static_cast<uint8_t>(byte2);
        auto sx    = b2 & 0b10000000;
        auto size  = b2 & 0b01111111;

        parser.BFX(dst, src, width64Or32(res64), width64Or32(arg64), sx, offset, size);
    }

    template <Width::Value width> static void FloatToInt(IsaParser& parser)
    {
        auto [dst, src] = ByteReaderM(parser.reader).ReadU4().ReadU4().Get();
        parser.FloatToInt(width, dst, src);
    }

    template <Width::Value width> static void IntToFloat(IsaParser& parser)
    {
        auto [dst, src] = ByteReaderM(parser.reader).ReadU4().ReadU4().Get();
        parser.IntToFloat(width, dst, src);
    }

    template <Common::Value op, Width::Value width> static void BinarySpecialized(IsaParser& parser)
    {
        auto [lhs, rhs] = ByteReaderM(parser.reader).ReadU4().ReadU4().Get();
        parser.Binary(op, width, lhs, lhs, rhs);
    }

    template <Width::Value width> static void BinaryGeneric(IsaParser& parser)
    {
        auto [op, dst, lhs, rhs] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().Get();
        parser.Binary(op, width, dst, lhs, rhs);
    }

    template <Width::Value width> static void BinaryImm(IsaParser& parser)
    {
        auto [op, dst, lhs, low4, hibits] =
            ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().ReadSLEB().Get();
        parser.BinaryImm(op, width, dst, lhs, static_cast<uint64_t>(MergeLowHi(low4, hibits)));
    }

    template <Width::Value width> static void CBinaryGeneric(IsaParser& parser)
    {
        auto [op, dst, lhs, rhs] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().Get();
        parser.CBinary(op, width, dst, lhs, rhs);
    }

    template <Width::Value width> static void SBinGeneric(IsaParser& parser)
    {
        auto [op, dst, lhs, rhs] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().Get();
        parser.SBinary(op, width, dst, lhs, rhs);
    }

    template <Width::Value width> static void SBinImmGeneric(IsaParser& parser)
    {
        auto [op, dst, lhs, low4, hibits] =
            ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().ReadSLEB().Get();
        parser.SBinaryImm(op, width, dst, lhs, static_cast<uint64_t>(MergeLowHi(low4, hibits)));
    }

    template <Width::Value width> static void CBinaryImm(IsaParser& parser)
    {
        auto [op, dst, lhs, low4, hibits] =
            ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().ReadSLEB().Get();
        parser.CBinaryImm(op, width, dst, lhs, static_cast<uint64_t>(MergeLowHi(low4, hibits)));
    }

    // Compiler-ISA cast layout: the four nibbles are (toType, fromType, to, from).
    // The engine's own RT form encodes a dense index into the cast pair table
    // instead (see `RT::CastInstruction`).
    static auto ReadCastOperands(IsaParser& parser)
    {
        auto [toType, fromType, to, from] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().Get();
        return std::tuple { CastPair(fromType, toType), to, from };
    }

    static void Cast(IsaParser& parser)
    {
        auto [cast, to, from] = ReadCastOperands(parser);
        parser.Cast(cast, to, from);
    }

    static void CheckedCast(IsaParser& parser)
    {
        auto [cast, to, from] = ReadCastOperands(parser);
        parser.CheckedCast(cast, to, from);
    }

    static CastType::Pair CastPair(Value fromType, Value toType)
    {
        return CastType::Pair {
            static_cast<CastType::Code>(static_cast<uint8_t>(fromType)),
            static_cast<CastType::Code>(static_cast<uint8_t>(toType)),
        };
    }

    static void NewArr(IsaParser& parser)
    {
        auto [dst, len, id] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadULEB().Get();
        parser.NewArr(dst, len, id);
    }

    static void NewArrGeneric(IsaParser& parser)
    {
        auto [dst, len, ti, _] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().Get();
        parser.NewArrGeneric(dst, len, ti);
    }

    template <Width::Value width> static void FMovImm(IsaParser& parser)
    {
        if constexpr (width == Width::W16) {
            auto [unused, dst, imm] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU16().Get();
            Utils::Float16 fimm     = Utils::Float16FromBits(static_cast<uint16_t>(imm));
            parser.FMovImm(dst, fimm);
        } else if constexpr (width == Width::W32) {
            auto [unused, dst, imm] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU32().Get();
            float fimm              = imm;
            parser.FMovImm(width, dst, fimm);
        } else {
            auto [unused, dst, imm] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU64().Get();
            double fimm             = imm;
            parser.FMovImm(width, dst, fimm);
        }
    }

    static void GcPoint(IsaParser& parser) { parser.GcPoint(); }

    static void Ld(IsaParser& parser)
    {
        auto [dst, base, fr] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadULEB().Get();
        parser.Ld(dst, base, fr);
    }

    static void LdStatic(IsaParser& parser)
    {
        auto [dst, skip, fr] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadULEB().Get();
        parser.LdStatic(dst, fr);
    }

    static void LdTyped(IsaParser& parser)
    {
        auto [dst, _, slot, fr] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadULEB().ReadULEB().Get();
        parser.LdTyped(dst, slot, fr);
    }

    static void LdDerived(IsaParser& parser)
    {
        auto [dst, _, baseRef, derived, fr] =
            ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().ReadULEB().Get();
        parser.LdDerived(dst, baseRef, derived, fr);
    }

    static void LdGeneric(IsaParser& parser)
    {
        auto [dst, baseRef, derived, ti, fr] =
            ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().ReadULEB().Get();
        parser.LdGeneric(dst, baseRef, derived, ti, fr);
    }

    static void Lea(IsaParser& parser)
    {
        auto [dst, base, fr] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadULEB().Get();
        parser.Lea(dst, base, fr);
    }

    static void LeaStatic(IsaParser& parser)
    {
        auto [dst, dstRefBase, fr] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadULEB().Get();
        parser.LeaStatic(dst, dstRefBase, fr);
    }

    static void LeaGeneric(IsaParser& parser)
    {
        auto [dst, _, base, ti, fr] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().ReadULEB().Get();
        parser.LeaGeneric(dst, base, ti, fr);
    }

    static void LeaBox(IsaParser& parser)
    {
        auto [dst, base] = ByteReaderM(parser.reader).ReadU4().ReadU4().Get();
        parser.LeaBox(dst, base);
    }

    static void St(IsaParser& parser)
    {
        auto [src, base, fr] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadULEB().Get();
        parser.St(src, base, fr);
    }

    static void StStatic(IsaParser& parser)
    {
        auto [src, skip, fr] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadULEB().Get();
        parser.StStatic(src, fr);
    }

    static void StTyped(IsaParser& parser)
    {
        auto [src, _, slot, fr] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadULEB().ReadULEB().Get();
        parser.StTyped(src, slot, fr);
    }

    static void StDerived(IsaParser& parser)
    {
        auto [src, _, baseRef, derived, fr] =
            ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().ReadULEB().Get();
        parser.StDerived(src, baseRef, derived, fr);
    }

    static void StGeneric(IsaParser& parser)
    {
        auto [src, baseRef, derived, ti, fr] =
            ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().ReadULEB().Get();
        parser.StGeneric(src, baseRef, derived, ti, fr);
    }

    static void ZeroValGeneric(IsaParser& parser)
    {
        auto [dst, ti] = ByteReaderM(parser.reader).ReadU4().ReadU4().Get();
        parser.ZeroVal(dst, ti);
    }

    static void FMathUnary16(IsaParser& parser)
    {
        auto [op, _, dst, src] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().Get();
        parser.FMathUnary16(Format::FloatMathOp::From(op), dst, src);
    }

    static void FMathUnary32(IsaParser& parser)
    {
        auto [op, _, dst, src] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().Get();
        parser.FMathUnary32(Format::FloatMathOp::From(op), dst, src);
    }

    static void FMathUnary64(IsaParser& parser)
    {
        auto [op, _, dst, src] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().Get();
        parser.FMathUnary64(Format::FloatMathOp::From(op), dst, src);
    }

    static void FPowi32(IsaParser& parser)
    {
        auto [_, dst, base, exp] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().Get();
        parser.FPowi32(dst, base, exp);
    }

    static void FPowi64(IsaParser& parser)
    {
        auto [_, dst, base, exp] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().Get();
        parser.FPowi64(dst, base, exp);
    }

    static void LoadTailParam(IsaParser& parser)
    {
        auto [dst, tailReg, ldk, _, num] =
            ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().ReadULEB().Get();
        parser.LoadTailParam(dst, tailReg, num, ldk);
    }

    static void Copy(IsaParser& parser)
    {
        auto [dstBase, dst, srcBase, src, typeId] =
            ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().ReadULEB().Get();
        parser.Copy(dstBase, dst, srcBase, src, typeId);
    }

    static void CopyGeneric(IsaParser& parser)
    {
        auto [dstBase, dst, srcBase, src, ti, _] =
            ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().ReadU4().ReadU4().Get();
        parser.CopyGeneric(dstBase, dst, srcBase, src, ti);
    }

    static void CopyLocal(IsaParser& parser)
    {
        auto [dst, src, typeId] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadULEB().Get();
        parser.CopyLocal(dst, src, typeId);
    }

    static void CopyToLocal(IsaParser& parser)
    {
        auto [_, dst, srcBase, src, typeId] =
            ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().ReadULEB().Get();
        parser.CopyToLocal(dst, srcBase, src, typeId);
    }

    static void CopyFromLocal(IsaParser& parser)
    {
        auto [dstBase, dst, _, src, typeId] =
            ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().ReadULEB().Get();
        parser.CopyFromLocal(dstBase, dst, src, typeId);
    }

    static void CopyLocalGeneric(IsaParser& parser)
    {
        auto [dst, src, ti, _] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().Get();
        parser.CopyLocalGeneric(dst, src, ti);
    }

    static void CopyToLocalGeneric(IsaParser& parser)
    {
        auto [dst, srcBase, src, ti] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().Get();
        parser.CopyToLocalGeneric(dst, srcBase, src, ti);
    }

    static void CopyFromLocalGeneric(IsaParser& parser)
    {
        auto [dstBase, dst, src, ti] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().Get();
        parser.CopyFromLocalGeneric(dstBase, dst, src, ti);
    }

    static void CopyTypeSlot(IsaParser& parser)
    {
        auto [dst, src] = ByteReaderM(parser.reader).ReadULEB().ReadULEB().Get();
        parser.CopyTypeSlot(dst, src);
    }

    static void CopyToTypeSlot(IsaParser& parser)
    {
        auto [dst, srcBase, src] = ByteReaderM(parser.reader).ReadULEB().ReadU4().ReadU4().Get();
        parser.CopyToTypeSlot(dst, srcBase, src);
    }

    static void CopyFromTypeSlot(IsaParser& parser)
    {
        auto [dstBase, dst, src] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadULEB().Get();
        parser.CopyFromTypeSlot(dstBase, dst, src);
    }

    static void CopyTypeSlotGeneric(IsaParser& parser)
    {
        auto [dst, src, ti, _] = ByteReaderM(parser.reader).ReadULEB().ReadULEB().ReadU4().ReadU4().Get();
        parser.CopyTypeSlotGeneric(dst, src, ti);
    }

    static void CopyToTypeSlotGeneric(IsaParser& parser)
    {
        auto [dst, srcBase, src, ti, _] =
            ByteReaderM(parser.reader).ReadULEB().ReadU4().ReadU4().ReadU4().ReadU4().Get();
        parser.CopyToTypeSlotGeneric(dst, srcBase, src, ti);
    }

    static void CopyFromTypeSlotGeneric(IsaParser& parser)
    {
        auto [dstBase, dst, src, ti, _] =
            ByteReaderM(parser.reader).ReadU4().ReadU4().ReadULEB().ReadU4().ReadU4().Get();
        parser.CopyFromTypeSlotGeneric(dstBase, dst, src, ti);
    }

    static void LeaIndex(IsaParser& parser)
    {
        auto [dst, src, idx, _, typeId] =
            ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().ReadULEB().Get();
        parser.LeaIndex(dst, src, idx, typeId);
    }

    static void LeaIndexGeneric(IsaParser& parser)
    {
        auto [dst, src, idx, ti] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().Get();
        parser.LeaIndexGeneric(dst, src, idx, ti);
    }

    static void LeaConstIndexGeneric(IsaParser& parser)
    {
        auto [dst, src, ti, _, idx] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().ReadSLEB().Get();
        parser.LeaConstIndexGeneric(dst, src, idx, ti);
    }

    static void LoadRawMemory(IsaParser& parser)
    {
        auto [dst, base, ldk, low4, hibits] =
            ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().ReadSLEB().Get();
        parser.LoadRawMemory(dst, base, MergeLowHi(low4, hibits), ldk);
    }

    static void StoreRawMemory(IsaParser& parser)
    {
        auto [src, base, stk, low4, hibits] =
            ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().ReadSLEB().Get();
        parser.StoreRawMemory(src, base, MergeLowHi(low4, hibits), stk);
    }

    static void TypeSize(IsaParser& parser)
    {
        auto [dst, ti] = ByteReaderM(parser.reader).ReadU4().ReadU4().Get();
        parser.TypeSize(dst, ti);
    }

    static void TypeAlign(IsaParser& parser)
    {
        auto [dst, ti] = ByteReaderM(parser.reader).ReadU4().ReadU4().Get();
        parser.TypeAlign(dst, ti);
    }

    static void LoadStatic(IsaParser& parser)
    {
        auto [r, id] = ByteReaderM(parser.reader).ReadU4Skip4().ReadULEB().Get();
        parser.LoadStatic(r, id);
    }

    static void LoadStackRec(IsaParser& parser)
    {
        auto [r, skip, ts] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadULEB().Get();
        parser.LoadStackRec(r, ts);
    }

    static void StoreStatic(IsaParser& parser)
    {
        auto [r, id] = ByteReaderM(parser.reader).ReadU4Skip4().ReadULEB().Get();
        parser.StoreStatic(r, id);
    }

    static void LoadField(IsaParser& parser)
    {
        auto [rb, rd, id] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadULEB().Get();
        parser.LoadField(rb, rd, id);
    }

    static void StoreField(IsaParser& parser)
    {
        auto [rb, rs, id] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadULEB().Get();
        parser.StoreField(rb, rs, id);
    }

    static void PrepareRecord(IsaParser& parser)
    {
        auto [id] = ByteReaderM(parser.reader).ReadULEB().Get();
        parser.PrepareRecord(id);
    }

    template <Width::Value width> static void Scc(IsaParser& parser)
    {
        auto [cc, dst, lhs, rhs] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().Get();
        ASSERT(width != Width::W16 || Format::CC(cc).IsFloatingPoint());
        parser.Scc(width, cc, dst, lhs, rhs);
    }

    template <Width::Value width> static void SccImm(IsaParser& parser)
    {
        auto [cc, dst, lhs, low4, hibits] =
            ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().ReadSLEB().Get();
        parser.SccImm(width, cc, dst, lhs, static_cast<uint64_t>(MergeLowHi(low4, hibits)));
    }

    static void InstanceOf(IsaParser& parser)
    {
        auto [dst, obj, id] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadULEB().Get();
        parser.InstanceOf(dst, obj, id);
    }

    static void LoadTypeInfoObj(IsaParser& parser)
    {
        auto [dst, obj] = ByteReaderM(parser.reader).ReadU4().ReadU4().Get();
        parser.LoadTypeInfoObj(dst, obj);
    }

    static void AssignGeneric(IsaParser& parser)
    {
        auto [dst, src, ti, _] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().Get();
        parser.AssignGeneric(dst, src, ti);
    }

    static void InstanceOfGeneric(IsaParser& parser)
    {
        auto [dst, obj, ti, _] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().Get();
        parser.InstanceOfGeneric(dst, obj, ti);
    }

    static void CallInterfGeneric(IsaParser& parser)
    {
        auto [argnum, methodId] = ByteReaderM(parser.reader).ReadU16().ReadULEB().Get();
        parser.ReadCallArgs();
        parser.CallInterfGeneric(argnum, methodId, { parser.callArgs.Data(), parser.callArgs.Size() });
    }

    static void CallDirect(IsaParser& parser)
    {
        auto methodId = parser.reader.ReadULEB();
        parser.ReadCallArgs();
        parser.CallDirect(methodId, { parser.callArgs.Data(), parser.callArgs.Size() });
    }

    static void CallVirt(IsaParser& parser)
    {
        auto methodId = parser.reader.ReadULEB();
        parser.ReadCallArgs();
        parser.CallVirtual(methodId, { parser.callArgs.Data(), parser.callArgs.Size() });
    }

    static void CallInterf(IsaParser& parser)
    {
        auto methodId = parser.reader.ReadULEB();
        parser.ReadCallArgs();
        parser.CallInterf(methodId, { parser.callArgs.Data(), parser.callArgs.Size() });
    }

    static void CallClosure(IsaParser& parser)
    {
        auto typeId = parser.reader.ReadULEB();
        parser.ReadCallArgs();
        parser.CallClosure(typeId, false, { parser.callArgs.Data(), parser.callArgs.Size() });
    }

    static void CallClosureGeneric(IsaParser& parser)
    {
        auto typeId = parser.reader.ReadULEB();
        parser.ReadCallArgs();
        parser.CallClosure(typeId, true, { parser.callArgs.Data(), parser.callArgs.Size() });
    }

    static void LeaCFunc(IsaParser& parser)
    {
        auto [dst, skip, id] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadULEB().Get();
        parser.LeaCFunc(dst, id);
    }

    static void CallCFunc(IsaParser& parser)
    {
        auto [target, _, methodId] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadULEB().Get();
        parser.ReadCallArgs();
        parser.CallCFunc(target, methodId, { parser.callArgs.Data(), parser.callArgs.Size() });
    }

    static void RegSymGroup(IsaParser& parser)
    {
        static constexpr bool GENERIC     = true;
        static constexpr bool NOT_GENERIC = false;

        auto [opc_, reg, id]  = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadULEB().Get();
        class RegSymGroup opc = opc_;
        switch (opc) {
            case Cbc::RegSymGroup::LoadTypeInfoSig: parser.LoadTypeInfoSig(reg, id); break;
            case Cbc::RegSymGroup::NewObj:          parser.NewObj(reg, id); break;
            case Cbc::RegSymGroup::TypeSize:        parser.TypeSizeSig(reg, id); break;
            case Cbc::RegSymGroup::TypeAlign:       parser.TypeAlignSig(reg, id); break;
            case Cbc::RegSymGroup::Spawn:           parser.Spawn(reg, id); break;
            case Cbc::RegSymGroup::SpawnFuture:     parser.SpawnFuture(reg, id); break;
            case Cbc::RegSymGroup::NewClosure:      parser.NewClosure(reg, id); break;

            case Cbc::RegSymGroup::NewClosureGeneric:   parser.NewClosureGeneric(reg, id); break;
            case Cbc::RegSymGroup::NewObjGeneric:       parser.NewObjGeneric(reg, id); break;
            case Cbc::RegSymGroup::LoadTypeInfoGeneric: parser.LoadTypeInfoGeneric(reg, id); break;

            default: {
                FATAL("Should not reach here");
            }
        }
    }

    static void RegGroup(IsaParser& parser)
    {
        auto [opc_, reg]   = ByteReaderM(parser.reader).ReadU4().ReadU4().Get();
        class RegGroup opc = opc_;
        switch (opc) {
            case Cbc::RegGroup::Ret32:     parser.Ret(Width::W32, reg); break;
            case Cbc::RegGroup::Ret64:     parser.Ret(Width::W64, reg); break;
            case Cbc::RegGroup::FRet16:    parser.FRet(Width::W16, reg); break;
            case Cbc::RegGroup::FRet32:    parser.FRet(Width::W32, reg); break;
            case Cbc::RegGroup::FRet64:    parser.FRet(Width::W64, reg); break;
            case Cbc::RegGroup::DivCheck:  parser.DivCheck(reg); break;
            case Cbc::RegGroup::Catch:     parser.Catch(reg); break;
            case Cbc::RegGroup::Throw:     parser.Throw(reg); break;
            case Cbc::RegGroup::RetRef:    parser.RetRef(reg); break;
            case Cbc::RegGroup::NullCheck: parser.NullCheck(reg); break;
            case Cbc::RegGroup::Alloca: {
                auto [sizeReg, alignLog] = ByteReaderM(parser.reader).ReadU4().ReadU4().Get();
                parser.Alloca(reg, sizeReg, alignLog);
                break;
            }
            default:                       {
                FATAL("Should not reach here");
            }
        }
    }

    static void InitObj(IsaParser& parser)
    {
        auto [ts] = ByteReaderM(parser.reader).ReadULEB().Get();
        parser.InitObj(ts);
    }

    static void InitString(IsaParser& parser)
    {
        auto [offset, ts] = ByteReaderM(parser.reader).ReadULEB().ReadULEB().Get();
        parser.InitString(ts, offset);
    }

    static void ArrayLength(IsaParser& parser)
    {
        auto [dst, ra] = ByteReaderM(parser.reader).ReadU4().ReadU4().Get();
        parser.ArrayLength(dst, ra);
    }

    static void ArrayIndexCheck(IsaParser& parser)
    {
        auto [rl, ri] = ByteReaderM(parser.reader).ReadU4().ReadU4().Get();
        parser.ArrayIndexCheck(rl, ri);
    }

    template <Width::Value width> static void FloatOp(IsaParser& parser)
    {
        auto [op, dst, lhs, rhs] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().Get();

        Format::FloatOperations fop = Format::FloatOperations::From(op);
        switch (fop) {
            case Format::FloatOperations::FADD: // fallthrough
            case Format::FloatOperations::FSUB: // fallthrough
            case Format::FloatOperations::FMUL: // fallthrough
            case Format::FloatOperations::FPOW: // fallthrough
            case Format::FloatOperations::FDIV: parser.FBinary(fop, width, dst, lhs, rhs); break;

            case Format::FloatOperations::FMOV: parser.FMov(width, dst, rhs); break;

            case Format::FloatOperations::FNEG: // fallthrough
            case Format::FloatOperations::FABS: // fallthrough
            case Format::FloatOperations::FSQRT: parser.FUnary(fop, width, dst, rhs); break;

            case Format::FloatOperations::I2F: parser.IntToFloat(width, dst, rhs); break;
            case Format::FloatOperations::F2I: parser.FloatToInt(width, dst, rhs); break;
        }
    }

    static void LoadUntyped(IsaParser& parser)
    {
        auto [dst, ldk, us] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadULEB().Get();
        parser.LoadUntyped(dst, ldk, us);
    }

    static void StoreUntyped(IsaParser& parser)
    {
        auto [src, stk, us] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadULEB().Get();
        parser.StoreUntyped(src, stk, us);
    }

    static void StoreUntypedImm(IsaParser& parser)
    {
        auto [us, imm] = ByteReaderM(parser.reader).ReadULEB().ReadSLEB().Get();
        parser.StoreUntypedImm(imm, us);
    }

    static void LoadTyped(IsaParser& parser)
    {
        auto [dst, ts, field] = ByteReaderM(parser.reader).ReadU4Skip4().ReadU16().ReadULEB().Get();
        parser.LoadTyped(dst, ts, field);
    }

    static void StoreTyped(IsaParser& parser)
    {
        auto [src, ts, field] = ByteReaderM(parser.reader).ReadU4Skip4().ReadU16().ReadULEB().Get();
        parser.StoreTyped(src, ts, field);
    }

    static void StoreTypedImm(IsaParser& parser)
    {
        auto [ts, field, imm] = ByteReaderM(parser.reader).ReadU16().ReadULEB().ReadSLEB().Get();
        parser.StoreTypedImm(imm, ts, field);
    }

    static void LoadArray(IsaParser& parser)
    {
        auto [dst, ldk, arr, idx] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().Get();
        parser.LoadArray(dst, ldk, arr, idx);
    }

    static void StoreArray(IsaParser& parser)
    {
        auto [src, stk, arr, idx] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().Get();
        parser.StoreArray(src, stk, arr, idx);
    }

    static void TypeArg(IsaParser& parser)
    {
        auto [ti, dst, idx] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadULEB().Get();
        parser.TypeArg(ti, idx, dst);
    }

    static void BoxRec(IsaParser& parser)
    {
        auto [src, dst, tk] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadULEB().Get();
        parser.Box(src, dst, tk);
    }

    static void UnboxRec(IsaParser& parser)
    {
        auto [dst, src, tk] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadULEB().Get();
        parser.Unbox(dst, src, tk);
    }

    static void BoxGeneric(IsaParser& parser)
    {
        auto [src, dst, ti, _] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().Get();
        parser.BoxGeneric(src, dst, ti);
    }

    static void Box(IsaParser& parser)
    {
        auto [src, dst, tk] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU8().Get();
        parser.Box(src, dst, tk);
    }

    static void BoxT(IsaParser& parser)
    {
        auto [_, dst, src] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadULEB().Get();
        parser.BoxT(src, dst);
    }

    static void BoxTGeneric(IsaParser& parser)
    {
        auto [ti, dst, src] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadULEB().Get();
        parser.BoxTGeneric(src, dst, ti);
    }

    static void Unbox(IsaParser& parser)
    {
        auto [dst, src, tk] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU8().Get();
        parser.Unbox(dst, src, tk);
    }

    static void UnboxT(IsaParser& parser)
    {
        auto [_, src, dst] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadULEB().Get();
        parser.UnboxT(dst, src);
    }

    static void Offset(IsaParser& parser)
    {
        auto [dst, ti, field] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadULEB().Get();
        parser.Offset(dst, ti, field, false);
    }

    static void AddOffset(IsaParser& parser)
    {
        auto [dst, ti, field] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadULEB().Get();
        parser.Offset(dst, ti, field, true);
    }

    static void TagGeneric(IsaParser& parser)
    {
        auto [dst, src, tiReg, _, typeId] =
            ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().ReadULEB().Get();
        parser.TagGeneric(dst, src, tiReg, typeId);
    }

    static void PayloadGeneric(IsaParser& parser)
    {
        auto [dst, src, underlyingTiReg, optionTiReg, typeId] =
            ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().ReadULEB().Get();
        parser.PayloadGeneric(dst, src, underlyingTiReg, optionTiReg, typeId);
    }

    static void NewNoneGeneric(IsaParser& parser)
    {
        auto [dst, underlyingTiReg, optionTiReg, _, typeId] =
            ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().ReadULEB().Get();
        parser.NewNoneGeneric(dst, underlyingTiReg, optionTiReg, typeId);
    }

    static void NewSomeGeneric(IsaParser& parser)
    {
        auto [dst, src, underlyingTiReg, optionTiReg, typeId] =
            ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().ReadULEB().Get();
        parser.NewSomeGeneric(dst, src, underlyingTiReg, optionTiReg, typeId);
    }

    static void AtomicLoad(IsaParser& parser)
    {
        auto [dst, obj, fieldId] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadULEB().Get();
        parser.AtomicLoad(dst, obj, fieldId);
    }

    static void AtomicStore(IsaParser& parser)
    {
        auto [src, obj, fieldId] = ByteReaderM(parser.reader).ReadU4().ReadU4().ReadULEB().Get();
        parser.AtomicStore(src, obj, fieldId);
    }

    static void CAS(IsaParser& parser)
    {
        auto [dst, obj, src1, src2, fieldId] =
            ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().ReadULEB().Get();
        parser.CAS(dst, obj, src1, src2, fieldId);
    }

    static void AtomicSwap(IsaParser& parser)
    {
        auto [dst, obj, src, _, fieldId] =
            ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().ReadULEB().Get();
        parser.AtomicSwap(dst, obj, src, fieldId);
    }

    static void AtomicFetchAdd(IsaParser& parser)
    {
        auto [dst, obj, src, _, fieldId] =
            ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().ReadULEB().Get();
        parser.AtomicFetchAdd(dst, obj, src, fieldId);
    }

    static void AtomicFetchSub(IsaParser& parser)
    {
        auto [dst, obj, src, _, fieldId] =
            ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().ReadULEB().Get();
        parser.AtomicFetchSub(dst, obj, src, fieldId);
    }

    static void AtomicFetchAnd(IsaParser& parser)
    {
        auto [dst, obj, src, _, fieldId] =
            ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().ReadULEB().Get();
        parser.AtomicFetchAnd(dst, obj, src, fieldId);
    }

    static void AtomicFetchOr(IsaParser& parser)
    {
        auto [dst, obj, src, _, fieldId] =
            ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().ReadULEB().Get();
        parser.AtomicFetchOr(dst, obj, src, fieldId);
    }

    static void AtomicFetchXor(IsaParser& parser)
    {
        auto [dst, obj, src, _, fieldId] =
            ByteReaderM(parser.reader).ReadU4().ReadU4().ReadU4().ReadU4().ReadULEB().Get();
        parser.AtomicFetchXor(dst, obj, src, fieldId);
    }

    template <Width::Value width, CC::Value value>
    static constexpr ParseFunction BranchSpecialized[] = {
        &BranchSpecializedDefault<width, value>,
        &BranchSpecializedWide<width, value>,
    };

    template <Width::Value width>
    static constexpr ParseFunction BranchGeneric[] = {
        &BranchGenericDefault<width>,
        &BranchGenericWide<width>,
    };

    template <Width::Value width>
    static constexpr ParseFunction BranchImm[] = {
        &BranchImmDefault<width>,
        &BranchImmWide<width>,
    };

    static constexpr ParseFunction Jump[] = {
        &JumpDefault,
        &JumpWide,
    };

    static void Unreachable(IsaParser& parser) {}
};

void IsaParser::ParseOne() { IsaParserImpl::ParseOne(*this); }

void IsaParser::End() {}

void IsaParser::ParseAll()
{
    while (!reader.IsEndReached()) {
        ParseOne();
    }
    End();
}

IsaParser::IsaParser(Decoder::FatByteReader reader) : reader(reader) {}

IsaParser::IsaParser(uint8_t* start, uint8_t* end) : reader(start, start, end) {}

IsaParser::IsaParser(Cbc::MethodCode& code) : IsaParser(code.CodePtr(), code.CodePtr() + code.CodeSize()) {}

} // namespace Cbc
