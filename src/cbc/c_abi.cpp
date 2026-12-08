#include "c_abi.h"

#include "engine/terms.h"
#include "platforms.h"
#include "resolution/resolution.h"
#include "utils/assertion.h"
#include "utils/misc.h"

#include <algorithm>

namespace Cbc {

static CbcTypeKind PieceKind(uint32_t size, bool isFloat)
{
    if (isFloat) {
        return size <= 2 ? CbcTypeKind::F16 : (size <= 4 ? CbcTypeKind::F32 : CbcTypeKind::F64);
    }
    if (size > 4) {
        return CbcTypeKind::I64;
    }
    if (size > 2) {
        return CbcTypeKind::I32;
    }
    return size == 2 ? CbcTypeKind::U16 : CbcTypeKind::U8;
}

static CAbiStructPlan ClassifySysV(Utils::Span<const CAbiField> fields, uint32_t size)
{
    CAbiStructPlan plan { CAbiPassBy::EMPTY, {} };
    if (size == 0) {
        return plan;
    }

    if (size > 16) {
        plan.passBy = CAbiPassBy::STACK;
        return plan;
    }

    plan.passBy = CAbiPassBy::REGS;
    for (uint32_t lo = 0; lo < size; lo += 8) {
        uint32_t hi   = std::min(lo + 8, size);
        bool allFloat = true;
        // Check that all fields of current piece are FP.
        for (const auto& f : fields) {
            uint32_t end = f.offset + f.size;
            if (end <= lo || f.offset >= hi) {
                // Field is not in current piece.
                continue;
            }
            ASSERTION(f.offset >= lo && end <= hi, "field is between two pieces");
            allFloat = allFloat && f.isFloat;
        }
        plan.pieces.PushBack(CAbiPiece { lo, PieceKind(hi - lo, allFloat) });
    }
    return plan;
}

static CAbiStructPlan ClassifyAAPCS64(Utils::Span<const CAbiField> fields, uint32_t size)
{
    CAbiStructPlan plan { CAbiPassBy::EMPTY, {} };
    if (size == 0) {
        return plan;
    }

    // HFA/HVA: 1-4 homogeneous floating-point fields.
    bool hfa = fields.Size() >= 1 && fields.Size() <= 4;
    if (hfa) {
        uint8_t elemSize = fields[0].size;
        hfa              = elemSize == 2 || elemSize == 4 || elemSize == 8;
        for (const auto& f : fields) {
            hfa = hfa && f.isFloat && f.size == elemSize;
        }
    }
    if (hfa) {
        plan.passBy = CAbiPassBy::REGS;
        plan.hfaElementSize = fields[0].size;
        for (const auto& f : fields) {
            // One FP reg for each element.
            plan.pieces.PushBack(CAbiPiece { f.offset, PieceKind(f.size, true) });
        }
        return plan;
    }

    if (size > 16) {
        // Too big, pass a pointer to a caller-made copy.
        plan.passBy = CAbiPassBy::REF;
    } else {
        // Pass by integer arg regs.
        plan.passBy = CAbiPassBy::REGS;
        for (uint32_t lo = 0; lo < size; lo += 8) {
            // Divide struct into 8-byte pieces.
            plan.pieces.PushBack(CAbiPiece { lo, PieceKind(std::min<uint32_t>(8, size - lo), false) });
        }
    }
    return plan;
}

static CAbiStructPlan ClassifyDarwinAArch64(Utils::Span<const CAbiField> fields, uint32_t size)
{
    return ClassifyAAPCS64(fields, size);
}

CAbiStructPlan ClassifyCAbiStruct(
    CAbi abi,
    Utils::Span<const CAbiField> fields,
    uint32_t size,
    bool isVarArg,
    bool onlyOnStackVarargs,
    int freeIRegs,
    int freeFRegs,
    bool ret
)
{
    CAbiStructPlan plan;
    switch (abi) {
        case CAbi::SYSV:           plan = ClassifySysV(fields, size); break;
        case CAbi::AAPCS64:        plan = ClassifyAAPCS64(fields, size); break;
        case CAbi::DARWIN_AARCH64: plan = ClassifyDarwinAArch64(fields, size); break;
        default:                   FATAL("unknown C ABI"); return plan;
    }

    if (plan.passBy == CAbiPassBy::REGS) {
        int needIRegs = 0;
        int needFRegs = 0;
        for (const auto& piece : plan.pieces) {
            (IsFloat(piece.kind) ? needFRegs : needIRegs)++;
        }

        if (ret) {
            ASSERT(needIRegs <= freeIRegs);
            ASSERT(needFRegs <= freeFRegs);
            return plan;
        }

        if ((isVarArg && onlyOnStackVarargs) || needIRegs > freeIRegs || needFRegs > freeFRegs) {
            plan.passBy = CAbiPassBy::STACK;
            plan.pieces.Clear();
        }
    }
    return plan;
}

template <Platform p> static constexpr std::pair<int, int> RetBudgetFromTraits()
{
    return { static_cast<int>(std::size(PlatformTraits<p>::RET_IREGS)),
             static_cast<int>(std::size(PlatformTraits<p>::RET_FREGS)) };
}

static std::pair<int, int> RetBudgetFor(CAbi abi)
{
    switch (abi) {
        case CAbi::SYSV:           return RetBudgetFromTraits<Platform::LINUX_X64>();
        case CAbi::AAPCS64:        return RetBudgetFromTraits<Platform::LINUX_AARCH64>();
        case CAbi::DARWIN_AARCH64: return RetBudgetFromTraits<Platform::DARWIN_AARCH64>();
    }
    FATAL("unknown C ABI");
}

CAbiStructPlan ClassifyCAbiStructRet(CAbi abi, Utils::Span<const CAbiField> fields, uint32_t size)
{
    auto [iRegs, fRegs] = RetBudgetFor(abi);
    return ClassifyCAbiStruct(abi, fields, size, false, false, iRegs, fRegs, true);
}

// Fills `fields` argument with collected leaf fields info.
bool FlattenCAbiFields(
    Resolution::Resolver& resolver, Engine::Term term, uint32_t base, Utils::Vector<CAbiField>& fields
)
{
    if (term.GetKind() == Engine::TermKind::VARRAY) {
        auto elem = term.Subterm(0);
        UNWRAP_OPT_B(elemSize, resolver.fieldManager->GetAlignedFlatSize(elem));
        for (uint32_t i = 0; i < Engine::VArrayTermId(term).GetNum(); ++i) {
            if (!FlattenCAbiFields(resolver, elem, base + i * elemSize, fields)) {
                return false;
            }
        }
        return true;
    }

    if (!term.IsRecord()) {
        UNWRAP_OPT_B(size, resolver.fieldManager->GetFlatSize(term));
        fields.PushBack(CAbiField { base, static_cast<uint8_t>(size), term.IsFloat() });
        return true;
    }

    auto* layout = resolver.fieldManager->GetLayout(term);
    if (!layout) {
        return false;
    }
    for (const auto& entry : layout->Fields()) {
        UNWRAP_OPT_B(offset, entry.offset);
        if (!FlattenCAbiFields(resolver, entry.fieldType, offset + base, fields)) {
            return false;
        }
    }
    return true;
}

} // namespace Cbc
