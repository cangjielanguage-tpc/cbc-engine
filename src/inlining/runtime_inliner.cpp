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
#include <vector>

namespace Cbc {

bool promoteCallerSaves = true;

namespace {

using Interpretation::ExecBytecodeInfo;
using Interpretation::GCPositionalInfo;
using Interpretation::InlineContext;
using Interpretation::InlineFrame;
using Interpretation::Resource;
using Interpretation::StackPtrsPositionalInfo;

struct PreparedInlineSite {
    const ExecBytecodeInfo* callee;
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
    const auto cbcOffset = caller.FindContainingCbcOffset(site.runtimeCallSiteOffset);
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

        auto insertion =
            PrepareSite(site, source, instructions, framePlan.placements[i], literalBase, prepared.literals);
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
    for (auto& [base, derived] : map.mutPairs) {
        ShiftSlot(base, slotShift);
        ShiftSlot(derived, slotShift);
    }
}

// Convert an entry save offset from the frame top to a static-frame slot index.
uint32_t SavedRegisterSlot(const ExpandedFrameLayout& layout, const InlineFramePlacement& placement, uint32_t reg)
{
    const int64_t offset = static_cast<int64_t>(layout.staticFrameSize) + placement.iRegSaveOffsets[reg];
    ASSERT(offset >= 0 && offset % STACK_SLOT_SIZE == 0);
    return static_cast<uint32_t>(offset / STACK_SLOT_SIZE);
}

void MoveSpilledResource(Resource& resource, const ExpandedFrameLayout& layout, const InlineFramePlacement& placement)
{
    if (resource.IsReg() && placement.iRegSaveOffsets[resource.idx] != 0) {
        resource.idx = IReg::COUNT_ISA_ONLY + SavedRegisterSlot(layout, placement, resource.idx);
    }
}

// Merge the caller's call-site roots and stack pointers into each callee
// statepoint, accounting for entry saves and both frame and bytecode relocation.
// Typed fields are tracked separately in the inline context.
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
        for (const auto& stackMap : callee.stackPtrsInfo.positionalInfo) {
            ASSERTION(stackMap.resources.Empty(), "Nonempty callee stack pointer map has no matching GC map");
        }
        return true;
    }

    // The map after the replaced call describes the caller resources live across the inline body.
    const auto callEnd     = site.oldEnd;
    const auto& callerMaps = caller.gcInfo.positionalInfo;
    const auto callerMap   = std::find_if(callerMaps.begin(), callerMaps.end(), [callEnd](const auto& map) {
        return map.rewrittenPos == callEnd;
    });
    if (callerMap == callerMaps.end() ||
        (!callee.abiInfo.hasTailReg && (!callerMap->paramRefSlots.Empty() || !callerMap->paramRecSlots.Empty()))) {
        return false;
    }

    // Caller slots move relative to the expanded static bottom. Callee slots
    // use the distance from that bottom to their assigned inline area.
    const auto callerSlotShift = layout.inlineAreaGrowth / STACK_SLOT_SIZE;
    const auto calleeSlotShift = placement.gcSlotByteShift / STACK_SLOT_SIZE;
    auto callerRoots           = *callerMap;
    ShiftGCSlots(callerRoots, callerSlotShift);

    // If the inline entry saves a caller register, its old value is live in the
    // save slot while the callee can use the register for its own value.
    for (uint32_t reg = 0; reg < IReg::COUNT; ++reg) {
        const auto bit = 1U << reg;
        if ((callerRoots.regMask & bit) != 0 && placement.iRegSaveOffsets[reg] != 0) {
            callerRoots.regMask &= ~bit;
            callerRoots.untypedRefSlots.PushBack(SavedRegisterSlot(layout, placement, reg));
        }
    }
    for (auto& [base, derived] : callerRoots.mutPairs) {
        MoveSpilledResource(base, layout, placement);
        MoveSpilledResource(derived, layout, placement);
    }

    // Stack pointer maps are sparse. When present at the call site, their
    // resources use the same local-slot and register-save adjustments.
    const auto& callerStackMaps = caller.stackPtrsInfo.positionalInfo;
    const auto callerStackMap =
        std::find_if(callerStackMaps.begin(), callerStackMaps.end(), [callEnd](const auto& map) {
            return map.rewrittenPos == callEnd;
        });
    Utils::Vector<Resource> callerStackPtrs;
    if (callerStackMap != callerStackMaps.end()) {
        callerStackPtrs = callerStackMap->resources;
        for (auto& resource : callerStackPtrs) {
            ShiftSlot(resource, callerSlotShift);
            MoveSpilledResource(resource, layout, placement);
        }
    }

    const auto& calleeStackMaps = callee.stackPtrsInfo.positionalInfo;
    auto calleeStackMap         = calleeStackMaps.begin();
    for (auto map : callee.gcInfo.positionalInfo) {
        // Map the original position through the body edits, then place it after the inline entry code.
        const auto oldPosition = map.rewrittenPos;
        const auto position    = RelocateRewrittenPosition(map.rewrittenPos, site.body.edits);
        ASSERTION(position.has_value(), "Callee state point must be on an instruction boundary");
        map.rewrittenPos = inlineStart + site.entryCode.Size() + *position;
        ShiftGCSlots(map, calleeSlotShift);

        // The caller's outgoing arguments are the callee's incoming arguments.
        // Their ABI slot indices are still relative to the physical frame bottom.
        map.paramRefSlots  = callerRoots.paramRefSlots;
        map.paramRecSlots  = callerRoots.paramRecSlots;

        // Both logical frames are live here and their roots are now expressed in the same frame.
        map.regMask       |= callerRoots.regMask;
        for (auto slot : callerRoots.untypedRefSlots) {
            map.untypedRefSlots.PushBack(slot);
        }
        for (const auto& pair : callerRoots.mutPairs) {
            map.mutPairs.PushBack(pair);
        }
        // Pair the callee's sparse stack pointer map with its GC map by the original RT position.
        auto stackPtrs = callerStackPtrs;
        while (calleeStackMap != calleeStackMaps.end() && calleeStackMap->rewrittenPos < oldPosition) {
            ASSERTION(calleeStackMap->resources.Empty(), "Nonempty callee stack pointer map has no matching GC map");
            ++calleeStackMap;
        }
        const bool hasCalleeStackMap =
            calleeStackMap != calleeStackMaps.end() && calleeStackMap->rewrittenPos == oldPosition;
        if (hasCalleeStackMap) {
            for (auto resource : calleeStackMap->resources) {
                ShiftSlot(resource, calleeSlotShift);
                stackPtrs.PushBack(resource);
            }
            ++calleeStackMap;
        }
        if (!stackPtrs.Empty()) {
            std::sort(stackPtrs.begin(), stackPtrs.end(), [](Resource lhs, Resource rhs) { return lhs.idx < rhs.idx; });
            const auto end = std::unique(stackPtrs.begin(), stackPtrs.end(), [](Resource lhs, Resource rhs) {
                return lhs.idx == rhs.idx;
            });
            stackPtrs.Resize(end - stackPtrs.begin());
        }
        if (hasCalleeStackMap || !stackPtrs.Empty()) {
            stackPtrsInfo.positionalInfo.PushBack(StackPtrsPositionalInfo { map.rewrittenPos, std::move(stackPtrs) });
        }
        gcInfo.positionalInfo.PushBack(std::move(map));
    }
    for (; calleeStackMap != calleeStackMaps.end(); ++calleeStackMap) {
        ASSERTION(calleeStackMap->resources.Empty(), "Nonempty callee stack pointer map has no matching GC map");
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
    const InlineFramePlan& framePlan,
    const std::vector<PreparedInlineSite>& sites,
    const AssembledBytecode& assembled
)
{
    auto context = source.inlineContext;
    context.Relocate(assembled.edits, 0, framePlan.layout.inlineAreaGrowth);
    for (size_t i = 0; i < sites.size(); ++i) {
        const auto& site     = sites[i];
        const auto begin     = static_cast<uint32_t>(assembled.inlineStarts[i] + site.entryCode.Size());
        const auto end       = static_cast<uint32_t>(begin + site.body.bytecode.Size());
        auto sourcePositions = site.callee->bcPositionsForExceptions;
        RelocateSourcePositions(sourcePositions, site.body.edits, begin);
        const auto refOffsetShift = framePlan.placements[i].gcSlotByteShift;
        auto refOffsets = site.callee->gcInfo.refOffsets;
        for (auto& offset : refOffsets) {
            offset += refOffsetShift;
        }
        auto children = site.callee->inlineContext;
        children.Relocate(site.body.edits, begin, refOffsetShift);
        context.AttachSubtree(
            InlineFrame {
                .begin           = begin,
                .end             = end,
                .callee          = site.callee->ownerFuh,
                .calleeVersion   = site.callee->version,
                .parent          = source.inlineContext.FindOwner(site.oldBegin),
                .callerCbcOffset = site.callerCbcOffset,
                .callerSourcePos = source.FindSourcePosition(site.oldEnd),
                .offsetsIndex    = site.callee->offsetsIndex.RelocateRewrittenOffsets(site.body.edits, begin),
                .sourcePositions = std::move(sourcePositions),
                .refOffsets      = std::move(refOffsets),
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
        for (auto& resource : info.resources) {
            ShiftSlot(resource, slotShift);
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
        .inlineContext            = BuildInlineContext(source, framePlan, sites, assembled),
        .offsetsIndex             = source.offsetsIndex.RelocateRewrittenOffsets(assembled.edits),
    };
}

// Check the plan against the current caller, lay out inline frames, and prepare
// the replacement bytecode, literal entries, and metadata for Rebuild.
std::optional<PreparedInlining> PrepareInlining(const InlinePlan& plan)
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

    const auto framePlan = PlanInlineFrames(*source, plan.callSites);
    if (!framePlan.has_value()) {
        return std::nullopt;
    }
    const auto instructions = DecodeRuntimeBytecode(source->code);
    auto sites              = PrepareSites(plan, *source, instructions, *framePlan);
    if (!sites.has_value()) {
        return std::nullopt;
    }
    auto assembled =
        EmitBytecode(source->code, instructions, sites->sites, framePlan->layout.callerSlotShift, sites->literals);
    if (!assembled.has_value()) {
        return std::nullopt;
    }
    auto metadata = RelocateMetadata(*source, *framePlan, sites->sites, *assembled);
    if (!metadata.has_value()) {
        return std::nullopt;
    }

    return PreparedInlining {
        .source      = source,
        .frameLayout = framePlan->layout,
        .savedIMask  = framePlan->savedIMask,
        .savedFMask  = framePlan->savedFMask,
        .bytecode    = std::move(assembled->bytecode),
        .literals    = std::move(sites->literals),
        .metadata    = std::move(*metadata),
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

InlineResult Rebuild(const InlinePlan& plan, Memory::Heap& heap)
{
    auto prepared = PrepareInlining(plan);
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

    return ExecBytecodeInfo {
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
        .inlineContext            = std::move(metadata.inlineContext),
        .inlineAreaSize           = prepared->frameLayout.inlineAreaSize,
        .version                  = source->version,
        .ownerFuh                 = source->ownerFuh,
    };
}

} // namespace Cbc
