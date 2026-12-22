#include "exception_handling.h"

#include <algorithm>
#include <cstring>
#include <optional>

#include "engine/image/reader.h"
#include "engine/terms.h"
#include "interpreter/ectype.h"
#ifdef CBC_ENGINE_ENABLE_INLINER
#include "interpreter/frame.h"
#endif
#include "interpreter/function_handle.h"

namespace EHSupport {

#ifdef CBC_ENGINE_ENABLE_INLINER
uint64_t engine_get_exception_handler(
    const Interpretation::ExecBytecodeInfo* bytecode,
    Decoder::ByteReader& reader,
    Interpretation::Ectype* ectype,
    uintptr_t frameStart
)
{
    const auto cursor = reader.Cursor() - bytecode->code.bytecode;
    ASSERT(cursor > 0 && static_cast<size_t>(cursor) <= bytecode->code.bytecodeSize);
    const auto target = bytecode->UnwindException(cursor, *ectype, frameStart);
    if (!target) {
        return EXC_HANDLER_NOT_FOUND;
    }
    reader.Advance(static_cast<int64_t>(*target) - cursor);
    return EXC_HANDLER_FOUND;
}
#else
uint64_t engine_get_exception_handler(Interpretation::DynamicFunctionHandle* handle, Decoder::ByteReader& reader)
{
    Engine::Session session(Engine::GetEngineInstance());
    auto bytecode     = handle->bytecode.load();
    auto offsetsIndex = bytecode->offsetsIndex;

    auto methodDef = Decode::Read(session, handle->methodDef);
    if (!methodDef.MethodCode().has_value()) {
        return EXC_HANDLER_FOUND;
    }

    uint8_t* bcStart = bytecode->code.bytecode;
    uint8_t* bcEnd   = bcStart + bytecode->code.bytecodeSize;
    ASSERT(bcStart <= reader.Cursor() && reader.Cursor() <= bcEnd);

    const auto bcPos = reader.Cursor() - bcStart;
    ASSERT(bcPos > 0);

    const auto exPos = bcPos - 1;
    auto methodCode = Decode::Read(session, methodDef.MethodCode().value());
    auto regions    = Decode::GetExceptionRegions(session, methodCode);
    auto it         = std::find_if(regions.begin(), regions.end(), [&](const Image::ExceptionRegion& region) {
        auto regStart = offsetsIndex.FindMappedOffset(Cbc::InstructionType::CBC, region.start);
        auto regEnd   = offsetsIndex.FindMappedOffset(Cbc::InstructionType::CBC, region.end);

        if (!regStart.has_value() || !regEnd.has_value()) {
            FATAL("Couldn't translate exception region offsets to rt bytecode offsets");
            return false;
        }

        return regStart.value() <= exPos && exPos <= regEnd.value();
    });

    if (it == regions.end()) {
        return EXC_HANDLER_NOT_FOUND; // no suitable handler found
    }

    auto target = offsetsIndex.FindMappedOffset(Cbc::InstructionType::CBC, it->target);
    if (!target.has_value()) {
        FATAL("Couldn't translate exception region target offset to rt bytecode offset");
        return EXC_HANDLER_NOT_FOUND;
    }

    auto delta = static_cast<int64_t>(target.value()) - static_cast<int64_t>(bcPos);
    reader.Advance(delta);
    return EXC_HANDLER_FOUND;
}
#endif

void FrameInfoProvider(DYN_InstructionPointer ip, DYN_FramePointer fp, INT_InterpretedFrameInfo* info)
{
    auto reader = reinterpret_cast<Decoder::ByteReader*>((uint8_t*)fp - READER_SLOT_OFFSET);
#ifdef CBC_ENGINE_ENABLE_INLINER
    auto bytecode = Interpretation::GetPinnedBytecode(fp);
#else
    auto fuh      = *reinterpret_cast<Interpretation::DynamicFunctionHandle**>((uint8_t*)fp - FUH_SLOT_OFFSET);
    auto bytecode = fuh->bytecode.load();
#endif

    uint8_t* bcStart = bytecode->code.bytecode;
    uint8_t* bcEnd   = bcStart + bytecode->code.bytecodeSize;
    ASSERT(bcStart <= reader->Cursor() && reader->Cursor() <= bcEnd);

    info->bcPos = reinterpret_cast<INT_BytecodePos>(reader->Cursor() - bcStart);
#ifdef CBC_ENGINE_ENABLE_INLINER
    info->fuh   = bytecode;
#else
    info->fuh   = fuh;
#endif
}

static char* AllocateString(std::string_view sv)
{
    char* buffer = new char[sv.size() + 1];
    std::memcpy(buffer, sv.data(), sv.size());
    buffer[sv.size()] = 0;
    return buffer;
}

static void FreeStrings(char* methodName, char* className, char* fileName)
{
    ASSERT(methodName != nullptr && className != nullptr && fileName != nullptr);
    delete[] methodName;
    delete[] className;
    delete[] fileName;
}

// TODO print "<...>" if type or method arity is > 1
static void VisitFrameDescription(
    const Interpretation::DynamicFunctionHandle* dynFuh,
#ifdef CBC_ENGINE_ENABLE_INLINER
    std::optional<uint32_t> sourcePos,
#else
    uint32_t rtPos,
#endif
    void* ctx,
    void (*callback)(void* ctx, INT_InterpretedFrameDesc* desc)
)
{
    INT_InterpretedFrameDesc description {};
    auto* frameDesc = &description;
    Engine::Session session(Engine::GetEngineInstance());

    auto methodDef = Decode::Read(session, dynFuh->methodDef);
    if (!methodDef.MethodCode().has_value()) {
        FATAL("Couldn't get method definition for stacktrace from FuH: %p", dynFuh);
        return;
    }

#ifndef CBC_ENGINE_ENABLE_INLINER
    std::optional<uint32_t> sourcePos;
    for (const auto& [rewritten, original] : dynFuh->bytecode.load()->bcPositionsForExceptions) {
        if (rewritten == rtPos) {
            sourcePos = original;
            break;
        }
    }
#endif
    frameDesc->lineNumber = 0;
    if (sourcePos) {
        auto code = Decode::Read(session, methodDef.MethodCode().value());
        auto sourceCodeInfo = Decode::GetSourceCodeInfo(session, code);
        auto& cbcBcPositions = sourceCodeInfo.cbcBcPositions;
        auto& cbcSourceLineNumbers = sourceCodeInfo.sourceLineNumbers;
        for (size_t i = 0; i < cbcBcPositions.Size(); ++i) {
            if (cbcBcPositions[i] == *sourcePos) {
                frameDesc->lineNumber = cbcSourceLineNumbers[i];
                break;
            }
        }
    }

    // Method name
    {
        std::string methodNameWithArgs;
        auto sourceFullNameId = methodDef.SourceFullName();
        auto methodNameId = sourceFullNameId ? *sourceFullNameId : methodDef.Name();
        auto methodName = Decode::Read(session, methodNameId);
        methodNameWithArgs.append(methodName).append("(");

        auto sig      = Engine::TermManager::Resolve(session, methodDef.Signature());
        int retSigIdx = sig.GetLength() - 1;
        for (int i = 0; i < retSigIdx; i++) {
            auto argTerm = sig.Subterm(i);
            methodNameWithArgs.append(argTerm.GetName(session));
            if (i != retSigIdx - 1) {
                methodNameWithArgs.append(", ");
            }
        }
        methodNameWithArgs.append(")");

        frameDesc->methodName = AllocateString(methodNameWithArgs);
    }

    // Type name
    {
        auto typeNameView = Decode::Read(session, methodDef.TypeName());

        size_t delimPos = typeNameView.find(':');
        if (delimPos == std::string_view::npos) {
            // method is in a package
            frameDesc->className = AllocateString(typeNameView);
        } else {
            // method in a class
            std::string typeName;
            typeName.reserve(typeNameView.size() + 1);

            typeName.append(typeNameView.substr(0, delimPos));
            typeName.append("::");
            typeName.append(typeNameView.substr(delimPos + 1));

            frameDesc->className = AllocateString(typeName);
        }
    }

    // File name
    if (methodDef.SourceFile().has_value()) {
        auto fileName       = Decode::Read(session, methodDef.SourceFile().value());
        frameDesc->fileName = AllocateString(fileName);
    } else {
        frameDesc->fileName = AllocateString("unknown"); // should it be possible?
    }

    callback(ctx, frameDesc);
    FreeStrings(frameDesc->methodName, frameDesc->className, frameDesc->fileName);
}

void VisitFrameDescriptionsProvider(
    INT_FunctionHandle fuh, void* pos, void* ctx, void (*callback)(void* ctx, INT_InterpretedFrameDesc* desc)
)
{
    const auto rtPos = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(pos));
#ifdef CBC_ENGINE_ENABLE_INLINER
    const auto* bytecode = static_cast<const Interpretation::ExecBytecodeInfo*>(fuh);
    for (const auto& frame : bytecode->GetStackTraceFrames(rtPos)) {
        ASSERT(frame.function != nullptr);
        VisitFrameDescription(frame.function, frame.sourcePos, ctx, callback);
    }
#else
    const auto* dynFuh = static_cast<const Interpretation::DynamicFunctionHandle*>(fuh);
    VisitFrameDescription(dynFuh, rtPos, ctx, callback);
#endif
}

} // namespace EHSupport
