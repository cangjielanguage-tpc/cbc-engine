#include "cbc/isa.h"
#include "cbc/isa_rt.h"
#include "segment.h"
#include "utils/reinterpretation.h"

namespace Cbc {
namespace Emitter {

void Encode(ByteBuffer& buf, RT::Opcode opc) { buf.AddW8(opc); }

void Encode(ByteBuffer& buf, Format::RR rr) { buf.AddW8(static_cast<uint32_t>(rr.x | (rr.y << 4))); }

void Encode(ByteBuffer& buf, Format::XR xr) { buf.AddW8(static_cast<uint32_t>(xr.imm | (xr.r << 4))); }

void Encode(ByteBuffer& buf, Format::XX xx) { buf.AddW8(static_cast<uint32_t>(xx.imm1 | (xx.imm2 << 4))); }

void Encode(ByteBuffer& buf, Format::Imm8 i8) { buf.AddW8(i8.imm); }

void Encode(ByteBuffer& buf, Format::Imm16 i16) { buf.AddW16(i16.imm); }

void Encode(ByteBuffer& buf, Format::Imm32 i32) { buf.AddW32(i32.imm); }

void Encode(ByteBuffer& buf, Format::Imm64 i64) { buf.AddW64(i64.imm); }

void Encode(ByteBuffer& buf, Format::XImm12 xi12) { buf.AddW16(Format::XImm12::Raw(xi12)); }

void Encode(ByteBuffer& buf, RT::B1 command) { Encode(buf, command.opc); }

void Encode(ByteBuffer& buf, RT::B2rr command)
{
    Encode(buf, command.opc);
    Encode(buf, command.rr);
}

void Encode(ByteBuffer& buf, RT::B2xr command)
{
    Encode(buf, command.opc);
    Encode(buf, command.xr);
}

void Encode(ByteBuffer& buf, RT::B3xri8 command)
{
    Encode(buf, command.opc);
    Encode(buf, command.xr);
    Encode(buf, command.imm8);
}

void Encode(ByteBuffer& buf, RT::B3xrrr command)
{
    Encode(buf, command.opc);
    Encode(buf, command.xr);
    Encode(buf, command.rr);
}

template <typename Kind> void Encode(ByteBuffer& buf, RT::CastInstruction<Kind> command)
{
    Encode(buf, command.opc);
    Encode(buf, Format::Imm8(command.cast.Raw()));
    Encode(buf, command.rr);
}

template void Encode<Format::UncheckedCasts>(ByteBuffer& buf, RT::UncheckedCastInstruction command);
template void Encode<Format::CheckedCasts>(ByteBuffer& buf, RT::CheckedCastInstruction command);

void Encode(ByteBuffer& buf, RT::B3xi12 command)
{
    Encode(buf, command.opc);
    Encode(buf, command.xi12);
}

void Encode(ByteBuffer& buf, RT::B3rrrr command)
{
    Encode(buf, command.opc);
    Encode(buf, command.rr1);
    Encode(buf, command.rr2);
}

void Encode(ByteBuffer& buf, RT::InitOption command)
{
    Encode(buf, command.opc);
    buf.AddW8(static_cast<uint32_t>(command.src.Raw() | (command.underlyingTi.Raw() << 4)));
}

void Encode(ByteBuffer& buf, RT::B4xi12rr command)
{
    Encode(buf, command.opc);
    Encode(buf, command.xi12);
    Encode(buf, command.rr);
}

void Encode(ByteBuffer& buf, RT::BinaryChecked command)
{
    Encode(buf, command.opc);
    Encode(buf, Format::Imm8(command.op));
    Encode(buf, command.rr);
    Encode(buf, command.imm);
}

void Encode(ByteBuffer& buf, RT::BinarySaturating command)
{
    Encode(buf, command.opc);
    Encode(buf, Format::Imm8(command.op));
    Encode(buf, command.rr);
    Encode(buf, command.imm);
}

void Encode(ByteBuffer& buf, RT::BFX command)
{
    Encode(buf, command.opc);
    Encode(buf, command.rr);
    buf.AddW8(command.offs);
    buf.AddW8(command.size);
}

void Encode(ByteBuffer& buf, RT::IOF command)
{
    Encode(buf, command.opc);
    Encode(buf, command.rr);
    buf.AddW64(command.imm64);
}

void Encode(ByteBuffer& buf, RT::B8xi12ri32 command)
{
    Encode(buf, command.opc);
    Encode(buf, command.xi12);
    Encode(buf, command.xr);
    Encode(buf, command.imm32);
}

void Encode(ByteBuffer& buf, RT::B11xrrri64 command)
{
    Encode(buf, command.opc);
    Encode(buf, command.xr);
    Encode(buf, command.rr);
    Encode(buf, command.imm64);
}

void Encode(ByteBuffer& buf, RT::B14xri64i32 command)
{
    Encode(buf, command.opc);
    Encode(buf, command.xr);
    Encode(buf, command.imm64);
    Encode(buf, command.imm32);
}

void Encode(ByteBuffer& buf, RT::DirectNativeCall command)
{
    Encode(buf, command.opc);
    Encode(buf, command.target);
    buf.AddW8(command.vecRegCount);
    buf.AddW8(command.stackArgsSize);
}

void Encode(ByteBuffer& buf, RT::VirtualCall command)
{
    Encode(buf, command.opc);
    buf.AddW16(command.vnum);
    buf.AddW16(command.edef);
    buf.AddW8(command.sret);
}

void Encode(ByteBuffer& buf, RT::B5i32 command)
{
    Encode(buf, command.opc);
    Encode(buf, command.imm32);
}

void Encode(ByteBuffer& buf, RT::B4xri16 command)
{
    Encode(buf, command.opc);
    Encode(buf, command.xr);
    Encode(buf, command.imm16);
}

void Encode(ByteBuffer& buf, RT::B6xri32 command)
{
    Encode(buf, command.opc);
    Encode(buf, command.xr);
    Encode(buf, command.imm32);
}

void Encode(ByteBuffer& buf, RT::B10xri64 command)
{
    Encode(buf, command.opc);
    Encode(buf, command.xr);
    Encode(buf, command.imm64);
}

void Encode(ByteBuffer& buf, RT::B7xrrri32 command)
{
    Encode(buf, command.opc);
    Encode(buf, command.xr);
    Encode(buf, command.rr);
    Encode(buf, command.imm32);
}

void Encode(ByteBuffer& buf, RT::B9i64 command)
{
    Encode(buf, command.opc);
    Encode(buf, command.imm64);
}

void Encode(ByteBuffer& buf, RT::InterfaceCall command)
{
    Encode(buf, command.opc);
    buf.AddW16(command.vnum);
    buf.AddW64(command.ti);
    buf.AddW8(command.sret);
    buf.AddW16(command.outerTiArg);
    buf.AddW16(command.thisTiArg);
}

void Encode(ByteBuffer& buf, RT::InterfaceCallGeneric command)
{
    Encode(buf, command.opc);
    buf.AddW16(command.vnum);
    buf.AddW8(command.sret);
    buf.AddW16(command.outerTiArg);
    buf.AddW16(command.thisTiArg);
}

void Encode(ByteBuffer& buf, RT::B13i64i32 command)
{
    Encode(buf, command.opc);
    Encode(buf, command.imm64);
    Encode(buf, command.imm32);
}

void Encode(ByteBuffer& buf, RT::AtomicOp command)
{
    Encode(buf, command.opc);
    Encode(buf, command.rr1);
    Encode(buf, command.rr2);
    buf.AddW16(command.offset);
}

void Encode(ByteBuffer& buf, RT::StructFieldOp command)
{
    Encode(buf, command.opc);
    Encode(buf, command.rr);
    buf.AddW8(command.offset);
    buf.AddW64(Bits::Raw64(command.ti));
}

void Encode(ByteBuffer& buf, RT::StoreGenericOp command)
{
    Encode(buf, command.opc);
    Encode(buf, Format::RR { command.src, command.base });
    Encode(buf, Format::RR { command.derived, command.ti });
    switch (command.opc) {
        case RT::Opcode::STORE_GENERIC:   break;
        case RT::Opcode::STORE_GENERIC_1: buf.AddW8(static_cast<uint8_t>(command.offset)); break;
        default:                          buf.AddW32(command.offset);
    }
}

void Encode(ByteBuffer& buf, RT::StoreFrameImm command)
{
    Encode(buf, command.opc);
    buf.AddW8(static_cast<uint8_t>(command.stk));
    switch (command.opc) {
        case RT::Opcode::STORE_FRAME_IMM_1: buf.AddW8(static_cast<uint8_t>(command.imm)); break;
        case RT::Opcode::STORE_FRAME_IMM_2: buf.AddW16(static_cast<uint16_t>(command.imm)); break;
        case RT::Opcode::STORE_FRAME_IMM_4: buf.AddW32(static_cast<uint32_t>(command.imm)); break;
        default:                            buf.AddW64(command.imm);
    }
    buf.AddW32(static_cast<uint32_t>(command.offs));
}

void Encode(ByteBuffer& buf, RT::CopyDerived command)
{
    Encode(buf, command.opc);
    Encode(buf, command.dst);
    Encode(buf, command.src);
    buf.AddW64(Bits::Raw64(command.ti));
}

void Encode(ByteBuffer& buf, RT::CopyDerivedGeneric command)
{
    Encode(buf, command.opc);
    Encode(buf, command.dst);
    Encode(buf, command.src);
    Encode(buf, command.ti);
}

void Encode(ByteBuffer& buf, RT::CopyLocal command)
{
    Encode(buf, command.opc);
    Encode(buf, command.records);
    buf.AddW64(Bits::Raw64(command.ti));
}

void Encode(ByteBuffer& buf, RT::CopyLocalGeneric command)
{
    Encode(buf, command.opc);
    Encode(buf, command.first);
    Encode(buf, command.second);
}

void Encode(ByteBuffer& buf, RT::CopyTypeSlot command)
{
    Encode(buf, command.opc);
    Encode(buf, command.dstOffset);
    Encode(buf, command.srcOffset);
    buf.AddW64(Bits::Raw64(command.ti));
}

void Encode(ByteBuffer& buf, RT::CopyTypeSlotGeneric command)
{
    Encode(buf, command.opc);
    Encode(buf, command.dstOffset);
    Encode(buf, command.srcOffset);
    Encode(buf, command.ti);
}

void Encode(ByteBuffer& buf, RT::CopyToTypeSlot command)
{
    Encode(buf, command.opc);
    Encode(buf, command.dstOffset);
    Encode(buf, command.src);
    buf.AddW64(Bits::Raw64(command.ti));
}

void Encode(ByteBuffer& buf, RT::CopyToTypeSlotGeneric command)
{
    Encode(buf, command.opc);
    Encode(buf, command.dstOffset);
    Encode(buf, command.src);
    Encode(buf, command.ti);
}

void Encode(ByteBuffer& buf, RT::CopyFromTypeSlot command)
{
    Encode(buf, command.opc);
    Encode(buf, command.dst);
    Encode(buf, command.srcOffset);
    buf.AddW64(Bits::Raw64(command.ti));
}

void Encode(ByteBuffer& buf, RT::CopyFromTypeSlotGeneric command)
{
    Encode(buf, command.opc);
    Encode(buf, command.dst);
    Encode(buf, command.srcOffset);
    Encode(buf, command.ti);
}

void Encode(ByteBuffer& buf, RT::Index command)
{
    Encode(buf, command.opc);
    Encode(buf, command.rr);
    Encode(buf, command.idx);
    buf.AddW64(Bits::Raw64(command.ti));
}

void Encode(ByteBuffer& buf, RT::IndexGeneric command)
{
    Encode(buf, command.opc);
    Encode(buf, command.rr);
    Encode(buf, command.idx);
}

void Encode(ByteBuffer& buf, RT::ConstIndexGeneric command)
{
    Encode(buf, command.opc);
    Encode(buf, command.rr);
    Encode(buf, command.ti);
    Encode(buf, command.idx);
}

void Encode(ByteBuffer& buf, RT::StackParam command)
{
    buf.AddW8(static_cast<uint8_t>(command.opc));
    buf.AddW8((static_cast<uint8_t>(command.src) << 4) | (static_cast<uint8_t>(command.stk) & 0xf));
    buf.AddW16(command.dst);
}

void Encode(ByteBuffer& buf, RT::StackParamF command)
{
    buf.AddW8(static_cast<uint8_t>(command.opc));
    buf.AddW8((static_cast<uint8_t>(command.src) << 4) | (static_cast<uint8_t>(command.stk) & 0xf));
    buf.AddW16(command.dst);
}

void Encode(ByteBuffer& buf, RT::StackParamS16 command)
{
    buf.AddW8(static_cast<uint8_t>(command.opc));
    buf.AddW16(static_cast<uint16_t>(command.src));
    buf.AddW16(command.dst);
    buf.AddW8(static_cast<uint8_t>(command.stk));
}

void Encode(ByteBuffer& buf, RT::StackParamS32 command)
{
    buf.AddW8(static_cast<uint8_t>(command.opc));
    buf.AddW32(static_cast<uint32_t>(command.src));
    buf.AddW16(command.dst);
    buf.AddW8(static_cast<uint8_t>(command.stk));
}

void Encode(ByteBuffer& buf, RT::LeaStackParam command)
{
    buf.AddW8(static_cast<uint8_t>(command.opc));
    buf.AddW8(static_cast<uint8_t>(command.dst) << 4);
    buf.AddW16(command.offset);
}

#ifdef CBC_ENGINE_ENABLE_INLINER
void Encode(ByteBuffer& buf, RT::FrameRange command)
{
    Encode(buf, command.opc);
    buf.AddW32(static_cast<uint32_t>(command.offset));
    buf.AddW32(command.size);
}

#endif
} // namespace Emitter
} // namespace Cbc
