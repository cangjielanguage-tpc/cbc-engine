#pragma once

#include <cstdint>

#include "frame.h"
#include "isa.h"
#include "platforms.h"
#include "utils/vector.h"

namespace Cbc {

// Identifies a register or a byte offset in a stack area.
// Stack source is relative to the untyped-slot area.
// Stack destination is relative to the outgoing argument area.
//
// Meaning:
// idx:  < 0  | [0, IReg::COUNT) | [IReg::COUNT, REG_COUNT) | REG_COUNT + byte offset ...
//       NIL  | integer register | floating-point register  | stack location          ...
//
struct Location {
    int idx;

    static constexpr int REG_COUNT = IReg::COUNT + FReg::COUNT;

    constexpr Location() : idx(0) {}

    constexpr Location(int idx) : idx(idx) {}

    enum Kind : char {
        NIL  = 'n',
        IREG = 'i',
        FREG = 'f',
        SLOT = 's',
    };

    Kind Kind() const
    {
        if (idx < 0)
            return NIL;
        if (idx < IReg::COUNT)
            return IREG;
        if (idx < REG_COUNT)
            return FREG;
        return SLOT;
    }

    uint32_t IRegIdx() const { return idx; }

    uint32_t FRegIdx() const { return idx - IReg::COUNT; }

    uint32_t StackOffset() const
    {
        ASSERT(Kind() == SLOT);
        return idx - REG_COUNT;
    }

    uint32_t SlotIdx() const
    {
        auto offset = StackOffset();
        ASSERT(offset % STACK_SLOT_SIZE == 0);
        return offset / STACK_SLOT_SIZE;
    }

    static Location IReg(IReg::Value reg) { return Location { static_cast<int>(reg) }; }

    static Location FReg(FReg::Value reg) { return Location { IReg::COUNT + static_cast<int>(reg) }; }

    static Location Stack(uint32_t offset) { return Location { REG_COUNT + static_cast<int>(offset) }; }

    static Location Slot(int slot) { return Stack(slot * STACK_SLOT_SIZE); }

    static constexpr Location Nil() { return Location(-1); }

    bool operator==(const Location& other) const { return idx == other.idx; }

    bool operator!=(const Location& other) const { return idx != other.idx; }

    Location& operator++()
    {
        ++idx;
        return *this;
    }

    operator int() const { return idx; }
};

// Stack destinations are byte offsets from the passing-area base;
// stack sources are byte offsets from the untyped-slot area.
class MoveEmitter {
public:
    virtual ~MoveEmitter()                                     = default;
    virtual void AssignIReg(IReg dst, IReg src)                = 0;
    virtual void AssignFReg(FReg dst, FReg src)                = 0;
    virtual void AssignParamSlot(uint32_t dstOffset, uint32_t srcOffset, Format::StoreAccessKind stk)    = 0;
    virtual void AssignRegFromFrame(Format::Reg dst, uint32_t srcOffset, Format::LoadAccessKind ldk)     = 0;
    virtual void AssignSlotFromIReg(uint32_t dstOffset, IReg src, Format::StoreAccessKind stk)           = 0;
    virtual void AssignSlotFromFReg(uint32_t dstOffset, FReg src, Format::StoreAccessKind stk)           = 0;
    virtual void AssignIRegFromAddr(IReg dst, Location addr, int32_t offset, Format::LoadAccessKind ldk) = 0;
    virtual void AssignFRegFromAddr(FReg dst, Location addr, int32_t offset, Format::LoadAccessKind ldk) = 0;
    virtual void AssignSlotFromAddr(
        uint32_t dstOffset, Location addr, int32_t srcOffset, Format::LoadAccessKind ldk
    )                                                    = 0;
    virtual void LeaParamArea(IReg dst, uint32_t offset) = 0;
};

// Collects src->dst register/slot moves and resolves them into a
// conflict-free instruction sequence. When multiple moves share a
// register, a temp register is used to stage values so no source is
// clobbered before it is read.
class MoveResolver {
public:
    MoveResolver(IReg iRegTemp = PlatformTraits<HOST_PLATFORM>::TR, FReg fRegTemp = FReg::FR15)
        : iRegTemp(iRegTemp),
          fRegTemp(fRegTemp)
    {}

    void Clear();
    void AddMove(Location dst, Location src, CbcTypeKind kind);

    void AddMove(Location dst, Location src)
    {
        AddMove(dst, src, dst.Kind() == Location::FREG ? CbcTypeKind::F64 : CbcTypeKind::U64);
    }

    void AddLoadFromAddr(Location dst, Location srcAddr, int32_t offset, Format::LoadAccessKind ldk);
    // Resolves the collected moves by emitting them through `emitter`.
    // Returns false when a move mixes register kinds (ireg<->freg),
    // which is unsupported.
    bool Resolve(MoveEmitter& emitter);

    static constexpr auto NIL = Location { -1 };

private:
    struct Assignment {
        Location dst;
        Location src;
        int32_t offset;
        Format::LoadAccessKind ldk;
        Format::StoreAccessKind stk;
        bool fromAddr;
    };

    Utils::Vector<Assignment> assignments;
    IReg iRegTemp;
    FReg fRegTemp;
};

} // namespace Cbc
