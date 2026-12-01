#include "interpreter/code.h"
#include "cbc/abi.h"
#include "cbc/call_stager.h"
#include "engine/image/flags.h"
#include "interpreter/ectype.h"
#include "platform_traits.h"
#include "utils/assertion.h"
#include "utils/ostream.h"
#include <algorithm>
#include <cstdint>
#include <string_view>

namespace Interpretation {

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

std::optional<uint32_t> ExecBytecodeInfo::FindSourcePosition(uint32_t rtPos) const
{
    return Interpretation::FindSourcePosition(bcPositionsForExceptions, rtPos);
}

std::vector<StackTraceFrame> ExecBytecodeInfo::GetStackTraceFrames(uint32_t rtPos) const
{
    if (rtPos != 0) {
        const auto instructionPos = rtPos - 1;
        const auto innermost = std::find_if(inlineFrames.rbegin(), inlineFrames.rend(), [instructionPos](const auto& frame) {
            return frame.begin <= instructionPos && instructionPos < frame.end;
        });
        if (innermost != inlineFrames.rend()) {
            std::vector<StackTraceFrame> frames {
                { innermost->callee, Interpretation::FindSourcePosition(innermost->sourcePositions, rtPos) },
            };
            const auto* frame = &*innermost;
            while (frame->parent) {
                const auto& parent = inlineFrames[*frame->parent];
                frames.push_back({ parent.callee, frame->callerSourcePos });
                frame = &parent;
            }
            frames.push_back({ ownerFuh, frame->callerSourcePos });
            return frames;
        }
    }
    return { { ownerFuh, FindSourcePosition(rtPos) } };
}

std::optional<uint32_t> InlineExceptionRegion::FindHandler(uint32_t throwPos) const
{
    const auto handler = std::find_if(handlers.begin(), handlers.end(), [throwPos](const auto& candidate) {
        return candidate.begin <= throwPos && throwPos < candidate.end;
    });
    return handler == handlers.end() ? std::nullopt : std::optional { handler->target };
}

Stream::Output& operator<<(Stream::Output& out, const ExecBytecodeInfo& bc)
{
    using namespace Stream;
    Stream::Indented out2(out, 2);
    Stream::Indented out4(out, 4);

    out << "ExecBytecodeInfo {" << endl;
    out2 << "version: " << bc.version << endl
         << "ownerFuh: " << Hex(bc.ownerFuh) << endl
         << "bytecodeSize: " << bc.code.bytecodeSize << endl
         << "literalCount: " << bc.code.literals->size() << endl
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

    out2 << "StackPtrsMap {" << endl;
    for (const auto& entry : bc.stackPtrsInfo.positionalInfo) {
        out4 << "rtPos: " << entry.rewrittenPos << ", resources: ";
        Std::Vector::Print(out4, entry.resources, [](Stream::Output& out, const Resource& resource) {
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
    for (const auto& region : bc.inlineExceptionRegions) {
        const auto& frame = bc.inlineFrames[region.frameIndex];
        out2.PrintLn("InlineExceptionRegion [{}, {}) -> caller call end {}", frame.begin, frame.end, frame.callerCallEnd);
        for (const auto& handler : region.handlers) {
            out2.PrintLn("  handler [{}, {}) -> {}", handler.begin, handler.end, handler.target);
        }
    }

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

    const bool hasTailReg = abi.MaxStackSlot() != 0;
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
