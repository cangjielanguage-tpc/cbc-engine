#include "call_stager.h"
#include "cbc/c_abi.h"
#include "engine/image/flags.h"
#include "resolution/resolution.h"
#include "runtimesupport/runtime.h"
#include "utils/assertion.h"

#include <utility>

namespace Cbc {

using LDK = Format::LoadAccessKind;

StagingResult CallStager::Fail(std::string&& msg) { return { .ok = false, .failure = std::move(msg) }; }

size_t ManagedArgCount(size_t paramCount, int funcVarCount, const CallAbiFlags& flags)
{
    size_t count = paramCount + funcVarCount + flags.isSRet + flags.hasOuterTi;
    switch (flags.abiKind) {
        case Image::MethodAbiKind::MUT:            count += 2; break;
        case Image::MethodAbiKind::REF_RECEIVER:
        case Image::MethodAbiKind::PRIM_RECEIVER:
        case Image::MethodAbiKind::FPRIM_RECEIVER:
        case Image::MethodAbiKind::REC_RECEIVER:
        case Image::MethodAbiKind::HAS_THIS_TI:    count++; break;
        case Image::MethodAbiKind::STATIC:         break;
    }
    return count;
}

bool CallStager::CheckForeignArgCount(
    size_t argCount, const CallAbiFlags& flags, size_t paramCount, bool isVarArg, StagingResult& result
)
{
    ASSERT(flags.abiKind == Image::MethodAbiKind::STATIC);
    ASSERT(!flags.hasOuterTi);

    size_t expected = flags.isSRet;
    // The vararg label is part of the reference signature but is not passed.
    expected += paramCount - (isVarArg ? 1 : 0);

    if (expected != argCount) {
        Stream::StringBuffer buf;
        buf.PrintLn(
            "Expected = {}. Actual = {}. ps = {}, sret = {}, abi_kind = {}",
            expected,
            argCount,
            paramCount,
            flags.isSRet,
            flags.abiKind
        );
        result = Fail(buf.ToString());
        return false;
    }
    return true;
}

std::optional<CAbiStructPlan> CallStager::StageForeignStructRet(
    Resolution::Resolver& resolver, const Resolution::MethodSignature& sig, const CallAbiFlags& flags
)
{
    if (!flags.isSRet) {
        return std::nullopt;
    }
    Utils::Vector<CAbiField> fields;
    uint32_t size = 0;
    auto retType  = sig.ResType().term;
    if (retType.IsRecord() && retType.GetKind() != Engine::TermKind::UNIT) {
        if (!FlattenCAbiFields(resolver, retType, 0, fields)) {
            return std::nullopt;
        }
        auto flatSize = resolver.fieldManager->GetFlatSize(retType);
        if (!flatSize.has_value()) {
            return std::nullopt;
        }
        size = *flatSize;
    }
    return StageForeignStructRet(fields, size, flags);
}

std::optional<CAbiStructPlan> CallStager::StageForeignStructRet(
    Utils::Span<const CAbiField> fields, uint32_t size, const CallAbiFlags& flags
)
{
    if (!flags.isSRet) {
        return std::nullopt;
    }
    return ClassifyCAbiStructRet(desc.cAbi, fields, size);
}

void CallStager::StageForeignStructArg(
    Location srcAddr,
    const ForeignParam& param,
    bool varArgPos,
    MoveResolver& moves,
    AbiAssigner& abi,
    Utils::Vector<ForeignStructCopy>& copies
)
{
    auto size = param.flatSize;
    auto plan = ClassifyCAbiStruct(
        desc.cAbi, param.fields, size, varArgPos, desc.onlyOnStackVarargs, abi.FreeIRegs(), abi.FreeFRegs()
    );
    switch (plan.passBy) {
        case CAbiPassBy::EMPTY: break;
        case CAbiPassBy::REGS:  {
            for (const auto& piece : plan.pieces) {
                auto loc = abi.Consume(piece.kind);
                moves.AddLoadFromAddr(loc, srcAddr, piece.offset, Ldk(piece.kind));
            }
            break;
        }
        case CAbiPassBy::STACK: {
            bool isHfa = plan.hfaElementSize != 0;
            if (isHfa && desc.exhaustFRegsOnHfaSpill && !(varArgPos && desc.onlyOnStackVarargs)) {
                while (abi.FreeFRegs() > 0) {
                    abi.Consume(CbcTypeKind::F64);
                }
            }

            auto width = isHfa ? plan.hfaElementSize : STACK_SLOT_SIZE;
            auto base  = isHfa && desc.compactStackSlots && !varArgPos ? abi.ConsumeStackBytes(size, width)
                                                                       : abi.ConsumeStackArea(size);
            auto ldk   = LDK::LD_64;
            if (width == 2)
                ldk = LDK::LD_U16;
            else if (width == 4)
                ldk = LDK::LD_32;

            for (uint32_t offset = 0; offset < size; offset += width) {
                moves.AddLoadFromAddr(Location::Stack(base + offset), srcAddr, offset, ldk);
            }
            break;
        }
        case CAbiPassBy::REF: {
            // Stage placing struct after all args and consume location for reference.
            auto target = varArgPos ? abi.ConsumeVarArg(CbcTypeKind::I64) : abi.Consume(CbcTypeKind::I64);
            copies.PushBack(ForeignStructCopy { srcAddr, target, size });
            break;
        }
    }
}

std::optional<ForeignParam> MakeForeignParam(Resolution::Resolver& resolver, Engine::Term term)
{
    ForeignParam param;
    if (term.GetKind() == Engine::TermKind::VARARGLABEL) {
        param.isVarArgLabel = true;
    } else if (term.GetKind() == Engine::TermKind::VARRAY) {
        param.isVArray = true;
    } else if (term.GetKind() == Engine::TermKind::UNIT) {
        param.kind = CbcTypeKind::I64;
    } else {
        param.kind = ArgTypeTraits<Engine::Term> {}.Kind(term);
        if (param.kind == CbcTypeKind::REC) {
            if (!FlattenCAbiFields(resolver, term, 0, param.fields)) {
                return std::nullopt;
            }
            auto size = resolver.fieldManager->GetFlatSize(term);
            if (!size.has_value()) {
                return std::nullopt;
            }
            param.flatSize = *size;
        }
    }
    return param;
}

} // namespace Cbc
