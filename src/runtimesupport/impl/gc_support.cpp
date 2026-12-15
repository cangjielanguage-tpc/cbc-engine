#include "gc_support.h"

#include "asm_export.h"
#include "asm_trampolines.h"
#include "cbc/frame.h"
#include "cjnative.h"
#include "engine/statics_manager.h"
#include "interpreter/ectype.h"
#ifdef CBC_ENGINE_ENABLE_INLINER
#include "interpreter/frame.h"
#endif
#include "interpreter/function_handle.h"
#include "runtimesupport/runtime.h"
#include "utils/logger.h"
#include "utils/ostream.h"
#include "utils/rt_logger.h"

namespace GCSupport {

using namespace Stream;

void VisitRoot(DYN_RootVisitor rootVisitor, Placeholder ph)
{
    LOG_TRACE(RTSupport::Log::gc, "visiting {}, value={}", Hex(ph), Hex(*ph));
    g_CJNativeInterfaceInstance.visitRootFromInterpreter(rootVisitor, ph);
}

void VisitMutPair(DYN_DerivedPtrVisitor derivedPtrVisitor, Placeholder basePh, Placeholder derivedPh)
{
    LOG_TRACE(
        RTSupport::Log::gc,
        "visiting derived placeholder={}, mut pair=({}, {})",
        Hex(derivedPh),
        Hex(*basePh),
        Hex(*derivedPh)
    );
    g_CJNativeInterfaceInstance.visitDerivedPtrFromInterpreter(derivedPtrVisitor, basePh, derivedPh);
}

bool IsCABiAdapterFrame(uintptr_t ip)
{
    return ip >= reinterpret_cast<uintptr_t>(&Asm::engine_c_abi_adapter_start) &&
           ip < reinterpret_cast<uintptr_t>(&Asm::engine_c_abi_adapter_end);
}

void IterateFramesWithState(
    DYN_CJThreadSpecificData threadSpecificData, void (*callback)(DYN_VisitingState, void*), void* ctx
)
{
    if (threadSpecificData == nullptr) {
        // fiber didn't executed patch code, nothing to do
        return;
    }

    LOG_INFO(
        RTSupport::Log::gc, "start scanning frames, thread spec data = {}", Stream::Hex(threadSpecificData)
    );

    auto ectype = static_cast<Interpretation::Ectype*>(NOTNULL(threadSpecificData))->Checked();

    RegistersTable regTable(ectype);
    DYN_VisitingState state = &regTable;

    callback(state, ctx);

    LOG_INFO(
        RTSupport::Log::gc, "end scanning frames, thread spec data = {}", Stream::Hex(threadSpecificData)
    );
}

void VisitGCFrameRoots(
    DYN_VisitingState state,
    INT_FrameDesc frame_desc,
    DYN_RootVisitor rootVisitor,
    std::optional<DYN_DerivedPtrVisitor> derivedPtrVisitorOpt
)
{
    if (IsCABiAdapterFrame(reinterpret_cast<uintptr_t>(frame_desc.ip))) {
        return;
    }

    using namespace Interpretation;
    auto regsLocationTable = reinterpret_cast<RegistersTable*>(state);

    auto fuh    = *reinterpret_cast<DynamicFunctionHandle**>((uint8_t*)frame_desc.fp - FUH_SLOT_OFFSET);
    auto reader = reinterpret_cast<Decoder::ByteReader*>((uint8_t*)frame_desc.fp - READER_SLOT_OFFSET);
#ifdef CBC_ENGINE_ENABLE_INLINER
    auto bc     = NOTNULL(GetPinnedBytecode(frame_desc.fp));
#else
    auto bc     = NOTNULL(fuh->bytecode.load());
#endif

    uint32_t curPos = reinterpret_cast<uintptr_t>(reader->Cursor()) - reinterpret_cast<uintptr_t>(bc->code.bytecode);

    const GCPositionalInfo* positionalInfo = nullptr;
    for (auto& info : bc->gcInfo.positionalInfo) {
        if (info.rewrittenPos == curPos) {
            positionalInfo = &info;
            break;
        }
    }

    if (!positionalInfo) {
        LOG_ERROR(RTSupport::Log::gc, [&](Output& out) {
            out.PrintFmtLn(
                "cannot find info for position (fuh=%p, ip=%p, fp=%p, pos=%p)",
                fuh,
                frame_desc.ip,
                frame_desc.fp,
                curPos
            );
        });
        return;
    }

    auto calleeSavedRegsEnd = ((uint8_t*)frame_desc.fp) - LOCAL_SLOTS_OFFSET;
    auto slotsStartAddr     = ((uint8_t*)frame_desc.fp) - LOCAL_SLOTS_OFFSET;

    auto stackBottomWithoutParams = slotsStartAddr - bc->staticFrameSize;
    auto stackBottom              = slotsStartAddr - bc->frameSize;

    LOG_INFO(RTSupport::Log::gc, [&](Output& out) {
        out.PrintFmtLn(
            "start visiting frame (fuh=%p, ip=%p, fp=%p, pos=%p, slots_addr=%p)",
            fuh,
            frame_desc.ip,
            frame_desc.fp,
            curPos,
            slotsStartAddr
        );
    });

    if (derivedPtrVisitorOpt.has_value()) {
        // Heap adjusting is in process
        auto derivedPtrVisitor = *derivedPtrVisitorOpt;
#ifdef CBC_ENGINE_ENABLE_INLINER
        const auto visitPairs = [&](size_t index, RegistersTable* regTable) {
            const auto& level = positionalInfo->levels[index];
            for (auto& pair : level.mutPairs) {
                auto basePh    = GetResourceLocation(pair.first, stackBottomWithoutParams, regTable);
                auto derivedPh = GetResourceLocation(pair.second, stackBottomWithoutParams, regTable);

                auto baseRef = Value::Reference { .value = *basePh };
                auto locKind = RTSupport::Execution::GetStructLocationKind(baseRef, *derivedPh);
                if (locKind == RTSupport::HEAP) {
                    VisitMutPair(derivedPtrVisitor, basePh, derivedPh); // Adjust derived pointer
                }
            }
        };
        VisitLogicalRegisterLevels(bc->inlineInfo, curPos, positionalInfo->levels.Size(), slotsStartAddr,
                                   *regsLocationTable, visitPairs);
#else
        for (auto& pair : positionalInfo->mutPairs) {
            auto basePh    = GetResourceLocation(pair.first, stackBottomWithoutParams, regsLocationTable);
            auto derivedPh = GetResourceLocation(pair.second, stackBottomWithoutParams, regsLocationTable);

            auto baseRef = Value::Reference { .value = *basePh };
            auto locKind = RTSupport::Execution::GetStructLocationKind(baseRef, *derivedPh);
            if (locKind == RTSupport::HEAP) {
                VisitMutPair(derivedPtrVisitor, basePh, derivedPh); // Adjust derived pointer
            }
        }
#endif
    }

    for (auto& refSlotNum : NOTNULL(positionalInfo)->untypedRefSlots) {
        auto refLocation = reinterpret_cast<Placeholder>(stackBottomWithoutParams + refSlotNum * STACK_SLOT_SIZE);
        LOG_TRACE(RTSupport::Log::gc, [&](Output& out) { out << refSlotNum << ": "; });
        VisitRoot(rootVisitor, refLocation);
    }

#ifdef CBC_ENGINE_ENABLE_INLINER
    for (const auto& argArea : positionalInfo->stackArgAreas) {
        for (auto paramSlot : argArea.refSlots) {
            auto refLocation = reinterpret_cast<Placeholder>(stackBottom + argArea.baseOffset + STACK_SLOT_SIZE * paramSlot);
            LOG_TRACE(RTSupport::Log::gc, [&](Output& out) { out << paramSlot << " (param ref): "; });
            VisitRoot(rootVisitor, refLocation);
        }
    }

    const auto visitTypedRoot = [&](uint32_t refOffset) {
        auto refLocation = reinterpret_cast<Placeholder>(stackBottomWithoutParams + refOffset);
        LOG_TRACE(RTSupport::Log::gc, "found reference at {}", Hex(refLocation));
        VisitRoot(rootVisitor, refLocation);
    };
    for (auto refOffset : bc->gcInfo.refOffsets) {
        visitTypedRoot(refOffset);
    }
    for (auto refOffset : positionalInfo->inlineRefOffsets) {
        visitTypedRoot(refOffset);
    }

    {
        auto visitReg = [&](Placeholder ph) { VisitRoot(rootVisitor, ph); };
        *regsLocationTable = VisitLogicalRegisterLevels(
            bc->inlineInfo, curPos, positionalInfo->levels.Size(), slotsStartAddr, *regsLocationTable,
            [&](size_t level, RegistersTable* regTable) {
                const auto aliveRegs = std::bitset<ECTYPE_IREGS_COUNT>(positionalInfo->levels[level].regMask);
                LOG_TRACE(
                    RTSupport::Log::gc, "visit alive regs at inline level {}: {}", level, aliveRegs.to_string().c_str()
                );
                regTable->VisitAliveRegs(aliveRegs, visitReg);
            }
        );
    }

    // Physical saves override inline saves where both describe the same register.
    // Without a physical save, the outermost inline save can hold the caller's value.
#else
    for (auto& paramSlot : NOTNULL(positionalInfo)->paramRefSlots) {
        auto refLocation = reinterpret_cast<Placeholder>(stackBottom + STACK_SLOT_SIZE * paramSlot);
        LOG_TRACE(RTSupport::Log::gc, [&](Output& out) { out << paramSlot << " (param ref): "; });
        VisitRoot(rootVisitor, refLocation);
    }

    for (auto refOffset : bc->gcInfo.refOffsets) {
        auto refLocation = reinterpret_cast<Placeholder>(stackBottomWithoutParams + refOffset);
        LOG_TRACE(RTSupport::Log::gc, "found reference at {}", Hex(refLocation));
        VisitRoot(rootVisitor, refLocation);
    }

    auto aliveRegsMap = std::bitset<ECTYPE_IREGS_COUNT>(NOTNULL(positionalInfo)->regMask);
    {
        LOG_TRACE(RTSupport::Log::gc, "visit alive regs, alive regs: {}", aliveRegsMap.to_string().c_str());

        auto visitReg = [&](Placeholder ph) { VisitRoot(rootVisitor, ph); };
        regsLocationTable->VisitAliveRegs(aliveRegsMap, visitReg);
    }

#endif
    auto savedRegsMap = bc->savedIRegs;
    {
        LOG_TRACE(RTSupport::Log::gc, [&](Output& out) {
            auto regs     = savedRegsMap;
            uint16_t mask = 0;
            while (!regs.IsEmpty()) {
                mask |= 1 << regs.ExtractReg();
            }
            std::bitset<ECTYPE_IREGS_COUNT> bitset(mask);
            out << "update regs table, saved regs: " << bitset.to_string().c_str() << endl;
        });

        regsLocationTable->UpdateRegLocations(savedRegsMap, reinterpret_cast<Placeholder>(calleeSavedRegsEnd));
    }

    LOG_INFO(RTSupport::Log::gc, "end visiting frame (fuh={})", Hex(fuh));
}

void VisitGlobalRoots(DYN_RootVisitor rootVisitor)
{
    LOG_INFO(RTSupport::Log::gc, "start visiting global roots");

    auto& engine = Engine::GetEngineInstance();
    auto& sm     = Engine::StaticsManager::Of(engine);

    auto untypedSlotsVisitor = [rootVisitor](Engine::RefLocation* refLocation) {
        VisitRoot(rootVisitor, &refLocation->reference);
    };

    sm.VisitRefLocations(untypedSlotsVisitor);

    LOG_INFO(RTSupport::Log::gc, "end visiting global roots");
}
} // namespace GCSupport
