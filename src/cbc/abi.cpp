#include "abi.h"

namespace Cbc {

AbiAssigner::AbiAssigner(const PlatformDescription& desc) : desc(desc), iargIdx(0), fargIdx(0), stackBytes(0) {}

static uint32_t StackArgSize(CbcTypeKind kind, bool compact)
{
    if (!compact) {
        return STACK_SLOT_SIZE;
    }
    switch (kind) {
        case CbcTypeKind::U8:
        case CbcTypeKind::I8:
        case CbcTypeKind::BOOL: return 1;
        case CbcTypeKind::F16:
        case CbcTypeKind::U16:
        case CbcTypeKind::I16:  return 2;
        case CbcTypeKind::U32:
        case CbcTypeKind::I32:
        case CbcTypeKind::F32:  return 4;
        default:                return STACK_SLOT_SIZE;
    }
}

int AbiAssigner::AlignStackCursor(uint32_t align)
{
    stackBytes = static_cast<int>(MathUtils::AlignUp(static_cast<uint32_t>(stackBytes), align));
    return stackBytes;
}

Location AbiAssigner::Consume(CbcTypeKind kind)
{
    if (IsFloat(kind) && fargIdx < desc.fregHeadArea.Size()) {
        return Location::FReg(desc.fregHeadArea[fargIdx++]);
    }
    if (!IsFloat(kind) && iargIdx < desc.iregHeadArea.Size()) {
        return Location::IReg(desc.iregHeadArea[iargIdx++]);
    }
    auto size = StackArgSize(kind, desc.compactStackSlots);
    return Location::Stack(ConsumeStackBytes(size, size));
}

Location AbiAssigner::ConsumeVarArg(CbcTypeKind kind)
{
    if (desc.onlyOnStackVarargs) {
        // Varargs always occupy a whole slot, never compacted.
        return Location::Stack(ConsumeStackBytes(STACK_SLOT_SIZE, STACK_SLOT_SIZE));
    }
    return Consume(kind);
}

Location AbiAssigner::ConsumeSret()
{
    if (desc.sretShifts) {
        return Consume(CbcTypeKind::REC);
    }
    return Location::IReg(static_cast<IReg::Value>(desc.sretIrIdx));
}

} // namespace Cbc
