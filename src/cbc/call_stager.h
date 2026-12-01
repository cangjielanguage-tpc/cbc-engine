#pragma once

#include "cbc/abi.h"
#include "cbc/c_abi.h"
#include "cbc/isa.h"
#include "cbc/move_resolver.h"
#include "engine/image/flags.h"
#include "utils/function.h"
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

struct ForeignCallSignature {
    Utils::Vector<ForeignParam> params;
    bool isVarArg = false;
    Utils::Vector<CAbiField> retFields;
    uint32_t retSize = 0;
};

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

    ForeignStagingResult StageForeign(
        Utils::Span<const Location> args,
        const CallAbiFlags& flags,
        const ForeignCallSignature& sig,
        std::optional<CAbiStructPlan> retPlan
    );

    std::optional<CAbiStructPlan> StageForeignStructRet(const ForeignCallSignature& sig, const CallAbiFlags& flags);

private:
    struct ForeignStructCopy {
        Location srcAddr; // location of caller-owned struct
        Location ptrLoc;  // where the pointer to the callee-owned copy is saved
        uint32_t size;
        uint32_t dstOffset = 0; // byte offset of the copy from the frame bottom
    };

    bool CheckForeignArgCount(
        size_t argCount, const CallAbiFlags& flags, const ForeignCallSignature& sig, StagingResult& result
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

std::optional<ForeignCallSignature> MakeForeignCallSignature(
    Resolution::Resolver& resolver, const Resolution::MethodSignature& sig
);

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
                kind == CbcTypeKind::REC ? Format::LoadAccessKind::LD_64 : Ldk(kind),
            });
        }
    };
    ForEachManagedArg(params, funcVarCount, flags, false, visit);
    return tail;
}

} // namespace Cbc
