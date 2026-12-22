#include "interpreter/code.h"
#include "cbc/abi.h"
#include "cbc/call_stager.h"
#include "engine/image/flags.h"
#include "interpreter/ectype.h"
#include "platform_traits.h"
#include "utils/assertion.h"
#include "utils/ostream.h"
#ifdef CBC_ENGINE_ENABLE_INLINER
#include <algorithm>
#include <cstring>
#endif
#include <cstdint>
#include <string_view>

namespace Interpretation {

#ifdef CBC_ENGINE_ENABLE_INLINER
// Until stack expansion walks logical levels, visit each physical location once.
Utils::Vector<Resource> StackPtrsPositionalInfo::PhysicalResources() const
{
    Utils::Vector<Resource> result;
    for (const auto& resources : resourcesByLevel) {
        for (auto resource : resources) {
            result.PushBack(resource);
        }
    }
    if (!result.Empty()) {
        std::sort(result.begin(), result.end(), [](Resource lhs, Resource rhs) { return lhs.idx < rhs.idx; });
        const auto end = std::unique(result.begin(), result.end(), [](Resource lhs, Resource rhs) {
            return lhs.idx == rhs.idx;
        });
        result.Resize(end - result.begin());
    }
    return result;
}

static std::optional<uint32_t> FindSourcePosition(
    const std::vector<std::pair<uint32_t, uint32_t>>& positions, uint32_t rtPos
)
{
    const auto found = std::lower_bound(positions.begin(), positions.end(), rtPos, [](const auto& entry, uint32_t pos) {
        return entry.first < pos;
    });
    if (found != positions.end() && found->first == rtPos) {
        return found->second;
    }
    return std::nullopt;
}

std::optional<size_t> ExecBytecodeInfo::FindInlineTraceFrame(uint32_t rtPos) const
{
    for (size_t i = inlineTraceFrames.size(); i != 0; --i) {
        const auto& frame = inlineTraceFrames[i - 1];
        if (frame.begin < rtPos && rtPos <= frame.end) {
            return i - 1;
        }
    }
    return std::nullopt;
}

std::optional<uint32_t> ExecBytecodeInfo::UnwindException(uint32_t cursor, Ectype& ectype, uintptr_t frameStart) const
{
    auto owner = FindInlineTraceFrame(cursor);
    auto level = owner;
    const auto& frames = inlineTraceFrames;
    // Relocation replaces a call with its entire expansion. A parent's [start, end)
    // therefore contains the throwing byte iff it protected the original call.
    const auto position = static_cast<uint32_t>(cursor - 1);
    for (;;) {
        const auto& regions = level ? frames[*level].exceptionRegions : exceptionRegions;
        auto handler = std::find_if(regions.begin(), regions.end(), [position](const auto& region) {
            return region.start <= position && position < region.end;
        });
        if (handler != regions.end()) {
            // Only crossed boundaries skip their normal restore. On a miss the
            // trampoline unwinds the physical frame with registers untouched.
            while (owner != level) {
                const auto& frame = frames[*owner];
                for (const auto& save : frame.saves) {
                    auto& value = save.floating ? ectype.fregs[save.reg].primitive : ectype.iregs[save.reg].primitive;
                    std::memcpy(&value, reinterpret_cast<const void*>(frameStart + save.offset), sizeof(value));
                }
                owner = frame.parent;
            }
            return handler->target;
        }
        if (!level) {
            return std::nullopt;
        }
        level = frames[*level].parent;
    }
}

std::vector<StackTraceFrame> ExecBytecodeInfo::GetStackTraceFrames(uint32_t rtPos) const
{
    auto owner = FindInlineTraceFrame(rtPos);
    const auto& positions = owner ? inlineTraceFrames[*owner].sourcePositions : bcPositionsForExceptions;
    auto sourcePos = Interpretation::FindSourcePosition(positions, rtPos);
    std::vector<StackTraceFrame> frames;
    while (owner) {
        const auto& frame = inlineTraceFrames[*owner];
        frames.push_back({ frame.function, sourcePos });
        sourcePos = frame.callerSourcePos;
        owner = frame.parent;
    }
    frames.push_back({ ownerFuh, sourcePos });
    return frames;
}
#endif

Stream::Output& operator<<(Stream::Output& out, const ExecBytecodeInfo& bc)
{
    using namespace Stream;
    Stream::Indented out2(out, 2);
    Stream::Indented out4(out, 4);

    out << "ExecBytecodeInfo {" << endl;
#ifdef CBC_ENGINE_ENABLE_INLINER
    out2 << "version: " << bc.version << endl
         << "ownerFuh: " << Hex(bc.ownerFuh) << endl
         << "bytecodeSize: " << bc.code.bytecodeSize << endl
         << "frameSize: " << bc.frameSize << endl
         << "staticFrameSize: " << bc.staticFrameSize << endl
         << "untypedSlotsCount: " << bc.untypedSlotCount << endl
         << "savedIRegs: " << Hex(bc.savedIRegs.value) << endl
         << "savedFRegs: " << Hex(bc.savedFRegs.value) << endl
         << "savedIRegsMask: " << Hex(bc.savedIRegs.Mask()) << endl
         << "savedFRegsMask: " << Hex(bc.savedFRegs.Mask()) << endl;

    const auto& abi = bc.abiInfo;
    out2 << "AbiInfo {" << endl;
    out4 << "stackPtrParams: " << Hex(abi.stackPtrParams) << endl
         << "referenceParams: " << Hex(abi.referenceParams) << endl
         << "derivedPairs: " << Hex(abi.derivedPairs) << endl
         << "outerTi: " << abi.staticCallTypeInfoArgs.outerTi << endl
         << "thisTi: " << abi.staticCallTypeInfoArgs.thisTi << endl
         << "iregParamCount: " << abi.iregParamCount << endl
         << "fregParamCount: " << abi.fregParamCount << endl
         << "isSRet: " << abi.isSRet << endl
         << "hasTailReg: " << abi.hasTailReg << endl;
    out2 << "}" << endl;

    out2 << "GCMap {" << endl;
    for (const auto& entry : bc.gcInfo.positionalInfo) {
        out4 << "rtPos: " << entry.rewrittenPos << ", regMask: " << entry.LiveRegisterMask() << ", ";
        Std::Vector::Print(out4, entry.untypedRefSlots);
        Std::Vector::Print(out4, entry.stackArgAreas, [](Stream::Output& out, const StackArgArea& area) {
            out << "{baseOffset: " << area.baseOffset << ", refSlots: ";
            Std::Vector::Print(out, area.refSlots);
            out << ", recSlots: ";
            Std::Vector::Print(out, area.recSlots);
            out << "}";
        });
        Utils::Vector<std::pair<Resource, Resource>> pairs;
        for (const auto& level : entry.levels) {
            for (const auto& pair : level.mutPairs) {
                pairs.PushBack(pair);
            }
        }
        Std::Vector::Print(out4, pairs, [](Stream::Output& out, std::pair<Resource, Resource> p) {
            out.Print("({}, {})", p.first.idx, p.second.idx);
        });
        out4 << endl;
    }
    out2 << "}" << endl;

    out2 << "StackPtrsMap {" << endl;
    for (const auto& entry : bc.stackPtrsInfo.positionalInfo) {
        out4 << "rtPos: " << entry.rewrittenPos << ", resources: ";
        Std::Vector::Print(out4, entry.PhysicalResources(), [](Stream::Output& out, const Resource& resource) {
            out << resource.idx;
        });
        out4 << endl;
    }
    out2 << "}" << endl;

    out2 << "ExceptionPositions: [";
    const char* separator = "";
    for (const auto& [rtPos, cbcPos] : bc.bcPositionsForExceptions) {
        out2 << separator << cbcPos << "->" << rtPos;
        separator = ", ";
    }
    out2 << "]" << endl;
#else
    out2 << "untypedSlotsCount: " << bc.untypedSlotCount << endl
         << "typedSlotsCount: " << bc.gcInfo.refOffsets.Size() << endl
         << "frameSize: " << bc.frameSize << endl;

    out2 << "GCMap {" << endl;
    for (const auto& entry : bc.gcInfo.positionalInfo) {
        out4 << "rtPos: " << entry.rewrittenPos << ", regMask: " << entry.regMask << ", ";
        Std::Vector::Print(out4, entry.untypedRefSlots);
        Std::Vector::Print(out4, entry.paramRefSlots);
        Std::Vector::Print(out4, entry.paramRecSlots);
        Std::Vector::Print(out4, entry.mutPairs, [](Stream::Output& out, std::pair<Resource, Resource> p) {
            out.Print("({}, {})", p.first.idx, p.second.idx);
        });
        out4 << endl;
    }
    out2 << "}" << endl;
#endif

    return out << "}" << endl;
}

AbiInfo BuildAbiInfo(Engine::Session& session, Engine::Term signature, AbiInfoFlags flags)
{
    uint16_t derivedPairs    = 0;
    uint16_t stackPtrParams  = 0;
    uint16_t referenceParams = 0;
    int totalIntArgs         = 0;
    int totalFloatArgs       = 0;

    Cbc::TrackedAbiAssigner abi([&](Cbc::Location target, Cbc::CbcTypeKind kind) {
        if (Cbc::IsFloat(kind)) {
            totalFloatArgs++;
            return;
        }
        totalIntArgs++;
        if (target.Kind() == Cbc::Location::IREG) {
            int idx = target.IRegIdx();
            if (kind == Cbc::CbcTypeKind::REC)
                stackPtrParams |= (1u << idx);
            if (kind == Cbc::CbcTypeKind::REF)
                referenceParams |= (1u << idx);
        }
    });

    auto visit = [&](Cbc::ManagedArgRole role, Cbc::CbcTypeKind kind) {
        auto target = role == Cbc::ManagedArgRole::Sret ? abi.ConsumeSret() : abi.Consume(kind);
        if (role == Cbc::ManagedArgRole::Derived) {
            ASSERT(target.Kind() == Cbc::Location::IREG);
            derivedPairs |= (1u << target.IRegIdx());
        }
    };
    auto params = signature.SubTerms();
    Cbc::ForEachManagedArg(
        Utils::Span(params.Data(), params.Size() - 1),
        flags.funcVars,
        { flags.isSRet, flags.hasOuterTi, flags.abiKind },
        false,
        visit
    );

#ifdef CBC_ENGINE_ENABLE_INLINER
    const bool hasTailReg = abi.MaxStackSlot() != 0;
#else
    bool hasTailReg = (totalIntArgs > IREG_PARAM_PASSING_AMOUNT || totalFloatArgs > FREG_ABI_AMOUNT);
#endif
    if (hasTailReg) {
        stackPtrParams |= (1u << IReg::TAIL_REG);
    }

    int iregParamCount = totalIntArgs;
    if (iregParamCount > IREG_PARAM_PASSING_AMOUNT)
        iregParamCount = IREG_PARAM_PASSING_AMOUNT;
    int fregParamCount = totalFloatArgs;
    if (fregParamCount > FREG_ABI_AMOUNT)
        fregParamCount = FREG_ABI_AMOUNT;

    return {
        .stackPtrParams  = stackPtrParams,
        .referenceParams = referenceParams,
        .derivedPairs    = derivedPairs,
        .iregParamCount  = (uint8_t)iregParamCount,
        .fregParamCount  = (uint8_t)fregParamCount,
        .isSRet          = flags.isSRet,
        .hasTailReg      = hasTailReg,
    };
}

} // namespace Interpretation
