#include "exception_handling.h"

#include <algorithm>
#include <cstring>

#include "engine/image/reader.h"
#include "engine/terms.h"
#include "interpreter/ectype.h"
#include "interpreter/frame.h"
#include "interpreter/function_handle.h"

namespace EHSupport {

static void RestoreInlineCaller(
    const Interpretation::InlineExceptionRegion& region, Interpretation::Ectype& ectype, uint8_t* frameStart
)
{
    for (size_t i = 0; i < region.iRegSaveOffsets.size(); ++i) {
        if (const auto offset = region.iRegSaveOffsets[i]; offset != 0) {
            std::memcpy(&ectype.iregs[i], frameStart + offset, sizeof(ectype.iregs[i]));
        }
    }
    for (size_t i = 0; i < region.fRegSaveOffsets.size(); ++i) {
        if (const auto offset = region.fRegSaveOffsets[i]; offset != 0) {
            std::memcpy(&ectype.fregs[i], frameStart + offset, sizeof(ectype.fregs[i]));
        }
    }
    if (region.clearSize != 0) {
        std::memset(frameStart + region.clearOffset, 0, region.clearSize);
    }
}

uint64_t engine_get_exception_handler(
    Interpretation::DynamicFunctionHandle* handle,
    Decoder::ByteReader& reader,
    Interpretation::ExecBytecodeInfo* bytecode,
    Interpretation::Ectype& ectype,
    uint8_t* frameStart
)
{
    Engine::Session session(Engine::GetEngineInstance());
    auto offsetsIndex = bytecode->offsetsIndex;

    auto methodDef = Decode::Read(session, handle->methodDef);
    if (!methodDef.MethodCode().has_value()) {
        return EXC_HANDLER_FOUND;
    }

    uint8_t* bcStart = bytecode->code.bytecode;
    uint8_t* bcEnd   = bcStart + bytecode->code.bytecodeSize;
    ASSERT(bcStart <= reader.Cursor() && reader.Cursor() <= bcEnd);

    auto bcPos      = reader.Cursor() - bcStart;

    ASSERT(bcPos > 0);

    const auto throwPos = bcPos - 1;
    const auto& inlineRegions = bytecode->inlineExceptionRegions;
    const auto inlineRegion = std::find_if(inlineRegions.begin(), inlineRegions.end(), [&](const auto& region) {
        const auto& frame = bytecode->inlineFrames[region.frameIndex];
        return frame.begin <= throwPos && throwPos < frame.end;
    });
    if (inlineRegion != inlineRegions.end()) {
        if (const auto target = inlineRegion->FindHandler(throwPos)) {
            reader.Advance(static_cast<int64_t>(*target) - bcPos);
            return EXC_HANDLER_FOUND;
        }
    }
    const auto exPos =
        inlineRegion == inlineRegions.end() ? throwPos : bytecode->inlineFrames[inlineRegion->frameIndex].callerCallEnd - 1;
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
    if (inlineRegion != inlineRegions.end()) {
        RestoreInlineCaller(*inlineRegion, ectype, frameStart);
    }
    reader.Advance(delta);
    return EXC_HANDLER_FOUND;
}

void FrameInfoProvider(DYN_InstructionPointer ip, DYN_FramePointer fp, INT_InterpretedFrameInfo* info)
{
    auto reader   = reinterpret_cast<Decoder::ByteReader*>((uint8_t*)fp - READER_SLOT_OFFSET);
    auto bytecode = Interpretation::GetPinnedBytecode(fp);

    uint8_t* bcStart = bytecode->code.bytecode;
    uint8_t* bcEnd   = bcStart + bytecode->code.bytecodeSize;
    ASSERT(bcStart <= reader->Cursor() && reader->Cursor() <= bcEnd);

    info->bcPos = reinterpret_cast<INT_BytecodePos>(reader->Cursor() - bcStart);
    info->fuh   = bytecode;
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
static void DescribeFrame(const Interpretation::StackTraceFrame& frame, INT_InterpretedFrameDesc* frameDesc)
{
    Engine::Session session(Engine::GetEngineInstance());
    auto dynFuh = frame.function;
    ASSERT(dynFuh != nullptr);

    auto methodDef = Decode::Read(session, dynFuh->methodDef);
    if (!methodDef.MethodCode().has_value()) {
        FATAL("Couldn't get method definition for stacktrace from FuH: %p", dynFuh);
        return;
    }

    frameDesc->lineNumber = 0;
    if (frame.sourcePos) {
        auto code = Decode::Read(session, methodDef.MethodCode().value());
        auto sourceCodeInfo = Decode::GetSourceCodeInfo(session, code);
        auto& cbcBcPositions = sourceCodeInfo.cbcBcPositions;
        auto& cbcSourceLineNumbers = sourceCodeInfo.sourceLineNumbers;
        for (size_t i = 0; i < cbcBcPositions.Size(); ++i) {
            if (cbcBcPositions[i] == *frame.sourcePos) {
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

}

void VisitFrameDescriptionsProvider(
    INT_FunctionHandle fuh, void* pos, void* ctx, void (*callback)(void* ctx, INT_InterpretedFrameDesc* desc)
)
{
    const auto* bytecode = static_cast<const Interpretation::ExecBytecodeInfo*>(fuh);
    for (const auto& frame : bytecode->GetStackTraceFrames(reinterpret_cast<uintptr_t>(pos))) {
        INT_InterpretedFrameDesc description {};
        DescribeFrame(frame, &description);
        callback(ctx, &description);
        FreeStrings(description.methodName, description.className, description.fileName);
    }
}

} // namespace EHSupport
