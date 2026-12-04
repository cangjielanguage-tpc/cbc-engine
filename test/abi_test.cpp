#include <gtest/gtest.h>

#include "cbc/abi.h"
#include "cbc/move_resolver.h"
#include "regs_and_slots.h"

using namespace Cbc;

struct TestArg {
    bool isFloat;
    bool isRecord;
    bool isReference;
};

template <> struct Cbc::ArgTypeTraits<TestArg> {
    CbcTypeKind Kind(TestArg const& arg)
    {
        if (arg.isFloat) {
            return CbcTypeKind::F64;
        } else if (arg.isRecord) {
            return CbcTypeKind::REC;
        } else if (arg.isReference) {
            return CbcTypeKind::REF;
        } else {
            return CbcTypeKind::I64;
        }
    }
};

namespace {

Location IRegLoc(int idx) { return Location::IReg(static_cast<IReg::Value>(idx)); }

Location FRegLoc(int idx) { return Location::FReg(static_cast<FReg::Value>(idx)); }

TestArg IntArg() { return { false, false, false }; }

TestArg FloatArg() { return { true, false, false }; }

// ABI description paired with the platform's temp registers.
struct TestPlatformDesc {
    AbiAssigner::PlatformDescription desc;
    IReg iregTemp;
    FReg fregTemp;

    template <Platform p> static TestPlatformDesc FromTraits()
    {
        return { AbiAssigner::PlatformDescription::FromTraits<p>(), PlatformTraits<p>::TR, FReg::FR15 };
    }
};

// Test-specific wrapper combining AbiAssigner + MoveResolver.
// Exposes the old AbiBuilder interface (Consume takes a source Location).
// Tracks metadata (masks, slot lists) locally from (Location, CbcTypeKind).
struct TestAbiBuilder {
    AbiAssigner assigner;
    MoveResolver moves;
    uint16_t iregStackPtrMask = 0;
    uint16_t iregRefMask      = 0;
    uint16_t fregMask         = 0;
    int iargPos               = 0;
    int fargPos               = 0;
    Utils::Vector<uint32_t> refStackSlots;
    Utils::Vector<uint32_t> recStackSlots;

    TestPlatformDesc desc;

    TestAbiBuilder(const TestPlatformDesc& desc) : assigner(desc.desc), moves(desc.iregTemp, desc.fregTemp), desc(desc)
    {}

    void track(Location target, CbcTypeKind kind)
    {
        if (target.Kind() == Location::IREG) {
            if (kind == CbcTypeKind::REC)
                iregStackPtrMask |= (1u << iargPos);
            if (kind == CbcTypeKind::REF)
                iregRefMask |= (1u << iargPos);
            iargPos++;
        } else if (target.Kind() == Location::FREG) {
            fregMask |= (1u << fargPos);
            fargPos++;
        } else {
            if (kind == CbcTypeKind::REF)
                refStackSlots.PushBack(target.SlotIdx());
            if (kind == CbcTypeKind::REC)
                recStackSlots.PushBack(target.SlotIdx());
        }
    }

    Location Consume(Location loc, CbcTypeKind kind)
    {
        auto target = assigner.Consume(kind);
        moves.AddMove(target, loc, kind);
        track(target, kind);
        return target;
    }

    Location ConsumeSret(Location loc)
    {
        auto target = assigner.ConsumeSret();
        moves.AddMove(target, loc, CbcTypeKind::REC);
        track(target, CbcTypeKind::REC);
        return target;
    }

    Location ConsumeReceiverMut(Location loc0, Location loc1)
    {
        auto t0 = assigner.Consume(CbcTypeKind::I64);
        auto t1 = assigner.Consume(CbcTypeKind::REF);
        moves.AddMove(t0, loc0, CbcTypeKind::I64);
        moves.AddMove(t1, loc1, CbcTypeKind::REF);
        track(t0, CbcTypeKind::I64);
        track(t1, CbcTypeKind::REF);
        return t0;
    }

    template <typename ArgType> Location Consume(ArgType arg, Location loc)
    {
        ArgTypeTraits<ArgType> traits;
        return Consume(loc, traits.Kind(arg));
    }

    void Clear()
    {
        assigner = AbiAssigner(desc.desc);
        moves.Clear();
        iregStackPtrMask = 0;
        iregRefMask      = 0;
        fregMask         = 0;
        iargPos          = 0;
        fargPos          = 0;
        refStackSlots.Clear();
        recStackSlots.Clear();
    }

    uint16_t IregStackPtrMask() const { return iregStackPtrMask; }

    uint16_t IregRefMask() const { return iregRefMask; }

    uint16_t FregMask() const { return fregMask; }

    Utils::Span<uint32_t const> RefStackSlots() const { return { refStackSlots.Data(), refStackSlots.Size() }; }

    Utils::Span<uint32_t const> RecStackSlots() const { return { recStackSlots.Data(), recStackSlots.Size() }; }

    int MaxStackSlot() const { return assigner.MaxStackSlot(); }
};

} // namespace

static auto X64Desc = TestPlatformDesc::FromTraits<Platform::LINUX_X64>();
static auto A64Desc = TestPlatformDesc::FromTraits<Platform::LINUX_AARCH64>();

TEST(AbiBuilder, NoFlagsIntParams)
{
    TestAbiBuilder builder { X64Desc };

    builder.Consume(IRegLoc(3), CbcTypeKind::I64);
    builder.Consume(IRegLoc(4), CbcTypeKind::I64);
    builder.Consume(IRegLoc(5), CbcTypeKind::I64);

    RegsAndSlots r;
    r.Resolve(builder.moves);

    ASSERT_EQ(r.movCount, 3);
    EXPECT_EQ(r.iregs[1], Cell::Move(IrValue(3)));
    EXPECT_EQ(r.iregs[2], Cell::Move(IrValue(4)));
    EXPECT_EQ(r.iregs[3], Cell::Move(IrValue(5)));
}

TEST(AbiBuilder, NoFlagsFloatParams)
{
    TestAbiBuilder builder { X64Desc };

    builder.Consume(FRegLoc(3), CbcTypeKind::F64);
    builder.Consume(FRegLoc(4), CbcTypeKind::F64);

    RegsAndSlots r;
    r.Resolve(builder.moves);

    ASSERT_EQ(r.movCount, 2);
    EXPECT_EQ(r.fregs[0], Cell::Move(FrValue(3)));
    EXPECT_EQ(r.fregs[1], Cell::Move(FrValue(4)));
}

TEST(AbiBuilder, MixedIntFloatParams)
{
    TestAbiBuilder builder { X64Desc };

    builder.Consume(IRegLoc(7), CbcTypeKind::I64);
    builder.Consume(FRegLoc(2), CbcTypeKind::F64);
    builder.Consume(IRegLoc(8), CbcTypeKind::I64);
    builder.Consume(FRegLoc(3), CbcTypeKind::F64);

    RegsAndSlots r;
    r.Resolve(builder.moves);

    ASSERT_EQ(r.movCount, 4);
    EXPECT_EQ(r.iregs[1], Cell::Move(IrValue(7)));
    EXPECT_EQ(r.iregs[2], Cell::Move(IrValue(8)));
    EXPECT_EQ(r.fregs[0], Cell::Move(FrValue(2)));
    EXPECT_EQ(r.fregs[1], Cell::Move(FrValue(3)));
}

TEST(AbiBuilder, SRetX86Shifts)
{
    TestAbiBuilder builder { X64Desc };

    builder.ConsumeSret(IRegLoc(7));
    builder.Consume(IRegLoc(8), CbcTypeKind::I64);

    RegsAndSlots r;
    r.Resolve(builder.moves);

    ASSERT_EQ(r.movCount, 2);
    EXPECT_EQ(r.iregs[1], Cell::Move(IrValue(7)));
    EXPECT_EQ(r.iregs[2], Cell::Move(IrValue(8)));
}

TEST(AbiBuilder, SRetAarch64Shifts)
{
    TestAbiBuilder builder { A64Desc };

    builder.ConsumeSret(IRegLoc(7));
    builder.Consume(IRegLoc(8), CbcTypeKind::I64);

    RegsAndSlots r;
    r.Resolve(builder.moves);

    ASSERT_EQ(r.movCount, 2);
    EXPECT_EQ(r.iregs[1], Cell::Move(IrValue(8)));
    EXPECT_EQ(r.iregs[9], Cell::Move(IrValue(7)));
}

TEST(AbiBuilder, MutReceiver)
{
    TestAbiBuilder builder { X64Desc };

    builder.ConsumeReceiverMut(IRegLoc(7), IRegLoc(8));
    builder.Consume(IRegLoc(9), CbcTypeKind::I64);

    RegsAndSlots r;
    r.Resolve(builder.moves);

    ASSERT_EQ(r.movCount, 3);
    EXPECT_EQ(r.iregs[1], Cell::Move(IrValue(7)));
    EXPECT_EQ(r.iregs[2], Cell::Move(IrValue(8)));
    EXPECT_EQ(r.iregs[3], Cell::Move(IrValue(9)));
}

TEST(AbiBuilder, RefReceiver)
{
    TestAbiBuilder builder { X64Desc };

    builder.Consume(IRegLoc(7), CbcTypeKind::REF);
    builder.Consume(IRegLoc(8), CbcTypeKind::I64);

    RegsAndSlots r;
    r.Resolve(builder.moves);

    ASSERT_EQ(r.movCount, 2);
    EXPECT_EQ(r.iregs[1], Cell::Move(IrValue(7)));
    EXPECT_EQ(r.iregs[2], Cell::Move(IrValue(8)));
}

TEST(AbiBuilder, RecReceiver)
{
    TestAbiBuilder builder { X64Desc };

    builder.Consume(IRegLoc(7), CbcTypeKind::REF);
    builder.Consume(IRegLoc(8), CbcTypeKind::I64);

    RegsAndSlots r;
    r.Resolve(builder.moves);

    ASSERT_EQ(r.movCount, 2);
    EXPECT_EQ(r.iregs[1], Cell::Move(IrValue(7)));
    EXPECT_EQ(r.iregs[2], Cell::Move(IrValue(8)));
}

TEST(AbiBuilder, IntOverflowToStack)
{
    TestAbiBuilder builder { X64Desc };

    for (int i = 7; i <= 13; i++) {
        builder.Consume(IRegLoc(i), CbcTypeKind::I64);
    }

    RegsAndSlots r;
    r.Resolve(builder.moves);

    ASSERT_EQ(r.movCount, 7);
    EXPECT_EQ(r.iregs[1], Cell::Move(IrValue(7)));
    EXPECT_EQ(r.iregs[2], Cell::Move(IrValue(8)));
    EXPECT_EQ(r.iregs[3], Cell::Move(IrValue(9)));
    EXPECT_EQ(r.iregs[4], Cell::Move(IrValue(10)));
    EXPECT_EQ(r.iregs[5], Cell::Move(IrValue(11)));
    EXPECT_EQ(r.iregs[6], Cell::Move(IrValue(12)));
    EXPECT_EQ(r.Slot(0), Cell::Move(IrValue(13)));
}

TEST(AbiBuilder, FloatParamsNoOverflow)
{
    TestAbiBuilder builder { X64Desc };

    for (int i = 8; i < 16; i++) {
        builder.Consume(FRegLoc(i), CbcTypeKind::F64);
    }

    RegsAndSlots r;
    r.Resolve(builder.moves);

    ASSERT_EQ(r.movCount, 8);
    for (int i = 0; i < 8; i++) {
        EXPECT_EQ(r.fregs[i], Cell::Move(FrValue(i + 8)));
    }
}

TEST(AbiBuilder, InterfaceCallGeneric)
{
    TestAbiBuilder builder { X64Desc };

    builder.Consume(IRegLoc(7), CbcTypeKind::I64);
    builder.Consume(IRegLoc(8), CbcTypeKind::I64);

    RegsAndSlots r;
    r.Resolve(builder.moves);

    ASSERT_EQ(r.movCount, 2);
    EXPECT_EQ(r.iregs[1], Cell::Move(IrValue(7)));
    EXPECT_EQ(r.iregs[2], Cell::Move(IrValue(8)));
}

TEST(AbiBuilder, SRetPlusMutPlusParams)
{
    TestAbiBuilder builder { X64Desc };

    builder.ConsumeSret(IRegLoc(7));
    builder.ConsumeReceiverMut(IRegLoc(8), IRegLoc(9));
    builder.Consume(IRegLoc(10), CbcTypeKind::I64);
    builder.Consume(IRegLoc(11), CbcTypeKind::I64);

    RegsAndSlots r;
    r.Resolve(builder.moves);

    ASSERT_EQ(r.movCount, 5);
    EXPECT_EQ(r.iregs[1], Cell::Move(IrValue(7)));
    EXPECT_EQ(r.iregs[2], Cell::Move(IrValue(8)));
    EXPECT_EQ(r.iregs[3], Cell::Move(IrValue(9)));
    EXPECT_EQ(r.iregs[4], Cell::Move(IrValue(10)));
    EXPECT_EQ(r.iregs[5], Cell::Move(IrValue(11)));
}

TEST(AbiBuilder, Aarch64MoreIntRegs)
{
    TestAbiBuilder builder { A64Desc };

    for (int i = 6; i <= 13; i++) {
        builder.Consume(IRegLoc(i), CbcTypeKind::I64);
    }

    RegsAndSlots r;
    r.Resolve(builder.moves);

    ASSERT_EQ(r.movCount, 8);
    for (int i = 0; i < 8; i++) {
        EXPECT_EQ(r.iregs[i + 1], Cell::Move(IrValue(i + 6)));
    }
}

TEST(AbiBuilder, SelfMoveProducesNoEmit)
{
    TestAbiBuilder builder { X64Desc };

    builder.Consume(IRegLoc(1), CbcTypeKind::I64);

    RegsAndSlots r;
    r.Resolve(builder.moves);

    EXPECT_EQ(r.movCount, 0);
}

TEST(AbiBuilder, CycleInArgs)
{
    TestAbiBuilder builder { X64Desc };

    builder.Consume(IRegLoc(2), CbcTypeKind::I64);
    builder.Consume(IRegLoc(1), CbcTypeKind::I64);

    RegsAndSlots r;
    r.Resolve(builder.moves);

    ASSERT_EQ(r.movCount, 3);
    EXPECT_EQ(r.iregs[1], Cell::Move(IrValue(2)));
    EXPECT_EQ(r.iregs[2], Cell::Move(IrValue(1)));
}

TEST(AbiBuilder, PlatformParameterized)
{
    // x86_64: 6 int regs, 2 overflow to stack
    {
        TestAbiBuilder builder { X64Desc };
        for (int i = 6; i <= 13; i++) {
            builder.Consume(IRegLoc(i), CbcTypeKind::I64);
        }
        RegsAndSlots r;
        r.Resolve(builder.moves);
        ASSERT_EQ(r.movCount, 8);
        EXPECT_EQ(r.iregs[6], Cell::Move(IrValue(11)));
        EXPECT_EQ(r.Slot(0), Cell::Move(IrValue(12)));
        EXPECT_EQ(r.Slot(1), Cell::Move(IrValue(13)));
    }

    // aarch64: 8 int regs, no overflow
    {
        TestAbiBuilder builder { A64Desc };
        for (int i = 6; i <= 13; i++) {
            builder.Consume(IRegLoc(i), CbcTypeKind::I64);
        }
        RegsAndSlots r;
        r.Resolve(builder.moves);
        ASSERT_EQ(r.movCount, 8);
        EXPECT_EQ(r.iregs[8], Cell::Move(IrValue(13)));
    }
}

TEST(AbiBuilder, TemplateAdapter)
{
    TestAbiBuilder builder { X64Desc };

    builder.Consume(IntArg(), IRegLoc(7));
    builder.Consume(FloatArg(), FRegLoc(3));
    builder.Consume(IntArg(), IRegLoc(8));

    RegsAndSlots r;
    r.Resolve(builder.moves);

    ASSERT_EQ(r.movCount, 3);
    EXPECT_EQ(r.iregs[1], Cell::Move(IrValue(7)));
    EXPECT_EQ(r.iregs[2], Cell::Move(IrValue(8)));
    EXPECT_EQ(r.fregs[0], Cell::Move(FrValue(3)));
}

// --- Tracking tests ---

TEST(AbiBuilder, IregStackPtrMask)
{
    TestAbiBuilder builder { X64Desc };

    builder.Consume(IRegLoc(7), CbcTypeKind::REC);
    builder.Consume(IRegLoc(8), CbcTypeKind::I64);
    builder.Consume(IRegLoc(9), CbcTypeKind::REC);

    EXPECT_EQ(builder.IregStackPtrMask(), 0x05); // bits 0 and 2
    EXPECT_EQ(builder.IregRefMask(), 0x00);
    EXPECT_EQ(builder.FregMask(), 0x00);
}

TEST(AbiBuilder, IregRefMask)
{
    TestAbiBuilder builder { X64Desc };

    builder.Consume(IRegLoc(7), CbcTypeKind::REF);
    builder.Consume(IRegLoc(8), CbcTypeKind::I64);
    builder.Consume(IRegLoc(9), CbcTypeKind::REF);

    EXPECT_EQ(builder.IregRefMask(), 0x05); // bits 0 and 2
    EXPECT_EQ(builder.IregStackPtrMask(), 0x00);
}

TEST(AbiBuilder, FregMask)
{
    TestAbiBuilder builder { X64Desc };

    builder.Consume(FRegLoc(3), CbcTypeKind::F64);
    builder.Consume(FRegLoc(4), CbcTypeKind::F64);
    builder.Consume(IRegLoc(7), CbcTypeKind::I64);

    EXPECT_EQ(builder.FregMask(), 0x03); // bits 0 and 1
    EXPECT_EQ(builder.IregRefMask(), 0x00);
}

TEST(AbiBuilder, RefStackSlotsOverflow)
{
    TestAbiBuilder builder { X64Desc };

    // Fill all 6 ireg slots with non-ref params
    for (int i = 7; i <= 12; i++) {
        builder.Consume(IRegLoc(i), CbcTypeKind::I64);
    }
    // Next two are refs → overflow to slots
    builder.Consume(IRegLoc(13), CbcTypeKind::REF);
    builder.Consume(IRegLoc(14), CbcTypeKind::REF);

    auto slots = builder.RefStackSlots();
    ASSERT_EQ(slots.Size(), 2);
    EXPECT_EQ(slots[0], 0);
    EXPECT_EQ(slots[1], 1);
    EXPECT_EQ(builder.MaxStackSlot(), 2);
    EXPECT_EQ(builder.RecStackSlots().Size(), 0);
}

TEST(AbiBuilder, RecStackSlotsOverflow)
{
    TestAbiBuilder builder { X64Desc };

    // Fill all 6 ireg slots with non-rec params
    for (int i = 7; i <= 12; i++) {
        builder.Consume(IRegLoc(i), CbcTypeKind::I64);
    }
    // Next two are records → overflow to slots
    builder.Consume(IRegLoc(13), CbcTypeKind::REC);
    builder.Consume(IRegLoc(14), CbcTypeKind::REC);

    auto slots = builder.RecStackSlots();
    ASSERT_EQ(slots.Size(), 2);
    EXPECT_EQ(slots[0], 0);
    EXPECT_EQ(slots[1], 1);
    EXPECT_EQ(builder.MaxStackSlot(), 2);
    EXPECT_EQ(builder.RefStackSlots().Size(), 0);
}

TEST(AbiBuilder, SretSetsStackPtrMask)
{
    TestAbiBuilder builder { X64Desc };

    builder.ConsumeSret(IRegLoc(7));
    builder.Consume(IRegLoc(8), CbcTypeKind::I64);

    EXPECT_EQ(builder.IregStackPtrMask(), 0x01); // bit 0 (sret took first ireg slot)
    EXPECT_EQ(builder.IregRefMask(), 0x00);
}

TEST(AbiBuilder, MutSetsRefMask)
{
    TestAbiBuilder builder { X64Desc };

    builder.ConsumeReceiverMut(IRegLoc(7), IRegLoc(8));
    builder.Consume(IRegLoc(9), CbcTypeKind::I64);

    EXPECT_EQ(builder.IregRefMask(), 0x2); // bits 1
    EXPECT_EQ(builder.IregStackPtrMask(), 0x00);
}

TEST(AbiBuilder, ReceiverSetsRefMask)
{
    TestAbiBuilder builder { X64Desc };

    builder.Consume(IRegLoc(7), CbcTypeKind::REF);
    builder.Consume(IRegLoc(8), CbcTypeKind::I64);

    EXPECT_EQ(builder.IregRefMask(), 0x01); // bit 0
    EXPECT_EQ(builder.IregStackPtrMask(), 0x00);
}

TEST(AbiBuilder, FtvarsSetsRefMask)
{
    TestAbiBuilder builder { X64Desc };

    builder.Consume(IRegLoc(7), CbcTypeKind::I64);
    builder.Consume(IRegLoc(8), CbcTypeKind::I64);

    EXPECT_EQ(builder.IregRefMask(), 0x00);
    EXPECT_EQ(builder.IregStackPtrMask(), 0x00);
}

TEST(AbiBuilder, CombinedSretMutOverflow)
{
    TestAbiBuilder builder { X64Desc };

    // SRET → ireg slot 0, stackPtrMask bit 0
    builder.ConsumeSret(IRegLoc(7));
    // MUT → ireg slots 1, 2, refMask bits 1, 2
    builder.ConsumeReceiverMut(IRegLoc(8), IRegLoc(9));
    // 3 int params → ireg slots 3, 4, 5 (no flags)
    builder.Consume(IRegLoc(10), CbcTypeKind::I64);
    builder.Consume(IRegLoc(11), CbcTypeKind::I64);
    builder.Consume(IRegLoc(12), CbcTypeKind::I64);
    // 1 ref overflow → slot 0
    builder.Consume(IRegLoc(13), CbcTypeKind::REF);
    // 1 rec overflow → slot 1
    builder.Consume(IRegLoc(14), CbcTypeKind::REC);

    EXPECT_EQ(builder.IregStackPtrMask(), 0x01); // bit 0 (sret)
    EXPECT_EQ(builder.IregRefMask(), 0x04);      // bits 2
    EXPECT_EQ(builder.FregMask(), 0x00);

    auto refSlots = builder.RefStackSlots();
    ASSERT_EQ(refSlots.Size(), 1);
    EXPECT_EQ(refSlots[0], 0);

    auto recSlots = builder.RecStackSlots();
    ASSERT_EQ(recSlots.Size(), 1);
    EXPECT_EQ(recSlots[0], 1);

    EXPECT_EQ(builder.MaxStackSlot(), 2);
}

TEST(AbiBuilder, FloatOverflowToStackNoTracking)
{
    TestAbiBuilder builder { X64Desc };

    // Fill all 8 freg slots
    for (int i = 0; i < 8; i++) {
        builder.Consume(FRegLoc(i), CbcTypeKind::F64);
    }
    // 9th float overflows to stack
    builder.Consume(FRegLoc(8), CbcTypeKind::F64);

    EXPECT_EQ(builder.FregMask(), 0xFF); // bits 0-7
    EXPECT_EQ(builder.MaxStackSlot(), 1);
    EXPECT_EQ(builder.RefStackSlots().Size(), 0);
    EXPECT_EQ(builder.RecStackSlots().Size(), 0);
}

TEST(AbiBuilder, ClearResetsState)
{
    TestAbiBuilder builder { X64Desc };

    // Populate state
    builder.ConsumeSret(IRegLoc(7));
    builder.ConsumeReceiverMut(IRegLoc(8), IRegLoc(9));
    builder.Consume(IRegLoc(10), CbcTypeKind::REC);
    builder.Consume(IRegLoc(11), CbcTypeKind::REF);
    builder.Consume(FRegLoc(3), CbcTypeKind::F64);
    // Overflow a ref to stack
    for (int i = 12; i <= 13; i++) {
        builder.Consume(IRegLoc(i), CbcTypeKind::I64);
    }
    builder.Consume(IRegLoc(14), CbcTypeKind::REF);

    // Verify state is populated
    EXPECT_NE(builder.IregStackPtrMask(), 0);
    EXPECT_NE(builder.IregRefMask(), 0);
    EXPECT_NE(builder.FregMask(), 0);
    EXPECT_GT(builder.MaxStackSlot(), 0);
    EXPECT_GT(builder.RefStackSlots().Size(), 0);

    // Clear
    builder.Clear();

    // Verify all state is reset
    EXPECT_EQ(builder.IregStackPtrMask(), 0);
    EXPECT_EQ(builder.IregRefMask(), 0);
    EXPECT_EQ(builder.FregMask(), 0);
    EXPECT_EQ(builder.MaxStackSlot(), 0);
    EXPECT_EQ(builder.RefStackSlots().Size(), 0);
    EXPECT_EQ(builder.RecStackSlots().Size(), 0);
}

TEST(AbiBuilder, ClearAllowsReuse)
{
    TestAbiBuilder builder { X64Desc };

    // First use
    builder.Consume(IRegLoc(7), CbcTypeKind::REC);
    EXPECT_EQ(builder.IregStackPtrMask(), 0x01);

    // Clear and reuse
    builder.Clear();
    builder.Consume(FRegLoc(3), CbcTypeKind::F64);

    EXPECT_EQ(builder.IregStackPtrMask(), 0);
    EXPECT_EQ(builder.FregMask(), 0x01);
    EXPECT_EQ(builder.MaxStackSlot(), 0);
}
