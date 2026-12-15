#include "stack_expansion.h"
#include "asm_export.h"
#include "asm_trampolines.h"
#include "cbc/frame.h"
#include "cbc/isa.h"
#include "gc_support.h"
#include "interpreter/function_handle.h"
#ifdef CBC_ENGINE_ENABLE_INLINER
#include "interpreter/frame.h"
#endif
#include "reg_table.h"
#include "utils/assertion.h"
#include "utils/ostream.h"
#include <cstdint>

namespace StackExpansion {

using namespace GCSupport;
using namespace Interpretation;

// Checks if the received ip is an ip of frame in which stack check is occured.
static bool IsTopInterpreterFrame(uintptr_t ip)
{
    return ip == reinterpret_cast<uintptr_t>(&Asm::engine_after_stack_grow);
}

static std::pair<const GCPositionalInfo*, const StackPtrsPositionalInfo*> FindPositionalInfo(
    ExecBytecodeInfo* bc, uintptr_t pos
)
{
    const GCPositionalInfo* gcPosInfo = nullptr;
    for (const auto& info : bc->gcInfo.positionalInfo) {
        if (info.rewrittenPos == pos) {
            gcPosInfo = &info;
            break;
        }
    }

    const StackPtrsPositionalInfo* stackPtrsPosInfo = nullptr;
    for (const auto& info : bc->stackPtrsInfo.positionalInfo) {
        if (info.rewrittenPos == pos) {
            stackPtrsPosInfo = &info;
        }
    }

    // Stack pointer maps are sparse: no entry means that the state point has no
    // pointers into the stack. GC info, however, is required at every state point.
    if (!gcPosInfo) {
        LOG_ERROR(RTSupport::Log::gc, "gc info not found (pos={})", pos);
    }

    return std::pair(gcPosInfo, stackPtrsPosInfo);
}

// TODO: support for frame arguments
void VisitFrameRootsForStackPtrs(
    DYN_VisitingState state,
    INT_FrameDesc frameDesc,
    DYN_RootVisitor stackPtrVisitor,
    DYN_DerivedPtrVisitor derivedPtrVisitor,
    DYN_RootVisitor stackAllocVisitor
)
{
    using namespace RTSupport;

    if (IsCABiAdapterFrame(reinterpret_cast<uintptr_t>(frameDesc.ip))) {
        return;
    }

    auto regTable = reinterpret_cast<GCSupport::RegistersTable*>(state);
    auto fuh      = *reinterpret_cast<DynamicFunctionHandle**>((uint8_t*)frameDesc.fp - FUH_SLOT_OFFSET);
#ifdef CBC_ENGINE_ENABLE_INLINER
    auto bc       = NOTNULL(GetPinnedBytecode(frameDesc.fp));
#else
    auto bc       = NOTNULL(fuh->bytecode.load());
#endif
    auto slotsStartAddr = ((uint8_t*)frameDesc.fp) - LOCAL_SLOTS_OFFSET;

    auto stackBottom              = slotsStartAddr - bc->frameSize;
    auto stackBottomWithoutParams = slotsStartAddr - bc->staticFrameSize;

    LOG_INFO(
        RTSupport::Log::gc,
        "start visiting frame for stack ptrs adjusting (fuh={}, ip={}, fp={})",
        Stream::Hex(fuh),
        Stream::Hex(frameDesc.ip),
        Stream::Hex(frameDesc.fp)
    );

    auto visitRoot = [&stackPtrVisitor](Placeholder ph) { VisitRoot(stackPtrVisitor, ph); };
    auto visitRef  = [&stackAllocVisitor](Placeholder ph) { VisitRoot(stackAllocVisitor, ph); };

    auto resLoc = [stackBottomWithoutParams, regTable, bc](uint32_t idx) {
        return GetResourceLocation(Resource { idx }, stackBottomWithoutParams, regTable);
    };

    // Frame pointer is also a pointer to stack, so it needs to be adjusted.
    visitRoot((Placeholder)frameDesc.fp);

    if (IsTopInterpreterFrame(reinterpret_cast<uintptr_t>(frameDesc.ip))) {
        // Detected frame is in which prologue stack check happens.
        // There are no stack ptr maps for prologue, find roots by abi and signature info.

        LOG_TRACE(
            RTSupport::Log::gc,
            "found top frame (ip={}, fp={})",
            Stream::Hex(frameDesc.ip),
            Stream::Hex(frameDesc.fp)
        );

        auto dumpSize      = STACK_OVERFLOW_REGDUMP_SIZE;
        auto dumpStartAddr = ((uint8_t*)frameDesc.fp) - (LOCAL_SLOTS_OFFSET + dumpSize);

        uintptr_t* regs = (uintptr_t*)dumpStartAddr;
        ASSERTION(regs[0] == 0, "must point to IRZ");
        ASSERT(regs[IReg::IR_ACC] == reinterpret_cast<uintptr_t>(regs));

        for (int regIdx = 0; regIdx < IReg::COUNT; regIdx++) {
            regTable->UpdateRegLocation(IReg::From(regIdx), &regs[regIdx]);
        }

        auto abiInfo = bc->abiInfo;
        LOG_WARN(
            RTSupport::Log::gc,
            "rec args: {}, {}\nderived pairs: {}",
            Stream::Hex(abiInfo.stackPtrParams),
            Stream::Hex(fuh),
            Stream::Hex(abiInfo.derivedPairs)
        );

        for (uint32_t i = 0; i < IReg::COUNT; i++) {
            if (abiInfo.stackPtrParams & (1 << i)) {
                visitRoot(resLoc(i));
            }
        }

        for (uint32_t i = 0; i < IReg::COUNT; i++) {
            if (abiInfo.referenceParams & (1 << i)) {
                visitRef(resLoc(i));
            }
        }

        for (uint32_t i = 0; i < IReg::COUNT; i++) {
            if (abiInfo.derivedPairs & (1 << i)) {
                auto basePh    = resLoc(i + 1);
                auto derivedPh = resLoc(i);
                VisitMutPair(derivedPtrVisitor, basePh, derivedPh);
            }
        }
    } else {
        // One of the caller frames, use stack ptr maps provided by compiler.

        auto reader = reinterpret_cast<Decoder::ByteReader*>((uint8_t*)frameDesc.fp - READER_SLOT_OFFSET);
        auto curPos = reinterpret_cast<uintptr_t>(reader->Cursor()) - reinterpret_cast<uintptr_t>(bc->code.bytecode);

        auto [gcPosInfo, stackPtrsInfo] = FindPositionalInfo(bc, curPos);

#ifdef CBC_ENGINE_ENABLE_INLINER
        const auto visitPairs = [&](size_t level, RegistersTable* regTable) {
                for (const auto& pair : gcPosInfo->levels[level].mutPairs) {
                    auto basePh    = GetResourceLocation(pair.first, stackBottomWithoutParams, regTable);
                    auto derivedPh = GetResourceLocation(pair.second, stackBottomWithoutParams, regTable);

                    VisitMutPair(derivedPtrVisitor, basePh, derivedPh);
                }
        };
        if (gcPosInfo != nullptr) {
            VisitLogicalRegisterLevels(bc->inlineInfo, curPos, gcPosInfo->levels.Size(),
                stackBottomWithoutParams + bc->staticFrameSize, *regTable, visitPairs);

            for (const auto& argArea : gcPosInfo->stackArgAreas) {
                for (auto paramSlot : argArea.recSlots) {
                    auto loc = stackBottom + argArea.baseOffset + STACK_SLOT_SIZE * paramSlot;
                    LOG_TRACE(RTSupport::Log::gc, "paramslot {}, loc={}", Stream::Hex(paramSlot), Stream::Hex(loc));
                    visitRoot(reinterpret_cast<Placeholder>(loc));
                }
            }
        }

        if (stackPtrsInfo != nullptr) {
            ASSERTION(gcPosInfo == nullptr || stackPtrsInfo->resourcesByLevel.Size() == gcPosInfo->levels.Size(),
                      "Stack pointer map does not match GC levels");
            const auto visitStackPtrs = [&](size_t level, RegistersTable* regTable) {
                for (auto& resource : stackPtrsInfo->resourcesByLevel[level]) {
                    visitRoot(GetResourceLocation(resource, stackBottomWithoutParams, regTable));
                }
            };
            VisitLogicalRegisterLevels(bc->inlineInfo, curPos, stackPtrsInfo->resourcesByLevel.Size(),
                stackBottomWithoutParams + bc->staticFrameSize, *regTable, visitStackPtrs);
        }
#else
        if (gcPosInfo != nullptr) {
            for (auto& pair : gcPosInfo->mutPairs) {
                auto basePh    = GetResourceLocation(pair.first, stackBottomWithoutParams, regTable);
                auto derivedPh = GetResourceLocation(pair.second, stackBottomWithoutParams, regTable);

                VisitMutPair(derivedPtrVisitor, basePh, derivedPh);
            }

            for (auto& paramSlot : gcPosInfo->paramRecSlots) {
                auto loc = stackBottom + STACK_SLOT_SIZE * paramSlot;
                LOG_TRACE(RTSupport::Log::gc, "paramslot {}, loc={}", Stream::Hex(paramSlot), Stream::Hex(loc));
                visitRoot(reinterpret_cast<Placeholder>(loc));
            }
        }

        if (stackPtrsInfo != nullptr) {
            for (auto& resource : stackPtrsInfo->resources) {
                visitRoot(GetResourceLocation(resource, stackBottomWithoutParams, regTable));
            }
        }
#endif

        GCSupport::VisitGCFrameRoots(state, frameDesc, stackAllocVisitor);
    }
}

uint32_t GetFrameSize(DYN_FramePointer fp)
{
#ifdef CBC_ENGINE_ENABLE_INLINER
    return GetPinnedBytecode(fp)->frameSize + ADDITIONAL_STACK_SPACE;
#else
    auto fuh = *reinterpret_cast<DynamicFunctionHandle**>((uint8_t*)fp - FUH_SLOT_OFFSET);
    return fuh->bytecode.load()->frameSize + ADDITIONAL_STACK_SPACE;
#endif
}

} // namespace StackExpansion
