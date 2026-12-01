#include "call_stager.h"
#include "cbc/c_abi.h"
#include "engine/image/flags.h"
#include "resolution/resolution.h"
#include "runtimesupport/runtime.h"
#include "utils/assertion.h"
#include "utils/math.h"

#include <tuple>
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
    size_t argCount, const CallAbiFlags& flags, const ForeignCallSignature& sig, StagingResult& result
)
{
    ASSERT(flags.abiKind == Image::MethodAbiKind::STATIC);
    ASSERT(!flags.hasOuterTi);

    size_t expected = flags.isSRet;
    // The vararg label is part of the reference signature but is not passed.
    expected += sig.params.Size() - (sig.isVarArg ? 1 : 0);

    if (expected != argCount) {
        Stream::StringBuffer buf;
        buf.PrintLn(
            "Expected = {}. Actual = {}. ps = {}, sret = {}, abi_kind = {}",
            expected,
            argCount,
            sig.params.Size(),
            flags.isSRet,
            flags.abiKind
        );
        result = Fail(buf.ToString());
        return false;
    }
    return true;
}

std::optional<CAbiStructPlan> CallStager::StageForeignStructRet(
    const ForeignCallSignature& sig, const CallAbiFlags& flags
)
{
    if (!flags.isSRet) {
        return std::nullopt;
    }
    return ClassifyCAbiStructRet(desc.cAbi, sig.retFields, sig.retSize);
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

ForeignStagingResult CallStager::StageForeign(
    Utils::Span<const Location> args,
    const CallAbiFlags& flags,
    const ForeignCallSignature& sig,
    std::optional<CAbiStructPlan> retPlan
)
{
    ForeignStagingResult staging;
    auto& result = staging.result;

    if (!CheckForeignArgCount(args.Size(), flags, sig, result)) {
        return staging;
    }

    MoveResolver moves;
    TrackedAbiAssigner abi(desc, [&](Location target, CbcTypeKind kind) {
        // Foreign functions cannot receive managed references.
        ASSERT(kind != CbcTypeKind::REF);
        if (target.Kind() == Location::SLOT && kind == CbcTypeKind::REC)
            result.paramRecSlots.PushBack(target.SlotIdx());
    });
    Utils::Vector<ForeignStructCopy> structCopies;

    bool returnsInRegisters = retPlan.has_value() && retPlan->passBy == CAbiPassBy::REGS;
    Location resultAddress  = retPlan.has_value() ? args[0] : Location::Nil();
    size_t argIndex         = retPlan.has_value() ? 1 : 0;

    if (retPlan.has_value() && retPlan->passBy != CAbiPassBy::EMPTY && !returnsInRegisters) {
        moves.AddMove(abi.ConsumeSret(), resultAddress, CbcTypeKind::REC);
    }

    bool variadic = false;
    for (const auto& param : sig.params) {
        if (param.isVarArgLabel) {
            variadic = true;
            continue;
        }

        auto source = args[argIndex++];
        if (param.kind == CbcTypeKind::REC && !param.isVArray) {
            StageForeignStructArg(source, param, variadic, moves, abi, structCopies);
            continue;
        }

        auto kind   = param.isVArray ? CbcTypeKind::I64 : param.kind;
        auto target = variadic ? abi.ConsumeVarArg(kind) : abi.Consume(kind);
        moves.AddMove(target, source, kind);
    }

    uint32_t sretSpillOffset = 0;
    if (returnsInRegisters && resultAddress.Kind() != Location::SLOT) {
        // Preserve the result address before argument moves overwrite its register.
        sretSpillOffset = abi.ConsumeStackArea(STACK_SLOT_SIZE);
        moves.AddMove(Location::Stack(sretSpillOffset), resultAddress);
    }

    // By-reference struct copies are placed after all stack arguments:
    // the I2N adapter copies only the stack-argument area, so each copy
    // stays in the frame and only its pointer is passed.
    staging.stackBytes       = abi.MaxStackBytes();
    uint32_t passingAreaSize = static_cast<uint32_t>(staging.stackBytes);
    for (auto& copy : structCopies) {
        copy.dstOffset = passingAreaSize;
        for (uint32_t offset = 0; offset < copy.size; offset += STACK_SLOT_SIZE) {
            moves.AddLoadFromAddr(Location::Stack(copy.dstOffset + offset), copy.srcAddr, offset, LDK::LD_64);
        }
        passingAreaSize += MathUtils::AlignUp(copy.size, STACK_SLOT_SIZE);
    }

    if (!moves.Resolve(moveEmitter)) {
        return { 0, 0, Fail("Register kind mismatch") };
    }

    for (const auto& copy : structCopies) {
        // Done after moves resolve, so copy.ptrLoc doesn't contain any useful data.
        if (copy.ptrLoc.Kind() == Location::SLOT) {
            moveEmitter.LeaParamArea(IReg::IR_ACC, copy.dstOffset);
            moveEmitter.AssignSlotFromIReg(copy.ptrLoc.StackOffset(), IReg::IR_ACC, Format::StoreAccessKind::ST_64);
        } else {
            moveEmitter.LeaParamArea(IReg::From(copy.ptrLoc.IRegIdx()), copy.dstOffset);
        }
    }

    if (returnsInRegisters) {
        // Move sret destination address into ACC. It will be used after call by `EmitFillSRetAreaByRegs`.
        if (resultAddress.Kind() != Location::SLOT) {
            moveEmitter.LeaParamArea(IReg::IR_ACC, sretSpillOffset);
            moveEmitter.AssignIRegFromAddr(IReg::IR_ACC, Location::IReg(IReg::IR_ACC), 0, LDK::LD_64);
        } else {
            moveEmitter.AssignRegFromFrame(IReg::IR_ACC, resultAddress.StackOffset(), LDK::LD_64);
        }
    }

    staging.fregs              = abi.MaxFRegs();
    result.maxParamPassingSize = passingAreaSize;
    return staging;
}

std::optional<ForeignCallSignature> MakeForeignCallSignature(
    Resolution::Resolver& resolver, const Resolution::MethodSignature& sig
)
{
    ForeignCallSignature info;
    info.isVarArg = sig.isVarArg;

    auto params = sig.Params();
    info.params.Reserve(params.Size());
    for (auto term : params) {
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
        info.params.PushBack(param);
    }

    auto retType = sig.ResType().term;
    if (retType.IsRecord() && retType.GetKind() != Engine::TermKind::UNIT) {
        if (!FlattenCAbiFields(resolver, retType, 0, info.retFields)) {
            return std::nullopt;
        }
        auto size = resolver.fieldManager->GetFlatSize(retType);
        if (!size.has_value()) {
            return std::nullopt;
        }
        info.retSize = *size;
    }
    return info;
}

} // namespace Cbc
