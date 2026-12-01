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
            if (plan.hfaElementSize != 0) {
                if (desc.exhaustFRegsOnHfaSpill && !(varArgPos && desc.onlyOnStackVarargs)) {
                    while (abi.FreeFRegs() > 0) {
                        abi.Consume(CbcTypeKind::F64);
                    }
                }
                auto width = plan.hfaElementSize;
                auto base  = desc.compactStackSlots && !varArgPos ? abi.ConsumeStackBytes(size, width)
                                                                  : abi.ConsumeStackArea(size);
                auto ldk   = width == 2 ? LDK::LD_U16 : (width == 4 ? LDK::LD_32 : LDK::LD_64);
                for (uint32_t offset = 0; offset < size; offset += width) {
                    auto dst = base + offset;
                    moves.AddLoadFromAddr(Location::Stack(dst), srcAddr, offset, ldk);
                }
                break;
            }
            auto base = abi.ConsumeStackArea(size);
            // Place struct in stack args area.
            for (uint32_t offset = 0; offset < size; offset += STACK_SLOT_SIZE) {
                moves.AddLoadFromAddr(Location::Stack(base + offset), srcAddr, offset, LDK::LD_64);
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

    int varArgLabelsCnt = (sig.isVarArg ? 1 : 0);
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

    int idx = 0;

    if (retPlan.has_value()) {
        idx++;
        if (retPlan->passBy != CAbiPassBy::EMPTY && retPlan->passBy != CAbiPassBy::REGS) {
            moves.AddMove(abi.ConsumeSret(), args[0], CbcTypeKind::REC);
        }
    }

    auto params = sig.params;
    ASSERT(args.Size() >= params.Size() + idx - varArgLabelsCnt);

    bool isVarArg = false;
    for (size_t j = 0; j < params.Size(); ++j) {
        if (params[j].isVarArgLabel) {
            isVarArg = true;
            continue;
        }

        if (params[j].isVArray) {
            // VArrays are always passed by reference.
            auto target = isVarArg ? abi.ConsumeVarArg(CbcTypeKind::I64) : abi.Consume(CbcTypeKind::I64);
            moves.AddMove(target, args[idx++], CbcTypeKind::I64);
        } else if (params[j].kind == CbcTypeKind::REC) {
            // Pass struct argument by value.
            StageForeignStructArg(args[idx++], params[j], isVarArg, moves, abi, structCopies);
        } else {
            auto kind   = params[j].kind;
            auto target = isVarArg ? abi.ConsumeVarArg(kind) : abi.Consume(kind);
            moves.AddMove(target, args[idx++], kind);
        }
    }

    uint32_t sretSpillOffset = 0;
    if (retPlan.has_value() && retPlan->PiecesNum() > 0) {
        // If sretAddrLocation is reg, move resolver can spoil it, so save it to stack before resolution.
        auto sretAddrLocation = args[0];
        if (sretAddrLocation.Kind() != Location::SLOT) {
            sretSpillOffset = abi.ConsumeStackArea(STACK_SLOT_SIZE);
            moves.AddMove(Location::Stack(sretSpillOffset), sretAddrLocation);
        }
    }

    // By-reference struct copies are placed after all stack arguments:
    // the I2N adapter copies only the stack-argument area, so each copy
    // stays in the frame and only its pointer is passed.
    uint32_t copyOffset = static_cast<uint32_t>(abi.MaxStackBytes());
    for (auto& copy : structCopies) {
        copy.dstOffset = copyOffset;
        for (uint32_t offset = 0; offset < copy.size; offset += STACK_SLOT_SIZE) {
            moves.AddLoadFromAddr(Location::Stack(copyOffset + offset), copy.srcAddr, offset, LDK::LD_64);
        }
        copyOffset += MathUtils::AlignUp(copy.size, STACK_SLOT_SIZE);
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

    if (retPlan.has_value() && retPlan->PiecesNum() > 0) {
        // Move sret destination address into ACC. It will be used after call by `EmitFillSRetAreaByRegs`.
        auto sretAddrLocation = args[0];
        if (sretAddrLocation.Kind() != Location::SLOT) {
            moveEmitter.LeaParamArea(IReg::IR_ACC, sretSpillOffset);
            moveEmitter.AssignIRegFromAddr(IReg::IR_ACC, Location::IReg(IReg::IR_ACC), 0, LDK::LD_64);
        } else {
            moveEmitter.AssignRegFromFrame(IReg::IR_ACC, sretAddrLocation.StackOffset(), LDK::LD_64);
        }
    }

    staging.stackBytes         = abi.MaxStackBytes();
    staging.fregs              = abi.MaxFRegs();
    result.maxParamPassingSize = std::max(result.maxParamPassingSize, copyOffset);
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
