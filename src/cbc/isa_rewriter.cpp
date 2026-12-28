#include "isa_rewriter.h"
#include "cbc/abi.h"
#include "cbc/c_abi.h"
#include "cbc/call_stager.h"
#include "cbc/emitter/emitter.h"
#include "cbc/emitter/symbols.h"
#include "cbc/formater_rt.h"
#include "cbc/frame.h"
#include "cbc/isa.h"
#include "cbc/isa_disasm.h"
#include "cbc/isa_parser.h"
#include "cbc/isa_rt.h"
#include "cbc/move_resolver.h"
#include "engine/decode/reader.h"
#include "engine/engine.h"
#include "engine/image/flags.h"
#include "engine/resolving_output.h"
#include "engine/terms.h"
#include "engine/typeinfo_manager.h"
#include "interpreter/code.h"
#include "interpreter/function_handle.h"
#include "interpreter/interpretation_loop.h"
#include "interpreter/loggers.h"
#include "offsets_index.h"
#include "resolution/resolution.h"
#include "runtimesupport/runtime.h"
#include "utils/assertion.h"
#include "utils/logger.h"
#include "utils/math.h"
#include "utils/ostream.h"
#include "utils/reinterpretation.h"
#include "utils/span.h"
#include "utils/vector.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <sys/types.h>
#include <variant>

namespace Cbc {

using namespace Resolution;

using TK  = CbcTypeKind;
using LDK = Format::LoadAccessKind;
using STK = Format::StoreAccessKind;

enum class New {
    Obj,
    ObjPinned,
    Arr,
};

STK Stk(Interpretation::BuiltinType bt)
{
    switch (bt) {
        case Interpretation::BUILTIN_UNIT:    FATAL("Unit has no payload to store");
        case Interpretation::BUILTIN_BOOLEAN: return STK::ST_8;
        case Interpretation::BUILTIN_U8:      return STK::ST_8;
        case Interpretation::BUILTIN_I8:      return STK::ST_8;
        case Interpretation::BUILTIN_U16:     return STK::ST_16;
        case Interpretation::BUILTIN_I16:     return STK::ST_16;
        case Interpretation::BUILTIN_U32:     return STK::ST_32;
        case Interpretation::BUILTIN_I32:     return STK::ST_32;
        case Interpretation::BUILTIN_U64:     return STK::ST_64;
        case Interpretation::BUILTIN_I64:     return STK::ST_64;
        case Interpretation::BUILTIN_UADDR:   return STK::ST_64;
        case Interpretation::BUILTIN_IADDR:   return STK::ST_64;
        case Interpretation::BUILTIN_F16:     return STK::ST_F16;
        case Interpretation::BUILTIN_F32:     return STK::ST_F32;
        case Interpretation::BUILTIN_F64:     return STK::ST_F64;
        case Interpretation::BUILTIN_RUNE:    return STK::ST_32;
        case Interpretation::BUILTIN_CSTRING: return STK::ST_64;
        case Interpretation::BUILTIN_NOTHING: return STK::ST_64; // anything allowed, ub
    }
}

LDK Ldk(Interpretation::BuiltinType bt)
{
    switch (bt) {
        case Interpretation::BUILTIN_UNIT:    FATAL("Unit has no payload to load");
        case Interpretation::BUILTIN_BOOLEAN: return LDK::LD_U8;
        case Interpretation::BUILTIN_U8:      return LDK::LD_U8;
        case Interpretation::BUILTIN_I8:      return LDK::LD_S8;
        case Interpretation::BUILTIN_U16:     return LDK::LD_U16;
        case Interpretation::BUILTIN_I16:     return LDK::LD_S16;
        case Interpretation::BUILTIN_U32:     return LDK::LD_32;
        case Interpretation::BUILTIN_I32:     return LDK::LD_32;
        case Interpretation::BUILTIN_U64:     return LDK::LD_64;
        case Interpretation::BUILTIN_I64:     return LDK::LD_64;
        case Interpretation::BUILTIN_UADDR:   return LDK::LD_64;
        case Interpretation::BUILTIN_IADDR:   return LDK::LD_64;
        case Interpretation::BUILTIN_F16:     return LDK::LD_F16;
        case Interpretation::BUILTIN_F32:     return LDK::LD_F32;
        case Interpretation::BUILTIN_F64:     return LDK::LD_F64;
        case Interpretation::BUILTIN_RUNE:    return LDK::LD_32;
        case Interpretation::BUILTIN_CSTRING: return LDK::LD_64;
        case Interpretation::BUILTIN_NOTHING: return LDK::LD_64; // anything allowed, ub
    }
}

struct RewriterMoveEmitter : public MoveEmitter {
    const FrameLayout& frameLayout;
    Emitter::Emitter& emit;

    RewriterMoveEmitter(const FrameLayout& frameLayout, Emitter::Emitter& emit) : frameLayout(frameLayout), emit(emit)
    {}

    void AssignIReg(IReg dst, IReg src) override { emit.Mov(dst, src); }

    void AssignFReg(FReg dst, FReg src) override { emit.Mov(dst, src); }

    void AssignParamSlot(uint32_t dstOffset, uint32_t srcOffset, Format::StoreAccessKind stk) override
    {
        auto offset = frameLayout.UntypedByteOffset(srcOffset);
        if (MathUtils::IsNBitsSigned(offset, 16)) {
            emit.StackParamS16(offset, dstOffset, stk);
        } else {
            emit.StackParamS32(offset, dstOffset, stk);
        }
    }

    void AssignRegFromFrame(Format::Reg dst, uint32_t srcOffset, Format::LoadAccessKind ldk) override
    {
        emit.LoadFrame(ldk, dst, frameLayout.UntypedByteOffset(srcOffset));
    }

    void AssignSlotFromIReg(uint32_t dstOffset, IReg src, Format::StoreAccessKind stk) override
    {
        emit.StackParam(src, dstOffset, stk);
    }

    void AssignSlotFromFReg(uint32_t dstOffset, FReg src, Format::StoreAccessKind stk) override
    {
        emit.StackParamF(src, dstOffset, stk);
    }

    void AssignIRegFromAddr(IReg dst, Location addr, int32_t offset, Format::LoadAccessKind ldk) override
    {
        emit.LoadRec(ldk, dst, AddrReg(addr), offset);
    }

    void AssignFRegFromAddr(FReg dst, Location addr, int32_t offset, Format::LoadAccessKind ldk) override
    {
        emit.LoadRec(ldk, dst, AddrReg(addr), offset);
    }

    void AssignSlotFromAddr(uint32_t dstOffset, Location addr, int32_t srcOffset, Format::LoadAccessKind ldk) override
    {
        auto base = AddrReg(addr);
        emit.LoadRec(ldk, SCRATCH_FOR_PBV, base, srcOffset);
        emit.StackParam(SCRATCH_FOR_PBV, dstOffset, StkOfLdk(ldk));
    }

    void LeaParamArea(IReg dst, uint32_t offset) override { emit.LeaStackParam(dst, offset); }

    IReg AddrReg(Location addr)
    {
        if (addr.Kind() == Location::IREG) {
            return IReg::From(addr.IRegIdx());
        }
        ASSERT(addr.Kind() == Location::SLOT);
        auto offset = frameLayout.UntypedByteOffset(addr.StackOffset());
        emit.LoadFrame(LDK::LD_64, SCRATCH_FOR_PBV, offset);
        return SCRATCH_FOR_PBV;
    }

    // This register is used for different operations during interpreation.
    // It's expected that on the moment of foreign call this register doesn't
    // contain any value that is needed after call.
    static constexpr IReg SCRATCH_FOR_PBV = IReg::IR_ACC;
};

struct IsaRewriter : public IsaParser {
    IsaRewriter(
        Resolver& resolver,
        Engine::Session& session,
        Image::Identifier<Image::MethodDefinition> method,
        MethodCode& code,
        FrameLayout& frameLayout,
        Emitter::Emitter& emit,
        Utils::Vector<TailParamInfo> tailParams
    )
        : IsaParser(code),
          session(session),
          method(method),
          fileId(method.GetFileId()),
          resolver(resolver),
          code(code),
          emit(emit),
          frameLayout(frameLayout),
          tailParams(std::move(tailParams)),
          bytecodeSize(reader.End() - reader.Start()),
          startPosition(0)
    {}

    Engine::Session& session;
    Image::Identifier<Image::MethodDefinition> method;
    Image::FileId fileId;
    Resolver& resolver;
    MethodCode& code;
    Emitter::Emitter& emit;
    FrameLayout& frameLayout;
    RewriterMoveEmitter moveEmitter { frameLayout, emit };
    CallStager stager { moveEmitter, AbiAssigner::PlatformDescription::FromTraits<HOST_PLATFORM>() };
    Utils::Vector<TailParamInfo> tailParams;
    size_t bytecodeSize;
    uint32_t maxParamPassingSize = 0;
    Utils::Vector<uint32_t> pendingParamRefSlots;
    Utils::Vector<uint32_t> pendingParamRecSlots;
    std::optional<int> pendingDerived;
#ifdef CBC_ENGINE_ENABLE_INLINER
    uint32_t managedStackBytes = 0;
    std::vector<std::tuple<Emitter::Label, Emitter::Label, uint32_t>> stackCalls;
#endif

    size_t startPosition;
    std::unordered_map<ssize_t, Emitter::Label> instructionLabel;

    // positions, where GC metadata is expected to be attached
    struct StatePoint {
        Emitter::Label label; // position in rewritten code
        ssize_t originalPos;  // position in original code
        Utils::Vector<uint32_t> paramRefSlots;
        Utils::Vector<uint32_t> paramRecSlots;
        std::optional<int> derivedLoc;
    };

    Utils::Vector<StatePoint> statePoints;

    struct FailureMessage {
        size_t position;
        std::string message;
    };

    Utils::Vector<FailureMessage> failureMessages;

    InstructionOffsetsIndex BuildOffsetsIndex() { return InstructionOffsetsIndex::Create(emit, instructionLabel); }

#ifdef CBC_ENGINE_ENABLE_INLINER
    std::vector<Interpretation::StackCallSite> BuildStackCallSites()
    {
        std::vector<Interpretation::StackCallSite> sites;
        sites.reserve(stackCalls.size());
        for (const auto& [setup, call, bytes] : stackCalls) {
            sites.push_back({ static_cast<uint32_t>(emit.LabelPosition(setup)),
                              static_cast<uint32_t>(emit.LabelPosition(call)), bytes });
        }
        return sites;
    }
#endif

    Emitter::Label InstructionLabel(ssize_t position)
    {
        ASSERTION(position >= 0, "label position is negative");
        ASSERTION(position <= bytecodeSize, "label position greater than bytecode size");
        if (auto existing = instructionLabel.find(position); existing != instructionLabel.end()) {
            return existing->second;
        } else {
            auto label = emit.NewLabel();
            instructionLabel.insert({ position, label });
            return label;
        }
    }

    void BindStatePoint()
    {
        auto label = emit.NewLabel();
        emit.Bind(label);
        StatePoint point {
            .label       = label,
            .originalPos = Pos(), // attached to the end of instruction
        };
        point.paramRefSlots = std::move(pendingParamRefSlots);
        point.paramRecSlots = std::move(pendingParamRecSlots);
        point.derivedLoc    = std::move(pendingDerived);
        pendingDerived      = std::nullopt;
        pendingParamRefSlots.Clear();
        pendingParamRecSlots.Clear();
        statePoints.PushBack(point);
    }

    template <typename Method> void EmitLogCall(std::string_view prefix, Method m)
    {
        if (Interpretation::Log::interpretation.GetLogLevel() < Logging::Level::TRACE) {
            return;
        }
        Stream::StringBuffer stream;
        stream << startPosition << ": " << prefix << ' ' << m;
        emit.LogInstruction(stream.ToCString());
    }

    char* returnedToMsg = nullptr;

    void EmitReturnedTo()
    {
        if (Interpretation::Log::interpretation.GetLogLevel() < Logging::Level::TRACE) {
            return;
        }
        if (!returnedToMsg) {
            Stream::StringBuffer buf;
            Stream::ResolvingOutput out(session, buf);
            out << "Returned to: " << method << ' ' << Stream::Detailed(method);
            returnedToMsg = buf.ToCString();
        }
        emit.LogInstruction(returnedToMsg);
    }

    void EmitFillSRetAreaByRegs(std::optional<CAbiStructPlan> retPlan)
    {
        UNWRAP_OPT(plan, retPlan, []() {});
        if (plan.PiecesNum() == 0) {
            return;
        }

        int intIdx                       = 0;
        int floatIdx                     = 0;
        for (const auto& piece : plan.pieces) {
            if (IsFloat(piece.kind)) {
                emit.StoreRec(Stk(piece.kind), HostTraits::RET_FREGS[floatIdx++], IReg::IR_ACC, piece.offset);
            } else {
                emit.StoreRec(Stk(piece.kind), HostTraits::RET_IREGS[intIdx++], IReg::IR_ACC, piece.offset);
            }
        }
    }

    ssize_t Pos()
    {
        auto start  = reader.Start();
        auto cursor = reader.Cursor();
        return cursor - start;
    }

    void AdjustReg(IReg expected, IReg actual)
    {
        if (expected != actual) {
            emit.Mov(expected, actual);
        }
    }

    ForeignStagingResult StageForeignCallArgs(
        Utils::Span<const Location> args,
        CallAbiFlags const& flags,
        Resolution::MethodSignature const& sig,
        const std::optional<CAbiStructPlan>& retPlan
    )
    {
        auto transform = [&](Engine::Term term) { return MakeForeignParam(resolver, term); };
        bool isVarArg  = false;
        for (auto term : sig.Params()) {
            isVarArg |= term.GetKind() == Engine::TermKind::VARARGLABEL;
        }
        auto staging = stager.StageForeign(args, flags, sig.Params(), isVarArg, retPlan, transform);
        if (!staging.result.ok) {
            return staging;
        }
        maxParamPassingSize  = std::max(maxParamPassingSize, staging.result.maxParamPassingSize);
        pendingParamRecSlots = std::move(staging.result.paramRecSlots);
        return staging;
    }

    void StageManagedCallArgs(
        Utils::Span<const Location> args,
        CallAbiFlags const& flags,
        Resolution::MethodSignature const& sig,
        Location* outerTiLoc = nullptr,
        Location* thisTiLoc  = nullptr,
        bool genericParams   = false
    )
    {
        ASSERT(!sig.isVarArg);
#ifdef CBC_ENGINE_ENABLE_INLINER
        managedStackBytes = 0;
#endif
        pendingParamRefSlots.Clear();
        pendingParamRecSlots.Clear();
        pendingDerived    = std::nullopt;
        auto params       = sig.Params();
        auto funcVarCount = sig.tvars.GetLength();
        auto expected     = ManagedArgCount(params.Size(), funcVarCount, flags);
        if (args.Size() != expected) {
            Stream::StringBuffer buf;
            buf.PrintLn(
                "Expected = {}. Actual = {}. ps = {}, ftvs = {}, sret = {}, outerti = {}, abi_kind = {}",
                expected,
                args.Size(),
                params.Size(),
                funcVarCount,
                flags.isSRet,
                flags.hasOuterTi,
                flags.abiKind
            );
            Fail(buf.ToString());
            return;
        }
        Location outerTi = Location::Nil();
        Location thisTi  = Location::Nil();
        auto consume     = [&](ManagedArgRole role, CbcTypeKind kind, Location target) {
            switch (role) {
                case ManagedArgRole::Derived:
                    ASSERT(target.Kind() == Location::IREG);
                    pendingDerived = target.IRegIdx();
                    break;
                case ManagedArgRole::OuterTi: outerTi = target; break;
                case ManagedArgRole::ThisTi:  thisTi = target; break;
                default:                      break;
            }
            if (target.Kind() == Location::SLOT) {
                if (kind == CbcTypeKind::REF)
                    pendingParamRefSlots.PushBack(target.SlotIdx());
                if (kind == CbcTypeKind::REC)
                    pendingParamRecSlots.PushBack(target.SlotIdx());
            }
        };
        auto stackBytes = stager.StageManaged(args, flags, params, funcVarCount, genericParams, consume);
        if (!stackBytes.has_value()) {
            pendingParamRefSlots.Clear();
            pendingParamRecSlots.Clear();
            pendingDerived = std::nullopt;
            Fail("Register kind mismatch");
            return;
        }
        if (outerTiLoc)
            *outerTiLoc = outerTi;
        if (thisTiLoc)
            *thisTiLoc = thisTi;
        maxParamPassingSize = std::max(maxParamPassingSize, *stackBytes);
#ifdef CBC_ENGINE_ENABLE_INLINER
        managedStackBytes = *stackBytes;
#endif
    }

    void Bcc(Format::Width width, Format::CC cc, AnyReg l, AnyReg r, int64_t delta) override
    {
        if (cc.IsFloatingPoint()) {
            // FIXME: support floats
            emit.Bcc(cc, width, FReg::From(l), FReg::From(r), InstructionLabel(Pos() + delta));
        } else {
            emit.Bcc(cc, width, IReg::From(l), IReg::From(r), InstructionLabel(Pos() + delta));
        }
    }

    void BccImm(Format::Width width, Format::CC cc, IReg l, uint64_t imm, int64_t delta) override
    {
        emit.BccImm(cc, width, IReg::From(l), imm, InstructionLabel(Pos() + delta));
    }

    void Nop() override { emit.Nop(); }

    void Jump(int64_t delta) override { emit.Jmp(InstructionLabel(Pos() + delta)); }

    void Mov(Format::Width width, IReg d, IReg s) override { emit.Mov(d, s); }

    void FMov(Format::Width width, FReg d, FReg s) override { emit.Mov(d, s); }

    void FloatToInt(Format::Width, IReg d, FReg s) override { emit.Mov(d, s); }

    void IntToFloat(Format::Width, FReg d, IReg s) override { emit.Mov(d, s); }

    void MovRef(IReg d, IReg s) override { emit.Mov(d, s); }

    void MovImm(Format::Width width, IReg d, uint64_t value) override { emit.MovImm(width, d, value); }

    void FMovImm(FReg d, Utils::Float16 value) override { emit.FMovI16(d, value); }

    virtual void FMovImm(Format::Width width, FReg d, double value) override
    {
        if (width == Format::Width::W32) {
            emit.FMovI32(d, (float)value);
        } else {
            emit.FMovI64(d, value);
        }
    }

    void Binary(Format::Common op, Format::Width width, IReg d, IReg l, IReg r) override
    {
        emit.Binary(op, width, d, l, r);
    }

    void BinaryImm(Format::Common op, Format::Width width, IReg d, IReg l, uint64_t value) override
    {
        emit.BinaryImm(op, width, d, l, value);
    }

    void CBinary(Format::Checked op, Format::Width width, IReg d, IReg l, IReg r) override
    {
        emit.Binary(op, width, d, l, r);
        BindStatePoint();
    }

    void CBinaryImm(Format::Checked op, Format::Width width, IReg d, IReg l, uint64_t value) override
    {
        emit.BinaryImm(op, width, d, l, value);
        BindStatePoint();
    }

    void SBinary(Format::Saturating op, Format::Width width, IReg d, IReg l, IReg r) override
    {
        emit.SatBinary(op, width, d, l, r);
    }

    void SBinaryImm(Format::Saturating op, Format::Width width, IReg d, IReg l, uint64_t value) override
    {
        emit.SatBinaryImm(op, width, d, l, value);
    }

    void FBinary(Format::FloatOperations op, Format::Width width, FReg d, FReg l, FReg r) override
    {
        emit.Binary(op, width, d, l, r);
    }

    void FUnary(Format::FloatOperations op, Format::Width width, FReg d, FReg s) override
    {
        emit.Unary(op, width, d, s);
    }

    void Cast(Format::CastType::Pair cast, AnyReg to, AnyReg from) override
    {
        EmitCast<Format::UncheckedCasts>(cast, to, from);
    }

    void CheckedCast(Format::CastType::Pair cast, AnyReg to, AnyReg from) override
    {
        EmitCast<Format::CheckedCasts>(cast, to, from);
        BindStatePoint();
    }

    template <typename Kind> void EmitCast(Format::CastType::Pair cast, AnyReg to, AnyReg from)
    {
        UNWRAP_OPT(op, Format::CastCode<Kind>::FromPair(cast.from, cast.to), [&]() {
            FailCast(RT::CastKindInfo<Kind>::MNEMONIC, cast);
        });
        emit.Cast(op, to, from);
    }

    void FailCast(std::string_view mnemonic, Format::CastType::Pair cast)
    {
        Fail(
            std::string(mnemonic) + ": unsupported cast " + std::string(Format::CastType::Name(cast.from)) + " -> " +
            std::string(Format::CastType::Name(cast.to))
        );
    }

    void MovBasePtr(IReg dst, bool local) override
    {
        auto basePtr = local ? RTSupport::Execution::GetLocalBasePtr() : RTSupport::Execution::GetGlobalBasePtr();
        emit.MovImm(Format::Width::W64, dst, basePtr.value);
    }

    void BFX(IReg dst, IReg src, Format::Width resW, Format::Width argW, bool sx, uint8_t offset, uint8_t size) override
    {
        // We can ignore resW and argW, because interpreter computes the result in 64-bit number anyway.
        if (sx) {
            emit.BFXS(dst, src, offset, size);
        } else {
            emit.BFXZ(dst, src, offset, size);
        }
    }

    void PrepareRecord(uint16_t ts) override {}

    void NewArr(IReg dst, IReg len, uint32_t typeId) override
    {
        AdjustReg(IReg::IR2, len);
        NewObject(dst, typeId, New::Arr);
    }

    void NewArrGeneric(IReg dst, IReg len, IReg ti) override
    {
        AdjustReg(IReg::IR2, len);
        emit.NewArrGeneric(ti);
        BindStatePoint();
        AdjustReg(dst, IReg::IR1);
    }

    void GcPoint() override
    {
        emit.GcPoint();
        BindStatePoint();
    }

    void ZeroVal(AnyReg dst, IReg ti) override
    {
        auto refPath = emit.NewLabel();
        auto end     = emit.NewLabel();
        emit.BranchIfRef(ti, refPath);
        {
            emit.NewObjGenericOnAcc(ti);
            BindStatePoint();
            AdjustReg(IReg::From(dst), IReg::IR_ACC);
        }
        emit.Jmp(end);
        emit.Bind(refPath);
        emit.MovImm(Format::Width::W64, IReg::From(dst), 0);
        emit.Bind(end);
    }

    virtual void FMathUnary16(Format::FloatMathOp op, FReg dst, FReg src) override
    {
        emit.FMathUnary(op, Format::Width::W16, dst, src);
    }

    virtual void FMathUnary32(Format::FloatMathOp op, FReg dst, FReg src) override
    {
        emit.FMathUnary(op, Format::Width::W32, dst, src);
    }

    virtual void FMathUnary64(Format::FloatMathOp op, FReg dst, FReg src) override
    {
        emit.FMathUnary(op, Format::Width::W64, dst, src);
    }

    virtual void FPowi32(FReg dst, FReg base, IReg exp) override { emit.FPowi(Format::Width::W32, dst, base, exp); }

    virtual void FPowi64(FReg dst, FReg base, IReg exp) override { emit.FPowi(Format::Width::W64, dst, base, exp); }

    void Ld(AnyReg dst, IReg base, uint32_t fieldId) override
    {
        UNWRAP_OPT(field, resolver.Query(Index<InstanceField>(fieldId)), Fail);
        UNWRAP_OPT(offset, field->offset, [&]() {
            LOG_ERROR(Interpretation::Log::preparation, "Failed to get offset of field {}", field);
            Fail();
        });
        auto kind = Ldk(field->fieldType.GetKind());
        if (field->refType.term.IsRecord()) {
            emit.LoadRec(kind, dst, base, offset);
        } else {
            emit.LoadObj(kind, dst, base, offset);
        }
    }

    void LdStatic(AnyReg dst, uint32_t fieldId) override
    {
        UNWRAP_OPT(field, resolver.Query(Index<StaticField>(fieldId)), Fail);
        UNWRAP_OPT(location, field->location, Fail);
        emit.LoadStatic(Ldk(field->fieldType.GetKind()), dst, location);
    }

    int32_t TypedSlotOffset(uint32_t typedSlot, uint32_t fieldOffset = 0)
    {
        return static_cast<int32_t>(static_cast<int64_t>(frameLayout.typedOffset[typedSlot])
                                    + static_cast<int64_t>(fieldOffset)
                                    - static_cast<int64_t>(frameLayout.frameSize));
    }

    std::optional<RTSupport::TypeInfo> TypeSlotTypeInfo(uint16_t slot)
    {
        auto type = resolver.Query(Index<Type>(code.StackAllocSigs()[slot]));
        if (!type.has_value()) {
            Fail();
            return std::nullopt;
        }
        auto ti = type->GetTypeInfo();
        if (!ti.has_value()) {
            Fail();
            return std::nullopt;
        }
        return ti.value();
    }

    void LdTyped(AnyReg dst, uint16_t slot, uint32_t fieldId) override
    {
        UNWRAP_OPT(field, resolver.Query(Index<InstanceField>(fieldId)), Fail);
        UNWRAP_OPT(fieldOffset, field->offset, [&]() {
            LOG_ERROR(Interpretation::Log::preparation, "Failed to get offset of field {}", field);
            Fail();
        });

        ASSERT(field->refType.term.IsRecord());
        auto offset = TypedSlotOffset(slot, fieldOffset);
        emit.LoadFrame(Ldk(field->fieldType.GetKind()), dst, offset);
    }

    void LdDerived(AnyReg dst, IReg baseRef, IReg derived, uint32_t fieldId) override
    {
        UNWRAP_OPT(field, resolver.Query(Index<InstanceField>(fieldId)), Fail);
        UNWRAP_OPT(fieldOffset, field->offset, [&]() {
            LOG_ERROR(Interpretation::Log::preparation, "Failed to get offset of field {}", field);
            Fail();
        });

        emit.LoadDerived(Ldk(field->fieldType.GetKind()), dst, baseRef, derived, fieldOffset);
    }

    void LdGeneric(IReg dst, IReg baseRef, IReg derived, IReg ti, uint32_t fieldId) override
    {
        UNWRAP_OPT(field, resolver.Query(Index<InstanceField>(fieldId)), Fail);
        UNWRAP_OPT(offset, field->offset, Fail);
        ASSERT(field->fieldType.GetKind() == CbcTypeKind::VOID);
        ASSERT(offset == 0);
        emit.LoadGeneric(dst, baseRef, derived, ti);
    }

    void Lea(IReg dst, IReg base, uint32_t fieldId) override
    {
        UNWRAP_OPT(field, resolver.Query(Index<InstanceField>(fieldId)), Fail);
        UNWRAP_OPT(offset, field->offset, [&]() {
            LOG_ERROR(Interpretation::Log::preparation, "Failed to get offset of field {}", field);
            Fail();
        });
        if (field->refType.term.IsRecord()) {
            emit.LoadRec(LDK::LD_LEA, dst, base, offset);
        } else {
            emit.LoadObj(LDK::LD_LEA, dst, base, offset);
        }
    }

    void LeaStatic(IReg dst, IReg dstBaseRef, uint32_t fieldId) override
    {
        UNWRAP_OPT(field, resolver.Query(Index<StaticField>(fieldId)), Fail);
        UNWRAP_OPT(location, field->location, Fail);
        emit.LoadStatic(LDK::LD_LEA, dst, location);
        emit.MovImm(Format::Width::W64, dstBaseRef, RTSupport::Execution::GetGlobalBasePtr().value);
    }

    void LeaGeneric(IReg dst, IReg base, IReg ti, uint32_t fieldId) override
    {
        UNWRAP_OPT(field, resolver.Query(Index<InstanceField>(fieldId)), Fail);
        UNWRAP_OPT(ordinal, field->ordinal, Fail);
        emit.LeaGeneric(dst, base, ti, ordinal);
        if (field->refType.GetKind() == CbcTypeKind::REF) {
            emit.AddI(Format::Width::W64, dst, dst, RTSupport::MetaInfo::ObjectHeaderSize());
        }
    }

    void St(AnyReg src, IReg base, uint32_t fieldId) override
    {
        UNWRAP_OPT(field, resolver.Query(Index<InstanceField>(fieldId)), Fail);
        UNWRAP_OPT(offset, field->offset, [&]() {
            LOG_ERROR(Interpretation::Log::preparation, "Failed to get offset of field {}", field);
            Fail();
        });
        auto kind = Stk(field->fieldType.GetKind());
        if (field->refType.term.IsRecord()) {
            emit.StoreRec(kind, src, base, offset);
        } else {
            emit.StoreObj(kind, src, base, offset);
        }
    }

    void StStatic(AnyReg src, uint32_t fieldId) override
    {
        UNWRAP_OPT(field, resolver.Query(Index<StaticField>(fieldId)), Fail);
        UNWRAP_OPT(location, field->location, Fail);
        emit.StoreStatic(Stk(field->fieldType.GetKind()), src, location);
    }

    void StTyped(AnyReg src, uint16_t slot, uint32_t fieldId) override
    {
        UNWRAP_OPT(field, resolver.Query(Index<InstanceField>(fieldId)), Fail);
        UNWRAP_OPT(fieldOffset, field->offset, [&]() {
            LOG_ERROR(Interpretation::Log::preparation, "Failed to get offset of field {}", field);
            Fail();
        });

        auto offset = TypedSlotOffset(slot, fieldOffset);
        emit.StoreFrame(Stk(field->fieldType.GetKind()), src, offset);
    }

    void StDerived(AnyReg src, IReg baseRef, IReg derived, uint32_t fieldId) override
    {
        UNWRAP_OPT(field, resolver.Query(Index<InstanceField>(fieldId)), Fail);
        UNWRAP_OPT(fieldOffset, field->offset, [&]() {
            LOG_ERROR(Interpretation::Log::preparation, "Failed to get offset of field {}", field);
            Fail();
        });

        emit.StoreDerived(Stk(field->fieldType.GetKind()), src, baseRef, derived, fieldOffset);
    }

    void StGeneric(IReg src, IReg baseRef, IReg derived, IReg ti, uint32_t fieldId) override
    {
        UNWRAP_OPT(field, resolver.Query(Index<InstanceField>(fieldId)), Fail);
        UNWRAP_OPT(offset, field->offset, Fail);
        ASSERT(field->fieldType.GetKind() == CbcTypeKind::VOID);
        emit.StoreGeneric(src, baseRef, derived, ti, offset);
    }

    void LeaBox(IReg dst, IReg base) override
    {
        emit.LoadObj(LDK::LD_LEA, dst, base, RTSupport::MetaInfo::ObjectHeaderSize());
    }

    void Copy(IReg dstBase, IReg dst, IReg srcBase, IReg src, uint32_t typeId) override
    {
        UNWRAP_OPT(type, resolver.Query(Index<Type>(typeId)), Fail);
        UNWRAP_OPT(typeInfo, type.GetTypeInfo(), [&]() {
            LOG_ERROR(Interpretation::Log::preparation, "Failed to get typeinfo for type {}", typeId);
            Fail();
        });
        emit.CopyDerived(dstBase, dst, srcBase, src, typeInfo);
    }

    void CopyGeneric(IReg dstBase, IReg dst, IReg srcBase, IReg src, IReg ti) override
    {
        emit.CopyDerivedGeneric(dstBase, dst, srcBase, src, ti);
    }

    void CopyLocal(IReg dst, IReg src, uint32_t typeId) override
    {
        UNWRAP_OPT(type, resolver.Query(Index<Type>(typeId)), Fail);
        UNWRAP_OPT(typeInfo, type.GetTypeInfo(), Fail);
        emit.CopyLocal(dst, src, typeInfo);
    }

    void CopyToLocal(IReg dst, IReg srcBase, IReg src, uint32_t typeId) override
    {
        UNWRAP_OPT(type, resolver.Query(Index<Type>(typeId)), Fail);
        UNWRAP_OPT(typeInfo, type.GetTypeInfo(), Fail);
        emit.CopyToLocal(dst, srcBase, src, typeInfo);
    }

    void CopyFromLocal(IReg dstBase, IReg dst, IReg src, uint32_t typeId) override
    {
        UNWRAP_OPT(type, resolver.Query(Index<Type>(typeId)), Fail);
        UNWRAP_OPT(typeInfo, type.GetTypeInfo(), Fail);
        emit.CopyFromLocal(dstBase, dst, src, typeInfo);
    }

    void CopyLocalGeneric(IReg dst, IReg src, IReg ti) override { emit.CopyLocalGeneric(dst, src, ti); }

    void CopyToLocalGeneric(IReg dst, IReg srcBase, IReg src, IReg ti) override
    {
        emit.CopyToLocalGeneric(dst, srcBase, src, ti);
    }

    void CopyFromLocalGeneric(IReg dstBase, IReg dst, IReg src, IReg ti) override
    {
        emit.CopyFromLocalGeneric(dstBase, dst, src, ti);
    }

    void CopyTypeSlot(uint16_t dst, uint16_t src) override
    {
        UNWRAP_OPT(dstTi, TypeSlotTypeInfo(dst), Fail);
        UNWRAP_OPT(srcTi, TypeSlotTypeInfo(src), Fail);
        ASSERT(dstTi.UInt() == srcTi.UInt());
        emit.CopyTypeSlot(TypedSlotOffset(dst), TypedSlotOffset(src), dstTi);
    }

    void CopyToTypeSlot(uint16_t dst, IReg srcBase, IReg src) override
    {
        UNWRAP_OPT(ti, TypeSlotTypeInfo(dst), Fail);
        emit.CopyToTypeSlot(TypedSlotOffset(dst), srcBase, src, ti);
    }

    void CopyFromTypeSlot(IReg dstBase, IReg dst, uint16_t src) override
    {
        UNWRAP_OPT(ti, TypeSlotTypeInfo(src), Fail);
        emit.CopyFromTypeSlot(dstBase, dst, TypedSlotOffset(src), ti);
    }

    void CopyTypeSlotGeneric(uint16_t dst, uint16_t src, IReg ti) override
    {
        emit.CopyTypeSlotGeneric(TypedSlotOffset(dst), TypedSlotOffset(src), ti);
    }

    void CopyToTypeSlotGeneric(uint16_t dst, IReg srcBase, IReg src, IReg ti) override
    {
        emit.CopyToTypeSlotGeneric(TypedSlotOffset(dst), srcBase, src, ti);
    }

    void CopyFromTypeSlotGeneric(IReg dstBase, IReg dst, uint16_t src, IReg ti) override
    {
        emit.CopyFromTypeSlotGeneric(dstBase, dst, TypedSlotOffset(src), ti);
    }

    void LeaIndex(IReg dst, IReg src, IReg idx, uint32_t typeId) override
    {
        UNWRAP_OPT(type, resolver.Query(Index<Type>(typeId)), Fail);
        auto kind = type.term.GetKind();
        assert(kind == Engine::TermKind::CANGJIE_ARRAY || kind == Engine::TermKind::VARRAY);
        UNWRAP_OPT(elemType, resolver.QueryElement(type), [&]() {
            LOG_ERROR(Interpretation::Log::preparation, "Failed to get kind for type {}", typeId);
            Fail();
        });
        UNWRAP_OPT(typeInfo, elemType.GetTypeInfo(), [&]() {
            LOG_ERROR(Interpretation::Log::preparation, "Failed to get typeinfo for type {}", typeId);
            Fail();
        });
        emit.LeaIndex(dst, src, idx, typeInfo, kind == Engine::TermKind::CANGJIE_ARRAY);
    }

    void LeaIndexGeneric(IReg dst, IReg src, IReg idx, IReg ti) override { emit.LeaIndexGeneric(dst, src, idx, ti); }

    void LeaConstIndexGeneric(IReg dst, IReg src, int64_t idx, IReg ti) override
    {
        emit.LeaConstIndexGeneric(dst, src, idx, ti);
    }

    void LoadStackRec(IReg r, uint16_t ts) override
    {
        emit.LoadFrame(Format::LoadAccessKind::LD_LEA, r, TypedSlotOffset(ts));
    }

    void LoadTailParam(AnyReg dst, IReg tailReg, int64_t number, Format::LoadAccessKind) override
    {
        if (number < 0 || static_cast<size_t>(number) >= tailParams.Size()) {
            Fail("tail parameter index " + std::to_string(number) + " is out of range");
            return;
        }
        const auto& param = tailParams[static_cast<size_t>(number)];
        LoadRawMemory(dst, tailReg, param.offset, param.ldk);
    }

    void LoadRawMemory(AnyReg dst, IReg base, int64_t offset, Format::LoadAccessKind ldk) override
    {
        emit.LoadRec(ldk, dst, base, offset);
    }

    void StoreRawMemory(AnyReg src, IReg base, int64_t offset, Format::StoreAccessKind stk) override
    {
        emit.StoreRec(stk, src, base, offset);
    }

    void TypeSize(IReg dst, IReg ti) override { emit.TypeSize(dst, ti); }

    void TypeAlign(IReg dst, IReg ti) override { emit.TypeAlign(dst, ti); }

private:
    void TypeSizeAlignSig(IReg dst, uint32_t typeId, bool isSize)
    {
        auto type = resolver.Query(Index<Type>(typeId));
        if (!type.has_value()) {
            Fail("Failed to resolve type for size/align query");
            return;
        }
        ASSERT(!type->term.IsGeneric());
        auto ti = type->GetTypeInfo();
        if (!ti.has_value()) {
            LOG_ERROR(Interpretation::Log::preparation, "Failed to get type info of {}", *type);
            Fail("Failed to get type info for size/align query");
            return;
        }
        auto value = isSize ? RTSupport::MetaInfo::GetTypeSize(*ti) : RTSupport::MetaInfo::GetAlign(*ti);
        emit.MovImm(Format::Width::W64, dst, value);
    }

public:
    void TypeSizeSig(IReg dst, uint32_t typeId) override { TypeSizeAlignSig(dst, typeId, true); }

    void TypeAlignSig(IReg dst, uint32_t typeId) override { TypeSizeAlignSig(dst, typeId, false); }

    void LoadStatic(AnyReg r, uint32_t fieldId) override
    {
        auto f = resolver.Query(Index<StaticField>(fieldId));
        if (!f.has_value()) {
            Fail();
            return;
        }
        auto field = f.value();
        if (!field->location.has_value()) {
            Fail();
            return;
        }
        emit.LoadStatic(Ldk(field->fieldType.GetKind()), r, field->location.value());
    }

    void StoreStatic(AnyReg r, uint32_t fieldId) override
    {
        auto f = resolver.Query(Index<StaticField>(fieldId));
        if (!f.has_value()) {
            Fail();
            return;
        }
        auto field = f.value();
        if (!field->location.has_value()) {
            Fail();
            return;
        }
        emit.StoreStatic(Stk(field->fieldType.GetKind()), r, field->location.value());
    }

    void LoadField(IReg rb, AnyReg rd, uint32_t fieldId) override
    {
        auto f = resolver.Query(Index<InstanceField>(fieldId));
        if (!f.has_value()) {
            Fail();
            return;
        }
        auto field = f.value();
        if (field->offset.has_value()) {
            emit.LoadObj(Ldk(field->fieldType.GetKind()), rd, rb, field->offset.value());
        } else {
            LOG_ERROR(Interpretation::Log::preparation, "Failed to get offset of field {}", field);
            Fail();
        }
    }

    void StoreField(IReg rb, AnyReg rs, uint32_t fieldId) override
    {
        auto f = resolver.Query(Index<InstanceField>(fieldId));
        if (!f.has_value()) {
            Fail();
            return;
        }
        auto field = f.value();
        if (field->offset.has_value()) {
            if (field->refType.GetKind() == CbcTypeKind::REF) {
                emit.StoreObj(Stk(field->fieldType.GetKind()), rs, rb, field->offset.value());
            } else {
                emit.StoreRec(Stk(field->fieldType.GetKind()), rs, rb, field->offset.value());
            }
        } else {
            LOG_ERROR(Interpretation::Log::preparation, "Failed to get offset of field {}", field);
            Fail();
        }
    }

    void LoadTypeInfoGeneric(IReg dst, uint32_t typeId) override
    {
        using namespace Engine;
        auto type = resolver.Query(Index<Type>(typeId));
        if (!type.has_value()) {
            Fail();
            return;
        }
        auto term = resolver.termManager.Globalize(type->term);
        emit.LoadGenericTypeInfo(Bits::Raw64(term));
        AdjustReg(dst, IReg::IR1);
    }

    void LoadTypeInfoSig(IReg dst, uint32_t typeId) override
    {
        auto t = resolver.Query(Index<Type>(typeId));
        if (!t.has_value()) {
            Fail();
            return;
        }
        auto ti = t->GetTypeInfo();
        if (!ti.has_value()) {
            LOG_ERROR(Interpretation::Log::preparation, "Failed to get type info of {}", *t);
            Fail();
            return;
        }
        emit.MovImm(Format::Width::W64, dst, ti->UInt());
    }

    void Offset(IReg dst, IReg ti, uint32_t fieldId, bool accumulate) override
    {
        auto f = resolver.Query(Index<InstanceField>(fieldId));
        if (!f.has_value()) {
            Fail();
            return;
        }
        auto field = f.value();
        if (!field->ordinal.has_value()) {
            Fail();
            return;
        }

        // TODO: one instruction
        if (accumulate) {
            emit.Offset(IReg::IR_ACC, field->ordinal.value(), ti);
            emit.Add(Format::Width::W64, dst, dst, IReg::IR_ACC);
        } else {
            emit.Offset(dst, field->ordinal.value(), ti);
        }

        if (field->refType.GetKind() == CbcTypeKind::REF) {
            emit.AddI(Format::Width::W64, dst, dst, RTSupport::MetaInfo::ObjectHeaderSize());
        }
    }

    void TagGeneric(IReg dst, IReg src, IReg ti, uint32_t typeId) override
    {
        auto t = resolver.Query(Index<Type>(typeId));
        if (!t.has_value()) {
            return Fail("resolution failure");
        }

        auto type      = *t;
        auto typeDefId = Engine::ExtractTypeDefIdentifier(type.term);
        auto typeDef   = Decode::Read(session, typeDefId);

        auto refPath = emit.NewLabel();
        auto end     = emit.NewLabel();
        emit.BranchIfRef(ti, refPath);
        emit.LoadObj(LDK::LD_U8, dst, src, RTSupport::MetaInfo::ObjectHeaderSize());
        emit.Jmp(end);
        emit.Bind(refPath);

        emit.LoadObj(LDK::LD_REF, dst, src, RTSupport::MetaInfo::ObjectHeaderSize());
        switch (typeDef->enumKind) {
            case Image::EnumKind::OPTION0: // enum { Some(T), None }
                emit.SCC(Format::CC::REQ, Format::Width::W64, dst, dst, IReg::IRZ);
                break;
            case Image::EnumKind::OPTION1: // enum { None, Some(T) }
                emit.SCC(Format::CC::RNE, Format::Width::W64, dst, dst, IReg::IRZ);
                break;
            default: return Fail("unexpected enum kind");
        }

        emit.Bind(end);
    }

    void PayloadGeneric(IReg dst, IReg src, IReg underlyingTypeInfo, IReg optionTypeInfo, uint32_t optionTypeInfoId)
        override
    {
        auto t = resolver.Query(Index<Type>(optionTypeInfoId));
        if (!t.has_value()) {
            return Fail("resolution failure");
        }

        emit.LeaGeneric(IReg::IR_ACC, src, optionTypeInfo, 1);
        emit.AddI(Format::Width::W64, IReg::IR_ACC, IReg::IR_ACC, RTSupport::MetaInfo::ObjectHeaderSize());
        emit.LoadGeneric(dst, src, IReg::IR_ACC, underlyingTypeInfo);
        BindStatePoint();
    }

    void NewNoneGeneric(IReg dst, IReg underlyingTypeInfo, IReg optionTypeInfo, uint32_t optionTypeInfoId) override
    {
        auto t = resolver.Query(Index<Type>(optionTypeInfoId));
        if (!t.has_value()) {
            return Fail("resolution failure");
        }
        auto type      = *t;
        auto typeDefId = Engine::ExtractTypeDefIdentifier(type.term);
        auto typeDef   = Decode::Read(session, typeDefId);

        emit.NewObjGenericOnAcc(optionTypeInfo);
        BindStatePoint();
        if (typeDef->enumKind == Image::EnumKind::OPTION0) {
            emit.InitNoneGenericOpt0(underlyingTypeInfo);
        }
        emit.Mov(dst, IReg::IR_ACC);
    }

    void NewSomeGeneric(IReg dst, IReg src, IReg underlyingTypeInfo, IReg optionTypeInfo, uint32_t optionTypeInfoId)
        override
    {
        auto t = resolver.Query(Index<Type>(optionTypeInfoId));
        if (!t.has_value()) {
            return Fail("resolution failure");
        }

        auto type      = *t;
        auto typeDefId = Engine::ExtractTypeDefIdentifier(type.term);
        auto typeDef   = Decode::Read(session, typeDefId);
        emit.NewObjGenericOnAcc(optionTypeInfo);
        BindStatePoint();
        emit.InitSomeGeneric(src, underlyingTypeInfo, typeDef->enumKind == Image::EnumKind::OPTION0);
        emit.Mov(dst, IReg::IR_ACC);
    }

    void AssignGeneric(IReg dst, IReg src, IReg ti) override { emit.AssignGeneric(dst, src, ti); }

    void InstanceOfGeneric(IReg dst, IReg obj, IReg ti) override { emit.InstanceOfGeneric(dst, obj, ti); }

    void AtomicLoad(IReg dst, IReg obj, uint32_t fieldId) override
    {
        auto f = resolver.Query(Index<InstanceField>(fieldId));
        if (!f.has_value()) {
            Fail();
            return;
        }
        auto field = f.value();
        if (!field->offset.has_value()) {
            LOG_ERROR(Interpretation::Log::preparation, "Failed to get offset of field {}", field);
            Fail();
            return;
        }
        auto ldk = Ldk(field->fieldType.GetKind());
        emit.AtomicLoad(dst, ldk, obj, field->offset.value());
    }

    void AtomicStore(IReg src, IReg obj, uint32_t fieldId) override
    {
        auto f = resolver.Query(Index<InstanceField>(fieldId));
        if (!f.has_value()) {
            Fail();
            return;
        }
        auto field = f.value();
        if (!field->offset.has_value()) {
            LOG_ERROR(Interpretation::Log::preparation, "Failed to get offset of field {}", field);
            Fail();
            return;
        }
        auto stk = Stk(field->fieldType.GetKind());
        emit.AtomicStore(src, stk, obj, field->offset.value());
    }

    void CAS(IReg dst, IReg obj, IReg expected, IReg newVal, uint32_t fieldId) override
    {
        auto f = resolver.Query(Index<InstanceField>(fieldId));
        if (!f.has_value()) {
            Fail();
            return;
        }
        auto field = f.value();
        if (!field->offset.has_value()) {
            LOG_ERROR(Interpretation::Log::preparation, "Failed to get offset of field {}", field);
            Fail();
            return;
        }
        auto stk = Stk(field->fieldType.GetKind());
        RT::Opcode opc;
        switch (stk) {
            case Format::StoreAccessKind::ST_8:   opc = RT::Opcode::CAS_8; break;
            case Format::StoreAccessKind::ST_16:  opc = RT::Opcode::CAS_16; break;
            case Format::StoreAccessKind::ST_32:  opc = RT::Opcode::CAS_32; break;
            case Format::StoreAccessKind::ST_64:  opc = RT::Opcode::CAS_64; break;
            case Format::StoreAccessKind::ST_REF: opc = RT::Opcode::CAS_REF; break;
            default:                              FATAL("unexpected kind %d", stk);
        }
        emit.CAS(opc, dst, obj, expected, newVal, field->offset.value());
    }

    void AtomicSwap(IReg dst, IReg obj, IReg src, uint32_t fieldId) override
    {
        auto f = resolver.Query(Index<InstanceField>(fieldId));
        if (!f.has_value()) {
            Fail();
            return;
        }
        auto field = f.value();
        if (!field->offset.has_value()) {
            LOG_ERROR(Interpretation::Log::preparation, "Failed to get offset of field {}", field);
            Fail();
            return;
        }
        auto stk = Stk(field->fieldType.GetKind());
        RT::Opcode opc;
        switch (stk) {
            case Format::StoreAccessKind::ST_8:   opc = RT::Opcode::ATOMIC_SWAP_8; break;
            case Format::StoreAccessKind::ST_16:  opc = RT::Opcode::ATOMIC_SWAP_16; break;
            case Format::StoreAccessKind::ST_32:  opc = RT::Opcode::ATOMIC_SWAP_32; break;
            case Format::StoreAccessKind::ST_64:  opc = RT::Opcode::ATOMIC_SWAP_64; break;
            case Format::StoreAccessKind::ST_REF: opc = RT::Opcode::ATOMIC_SWAP_REF; break;
            default:                              FATAL("unexpected kind %d", stk);
        }
        emit.AtomicOp(opc, dst, obj, src, field->offset.value());
    }

    void AtomicFetchAdd(IReg dst, IReg obj, IReg src, uint32_t fieldId) override
    {
        auto f = resolver.Query(Index<InstanceField>(fieldId));
        if (!f.has_value()) {
            Fail();
            return;
        }
        auto field = f.value();
        if (!field->offset.has_value()) {
            LOG_ERROR(Interpretation::Log::preparation, "Failed to get offset of field {}", field);
            Fail();
            return;
        }
        auto stk = Stk(field->fieldType.GetKind());
        RT::Opcode opc;
        switch (stk) {
            case Format::StoreAccessKind::ST_8:  opc = RT::Opcode::ATOMIC_FETCH_ADD_8; break;
            case Format::StoreAccessKind::ST_16: opc = RT::Opcode::ATOMIC_FETCH_ADD_16; break;
            case Format::StoreAccessKind::ST_32: opc = RT::Opcode::ATOMIC_FETCH_ADD_32; break;
            case Format::StoreAccessKind::ST_64: opc = RT::Opcode::ATOMIC_FETCH_ADD_64; break;
            default:                             FATAL("unexpected kind %d", stk);
        }
        emit.AtomicOp(opc, dst, obj, src, field->offset.value());
    }

    void AtomicFetchSub(IReg dst, IReg obj, IReg src, uint32_t fieldId) override
    {
        auto f = resolver.Query(Index<InstanceField>(fieldId));
        if (!f.has_value()) {
            Fail();
            return;
        }
        auto field = f.value();
        if (!field->offset.has_value()) {
            LOG_ERROR(Interpretation::Log::preparation, "Failed to get offset of field {}", field);
            Fail();
            return;
        }
        auto stk = Stk(field->fieldType.GetKind());
        RT::Opcode opc;
        switch (stk) {
            case Format::StoreAccessKind::ST_8:  opc = RT::Opcode::ATOMIC_FETCH_SUB_8; break;
            case Format::StoreAccessKind::ST_16: opc = RT::Opcode::ATOMIC_FETCH_SUB_16; break;
            case Format::StoreAccessKind::ST_32: opc = RT::Opcode::ATOMIC_FETCH_SUB_32; break;
            case Format::StoreAccessKind::ST_64: opc = RT::Opcode::ATOMIC_FETCH_SUB_64; break;
            default:                             FATAL("unexpected kind %d", stk);
        }
        emit.AtomicOp(opc, dst, obj, src, field->offset.value());
    }

    void AtomicFetchAnd(IReg dst, IReg obj, IReg src, uint32_t fieldId) override
    {
        auto f = resolver.Query(Index<InstanceField>(fieldId));
        if (!f.has_value()) {
            Fail();
            return;
        }
        auto field = f.value();
        if (!field->offset.has_value()) {
            LOG_ERROR(Interpretation::Log::preparation, "Failed to get offset of field {}", field);
            Fail();
            return;
        }
        auto stk = Stk(field->fieldType.GetKind());
        RT::Opcode opc;
        switch (stk) {
            case Format::StoreAccessKind::ST_8:  opc = RT::Opcode::ATOMIC_FETCH_AND_8; break;
            case Format::StoreAccessKind::ST_16: opc = RT::Opcode::ATOMIC_FETCH_AND_16; break;
            case Format::StoreAccessKind::ST_32: opc = RT::Opcode::ATOMIC_FETCH_AND_32; break;
            case Format::StoreAccessKind::ST_64: opc = RT::Opcode::ATOMIC_FETCH_AND_64; break;
            default:                             FATAL("unexpected kind %d", stk);
        }
        emit.AtomicOp(opc, dst, obj, src, field->offset.value());
    }

    void AtomicFetchOr(IReg dst, IReg obj, IReg src, uint32_t fieldId) override
    {
        auto f = resolver.Query(Index<InstanceField>(fieldId));
        if (!f.has_value()) {
            Fail();
            return;
        }
        auto field = f.value();
        if (!field->offset.has_value()) {
            LOG_ERROR(Interpretation::Log::preparation, "Failed to get offset of field {}", field);
            Fail();
            return;
        }
        auto stk = Stk(field->fieldType.GetKind());
        RT::Opcode opc;
        switch (stk) {
            case Format::StoreAccessKind::ST_8:  opc = RT::Opcode::ATOMIC_FETCH_OR_8; break;
            case Format::StoreAccessKind::ST_16: opc = RT::Opcode::ATOMIC_FETCH_OR_16; break;
            case Format::StoreAccessKind::ST_32: opc = RT::Opcode::ATOMIC_FETCH_OR_32; break;
            case Format::StoreAccessKind::ST_64: opc = RT::Opcode::ATOMIC_FETCH_OR_64; break;
            default:                             FATAL("unexpected kind %d", stk);
        }
        emit.AtomicOp(opc, dst, obj, src, field->offset.value());
    }

    void AtomicFetchXor(IReg dst, IReg obj, IReg src, uint32_t fieldId) override
    {
        auto f = resolver.Query(Index<InstanceField>(fieldId));
        if (!f.has_value()) {
            Fail();
            return;
        }
        auto field = f.value();
        if (!field->offset.has_value()) {
            LOG_ERROR(Interpretation::Log::preparation, "Failed to get offset of field {}", field);
            Fail();
            return;
        }
        auto stk = Stk(field->fieldType.GetKind());
        RT::Opcode opc;
        switch (stk) {
            case Format::StoreAccessKind::ST_8:  opc = RT::Opcode::ATOMIC_FETCH_XOR_8; break;
            case Format::StoreAccessKind::ST_16: opc = RT::Opcode::ATOMIC_FETCH_XOR_16; break;
            case Format::StoreAccessKind::ST_32: opc = RT::Opcode::ATOMIC_FETCH_XOR_32; break;
            case Format::StoreAccessKind::ST_64: opc = RT::Opcode::ATOMIC_FETCH_XOR_64; break;
            default:                             FATAL("unexpected kind %d", stk);
        }
        emit.AtomicOp(opc, dst, obj, src, field->offset.value());
    }

    bool IsFuture(const Type& type)
    {
        if (type.term.GetKind() != Engine::TermKind::TYPE) {
            return false;
        }

        auto identifier = Engine::ExtractTypeDefIdentifier(type.term);
        auto def        = Decode::Read(session, identifier);
        return Decode::Read(session, def.GetName()).compare("std.core:Future") == 0;
    }

    std::optional<Type> NewObject(IReg dst, uint32_t typeId, New kind)
    {
        auto t = resolver.Query(Index<Type>(typeId));
        if (!t.has_value()) {
            Fail();
            return std::nullopt;
        }
        auto ti = t->GetTypeInfo();
        if (!ti.has_value()) {
            LOG_ERROR(Interpretation::Log::preparation, "Failed to get type info of {}", *t);
            Fail();
            return std::nullopt;
        }

        if (kind == New::Obj && IsFuture(*t)) {
            kind = New::ObjPinned;
        }

        auto typeInfo = *ti;
        switch (kind) {
            case New::Obj:       emit.NewObj(typeInfo, false); break;
            case New::Arr:       emit.NewArr(typeInfo); break;
            case New::ObjPinned: emit.NewObj(typeInfo, true); break;
        }
        BindStatePoint();
        AdjustReg(dst, IReg::IR1);
        return *t;
    }

    void NewObj(IReg dst, uint32_t typeId) override { NewObject(dst, typeId, New::Obj); }

    void LeaCForeign(IReg dst, uint32_t methodId) override
    {
        UNWRAP_OPT(method, resolver.Query(Index<DirectCall>(methodId)), Fail);
        if (auto data = std::get_if<DirectCall::Compiled>(&method->data)) {
            emit.MovImm(Format::Width::W64, dst, data->funcPtr);
        } else {
            Fail();
        }
    }

    void CallCFunc(IReg target, uint32_t methodId, Utils::Span<const Location> args) override
    {
        auto ref = Decode::Read(
            session,
            Image::RefIdentifier<Image::MethodReference>(Image::RefId<Image::MethodReference>(methodId), fileId)
        );
        auto sig   = Engine::TermManager::Resolve(session, ref.methodSig);
        auto tvars = Engine::TermManager::Resolve(session, ref.tvars);
        ASSERT(tvars.GetLength() == 0);
        Resolution::MethodSignature methodSig = { .resolver = &resolver,
                                                  .term     = sig,
                                                  .tvars    = tvars }; // synthetic method signature
        auto flags   = MakeCallAbiFlags(ref.flags, ref.abiKind);
        auto retPlan                          = stager.StageForeignStructRet(resolver, methodSig, flags);
        if (flags.isSRet && !retPlan.has_value()) {
            Fail("Unable to plan struct returning");
            return;
        }
        auto staged = StageForeignCallArgs(args, flags, methodSig, retPlan);
        if (!staged.result.ok) {
            Fail(std::move(staged.result.failure));
            return;
        }
        ASSERTION(staged.stackBytes <= UINT8_MAX, "too many stack arguments in foreign call");
        emit.CallCFunc(target, staged.stackBytes, staged.fregs);
        EmitFillSRetAreaByRegs(retPlan);
        BindStatePoint();
        EmitReturnedTo();
    }

    CallAbiFlags MakeCallAbiFlags(Image::MethodRefFlags flags, Image::MethodAbiKind abiKind) const
    {
        return { .isSRet     = flags.Is(Image::MethodRefFlag::SRET),
                 .hasOuterTi = flags.Is(Image::MethodRefFlag::HAS_OUTER_TI),
                 .abiKind    = abiKind };
    }

    void CallDirect(uint32_t methodId, Utils::Span<const Location> args) override
    {
        UNWRAP_OPT(method, resolver.Query(Index<DirectCall>(methodId)), [&]() {
            Fail("Failed to resolve direct call @" + std::to_string(methodId));
        });

        auto ref = Decode::Read(
            session,
            Image::RefIdentifier<Image::MethodReference>(Image::RefId<Image::MethodReference>(methodId), fileId)
        );
        auto compiled  = std::get_if<DirectCall::Compiled>(&method->data);
        auto callFlags = MakeCallAbiFlags(ref.flags, ref.abiKind);

        if (compiled && compiled->isForeign) {
            auto retPlan = stager.StageForeignStructRet(resolver, method->signature, callFlags);
            if (callFlags.isSRet && !retPlan.has_value()) {
                Fail("Unable to plan struct returning");
                return;
            }
            auto staged = StageForeignCallArgs(args, callFlags, method->signature, retPlan);
            if (!staged.result.ok) {
                Fail(std::move(staged.result.failure));
                return;
            }
            EmitLogCall("call.2n", method);
            ASSERTION(staged.stackBytes <= UINT8_MAX, "too many stack arguments in foreign call");
            emit.DirectCall2n(compiled->funcPtr, staged.stackBytes, staged.fregs);
            BindStatePoint();
            EmitFillSRetAreaByRegs(retPlan);
        } else if (compiled) {
            // AOT managed call
            StageManagedCallArgs(args, callFlags, method->signature);
            EmitLogCall("call.2c", method);
            emit.DirectCall2c(compiled->funcPtr);
            BindStatePoint();
        } else {
            // CBC managed call
            StageManagedCallArgs(args, callFlags, method->signature);
            EmitLogCall("call.2i", method);
            auto fuh = std::get<Interpretation::DynamicFunctionHandle*>(method->data);
#ifdef CBC_ENGINE_ENABLE_INLINER
            if (managedStackBytes != 0) {
                auto call = emit.NewLabel();
                emit.Bind(call);
                stackCalls.emplace_back(InstructionLabel(startPosition), call, managedStackBytes);
            }
#endif
            emit.DirectCall2i(reinterpret_cast<uintptr_t>(fuh));
            BindStatePoint();
        }
        EmitReturnedTo();
    }

    void CallVirtual(uint32_t methodId, Utils::Span<const Location> args) override
    {
        auto m = resolver.Query(Index<VirtualCall>(methodId));
        if (!m.has_value()) {
            Fail();
            return;
        }
        auto method = m.value();
        auto ref    = Decode::Read(
            session,
            Image::RefIdentifier<Image::MethodReference>(Image::RefId<Image::MethodReference>(methodId), fileId)
        );
        StageManagedCallArgs(args, MakeCallAbiFlags(ref.flags, ref.abiKind), method->signature);
        EmitLogCall("call.virt", method);
        emit.VirtualCall(method->methodNum, method->extDefNum, method->sret);
        BindStatePoint();
        EmitReturnedTo();
    }

    static uint16_t ArgNumber(Location loc)
    {
        uint16_t argnum = 0;
        if (loc.Kind() == Location::NIL) {
            argnum = Interpretation::StaticCallTypeInfoArgs::NONE;
        } else if (loc.Kind() == Location::IREG) {
            argnum = loc.IRegIdx();
            ASSERT(argnum < IReg::COUNT);
        } else if (loc.Kind() == Location::SLOT) {
            argnum = loc.SlotIdx() + IReg::COUNT;
        } else {
            ASSERTION(false, "outerti loc can not be freg");
        }
        return argnum;
    }

    void CallInterf(uint32_t methodId, Utils::Span<const Location> args) override
    {
        auto m = resolver.Query(Index<InterfaceCall>(methodId));
        if (!m.has_value()) {
            Fail();
            return;
        }
        auto method = m.value();
        auto ti     = method->refType.GetTypeInfo();
        if (!ti.has_value()) {
            Fail();
            return;
        }
        auto ref = Decode::Read(
            session,
            Image::RefIdentifier<Image::MethodReference>(Image::RefId<Image::MethodReference>(methodId), fileId)
        );

        auto flags         = MakeCallAbiFlags(ref.flags, ref.abiKind);
        Location thisTiLoc = Location::Nil();
        StageManagedCallArgs(args, flags, method->signature, nullptr, &thisTiLoc);
        EmitLogCall("call.interf", method);

        uint16_t thisTiLocArgNum = ArgNumber(thisTiLoc);

        Interpretation::StaticCallTypeInfoArgs tiArgs = {
            .outerTi = Interpretation::StaticCallTypeInfoArgs::NONE,
            .thisTi  = thisTiLocArgNum,
        };

        emit.InterfaceCall(method->methodNum, *ti, flags.isSRet, tiArgs);
        BindStatePoint();
        EmitReturnedTo();
    }

    void CallInterfGeneric(uint16_t _, uint32_t methodId, Utils::Span<const Location> args) override
    {
        auto m = resolver.Query(Index<InterfaceCall>(methodId));
        if (!m.has_value()) {
            Fail();
            return;
        }
        auto method = m.value();
        auto ref    = Decode::Read(
            session,
            Image::RefIdentifier<Image::MethodReference>(Image::RefId<Image::MethodReference>(methodId), fileId)
        );
        auto flags          = MakeCallAbiFlags(ref.flags, ref.abiKind);
        Location outerTiLoc = Location::Nil();
        Location thisTiLoc  = Location::Nil();
        StageManagedCallArgs(args, flags, method->signature, &outerTiLoc, &thisTiLoc);
        EmitLogCall("call.interf.g", method);

        uint16_t outerTiLocArgNum = ArgNumber(outerTiLoc);
        uint16_t thisTiLocArgNum  = ArgNumber(thisTiLoc);

        Interpretation::StaticCallTypeInfoArgs tiArgs = {
            .outerTi = outerTiLocArgNum,
            .thisTi  = thisTiLocArgNum,
        };

        EmitLogCall("call.interf.g", method);
        emit.InterfaceCallGeneric(method->methodNum, flags.isSRet, tiArgs);
        BindStatePoint();
        EmitReturnedTo();
    }

    void Spawn(IReg closure, uint32_t typeId) override
    {
        AdjustReg(IReg::IR_ACC, closure);

        auto t = resolver.QueryFutureByFunctional(Index<Type>(typeId));
        if (!t.has_value()) {
            Fail();
            return;
        }
        auto type        = t.value();
        auto optTypeInfo = type.GetTypeInfo();
        if (!optTypeInfo.has_value()) {
            Fail();
            return;
        }
        auto typeInfo = *optTypeInfo;
        emit.Spawn(typeInfo);
        BindStatePoint();
    }

    void SpawnFuture(IReg future, uint32_t /*typeId*/) override
    {
        AdjustReg(IReg::IR_ACC, future);
        emit.SpawnFuture();
        BindStatePoint();
    }

    void CallClosure(uint32_t typeId, bool generic, Utils::Span<const Location> args) override
    {
        auto t = resolver.Query(Index<Type>(typeId));
        if (!t.has_value() || t->term.GetKind() != Engine::TermKind::FUNCTIONAL) {
            return Fail("failed to resolve type");
        }
        auto term    = t->term;
        auto retType = term.Subterm(term.GetLength() - 1);

        // For instantiated version of closure `sret` can be computed
        // by retType kind.
        bool sret = (resolver.Wrap(retType).GetKind() == TK::REC) || generic;

        Resolution::MethodSignature sig { &resolver, term, Engine::Term::Predefined(Engine::TermKind::NIL) };
        StageManagedCallArgs(
            args,
            { .isSRet = sret, .hasOuterTi = true, .abiKind = Image::MethodAbiKind::REF_RECEIVER },
            sig,
            nullptr,
            nullptr,
            generic
        );

        if (generic) {
            // Generic calls of closure are always considered as `sret`.
            emit.CallClosureGeneric();
            BindStatePoint();
            return;
        }

        emit.CallClosure(sret);
        BindStatePoint();
    }

    void NewClosure(IReg dst, uint32_t typeId) override
    {
        auto type = NewObject(IReg::IR1, typeId, New::Obj); // has BindStatePoint call inside
        if (!type.has_value()) {
            return;
        }

        auto typeDefId = Engine::TypeTermId(type->term).GetIdentifier();
        auto typeDef   = Decode::Read(resolver, typeDefId);

        // - Get 1th methodId out of iterator.
        // - Emit `InitClosure` with flags of 1th method.
        // - Ensure that there are only two methods in the closure type.
        int idx = 0;
        for (auto methodId : Decode::Resolve(resolver, typeDef.GetVirtualMethods())) {
            if (idx == 1) {
                auto method = Decode::Read(resolver, methodId);
                auto sret   = method.GetFlags().Is(Image::MethodFlag::SRET);

                emit.InitClosure(sret);
                AdjustReg(dst, IReg::IR1);
            }
            idx++;
        }
        if (idx != 2) {
            Fail("failed to find instantiated version of method in closure");
        }
    }

    void NewObjGeneric(IReg ti, uint32_t typeId) override
    {
        auto type = resolver.Query(Index<Type>(typeId));
        if (!type.has_value()) {
            Fail("failed to resolve generic object type");
            return;
        }

        emit.NewObjGeneric(ti, IsFuture(*type));
        BindStatePoint();
    }

    void NewClosureGeneric(IReg ti, uint32_t typeId) override
    {
        auto type = resolver.Query(Index<Type>(typeId));
        if (!type.has_value()) {
            return;
        }

        emit.NewObjGeneric(ti);
        BindStatePoint();
        emit.InitClosure(true); // generic closures are always SRET
    }

    void Scc(Format::Width width, Format::CC cc, IReg d, AnyReg l, AnyReg r) override
    {
        if (cc.IsFloatingPoint()) {
            emit.SCC(cc, width, d, FReg::From(l), FReg::From(r));
        } else {
            emit.SCC(cc, width, d, IReg::From(l), IReg::From(r));
        }
    }

    void SccImm(Format::Width width, Format::CC cc, IReg d, IReg l, uint64_t imm) override
    {
        emit.SCCImm(cc, width, d, l, imm);
    }

    void Ret(Format::Width width, IReg src) override
    {
        AdjustReg(IReg::IR1, src);
        emit.Ret();
    }

    void FRet(Format::Width width, FReg src) override
    {
        if (src != FReg::FR0) {
            emit.Mov(FReg::FR0, src);
        }
        emit.Ret();
    }

    void RetRef(IReg src) override
    {
        AdjustReg(IReg::IR1, src);
        emit.Ret();
    }

    void DivCheck(IReg reg) override
    {
        emit.DivCheck(reg);
        BindStatePoint();
    }

    void NullCheck(IReg reg) override
    {
        emit.NullCheck(reg);
        BindStatePoint();
    }

    void Catch(IReg reg) override { emit.Catch(reg); }

    void Throw(IReg reg) override { emit.Throw(reg); }

    void InstanceOf(IReg dst, IReg obj, uint32_t typeId) override
    {
        auto t = resolver.Query(Index<Type>(typeId));
        if (!t.has_value()) {
            Fail();
            return;
        }
        auto type = t.value();
        if (!type.GetTypeInfo().has_value()) {
            LOG_ERROR(Interpretation::Log::preparation, "Failed to get type info of {}", type);
            Fail();
            return;
        }

        auto typeInfo = type.GetTypeInfo().value();
        emit.InstanceOf(dst, obj, typeInfo);
    }

    void LoadTypeInfoObj(IReg dst, IReg obj) override { emit.LoadObj(Format::LoadAccessKind::LD_64, dst, obj, 0); }

    void InitObj(uint16_t ts) override { FATAL("not implemented"); }

    void InitString(uint16_t ts, uint32_t offset) override
    {
        auto str = resolver.QueryString(offset);
        // FIXME: string intern!
        if (str.size() > UINT32_MAX) {
            // TODO: log
            Fail();
        }
        // TODO: allocate proper array in heap?
        size_t size = str.size();
        auto mem    = std::malloc(sizeof(Interpretation::StringStorage) + size + 1);
        if (!mem) {
            Fail("out of memory on string literal allocation");
            return;
        }

        auto ti = [&]() {
            // Lazily computed once, the computation is guaranteed to be idempotent.
            static std::atomic<RTSupport::TypeInfo> cache;
            if (auto res = cache.load(std::memory_order_acquire); res.Raw() != nullptr) {
                return RTSupport::TypeInfo(res);
            }

            Engine::Term typeByte = Engine::Term::Predefined(Engine::TermKind::U8);
            auto typeByteArray = Engine::TermManager::NewTermWithId(session, Engine::TagTermId(Engine::TermKind::CANGJIE_ARRAY), true, Utils::Span(&typeByte, 1));
            auto& manager = Engine::TypeInfoManager::Of(session);

            auto result = *manager.AcquireTypeInfo(session, typeByteArray);
            cache.store(result, std::memory_order_release);
            return result;
        }();

        auto storage = new (mem) Interpretation::StringStorage { ti, size };
        std::memcpy(storage->string, str.data(), size);
        storage->string[size] = 0;
        emit.StringLit(storage, TypedSlotOffset(ts));
    }

    void ArrayLength(IReg dst, IReg arr) override
    {
        emit.LoadObj(Format::LoadAccessKind::LD_64, dst, arr, RTSupport::MetaInfo::ObjectHeaderSize());
    }

    void ArrayIndexCheck(IReg length, IReg index) override
    {
        emit.ArrayIndexCheck(length, index);
        BindStatePoint();
    }

    int32_t UntypedSlotOffset(uint16_t us) { return frameLayout.UntypedSlotOffset(us); }

    void LoadUntyped(AnyReg dst, Format::LoadAccessKind ldk, uint16_t us) override
    {
        emit.LoadFrame(ldk, dst, UntypedSlotOffset(us));
    }

    void StoreUntyped(AnyReg src, Format::StoreAccessKind stk, uint16_t us) override
    {
        emit.StoreFrame(stk, src, UntypedSlotOffset(us));
    }

    void StoreUntypedImm(uint64_t imm, uint16_t us) override
    {
        emit.StoreFrameImm(Format::StoreAccessKind::ST_64, imm, UntypedSlotOffset(us));
    }

    void LoadTyped(AnyReg dst, uint16_t ts, uint16_t fieldId) override
    {
        auto f = resolver.Query(Index<InstanceField>(fieldId));
        if (!f.has_value()) {
            Fail();
            return;
        }
        auto field = f.value();
        if (field->offset.has_value()) {
            auto offset = TypedSlotOffset(ts, field->offset.value());
            emit.LoadFrame(Ldk(field->fieldType.GetKind()), dst, offset);
        } else {
            LOG_ERROR(Interpretation::Log::preparation, "Failed to get offset of field {}", field);
            Fail();
        }
    }

    void StoreTyped(AnyReg src, uint16_t ts, uint16_t fieldId) override
    {
        auto f = resolver.Query(Index<InstanceField>(fieldId));
        if (!f.has_value()) {
            Fail();
            return;
        }
        auto field = f.value();
        if (field->offset.has_value()) {
            auto offset = TypedSlotOffset(ts, field->offset.value());
            emit.StoreFrame(Stk(field->fieldType.GetKind()), src, offset);
        } else {
            LOG_ERROR(Interpretation::Log::preparation, "Failed to get offset of field {}", field);
            Fail();
        }
    }

    void StoreTypedImm(uint64_t imm, uint16_t ts, uint16_t fieldId) override
    {
        auto f = resolver.Query(Index<InstanceField>(fieldId));
        if (!f.has_value()) {
            Fail();
            return;
        }
        auto field = f.value();
        if (field->offset.has_value()) {
            auto offset = TypedSlotOffset(ts, field->offset.value());
            emit.StoreFrameImm(Stk(field->fieldType.GetKind()), imm, offset);
        } else {
            LOG_ERROR(Interpretation::Log::preparation, "Failed to get offset of field {}", field);
            Fail();
        }
    }

    void LoadArray(AnyReg dst, Format::LoadAccessKind ldk, IReg arr, IReg idx) override
    {
        emit.LoadArray(ldk, dst, arr, idx);
    }

    void StoreArray(AnyReg src, Format::StoreAccessKind stk, IReg arr, IReg idx) override
    {
        emit.StoreArray(stk, src, arr, idx);
    }

    void TypeArg(IReg ti, int idx, IReg dst) override { emit.TypeArg(dst, ti, idx); }

    Interpretation::BuiltinType ToBuiltin(Engine::TermKind tk)
    {
        using namespace Interpretation;
        switch (tk) {
            case Engine::TermKind::UNIT:    return BUILTIN_UNIT;
            case Engine::TermKind::BOOLEAN: return BUILTIN_BOOLEAN;
            case Engine::TermKind::U8:      return BUILTIN_U8;
            case Engine::TermKind::I8:      return BUILTIN_I8;
            case Engine::TermKind::U16:     return BUILTIN_U16;
            case Engine::TermKind::I16:     return BUILTIN_I16;
            case Engine::TermKind::U32:     return BUILTIN_U32;
            case Engine::TermKind::I32:     return BUILTIN_I32;
            case Engine::TermKind::U64:     return BUILTIN_U64;
            case Engine::TermKind::I64:     return BUILTIN_I64;
            case Engine::TermKind::UADDR:   return BUILTIN_UADDR;
            case Engine::TermKind::IADDR:   return BUILTIN_IADDR;
            case Engine::TermKind::F16:     return BUILTIN_F16;
            case Engine::TermKind::F32:     return BUILTIN_F32;
            case Engine::TermKind::F64:     return BUILTIN_F64;
            case Engine::TermKind::UCHAR32: return BUILTIN_RUNE;
            case Engine::TermKind::BSTRING: return BUILTIN_CSTRING;
            case Engine::TermKind::NOTHING: return BUILTIN_NOTHING;

            default: Fail("unexpected builtin kind"); return Interpretation::BUILTIN_I64;
        }
    }

    void Box(AnyReg src, IReg dst, uint32_t type) override
    {
        if (type < Engine::Term::FIRST_NON_PRIMITIVE) {
            auto tk = Engine::TermKind(type);
            auto bt = ToBuiltin(tk);
            emit.NewBox(bt); // Spoils IR_ACC
            BindStatePoint();
            // Unit's box contains only the object header.
            if (bt != Interpretation::BUILTIN_UNIT) {
                emit.StoreObj(Stk(bt), src, IReg::IR_ACC, RTSupport::MetaInfo::ObjectHeaderSize());
            }
            AdjustReg(dst, IReg::IR_ACC);
        } else {
            auto t = resolver.Query(Index<Type>(type));
            if (!t.has_value()) {
                Fail();
                return;
            }
            auto type = t.value();
            auto ti   = type.GetTypeInfo();
            if (!ti.has_value()) {
                Fail();
                return;
            }
            emit.NewBox(*ti); // Spoils IR_ACC
            BindStatePoint();
            auto kind = type.GetKind();
            switch (kind) {
                case CbcTypeKind::REC:
                    emit.WriteStructField(IReg::From(src), IReg::IR_ACC, RTSupport::MetaInfo::ObjectHeaderSize(), *ti);
                    break;
                default: emit.StoreObj(Stk(kind), src, IReg::IR_ACC, RTSupport::MetaInfo::ObjectHeaderSize()); break;
            }
            AdjustReg(dst, IReg::IR_ACC);
        }
    }

    void BoxGeneric(IReg src, IReg dst, IReg ti) override
    {
        emit.NewObjGenericOnAcc(ti);
        BindStatePoint();
        emit.StoreGeneric(src, IReg::IR_ACC, IReg::IR_ACC, ti, RTSupport::MetaInfo::ObjectHeaderSize());
        AdjustReg(dst, IReg::IR_ACC);
    }

    void BoxT(uint16_t srcTs, IReg dst) override
    {
        UNWRAP_OPT(typeInfo, TypeSlotTypeInfo(srcTs), Fail);
        auto offset = TypedSlotOffset(srcTs);
        emit.NewBox(typeInfo);
        BindStatePoint();
        AdjustReg(dst, IReg::IR_ACC);

        emit.LoadFrame(Format::LoadAccessKind::LD_LEA, IReg::IR_ACC, offset);
        emit.WriteStructField(IReg::IR_ACC, dst, RTSupport::MetaInfo::ObjectHeaderSize(), typeInfo);
    }

    void BoxTGeneric(uint16_t srcTs, IReg dst, IReg ti) override
    {
        const auto offset = TypedSlotOffset(srcTs);
        emit.LoadFrame(Format::LoadAccessKind::LD_LEA, IReg::IR_ACC, offset);
        emit.LoadGeneric(dst, IReg::IRZ, IReg::IR_ACC, ti);
        BindStatePoint();
    }

    void Unbox(AnyReg dst, IReg src, uint32_t type) override
    {
        if (type < Engine::Term::FIRST_NON_PRIMITIVE) {
            auto tk = Engine::TermKind(type);
            auto bt = ToBuiltin(tk);
            if (bt == Interpretation::BUILTIN_UNIT) {
                AdjustReg(IReg::From(dst), IReg::IRZ);
            } else {
                emit.LoadObj(Ldk(bt), dst, src, RTSupport::MetaInfo::ObjectHeaderSize());
            }
        } else {
            auto t = resolver.Query(Index<Type>(type));
            if (!t.has_value()) {
                Fail();
                return;
            }
            auto type = t.value();
            auto kind = type.GetKind();
            switch (kind) {
                case CbcTypeKind::REF:
                    emit.LoadObj(Format::LoadAccessKind::LD_REF, dst, src, RTSupport::MetaInfo::ObjectHeaderSize());
                    break;
                case CbcTypeKind::REC: {
                    auto ti = type.GetTypeInfo();
                    if (!ti.has_value()) {
                        Fail();
                        return;
                    }
                    auto typeInfo = ti.value();
                    emit.ReadStructField(IReg::From(dst), src, RTSupport::MetaInfo::ObjectHeaderSize(), typeInfo);
                    break;
                }
                default: emit.LoadObj(Ldk(kind), dst, src, RTSupport::MetaInfo::ObjectHeaderSize()); break;
            }
        }
    }

    void UnboxT(uint16_t dstTs, IReg src) override
    {
        auto offset = TypedSlotOffset(dstTs);
        emit.UnboxT(src, offset);
    }

    enum HeadKind {
        HEAD_NONE,
        HEAD_OBJ,
        HEAD_REC,
        HEAD_DERIVED,
        HEAD_STATIC,
        HEAD_FRAME
    };

    void ParseOne() override
    {
        auto position = Pos();
        startPosition = position;
        emit.Bind(InstructionLabel(position));
        IsaParser::ParseOne();
    }

    void End() override
    {
        emit.Bind(InstructionLabel(Pos()));
        IsaParser::End();
    }

    void Fail(std::string&& msg = "") { failureMessages.PushBack({ startPosition, std::move(msg) }); }

    void StopRewrite()
    {
        Fail();
        auto left = reader.End() - reader.Cursor();
        reader.Advance(left);
    }
};

static std::optional<FrameLayout> MakeFrameLayout(Image::Code code, Resolver& resolver, int savedRegCount)
{
    auto& log = Interpretation::Log::preparation;

    auto savedRegsSpace = Cbc::STACK_SLOT_SIZE * savedRegCount;

    auto untypedSlotsSize = Cbc::STACK_SLOT_SIZE * code.UntypedSlotCount();

    Utils::Vector<uint32_t> typedOffset;
    typedOffset.Resize(code.StackAllocSigsCount() + 1);

    Utils::Vector<uint32_t> refOffsets;

    auto stackAllocSize = untypedSlotsSize;
    uint32_t i;
    for (i = 0; i < code.StackAllocSigsCount(); i++) {
        auto typeOpt = resolver.Query(Index<Type>(code.StackAllocSigs()[i]));
        if (!typeOpt.has_value()) {
            LOG_ERROR(log, "Failed to query type at stack-alloc index {}", i);
            return std::nullopt;
        }
        auto type = typeOpt.value();
        if (type.GetKind() != CbcTypeKind::REC) {
            LOG_ERROR(log, "Unexpected kind {} at t{} for type {}", (uint8_t)type.GetKind(), i, type);
            return std::nullopt;
        }
        auto size = type.GetFlatSize();
        if (!size.has_value()) {
            LOG_ERROR(log, "Unknown size at t{} for type {}", i, type);
            return std::nullopt;
        }

        type.FillReferenceOffsets(refOffsets, stackAllocSize);
        typedOffset[i]  = stackAllocSize;
        stackAllocSize += MathUtils::AlignUp(size.value(), Cbc::STACK_SLOT_SIZE);
    }

    typedOffset[code.StackAllocSigsCount()] = stackAllocSize;
    auto frameSize                          = savedRegsSpace + stackAllocSize;
    // Transform all offsets from bottom-relative to end-of-essentials-relative (negative).

    return FrameLayout { std::move(typedOffset), std::move(refOffsets), frameSize };
}

static Utils::Vector<Interpretation::GCPositionalInfo> CalculatePositionalGCInfo(
    Engine::Session& session,
    const MethodCode& code,
    Emitter::Emitter const& emitter,
    Utils::Span<IsaRewriter::StatePoint const> statePoints,
    int32_t frameSize
)
{
    auto livenessInfo = Decode::GetLivenessInfo(session, code);

    Utils::Vector<Interpretation::GCPositionalInfo> posInfo;
    posInfo.Reserve(livenessInfo.Size());

    std::unordered_map<ssize_t, Image::LivenessInfo const&> infos;
    for (const auto& info : livenessInfo) {
        infos.insert({ info.cbcPos, info });
    }

    for (auto& point : statePoints) {
        auto originalPos  = point.originalPos;
        auto rewrittenPos = emitter.LabelPosition(point.label);
        auto it           = infos.find(originalPos);
        if (it == infos.end()) {
            continue;
        } else if (rewrittenPos > UINT32_MAX) {
            FATAL("Position too big");
        }
        auto& info = it->second;

        posInfo.PushBack({ .rewrittenPos    = (uint32_t)rewrittenPos,
#ifdef CBC_ENGINE_ENABLE_INLINER
                           .levels          = { { .regMask = info.regMask } },
                           .untypedRefSlots = info.refSlotNums });

        auto& map = posInfo.Back();
        if (!point.paramRefSlots.Empty() || !point.paramRecSlots.Empty()) {
            map.stackArgAreas.PushBack({ .refSlots = point.paramRefSlots, .recSlots = point.paramRecSlots });
        }

        map.levels[0].mutPairs.Reserve(info.mutPairs.Size());
        for (const auto& pair : info.mutPairs) {
            auto mutRes = std::pair(
                Interpretation::Resource { .idx = pair.first }, Interpretation::Resource { .idx = pair.second }
            );
            map.levels[0].mutPairs.PushBack(mutRes);
#else
                           .regMask         = info.regMask,
                           .untypedRefSlots = info.refSlotNums,
                           .paramRefSlots   = point.paramRefSlots,
                           .paramRecSlots   = point.paramRecSlots,
                           .mutPairs        = {} });

        posInfo.Back().mutPairs.Reserve(info.mutPairs.Size());
        for (const auto& pair : info.mutPairs) {
            auto mutRes = std::pair(
                Interpretation::Resource { .idx = pair.first }, Interpretation::Resource { .idx = pair.second }
            );
            posInfo.Back().mutPairs.PushBack(mutRes);
#endif
        }
    }

    return posInfo;
}

static Utils::Vector<Interpretation::StackPtrsPositionalInfo> CalculateStackPtrsPositionalInfo(
    Engine::Session& session,
    const MethodCode& code,
    Emitter::Emitter const& emitter,
    Utils::Span<IsaRewriter::StatePoint const> statePoints
)
{
    auto stackPtrsInfo = Decode::GetStackPtrsInfo(session, code);

    Utils::Vector<Interpretation::StackPtrsPositionalInfo> posInfo;
    posInfo.Reserve(stackPtrsInfo.Size());

    // FIXME: the data must be stored in the format that is compact and fast to query.
    std::unordered_map<ssize_t, Image::StackPtrsInfo const&> infos;
    for (const auto& info : stackPtrsInfo) {
        infos.insert({ info.cbcPos, info });
    }

    for (auto& point : statePoints) {
        auto originalPos  = point.originalPos;
        auto rewrittenPos = emitter.LabelPosition(point.label);
        auto it           = infos.find(originalPos);
        if (it == infos.end()) {
            // Stack ptrs info is collected for a subset of state points
            continue;
        } else if (rewrittenPos > UINT32_MAX) {
            FATAL("Position too big");
        }
        auto& info = it->second;

#ifdef CBC_ENGINE_ENABLE_INLINER
        Interpretation::StackPtrsPositionalInfo newInfo = { .rewrittenPos = (uint32_t)rewrittenPos };

        newInfo.resourcesByLevel[0].Reserve(info.resources.Size());
        for (const auto& res : info.resources) {
            newInfo.resourcesByLevel[0].PushBack(Interpretation::Resource { .idx = res });
#else
        Interpretation::StackPtrsPositionalInfo newInfo = { .rewrittenPos = (uint32_t)rewrittenPos, .resources = {} };

        newInfo.resources.Reserve(info.resources.Size());
        for (const auto& res : info.resources) {
            newInfo.resources.PushBack(Interpretation::Resource { .idx = res });
#endif
        }
        posInfo.EmplaceBack(std::move(newInfo));
    }

    return posInfo;
}

static std::vector<std::pair<uint32_t, uint32_t>> CalculateBcPositionsForExceptions(
    Engine::Session& session,
    const MethodCode& code,
    Emitter::Emitter const& emitter,
    Utils::Vector<IsaRewriter::StatePoint> const& statePoints
)
{
    auto sourceCodeInfo = Decode::GetSourceCodeInfo(session, code);

    std::unordered_set<ssize_t> infos;
    for (const auto& bcPos : sourceCodeInfo.cbcBcPositions) {
        infos.insert(bcPos);
    }

    std::vector<std::pair<uint32_t, uint32_t>> bcPositions;
    for (auto& point : statePoints) {
        auto originalPos  = point.originalPos;
        auto rewrittenPos = emitter.LabelPosition(point.label);
        auto it           = infos.find(originalPos);
        if (it == infos.end()) {
            continue;
        }
        if (rewrittenPos > UINT32_MAX) {
            FATAL("Position too big");
        } else {
            bcPositions.emplace_back(std::pair { rewrittenPos, originalPos });
        }
    }

    return bcPositions;
}

static std::vector<Interpretation::RtExceptionRegion> CalculateRtExceptionRegions(
    Engine::Session& session, const MethodCode& code, const InstructionOffsetsIndex& offsetsIndex
)
{
    std::vector<Interpretation::RtExceptionRegion> exceptionRegions;
    for (const auto& region : Decode::GetExceptionRegions(session, code)) {
        auto start  = offsetsIndex.FindMappedOffset(InstructionType::CBC, region.start);
        auto end    = offsetsIndex.FindMappedOffset(InstructionType::CBC, region.end);
        auto target = offsetsIndex.FindMappedOffset(InstructionType::CBC, region.target);
        if (!start.has_value() || !end.has_value() || !target.has_value()) {
            FATAL("Couldn't translate exception region offsets to RT bytecode offsets");
        }
        exceptionRegions.push_back({ *start, *end, *target });
    }
    return exceptionRegions;
}

#if CBC_ENGINE_ENABLE_ISA_FORMATTING
static std::string Descriptor(Engine::Session& session, Image::Identifier<Image::MethodDefinition> method)
{
    Stream::StringBuffer buf;
    Stream::ResolvingOutput out(session, buf);
    out << method << " ";
    return buf.ToString();
}
#endif

std::optional<Interpretation::ExecBytecodeInfo> Rewrite(
    Engine::Session& session,
    MethodCode& code,
    Resolver& resolver,
    Memory::Heap& heap,
    Image::Identifier<Image::MethodDefinition> method
)
{
    using namespace Stream;
    Emitter::Emitter emitter;
    auto def = Decode::Read(session, method);

    const bool preserveCallerRegs =
        Decode::Read(session, def.Name()) == "_CN32cangjie.runtime.cbcengine.helper22throwImplicitExceptionHl";

    const uint16_t savedIRegs = preserveCallerRegs ? (1u << IReg::VIRT_COUNT) - (1u << IReg::IR2)
                                                  : code.UsedNonVolIRegMask() << IReg::FIRST_NON_VOL;
    const uint16_t savedFRegs = preserveCallerRegs ? (1u << FReg::COUNT) - 1
                                                  : code.UsedNonVolFRegMask() << FReg::FIRST_NON_VOL;

    int savedRegCount = 0;
    for (uint8_t i = 0; i < IReg::COUNT; i++) {
        if ((savedIRegs & (1u << i)) != 0)
            savedRegCount++;
    }

    for (uint8_t i = 0; i < FReg::COUNT; i++) {
        if ((savedFRegs & (1u << i)) != 0)
            savedRegCount++;
    }

    auto frameLayout = MakeFrameLayout(code, resolver, savedRegCount);

    if (!frameLayout.has_value()) {
        FATAL("Rewriter failed: cannot make frame layout.");
    }

    auto flags   = def.GetABIFlags();
    auto sigTerm = Engine::TermManager::Resolve(session, def.Signature());

    auto params     = sigTerm.SubTerms();
    auto tailParams = ComputeTailParams(
        Utils::Span(params.Data(), params.Size() - 1),
        def->arity,
        { .isSRet     = flags.Is(Image::MethodRefFlag::SRET),
          .hasOuterTi = flags.Is(Image::MethodRefFlag::HAS_OUTER_TI),
          .abiKind    = def->abiKind },
        AbiAssigner::PlatformDescription::FromTraits<HOST_PLATFORM>()
    );

    auto rewriter = IsaRewriter(resolver, session, method, code, *frameLayout, emitter, std::move(tailParams));
    rewriter.ParseAll();

    auto fullFrameSize =
        MathUtils::AlignUp(frameLayout->frameSize + rewriter.maxParamPassingSize, Cbc::FRAME_ALIGNMENT);

    if (!rewriter.failureMessages.Empty()) {
        LOG_ERROR(Interpretation::Log::preparation, [&](Stream::Output& out) {
            out << "Failed to rewrite method at positions: ";
            for (auto failure : rewriter.failureMessages) {
                out << failure.position << ": " << failure.message << endl;
            }
        });
        return std::nullopt;
    }

    auto abiInfo = Interpretation::BuildAbiInfo(
        session,
        sigTerm,
        {
            .isSRet     = flags.Is(Image::MethodRefFlag::SRET),
            .isMut      = def->abiKind == Image::MethodAbiKind::MUT,
            .hasOuterTi = flags.Is(Image::MethodRefFlag::HAS_OUTER_TI),
            .abiKind    = def->abiKind,
            .funcVars   = def->arity,
        }
    );

    auto rewrittenCode = emitter.Build(heap);
    auto offsetsIndex = rewriter.BuildOffsetsIndex();
    auto exceptionRegions = CalculateRtExceptionRegions(session, code, offsetsIndex);

    return Interpretation::ExecBytecodeInfo {
        .code             = rewrittenCode,
        .savedIRegs       = Interpretation::NonVolatileRegs(savedIRegs),
        .savedFRegs       = Interpretation::NonVolatileRegs(savedFRegs),
        .frameSize        = fullFrameSize,
        .staticFrameSize  = frameLayout->frameSize,
        .untypedSlotCount = static_cast<uint16_t>(code.UntypedSlotCount()),
        .abiInfo          = std::move(abiInfo),
        .gcInfo =
            Interpretation::GcInfo {
                .positionalInfo =
                    CalculatePositionalGCInfo(session, code, emitter, rewriter.statePoints, frameLayout->frameSize),
                .refOffsets = std::move(frameLayout->refOffsets),
            },
        .stackPtrsInfo =
            Interpretation::StackPtrsInfo {
                .positionalInfo = CalculateStackPtrsPositionalInfo(session, code, emitter, rewriter.statePoints),
            },
        .offsetsIndex             = std::move(offsetsIndex),
        .bcPositionsForExceptions = CalculateBcPositionsForExceptions(session, code, emitter, rewriter.statePoints),
        .exceptionRegions         = std::move(exceptionRegions),
#ifdef CBC_ENGINE_ENABLE_INLINER
        .stackCallSites           = rewriter.BuildStackCallSites(),
#endif
    };
}

std::optional<Interpretation::ExecBytecodeInfo> Rewrite(
    Engine::Session& session, Image::Identifier<Image::MethodDefinition> method, Memory::Heap& heap
)
{
    using namespace Stream;
    auto def = Decode::Read(session, method);
    ASSERTION(def.MethodCode().has_value(), "fuh preparation must be unreachable for methods without code");

    Resolver resolver(session, method);
    auto code = Decode::Read(session, def.MethodCode().value());

#if CBC_ENGINE_ENABLE_ISA_FORMATTING
    if (Disasm) {
        LOG_TRACE(Interpretation::Log::preparation, [&](Stream::Output& out) {
            Descripted desc(out, Descriptor(session, method));
            ResolvingOutput resolving(session, desc);
            resolving << code;
            Disasm(desc, code, &resolver);
        });
    }
#endif

    auto resOpt = Rewrite(session, code, resolver, heap, method);
    if (!resOpt.has_value()) {
        return std::nullopt;
    }
    auto res = *resOpt;

#if CBC_ENGINE_ENABLE_ISA_FORMATTING
    LOG_TRACE(Interpretation::Log::preparation, [&](Stream::Output& out) {
        Descripted desc(out, Descriptor(session, method));

        desc.Print("bytecode: {} {}", Hex(res.code.bytecode), res.code.bytecodeSize);
        desc.NewLine();

        desc << res;
        Cbc::RT::Log(res.code, desc);
    });
#endif

    return res;
}

} // namespace Cbc
