#include "runtime_inliner.h"

#include "cbc/emitter/emitter.h"
#include "cbc/frame.h"
#include "cbc/offsets_index.h"
#include "inlining/inline_plan.h"
#include "inlining/runtime_bytecode.h"
#include "inlining/runtime_frame.h"
#include "interpreter/function_handle.h"
#include "interpreter/literals.h"
#include "utils/assertion.h"
#include "utils/heap.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Cbc {

bool promoteCallerSaves = true;

namespace {

using Interpretation::ExecBytecodeInfo;
using Interpretation::GCPositionalInfo;
using Interpretation::Resource;
using Interpretation::StackPtrsPositionalInfo;

struct PreparedInlineSite {
    const ExecBytecodeInfo* callee;
    std::shared_ptr<const InlineContext> calleeContext;
    uint32_t oldBegin;
    uint32_t oldEnd;
    uint32_t callerCbcOffset;
    RelocatedInlineBody body;
    Utils::Vector<uint8_t> entryCode;
    Utils::Vector<uint8_t> restoreCode;
};

struct PreparedSites {
    std::vector<PreparedInlineSite> sites;
    std::vector<Interpretation::Literal> literals;
};

struct AssembledBytecode {
    Utils::Vector<uint8_t> bytecode;
    std::vector<RewrittenCodeEdit> edits;
    std::vector<uint32_t> inlineStarts; // Offsets in the new bytecode, in call-site order.
};

struct RelocatedMetadata {
    Interpretation::GcInfo gcInfo;
    Interpretation::StackPtrsInfo stackPtrsInfo;
    std::vector<std::pair<uint32_t, uint32_t>> bcPositionsForExceptions;
    InlineContext inlineContext;
    InstructionOffsetsIndex offsetsIndex;
};

struct PreparedInlining {
    const ExecBytecodeInfo* source;
    ExpandedFrameLayout frameLayout;
    uint16_t savedIMask;
    uint16_t savedFMask;
    Utils::Vector<uint8_t> bytecode;
    std::vector<Interpretation::Literal> literals;
    RelocatedMetadata metadata;
    std::vector<Interpretation::InlineTraceFrame> traceFrames;
};

struct InlineFrameCode {
    Utils::Vector<uint8_t> entry;
    Utils::Vector<uint8_t> restore;
};

// Emit register saves and restores for the assigned slots. Initialize the
// inline locals before the new logical frame becomes visible to GC.
// Initialize TAIL_REG to the caller's outgoing argument area when required.
InlineFrameCode MakeInlineFrameCode(const InlineFramePlacement& placement, bool hasTailReg)
{
    Emitter::Emitter entry;
    Emitter::Emitter restore;
    for (uint32_t index = 0; index < placement.iRegSaveOffsets.size(); ++index) {
        const auto offset = placement.iRegSaveOffsets[index];
        if (offset != 0) {
            const auto reg = IReg::From(index);
            entry.StoreFrame(Format::StoreAccessKind::ST_64, reg, offset);
            restore.LoadFrame(Format::LoadAccessKind::LD_64, reg, offset);
        }
    }
    for (uint32_t index = 0; index < placement.fRegSaveOffsets.size(); ++index) {
        const auto offset = placement.fRegSaveOffsets[index];
        if (offset != 0) {
            const auto reg = FReg::From(index);
            entry.StoreFrame(Format::StoreAccessKind::ST_F64, reg, offset);
            restore.LoadFrame(Format::LoadAccessKind::LD_F64, reg, offset);
        }
    }

    if (placement.localsSize != 0) {
        entry.ZeroFrame(placement.localsOffset, placement.localsSize);
    }
    if (hasTailReg) {
        entry.LeaStackParam(IReg::TAIL_REG, 0);
    }
    return { entry.FinishWithoutFixups(), restore.FinishWithoutFixups() };
}

// Revalidate the planned call site and callee version, then prepare the relocated
// body and its entry and restore code to replace the original call.
std::optional<PreparedInlineSite> PrepareSite(
    const InlineCallSite& site,
    const ExecBytecodeInfo& caller,
    const InlineContext& callerContext,
    const RuntimeInliner& inliner,
    const std::vector<RuntimeInstruction>& callerInstructions,
    const InlineFramePlacement& placement,
    uint32_t literalBase,
    std::vector<Interpretation::Literal>& literals
)
{
    const auto instruction = std::lower_bound(
        callerInstructions.begin(),
        callerInstructions.end(),
        site.runtimeCallSiteOffset,
        [](const auto& candidate, uint32_t offset) { return candidate.offset < offset; }
    );
    if (instruction == callerInstructions.end() || instruction->offset != site.runtimeCallSiteOffset ||
        instruction->opcode != RT::Opcode::DIRECT_CALL_2I) {
        return std::nullopt;
    }
    const auto cbcOffset = callerContext.FindContainingCbcOffset(caller, site.runtimeCallSiteOffset);
    if (!cbcOffset.has_value() || cbcOffset.value() != site.cbcCallSiteOffset || site.calleeFuh == nullptr) {
        return std::nullopt;
    }

    auto* const callerEnd = caller.code.bytecode + caller.code.bytecodeSize;
    auto* const callStart = caller.code.bytecode + site.runtimeCallSiteOffset;
    Decoder::ByteReader reader(callStart, caller.code.bytecode, callerEnd);
    const auto call    = RT::B3xi12::Decode(reader);
    const auto literal = caller.code.literals->at(call.xi12.imm12).uintptr;
    if (literal != reinterpret_cast<uintptr_t>(site.calleeFuh)) {
        return std::nullopt;
    }

    auto* callee        = site.expectedCalleeBytecode;
    auto* currentCallee = site.calleeFuh->bytecode.load();
    if (currentCallee != callee || callee->version != site.expectedCalleeVersion ||
        callee->ownerFuh != site.calleeFuh ||
        (callee->abiInfo.hasTailReg && caller.frameSize == caller.staticFrameSize)) {
        return std::nullopt;
    }
    auto calleeContext = inliner.GetContext(*callee);
    if (!calleeContext) {
        return std::nullopt;
    }
    const auto calleeInstructions = DecodeRuntimeBytecode(callee->code);
    if (!IsSupportedBody(callee->code, calleeInstructions) || !HasSupportedInlineGC(*callee)) {
        return std::nullopt;
    }
    auto body = RelocateInlineBody(callee->code, calleeInstructions, placement.frameShift, literalBase, literals);
    if (!body.has_value()) {
        return std::nullopt;
    }

    auto frameCode = MakeInlineFrameCode(placement, callee->abiInfo.hasTailReg);
    return PreparedInlineSite {
        .callee          = callee,
        .calleeContext   = std::move(calleeContext),
        .oldBegin        = site.runtimeCallSiteOffset,
        .oldEnd          = site.runtimeCallSiteOffset + instruction->size,
        .callerCbcOffset = *cbcOffset,
        .body            = std::move(*body),
        .entryCode       = std::move(frameCode.entry),
        .restoreCode     = std::move(frameCode.restore),
    };
}

// Copy a source table into the working vector if it fits the RT literal budget.
bool AppendLiteralTable(std::vector<Interpretation::Literal>& literals, const Interpretation::LiteralTable& table)
{
    const auto base = literals.size();
    const auto size = table.size();
    if (size > RT::LIT_TABLE_SIZE - base) {
        return false;
    }
    if (size != 0) {
        literals.resize(base + size);
        std::memcpy(literals.data() + base, table._table, size * Interpretation::LITERAL_SIZE);
    }
    return true;
}

// Keep caller literal indices at base zero and reuse each callee table's assigned
// base across call sites. Prepare the replacements in call-site order.
std::optional<PreparedSites> PrepareSites(
    const InlinePlan& plan,
    const ExecBytecodeInfo& source,
    const InlineContext& callerContext,
    const RuntimeInliner& inliner,
    const std::vector<RuntimeInstruction>& instructions,
    const InlineFramePlan& framePlan
)
{
    PreparedSites prepared;
    prepared.sites.reserve(plan.callSites.size());
    if (!AppendLiteralTable(prepared.literals, *source.code.literals)) {
        return std::nullopt;
    }
    std::unordered_map<const Interpretation::LiteralTable*, uint32_t> literalBases { { source.code.literals, 0 } };

    uint32_t previousEnd = 0;
    for (size_t i = 0; i < plan.callSites.size(); ++i) {
        const auto& site     = plan.callSites[i];
        const auto* table    = site.expectedCalleeBytecode->code.literals;
        uint32_t literalBase = 0;
        if (table->size() != 0) {
            const auto [base, inserted] =
                literalBases.try_emplace(table, static_cast<uint32_t>(prepared.literals.size()));
            if (inserted && !AppendLiteralTable(prepared.literals, *table)) {
                return std::nullopt;
            }
            literalBase = base->second;
        }

        auto insertion = PrepareSite(
            site, source, callerContext, inliner, instructions, framePlan.placements[i], literalBase, prepared.literals
        );
        if (!insertion.has_value() || insertion->oldBegin < previousEnd) {
            return std::nullopt;
        }
        previousEnd = insertion->oldEnd;
        prepared.sites.push_back(std::move(*insertion));
    }
    return prepared;
}

// Splice the prepared sites into the caller and record their new starts and size
// edits. Use the edits to patch the original caller's branches after assembly.
std::optional<AssembledBytecode> EmitBytecode(
    const Interpretation::Code& source,
    const std::vector<RuntimeInstruction>& instructions,
    const std::vector<PreparedInlineSite>& sites,
    uint32_t callerSlotShift,
    std::vector<Interpretation::Literal>& literals
)
{
    AssembledBytecode assembled;
    assembled.edits.reserve(sites.size());
    assembled.inlineStarts.reserve(sites.size());
    Emitter::Segment output;
    auto append = [&](const uint8_t* bytes, size_t size) {
        for (size_t i = 0; i < size; ++i) {
            output.AddW8(bytes[i]);
        }
    };
    auto site = sites.begin();
    for (const auto& instruction : instructions) {
        const auto begin      = output.Pos();
        const bool inlineCall = site != sites.end() && site->oldBegin == instruction.offset;
        const auto maxSize = inlineCall ? static_cast<uint64_t>(site->entryCode.Size()) + site->body.bytecode.Size() +
                                              site->restoreCode.Size()
                                        : static_cast<uint64_t>(instruction.size) + (callerSlotShift != 0 ? 3 : 0);
        if (maxSize >= static_cast<uint64_t>(std::numeric_limits<int32_t>::max() - begin)) {
            return std::nullopt;
        }
        if (inlineCall) {
            assembled.inlineStarts.push_back(static_cast<uint32_t>(begin));
            append(site->entryCode.Data(), site->entryCode.Size());
            append(site->body.bytecode.Data(), site->body.bytecode.Size());
            append(site->restoreCode.Data(), site->restoreCode.Size());
            ++site;
        } else if (callerSlotShift != 0) {
            EmitRelocatedInstruction(output, source, instruction, callerSlotShift, 0);
        } else {
            append(source.bytecode + instruction.offset, instruction.size);
        }
        const auto size = static_cast<uint32_t>(output.Pos() - begin);
        if (inlineCall || size != instruction.size) {
            assembled.edits.push_back({ instruction.offset, instruction.offset + instruction.size, size });
        }
    }
    ASSERT(site == sites.end());
    const auto branchPatches = PrepareBranchPatches(source, instructions, assembled.edits, 0, literals);
    if (!branchPatches.has_value()) {
        return std::nullopt;
    }
    assembled.bytecode = output.Finish();
    ApplyBranchPatches(assembled.bytecode.Data(), assembled.bytecode.Size(), *branchPatches);
    return assembled;
}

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

using StackPointerLevels = Utils::Vector<Utils::Vector<Resource>>;

void ShiftStackPointerSlots(StackPointerLevels& levels, uint32_t slotShift)
{
    for (auto& resources : levels) {
        for (auto& resource : resources) {
            ShiftSlot(resource, slotShift);
        }
    }
}

GCPositionalInfo BuildInlineGCPoint(
    GCPositionalInfo map, const GCPositionalInfo& callerRoots, const PreparedInlineSite& site,
    const InlineFramePlacement& placement, uint32_t callerByteShift, uint32_t bodyStart
)
{
    // Map the original position through the body edits, then place it after the inline entry code.
    const auto position    = RelocateRewrittenPosition(map.rewrittenPos, site.body.edits);
    ASSERTION(position.has_value(), "Callee state point must be on an instruction boundary");
    map.rewrittenPos = bodyStart + *position;
    ShiftGCSlots(map, placement.gcSlotByteShift / STACK_SLOT_SIZE);

    // Include callee's active inserts, callee itself, and the caller's active inserts.
    for (auto& offset : map.inlineRefOffsets) {
        offset += placement.gcSlotByteShift;
    }
    for (auto offset : site.callee->gcInfo.refOffsets) {
        map.inlineRefOffsets.PushBack(offset + placement.gcSlotByteShift);
    }
    for (auto offset : callerRoots.inlineRefOffsets) {
        map.inlineRefOffsets.PushBack(offset + callerByteShift);
    }

    // The caller's outgoing arguments are the callee's incoming arguments.
    // Their ABI slot indices are still relative to the physical frame bottom.
    map.stackArgAreas = callerRoots.stackArgAreas;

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
    const InlineFramePlacement& placement,
    uint32_t inlineStart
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
    if (callerMap == callerMaps.end() ||
        (!callee.abiInfo.hasTailReg &&
         (!callerMap->stackArgAreas[0].refSlots.Empty() || !callerMap->stackArgAreas[0].recSlots.Empty()))) {
        return false;
    }

    // Caller slots move relative to the expanded static bottom. Callee slots
    // use the distance from that bottom to their assigned inline area.
    const auto callerSlotShift = layout.inlineAreaGrowth / STACK_SLOT_SIZE;
    const auto calleeSlotShift = placement.gcSlotByteShift / STACK_SLOT_SIZE;
    auto callerRoots           = *callerMap;
    ShiftGCSlots(callerRoots, callerSlotShift);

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
    const auto bodyStart        = inlineStart + site.entryCode.Size();
    for (const auto& calleePoint : callee.gcInfo.positionalInfo) {
        auto map = BuildInlineGCPoint(calleePoint, callerRoots, site, placement, layout.inlineAreaGrowth, bodyStart);
        AppendInlineStackPointerPoint(
            stackPtrsInfo,
            callerStackPtrs,
            calleeStackMap,
            calleeStackMaps.end(),
            calleePoint.rewrittenPos,
            map,
            calleeSlotShift
        );
        gcInfo.positionalInfo.PushBack(std::move(map));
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
    const InlineFramePlan& framePlan,
    const std::vector<PreparedInlineSite>& sites,
    const AssembledBytecode& assembled
)
{
    auto context = callerContext;
    context.Relocate(assembled.edits, 0);
    context.ShiftSaveOffsets(framePlan.layout.callerSlotShift);
    for (size_t i = 0; i < sites.size(); ++i) {
        const auto& site     = sites[i];
        const auto& placement = framePlan.placements[i];
        const auto begin     = static_cast<uint32_t>(assembled.inlineStarts[i] + site.entryCode.Size());
        const auto end       = static_cast<uint32_t>(begin + site.body.bytecode.Size());
        auto sourcePositions = site.callee->bcPositionsForExceptions;
        RelocateSourcePositions(sourcePositions, site.body.edits, begin);
        auto children = *site.calleeContext;
        children.Relocate(site.body.edits, begin);
        children.ShiftSaveOffsets(placement.frameShift);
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
                .iRegSaveOffsets = { placement.iRegSaveOffsets.begin(), placement.iRegSaveOffsets.end() },
                .fRegSaveOffsets = { placement.fRegSaveOffsets.begin(), placement.fRegSaveOffsets.end() },
            },
            std::move(children)
        );
    }
    return context;
}

// Build metadata for the assembled caller, replacing removed call statepoints
// with merged inline maps and relocating the surviving positions and resources.
std::optional<RelocatedMetadata> RelocateMetadata(
    const ExecBytecodeInfo& source,
    const InlineContext& callerContext,
    const InlineFramePlan& framePlan,
    const std::vector<PreparedInlineSite>& sites,
    const AssembledBytecode& assembled
)
{
    const auto& layout   = framePlan.layout;
    const auto slotShift = layout.inlineAreaGrowth / STACK_SLOT_SIZE;

    Interpretation::GcInfo gcInfo;
    Interpretation::StackPtrsInfo stackPtrsInfo;
    for (size_t i = 0; i < sites.size(); ++i) {
        if (!AppendInlineStatePoints(
                gcInfo, stackPtrsInfo, source, sites[i], layout, framePlan.placements[i], assembled.inlineStarts[i]
            )) {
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

    return RelocatedMetadata {
        .gcInfo                   = std::move(gcInfo),
        .stackPtrsInfo            = std::move(stackPtrsInfo),
        .bcPositionsForExceptions = std::move(bcPositionsForExceptions),
        .inlineContext            = BuildInlineContext(source, callerContext, framePlan, sites, assembled),
        .offsetsIndex             = source.offsetsIndex.RelocateRewrittenOffsets(assembled.edits),
    };
}

// Check the plan against the current caller, lay out inline frames, and prepare
// the replacement bytecode, literal entries, and metadata for Rebuild.
std::optional<PreparedInlining> PrepareInlining(const InlinePlan& plan, const RuntimeInliner& inliner)
{
    if (plan.callerFuh == nullptr || plan.callSites.empty()) {
        return std::nullopt;
    }

    auto* source        = plan.expectedBytecode;
    auto* currentCaller = plan.callerFuh->bytecode.load();
    if (source == nullptr || currentCaller != source || source->version != plan.expectedVersion ||
        source->ownerFuh != plan.callerFuh || source->code.bytecodeSize >= std::numeric_limits<int32_t>::max()) {
        return std::nullopt;
    }

    const auto callerContext = inliner.GetContext(*source);
    if (!callerContext) {
        return std::nullopt;
    }
    const auto framePlan = PlanInlineFrames(*source, *callerContext, plan.callSites);
    if (!framePlan.has_value()) {
        return std::nullopt;
    }
    const auto instructions = DecodeRuntimeBytecode(source->code);
    auto sites              = PrepareSites(plan, *source, *callerContext, inliner, instructions, *framePlan);
    if (!sites.has_value()) {
        return std::nullopt;
    }
    auto assembled =
        EmitBytecode(source->code, instructions, sites->sites, framePlan->layout.callerSlotShift, sites->literals);
    if (!assembled.has_value()) {
        return std::nullopt;
    }
    auto metadata = RelocateMetadata(*source, *callerContext, *framePlan, sites->sites, *assembled);
    if (!metadata.has_value()) {
        return std::nullopt;
    }

    std::vector<Interpretation::InlineTraceFrame> traceFrames;
    traceFrames.reserve(metadata->inlineContext.Size());
    for (size_t i = 0; i < metadata->inlineContext.Size(); ++i) {
        const auto& frame = metadata->inlineContext.Get(i);
        traceFrames.push_back({
            .begin = frame.begin,
            .end = frame.end,
            .function = frame.callee,
            .parent = frame.parent,
            .callerSourcePos = frame.callerSourcePos,
            .sourcePositions = frame.sourcePositions,
        });
    }

    return PreparedInlining {
        .source      = source,
        .frameLayout = framePlan->layout,
        .savedIMask  = framePlan->savedIMask,
        .savedFMask  = framePlan->savedFMask,
        .bytecode    = std::move(assembled->bytecode),
        .literals    = std::move(sites->literals),
        .metadata    = std::move(*metadata),
        .traceFrames = std::move(traceFrames),
    };
}

// Copy the merged entries into a heap-allocated LiteralTable for the new Code.
// The working vector is destroyed when Rebuild returns, and old code keeps its table.
Interpretation::LiteralTable* CloneLiterals(const std::vector<Interpretation::Literal>& literals, Memory::Heap& heap)
{
    const auto byteSize       = literals.size() * Interpretation::LITERAL_SIZE;
    const auto allocationSize = sizeof(Interpretation::LiteralTable) + byteSize;
    auto* clone =
        static_cast<Interpretation::LiteralTable*>(heap.Allocate(allocationSize, alignof(Interpretation::LiteralTable))
        );
    clone->_byteSize = byteSize;
    if (byteSize != 0) {
        std::memcpy(clone->_table, literals.data(), byteSize);
    }
    return clone;
}

} // namespace

std::shared_ptr<const InlineContext> RuntimeInliner::GetContext(const ExecBytecodeInfo& bytecode) const
{
    if (bytecode.version == 0) {
        static const auto empty = std::make_shared<const InlineContext>();
        return empty;
    }

    std::lock_guard guard(mutex);
    const auto found = contexts.find(bytecode.ownerFuh);
    if (found == contexts.end() || found->second.bytecode != &bytecode) {
        return nullptr;
    }
    return found->second.context;
}

void RuntimeInliner::PublishContext(const ExecBytecodeInfo& bytecode, InlineContext context)
{
    ASSERT(bytecode.ownerFuh != nullptr && bytecode.version != 0);
    auto snapshot = std::make_shared<const InlineContext>(std::move(context));
    std::lock_guard guard(mutex);
    contexts.insert_or_assign(bytecode.ownerFuh, PublishedContext { &bytecode, std::move(snapshot) });
}

namespace {

Interpretation::InlineInfo BuildInlineInfo(const RelocatedMetadata& metadata)
{
    Interpretation::InlineInfo inlineInfo;
    inlineInfo.positionalInfo.reserve(metadata.gcInfo.positionalInfo.Size());
    for (const auto& map : metadata.gcInfo.positionalInfo) {
        Interpretation::InlinePositionalInfo point { .rewrittenPos = map.rewrittenPos };
        auto owner = map.rewrittenPos == 0 ? std::nullopt : metadata.inlineContext.FindOwner(map.rewrittenPos - 1);
        while (owner) {
            const auto& frame = metadata.inlineContext.Get(*owner);
            point.saves.push_back({ frame.iRegSaveOffsets, frame.fRegSaveOffsets });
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

std::optional<RebuiltBytecode> RuntimeInliner::Rebuild(const InlinePlan& plan, Memory::Heap& heap) const
{
    auto prepared = PrepareInlining(plan, *this);
    if (!prepared.has_value()) {
        return std::nullopt;
    }

    auto* source            = prepared->source;
    const auto bytecodeSize = prepared->bytecode.Size();
    auto* newBytecode       = static_cast<uint8_t*>(heap.Allocate(bytecodeSize, alignof(uint8_t)));
    if (bytecodeSize != 0) {
        std::memcpy(newBytecode, prepared->bytecode.Data(), bytecodeSize);
    }
    auto& metadata = prepared->metadata;
    auto* literals = CloneLiterals(prepared->literals, heap);

    auto inlineInfo = BuildInlineInfo(metadata);
    DeduplicateStackPointerMaps(metadata.stackPtrsInfo, inlineInfo, prepared->frameLayout.staticFrameSize);

    auto bytecode = ExecBytecodeInfo {
        .code =
            Interpretation::Code {
                .bytecodeSize = bytecodeSize,
                .bytecode     = newBytecode,
                .literals     = literals,
            },
        .savedIRegs               = Interpretation::NonVolatileRegs(prepared->savedIMask),
        .savedFRegs               = Interpretation::NonVolatileRegs(prepared->savedFMask),
        .frameSize                = prepared->frameLayout.frameSize,
        .staticFrameSize          = prepared->frameLayout.staticFrameSize,
        .untypedSlotCount         = source->untypedSlotCount,
        .abiInfo                  = source->abiInfo,
        .gcInfo                   = std::move(metadata.gcInfo),
        .stackPtrsInfo            = std::move(metadata.stackPtrsInfo),
        .offsetsIndex             = std::move(metadata.offsetsIndex),
        .bcPositionsForExceptions = std::move(metadata.bcPositionsForExceptions),
        .inlineTraceFrames        = std::move(prepared->traceFrames),
        .inlineInfo               = std::move(inlineInfo),
        .inlineAreaSize           = prepared->frameLayout.inlineAreaSize,
        .version                  = source->version,
        .ownerFuh                 = source->ownerFuh,
    };
    return RebuiltBytecode { std::move(bytecode), std::move(metadata.inlineContext) };
}

} // namespace Cbc
