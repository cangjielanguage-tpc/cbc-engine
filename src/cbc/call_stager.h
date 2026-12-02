#pragma once

#include "cbc/abi.h"
#include "cbc/c_abi.h"
#include "cbc/isa.h"
#include "cbc/move_resolver.h"
#include "engine/image/flags.h"
#include "utils/function.h"
#include "utils/math.h"
#include "utils/span.h"
#include "utils/vector.h"

#include <optional>
#include <string>

namespace Resolution {
struct Resolver;
struct MethodSignature;
} // namespace Resolution

namespace Cbc {

enum class ManagedArgRole {
    Sret,
    Derived,
    Receiver,
    Param,
    FuncVar,
    OuterTi,
    ThisTi,
};

/// Stack-passed parameter as seen by the callee: its byte offset from the
/// tail base (the `n`-th stack parameter is `ld.tail` operand `n`) and the
/// load kind that reads exactly what the caller-side store wrote.
struct TailParamInfo {
    uint32_t offset;
    Format::LoadAccessKind ldk;
};

struct ForeignParam {
    ForeignParam() = default;

    ForeignParam(CbcTypeKind kind) : kind(kind) {}

    CbcTypeKind kind   = CbcTypeKind::INVALID;
    bool isVarArgLabel = false;
    bool isVArray      = false;
    Utils::Vector<CAbiField> fields; // filled only for by-value records
    uint32_t flatSize = 0;
};

template <typename Param, typename Transform>
bool ForEachForeignArg(
    Utils::Span<Param> params, Transform transform, Utils::Function<void(const ForeignParam&, bool)> visit
)
{
    bool variadic = false;
    for (const auto& value : params) {
        auto param = transform(value);
        if (!param) {
            return false;
        }
        if (param->isVarArgLabel) {
            variadic = true;
            continue;
        }
        visit(*param, variadic);
    }
    return true;
}

struct CallAbiFlags {
    bool isSRet;
    bool hasOuterTi;
    Image::MethodAbiKind abiKind;
};

size_t ManagedArgCount(size_t paramCount, int funcVarCount, const CallAbiFlags& flags);

template <typename Param>
void ForEachManagedArg(
    Utils::Span<Param> params,
    int funcVarCount,
    const CallAbiFlags& flags,
    bool genericParams,
    Utils::Function<void(ManagedArgRole, CbcTypeKind)> visit
)
{
    using Role = ManagedArgRole;
    if (flags.isSRet) {
        visit(Role::Sret, CbcTypeKind::REC);
    }
    switch (flags.abiKind) {
        case Image::MethodAbiKind::MUT:
            visit(Role::Derived, CbcTypeKind::I64);
            visit(Role::Receiver, CbcTypeKind::REF);
            break;
        case Image::MethodAbiKind::REF_RECEIVER:   visit(Role::Receiver, CbcTypeKind::REF); break;
        case Image::MethodAbiKind::PRIM_RECEIVER:  visit(Role::Receiver, CbcTypeKind::I64); break;
        case Image::MethodAbiKind::FPRIM_RECEIVER: visit(Role::Receiver, CbcTypeKind::F64); break;
        case Image::MethodAbiKind::REC_RECEIVER:   visit(Role::Receiver, CbcTypeKind::REC); break;
        case Image::MethodAbiKind::STATIC:
        case Image::MethodAbiKind::HAS_THIS_TI:    break;
    }
    for (const auto& param : params) {
        CbcTypeKind kind;
        if (genericParams) {
            kind = CbcTypeKind::REF;
        } else if constexpr (std::is_same_v<std::remove_const_t<Param>, CbcTypeKind>) {
            kind = param;
        } else {
            kind = ArgTypeTraits<std::remove_const_t<Param>> {}.Kind(param);
        }
        visit(Role::Param, kind);
    }
    for (int i = 0; i < funcVarCount; i++) {
        visit(Role::FuncVar, CbcTypeKind::I64);
    }
    if (flags.hasOuterTi) {
        visit(Role::OuterTi, CbcTypeKind::I64);
    }
    if (flags.abiKind == Image::MethodAbiKind::HAS_THIS_TI) {
        visit(Role::ThisTi, CbcTypeKind::I64);
    }
}

struct StagingResult {
    Utils::Vector<uint32_t> paramRefSlots;
    Utils::Vector<uint32_t> paramRecSlots;
    std::optional<int> derived;
    uint32_t maxParamPassingSize = 0;
    bool ok                      = true;
    std::string failure;
};

struct ForeignStagingResult {
    int stackBytes = 0;
    int fregs      = 0;
    StagingResult result;
};

class CallStager {
public:
    CallStager(MoveEmitter& moveEmitter, const AbiAssigner::PlatformDescription& desc)
        : moveEmitter(moveEmitter),
          desc(desc)
    {}

    template <typename Param>
    std::optional<uint32_t> StageManaged(
        Utils::Span<const Location> args,
        const CallAbiFlags& flags,
        Utils::Span<Param> params,
        int funcVarCount,
        bool genericParams,
        Utils::Function<void(ManagedArgRole, CbcTypeKind, Location)> consume
    )
    {
        if (args.Size() != ManagedArgCount(params.Size(), funcVarCount, flags)) {
            return std::nullopt;
        }
        AbiAssigner abi(desc);
        MoveResolver moves;
        size_t idx = 0;
        auto visit = [&](ManagedArgRole role, CbcTypeKind kind) {
            auto target = role == ManagedArgRole::Sret ? abi.ConsumeSret() : abi.Consume(kind);
            moves.AddMove(target, args[idx++], kind);
            consume(role, kind, target);
        };
        ForEachManagedArg(params, funcVarCount, flags, genericParams, visit);
        if (!moves.Resolve(moveEmitter)) {
            return std::nullopt;
        }
        return static_cast<uint32_t>(abi.MaxStackBytes());
    }

    template <typename Param, typename Transform>
    ForeignStagingResult StageForeign(
        Utils::Span<const Location> args,
        const CallAbiFlags& flags,
        Utils::Span<Param> params,
        bool isVarArg,
        const std::optional<CAbiStructPlan>& retPlan,
        Transform transform
    )
    {
        using LDK = Format::LoadAccessKind;
        ForeignStagingResult staging;
        auto& result = staging.result;
        if (!CheckForeignArgCount(args.Size(), flags, params.Size(), isVarArg, result)) {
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

        auto visit = [&](const ForeignParam& param, bool variadic) {
            auto source = args[argIndex++];
            if (param.kind == CbcTypeKind::REC && !param.isVArray) {
                StageForeignStructArg(source, param, variadic, moves, abi, structCopies);
            } else {
                auto kind   = param.isVArray ? CbcTypeKind::I64 : param.kind;
                auto target = variadic ? abi.ConsumeVarArg(kind) : abi.Consume(kind);
                moves.AddMove(target, source, kind);
            }
        };
        if (!ForEachForeignArg(params, transform, visit)) {
            return { 0, 0, Fail("Unable to flatten struct arguments") };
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
            // Materialize pointers only after moves have consumed their original values.
            if (copy.ptrLoc.Kind() == Location::SLOT) {
                moveEmitter.LeaParamArea(IReg::IR_ACC, copy.dstOffset);
                moveEmitter.AssignSlotFromIReg(copy.ptrLoc.StackOffset(), IReg::IR_ACC, Format::StoreAccessKind::ST_64);
            } else {
                moveEmitter.LeaParamArea(IReg::From(copy.ptrLoc.IRegIdx()), copy.dstOffset);
            }
        }

        if (returnsInRegisters) {
            // The return-value stores emitted after the call use ACC as their destination address.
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

    std::optional<CAbiStructPlan> StageForeignStructRet(
        Resolution::Resolver& resolver, const Resolution::MethodSignature& sig, const CallAbiFlags& flags
    );

    std::optional<CAbiStructPlan> StageForeignStructRet(
        Utils::Span<const CAbiField> fields, uint32_t size, const CallAbiFlags& flags
    );

private:
    struct ForeignStructCopy {
        Location srcAddr; // location of caller-owned struct
        Location ptrLoc;  // where the pointer to the callee-owned copy is saved
        uint32_t size;
        uint32_t dstOffset = 0; // byte offset of the copy from the frame bottom
    };

    bool CheckForeignArgCount(
        size_t argCount, const CallAbiFlags& flags, size_t paramCount, bool isVarArg, StagingResult& result
    );

    void StageForeignStructArg(
        Location srcAddr,
        const ForeignParam& param,
        bool varArgPos,
        MoveResolver& moves,
        AbiAssigner& abi,
        Utils::Vector<ForeignStructCopy>& copies
    );

    static StagingResult Fail(std::string&& msg);

    MoveEmitter& moveEmitter;
    AbiAssigner::PlatformDescription desc;
};

std::optional<ForeignParam> MakeForeignParam(Resolution::Resolver& resolver, Engine::Term term);

/// Tail layout of a managed method: one entry per stack-passed parameter, in
/// `ld.tail` ordinal order. Mirrors the placement `StageManaged` produces for
/// a call to the same signature.
template <typename Param>
Utils::Vector<TailParamInfo> ComputeTailParams(
    Utils::Span<Param> params, int funcVarCount, const CallAbiFlags& flags, const AbiAssigner::PlatformDescription& desc
)
{
    Utils::Vector<TailParamInfo> tail;
    AbiAssigner abi(desc);
    auto visit = [&](ManagedArgRole role, CbcTypeKind kind) {
        auto target = role == ManagedArgRole::Sret ? abi.ConsumeSret() : abi.Consume(kind);
        if (target.Kind() == Location::SLOT) {
            tail.PushBack({
                target.StackOffset(),
                Ldk(kind == CbcTypeKind::REC ? CbcTypeKind::U64 : kind),
            });
        }
    };
    ForEachManagedArg(params, funcVarCount, flags, false, visit);
    return tail;
}

} // namespace Cbc
