#pragma once

#include "interpreter/code.h"
#include "interpreter/ectype.h"
#include "runtimesupport/runtime.h"
#include "utils/function.h"
#include "utils/logger.h"
#include "utils/rt_logger.h"

#include <bitset>
#include <cstdint>
#ifdef CBC_ENGINE_ENABLE_INLINER
#include <algorithm>
#endif

namespace GCSupport {

using Placeholder = uintptr_t*;

class RegistersTable {
    using IReg = Cbc::IReg;

public:
    RegistersTable(Interpretation::Ectype* ectype);

    void VisitAliveRegs(std::bitset<ECTYPE_IREGS_COUNT> aliveRegsMap, Utils::Function<void(Placeholder)> visitor);

    void UpdateRegLocations(Interpretation::NonVolatileRegs savedRegs, Placeholder calleeSavedRegsEnd);

    Placeholder GetRegLocation(IReg reg) { return regLocationMap[reg.Raw()]; }

    void UpdateRegLocation(IReg reg, Placeholder newPlace) { regLocationMap[reg.Raw()] = newPlace; }

private:
    Placeholder regLocationMap[IReg::COUNT];
};

Placeholder GetResourceLocation(Interpretation::Resource resource, uint8_t* slotsStartAddr, RegistersTable* regTable);

#ifdef CBC_ENGINE_ENABLE_INLINER
// Walk a copy so independent visits can start from the innermost level.
// The result describes register locations at the outermost logical level.
template <typename Visitor>
RegistersTable VisitLogicalRegisterLevels(
    const Interpretation::InlineInfo& info, uint32_t position, size_t levelCount,
    uint8_t* frameTop, RegistersTable table, Visitor visit
)
{
    const auto point = std::lower_bound(info.positionalInfo.begin(), info.positionalInfo.end(), position,
        [](const auto& entry, uint32_t pos) { return entry.rewrittenPos < pos; });
    ASSERTION(levelCount != 0 &&
              (levelCount == 1 || (point != info.positionalInfo.end() && point->rewrittenPos == position &&
                                  point->saves.size() == levelCount - 1)),
              "Missing inline register saves for GC levels");
    for (size_t depth = 0; depth < levelCount; ++depth) {
        const auto level = levelCount - 1 - depth;
        visit(level, &table);
        if (level != 0) {
            const auto& offsets = point->saves[depth].iRegSaveOffsets;
            for (size_t reg = 0; reg < offsets.size(); ++reg) {
                if (offsets[reg] != 0) {
                    table.UpdateRegLocation(Cbc::IReg::From(reg), reinterpret_cast<Placeholder>(frameTop + offsets[reg]));
                }
            }
        }
    }
    return table;
}

#endif
} // namespace GCSupport
