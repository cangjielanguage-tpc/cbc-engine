#include "runtime_metadata.h"

#include "cbc/frame.h"
#include "interpreter/function_handle.h"

#include <algorithm>
#include <unordered_set>

namespace Cbc::Inlining {
namespace {

using Interpretation::ExecBytecodeInfo;
using Interpretation::GCPositionalInfo;
using Interpretation::Resource;
using Interpretation::StackCallSite;
using Interpretation::StackPtrsPositionalInfo;

void ShiftSlot(Resource& resource, uint32_t slotShift)
{
    if (!resource.IsReg()) {
        resource.idx += slotShift;
    }
}

// Rebase local stack slots. Outgoing argument slots keep their physical-frame indices.
void ShiftGCSlots(GCPositionalInfo& map, uint32_t slotShift)
{
    for (auto& slot : map.untypedRefSlots) {
        slot += slotShift;
    }
    for (auto& level : map.levels) {
        for (auto& [base, derived] : level.mutPairs) {
            ShiftSlot(base, slotShift);
            ShiftSlot(derived, slotShift);
        }
    }
}

bool FitsArgumentArea(const Interpretation::StackArgArea& area, uint32_t limit)
{
    if (area.baseOffset < 0 || static_cast<uint32_t>(area.baseOffset) >= limit) {
        return false;
    }
    const auto slotCount = (limit - area.baseOffset) / STACK_SLOT_SIZE;
    const auto fits = [slotCount](uint32_t slot) { return slot < slotCount; };
    return std::all_of(area.refSlots.begin(), area.refSlots.end(), fits) &&
           std::all_of(area.recSlots.begin(), area.recSlots.end(), fits);
}

bool ShiftArgumentAreas(GCPositionalInfo& map, uint32_t scratchSize, uint32_t dynamicSize, uint32_t shift)
{
    for (auto& area : map.stackArgAreas) {
        const bool scratch = area.baseOffset < static_cast<int32_t>(scratchSize);
        if (!FitsArgumentArea(area, scratch ? scratchSize : dynamicSize)) {
            return false;
        }
        if (!scratch) {
            area.baseOffset += static_cast<int32_t>(shift);
        }
    }
    return true;
}

using StackPointerLevels = Utils::Vector<Utils::Vector<Resource>>;

void ShiftStackPointerSlots(StackPointerLevels& levels, uint32_t slotShift)
{
    for (auto& resources : levels) {
        for (auto& resource : resources) {
            ShiftSlot(resource, slotShift);
        }
    }
}

std::optional<GCPositionalInfo> BuildInlineGCPoint(
    GCPositionalInfo map, const GCPositionalInfo& callerRoots, const PreparedInlineSite& site,
    uint32_t callerByteShift
)
{
    const auto calleeByteShift = site.placement.gcSlotByteShift;
    // Map the original position through the body edits, then place it after the inline entry code.
    const auto position    = RelocateRewrittenPosition(map.rewrittenPos, site.body.edits);
    ASSERTION(position.has_value(), "Callee state point must be on an instruction boundary");
    map.rewrittenPos = site.bodyStart + *position;
    ShiftGCSlots(map, calleeByteShift / STACK_SLOT_SIZE);

    // Include callee's active inserts, callee itself, and the caller's active inserts.
    for (auto& offset : map.inlineRefOffsets) {
        offset += calleeByteShift;
    }
    for (auto offset : site.callee->gcInfo.refOffsets) {
        map.inlineRefOffsets.PushBack(offset + calleeByteShift);
    }
    for (auto offset : callerRoots.inlineRefOffsets) {
        map.inlineRefOffsets.PushBack(offset + callerByteShift);
    }

    if (!ShiftArgumentAreas(
            map, site.calleeScratchSize, site.callee->frameSize - site.callee->staticFrameSize, site.calleeArgumentShift
        )) {
        return std::nullopt;
    }
    for (const auto& area : callerRoots.stackArgAreas) {
        map.stackArgAreas.PushBack(area);
    }

    // Both logical frames are live here and their roots are now expressed in the same frame.
    auto levels = callerRoots.levels;
    for (auto& level : map.levels) {
        levels.PushBack(std::move(level));
    }
    map.levels = std::move(levels);
    for (auto slot : callerRoots.untypedRefSlots) {
        map.untypedRefSlots.PushBack(slot);
    }
    return map;
}

template <typename Iterator>
void AppendInlineStackPointerPoint(
    Interpretation::StackPtrsInfo& stackPtrsInfo, const StackPointerLevels& callerStackPtrs,
    Iterator& calleeStackMap, Iterator end, uint32_t oldPosition, const GCPositionalInfo& gcPoint,
    uint32_t calleeSlotShift
)
{
    // Pair the callee's sparse stack pointer map with its GC map by the original RT position.
    auto stackPtrs = callerStackPtrs;
    while (calleeStackMap != end && calleeStackMap->rewrittenPos < oldPosition) {
        ASSERTION(calleeStackMap->Empty(), "Nonempty callee stack pointer map has no matching GC map");
        ++calleeStackMap;
    }
    const bool hasCalleeStackMap =
        calleeStackMap != end && calleeStackMap->rewrittenPos == oldPosition;
    if (hasCalleeStackMap) {
        auto calleeStackPtrs = calleeStackMap->resourcesByLevel;
        ShiftStackPointerSlots(calleeStackPtrs, calleeSlotShift);
        for (auto& resources : calleeStackPtrs) {
            stackPtrs.PushBack(std::move(resources));
        }
        ++calleeStackMap;
    }
    stackPtrs.Resize(gcPoint.levels.Size());
    StackPtrsPositionalInfo stackMap { gcPoint.rewrittenPos, std::move(stackPtrs) };
    if (hasCalleeStackMap || !stackMap.Empty()) {
        stackPtrsInfo.positionalInfo.PushBack(std::move(stackMap));
    }
}

// Merge the caller's call-site roots and stack pointers into each callee
// statepoint, preserving logical register levels while relocating stack slots and RT positions.
// Typed fields of active inline frames are recorded in each resulting map.
bool AppendInlineStatePoints(
    Interpretation::GcInfo& gcInfo,
    Interpretation::StackPtrsInfo& stackPtrsInfo,
    const ExecBytecodeInfo& caller,
    const PreparedInlineSite& site,
    const ExpandedFrameLayout& layout,
    const ArgumentLayout& arguments
)
{
    const auto& callee = *site.callee;
    if (callee.gcInfo.positionalInfo.Empty()) {
        return true;
    }

    // The map after the replaced call describes the caller resources live across the inline body.
    const auto callEnd     = site.oldEnd;
    const auto& callerMaps = caller.gcInfo.positionalInfo;
    const auto callerMap   = std::find_if(callerMaps.begin(), callerMaps.end(), [callEnd](const auto& map) {
        return map.rewrittenPos == callEnd;
    });
    if (callerMap == callerMaps.end()) {
        return false;
    }

    // Caller slots move relative to the expanded static bottom. Callee slots
    // use the distance from that bottom to their assigned inline area.
    const auto callerSlotShift = layout.inlineAreaGrowth / STACK_SLOT_SIZE;
    const auto calleeSlotShift = site.placement.gcSlotByteShift / STACK_SLOT_SIZE;
    auto callerRoots           = *callerMap;
    ShiftGCSlots(callerRoots, callerSlotShift);
    if (!ShiftArgumentAreas(callerRoots, arguments.oldScratchSize, arguments.oldDynamicSize, arguments.callerShift)) {
        return false;
    }
    for (auto& area : callerRoots.stackArgAreas) {
        if (static_cast<uint32_t>(area.baseOffset) < arguments.scratchSize) {
            if (!site.incomingArgBase || !FitsArgumentArea(area, site.stackCall->argumentSize)) {
                return false;
            }
            area.baseOffset += *site.incomingArgBase;
        }
    }

    // Rebase slots only. Runtime walkers resolve registers through inline entry saves.
    const auto& callerStackMaps = caller.stackPtrsInfo.positionalInfo;
    const auto callerStackMap =
        std::find_if(callerStackMaps.begin(), callerStackMaps.end(), [callEnd](const auto& map) {
            return map.rewrittenPos == callEnd;
        });
    StackPointerLevels callerStackPtrs;
    if (callerStackMap != callerStackMaps.end()) {
        callerStackPtrs = callerStackMap->resourcesByLevel;
        ShiftStackPointerSlots(callerStackPtrs, callerSlotShift);
    }
    callerStackPtrs.Resize(callerRoots.levels.Size());

    const auto& calleeStackMaps = callee.stackPtrsInfo.positionalInfo;
    auto calleeStackMap         = calleeStackMaps.begin();
    for (const auto& calleePoint : callee.gcInfo.positionalInfo) {
        auto map = BuildInlineGCPoint(calleePoint, callerRoots, site, layout.inlineAreaGrowth);
        if (!map) {
            return false;
        }
        AppendInlineStackPointerPoint(
            stackPtrsInfo,
            callerStackPtrs,
            calleeStackMap,
            calleeStackMaps.end(),
            calleePoint.rewrittenPos,
            *map,
            calleeSlotShift
        );
        gcInfo.positionalInfo.PushBack(std::move(*map));
    }
    return true;
}

// Map an old RT position through the edits. Metadata must not point inside a replacement.
void RelocateMetadataPosition(uint32_t& position, const std::vector<RewrittenCodeEdit>& edits)
{
    auto relocated = RelocateRewrittenPosition(position, edits);
    ASSERTION(relocated.has_value(), "Runtime metadata points inside a replaced call instruction");
    position = *relocated;
}

void RelocateSourcePositions(
    std::vector<std::pair<uint32_t, uint32_t>>& positions, const std::vector<RewrittenCodeEdit>& edits, uint32_t base
)
{
    for (auto& entry : positions) {
        RelocateMetadataPosition(entry.first, edits);
        entry.first += base;
    }
}

// Resolve each call in the source context before attaching it to the relocated tree.
InlineContext BuildInlineContext(
    const ExecBytecodeInfo& source,
    const InlineContext& callerContext,
    const ExpandedFrameLayout& layout,
    const PreparedSites& prepared,
    const AssembledBytecode& assembled
)
{
    const auto& sites = prepared.sites;
    const auto& arguments = prepared.arguments;
    auto context = callerContext;
    context.Relocate(assembled.edits, 0);
    context.ShiftSaveOffsets(layout.callerSlotShift);
    context.ShiftArgumentBases(arguments.callerShift);
    context.inlineArgumentSize = arguments.inlineSize;
    for (const auto& site : sites) {
        const auto& placement = site.placement;
        const auto begin     = site.bodyStart;
        const auto end       = static_cast<uint32_t>(begin + site.body.bytecode.Size());
        auto sourcePositions = site.callee->bcPositionsForExceptions;
        RelocateSourcePositions(sourcePositions, site.body.edits, begin);
        auto children = *site.calleeContext;
        children.Relocate(site.body.edits, begin);
        children.ShiftSaveOffsets(placement.frameShift);
        children.ShiftArgumentBases(site.calleeArgumentShift);
        context.AttachSubtree(
            InlineFrame {
                .begin           = begin,
                .end             = end,
                .callee          = site.callee->ownerFuh,
                .calleeVersion   = site.callee->version,
                .parent          = callerContext.FindOwner(site.oldBegin),
                .callerCbcOffset = site.callerCbcOffset,
                .callerSourcePos = callerContext.FindSourcePosition(source, site.oldEnd),
                .offsetsIndex    = site.callee->offsetsIndex.RelocateRewrittenOffsets(site.body.edits, begin),
                .sourcePositions = std::move(sourcePositions),
                .saves           = {
                    .iRegSaveOffsets = { placement.iRegSaveOffsets.begin(), placement.iRegSaveOffsets.end() },
                    .fRegSaveOffsets = { placement.fRegSaveOffsets.begin(), placement.fRegSaveOffsets.end() },
                },
                .incomingArgBase = site.incomingArgBase,
            },
            std::move(children)
        );
    }
    return context;
}

Interpretation::InlineInfo BuildInlineInfo(const RelocatedMetadata& metadata)
{
    Interpretation::InlineInfo inlineInfo;
    inlineInfo.positionalInfo.reserve(metadata.gcInfo.positionalInfo.Size());
    for (const auto& map : metadata.gcInfo.positionalInfo) {
        Interpretation::InlinePositionalInfo point { .rewrittenPos = map.rewrittenPos };
        auto owner = map.rewrittenPos == 0 ? std::nullopt : metadata.inlineContext.FindOwner(map.rewrittenPos - 1);
        while (owner) {
            const auto& frame = metadata.inlineContext.Get(*owner);
            point.saves.push_back(frame.saves);
            owner = frame.parent;
        }
        inlineInfo.positionalInfo.push_back(std::move(point));
    }
    return inlineInfo;
}

// Deduplicate by physical location, following the same save chain as stack expansion.
void DeduplicateStackPointerMaps(
    Interpretation::StackPtrsInfo& stackPtrsInfo, const Interpretation::InlineInfo& inlineInfo, uint32_t staticFrameSize
)
{
    auto point = inlineInfo.positionalInfo.begin();
    for (auto& map : stackPtrsInfo.positionalInfo) {
        while (point != inlineInfo.positionalInfo.end() && point->rewrittenPos < map.rewrittenPos) {
            ++point;
        }
        const auto levelCount = map.resourcesByLevel.Size();
        if (levelCount <= 1) {
            continue;
        }
        ASSERT(point != inlineInfo.positionalInfo.end() && point->rewrittenPos == map.rewrittenPos &&
               point->saves.size() == levelCount - 1);
        uint32_t registerLocations[IReg::COUNT_ISA_ONLY];
        for (uint32_t reg = 0; reg < IReg::COUNT_ISA_ONLY; ++reg) {
            registerLocations[reg] = reg;
        }
        std::unordered_set<uint32_t> seen;
        for (size_t depth = 0; depth < levelCount; ++depth) {
            auto& resources = map.resourcesByLevel[levelCount - 1 - depth];
            if (!resources.Empty()) {
                const auto end = std::remove_if(resources.begin(), resources.end(), [&](Resource resource) {
                    const auto key = resource.IsReg() ? registerLocations[resource.idx] : resource.idx;
                    return !seen.insert(key).second;
                });
                resources.Resize(end - resources.begin());
            }
            if (depth + 1 < levelCount) {
                const auto& offsets = point->saves[depth].iRegSaveOffsets;
                for (size_t reg = 0; reg < offsets.size(); ++reg) {
                    if (offsets[reg] != 0) {
                        const auto offset = static_cast<int64_t>(staticFrameSize) + offsets[reg];
                        ASSERT(reg < IReg::COUNT_ISA_ONLY && offset >= 0 && offset % STACK_SLOT_SIZE == 0);
                        registerLocations[reg] = IReg::COUNT_ISA_ONLY + offset / STACK_SLOT_SIZE;
                    }
                }
            }
        }
    }

}

} // namespace

// Build metadata for the assembled caller, replacing removed call statepoints
// with merged inline maps and relocating the surviving positions and resources.
std::optional<RelocatedMetadata> RelocateMetadata(
    const ExecBytecodeInfo& source,
    const InlineContext& callerContext,
    const ExpandedFrameLayout& layout,
    const PreparedSites& prepared,
    const AssembledBytecode& assembled
)
{
    const auto& sites = prepared.sites;
    const auto& arguments = prepared.arguments;
    const auto slotShift = layout.inlineAreaGrowth / STACK_SLOT_SIZE;

    Interpretation::GcInfo gcInfo;
    Interpretation::StackPtrsInfo stackPtrsInfo;
    for (const auto& site : sites) {
        if (!AppendInlineStatePoints(gcInfo, stackPtrsInfo, source, site, layout, arguments)) {
            return std::nullopt;
        }
    }

    // Skip the original return-position maps for replaced calls. Each inline
    // body's statepoint maps already include the caller state at its call site.
    const auto wasRemovedCall = [&](uint32_t position) {
        return std::any_of(sites.begin(), sites.end(), [position](const auto& site) {
            return site.oldEnd == position;
        });
    };

    // Append the caller's GC reference offsets. The inline area below the caller's
    // slots increases their byte offsets from the bottom of the static frame.
    for (auto offset : source.gcInfo.refOffsets) {
        gcInfo.refOffsets.PushBack(offset + layout.inlineAreaGrowth);
    }

    // Relocate the remaining caller GC maps and sort them together with the inline maps.
    for (auto info : source.gcInfo.positionalInfo) {
        if (wasRemovedCall(info.rewrittenPos)) {
            continue;
        }
        RelocateMetadataPosition(info.rewrittenPos, assembled.edits);
        ShiftGCSlots(info, slotShift);
        if (!ShiftArgumentAreas(info, arguments.oldScratchSize, arguments.oldDynamicSize, arguments.callerShift)) {
            return std::nullopt;
        }
        for (auto& offset : info.inlineRefOffsets) {
            offset += layout.inlineAreaGrowth;
        }
        gcInfo.positionalInfo.PushBack(std::move(info));
    }
    std::sort(gcInfo.positionalInfo.begin(), gcInfo.positionalInfo.end(), [](const auto& lhs, const auto& rhs) {
        return lhs.rewrittenPos < rhs.rewrittenPos;
    });

    // Relocate stack pointer maps the same way. ShiftSlot preserves register indices.
    for (auto info : source.stackPtrsInfo.positionalInfo) {
        if (wasRemovedCall(info.rewrittenPos)) {
            continue;
        }
        RelocateMetadataPosition(info.rewrittenPos, assembled.edits);
        for (auto& resources : info.resourcesByLevel) {
            for (auto& resource : resources) {
                ShiftSlot(resource, slotShift);
            }
        }
        stackPtrsInfo.positionalInfo.PushBack(std::move(info));
    }
    std::sort(
        stackPtrsInfo.positionalInfo.begin(),
        stackPtrsInfo.positionalInfo.end(),
        [](const auto& lhs, const auto& rhs) { return lhs.rewrittenPos < rhs.rewrittenPos; }
    );

    // Relocate the RT keys of source positions used for stack traces.
    auto bcPositionsForExceptions = source.bcPositionsForExceptions;
    RelocateSourcePositions(bcPositionsForExceptions, assembled.edits, 0);

    std::vector<StackCallSite> stackCallSites;
    const auto appendCall = [&](StackCallSite call, const auto& edits, uint32_t base) {
        RelocateMetadataPosition(call.setupBegin, edits);
        RelocateMetadataPosition(call.callPos, edits);
        call.setupBegin += base;
        call.callPos += base;
        stackCallSites.push_back(call);
    };
    for (const auto& call : source.stackCallSites) {
        if (std::none_of(sites.begin(), sites.end(), [&](const auto& site) { return site.stackCall == &call; })) {
            appendCall(call, assembled.edits, 0);
        }
    }
    for (const auto& site : sites) {
        for (const auto& call : site.callee->stackCallSites) {
            appendCall(call, site.body.edits, site.bodyStart);
        }
    }
    std::sort(stackCallSites.begin(), stackCallSites.end(), [](const auto& lhs, const auto& rhs) {
        return lhs.callPos < rhs.callPos;
    });

    RelocatedMetadata metadata {
        .gcInfo                   = std::move(gcInfo),
        .stackPtrsInfo            = std::move(stackPtrsInfo),
        .bcPositionsForExceptions = std::move(bcPositionsForExceptions),
        .inlineContext            = BuildInlineContext(source, callerContext, layout, prepared, assembled),
        .offsetsIndex             = source.offsetsIndex.RelocateRewrittenOffsets(assembled.edits),
        .stackCallSites            = std::move(stackCallSites),
    };
    std::vector<Interpretation::InlineTraceFrame> traceFrames;
    traceFrames.reserve(metadata.inlineContext.Size());
    for (size_t i = 0; i < metadata.inlineContext.Size(); ++i) {
        const auto& frame = metadata.inlineContext.Get(i);
        traceFrames.push_back({
            .begin = frame.begin,
            .end = frame.end,
            .function = frame.callee,
            .parent = frame.parent,
            .callerSourcePos = frame.callerSourcePos,
            .sourcePositions = frame.sourcePositions,
        });
    }

    metadata.traceFrames = std::move(traceFrames);
    metadata.inlineInfo = BuildInlineInfo(metadata);
    DeduplicateStackPointerMaps(metadata.stackPtrsInfo, metadata.inlineInfo, layout.staticFrameSize);
    return metadata;
}

} // namespace Cbc::Inlining
