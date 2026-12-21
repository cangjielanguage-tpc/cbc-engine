#include "reader.h"
#include "engine/decode/decoder.h"
#include "engine/image/cbc_file.h"
#include "engine/image/flags.h"
#include "engine/image/io/stream_file_reader.h"
#include "engine/terms.h"
#include "utils/assertion.h"
#include "utils/misc.h"

#include <cstdint>
#include <new>

namespace Decode {

using namespace Image;

SourceCodeInfo Reader::GetSourceCodeInfo(Engine::Session& session, Code const& code)
{
    IO::StreamFileReader reader(*session.FileOf(code.sourceCodeInfo.fileId), code.sourceCodeInfo.start);

    Utils::Vector<uint32_t> cbcBcPositions;
    Utils::Vector<uint32_t> sourceLineNumbers;

    bool cbcPos = true;
    while (reader.Position() < code.sourceCodeInfo.end) {
        if (cbcPos) {
            cbcBcPositions.PushBack(reader.ReadULEB());
        } else {
            sourceLineNumbers.PushBack(reader.ReadULEB());
        }
        cbcPos = !cbcPos;
    }
    ASSERTION(cbcPos, "pairs (bcPos, sourceLineNumber) are expected");

    return SourceCodeInfo {
        .cbcBcPositions = cbcBcPositions,
        .sourceLineNumbers = sourceLineNumbers
    };
}

Utils::Vector<ExceptionRegion> Reader::GetExceptionRegions(Engine::Session& session, Code const& code)
{
    IO::StreamFileReader reader(*session.FileOf(code.rawExTable.fileId), code.rawExTable.start);
    Utils::Vector<ExceptionRegion> regions;
    while (reader.Position() < code.rawExTable.end) {
        regions.EmplaceBack(ExceptionRegion {
            .start  = reader.ReadULEB(),
            .end    = reader.ReadULEB(),
            .target = reader.ReadULEB(),
        });
    }
    return regions;
}

Utils::Vector<LivenessInfo> Reader::GetLivenessInfo(Engine::Session& session, Code const& code)
{
    auto& rawLivenessInfo = code.rawLivenessInfo;
    IO::StreamFileReader reader(*session.FileOf(rawLivenessInfo.fileId), rawLivenessInfo.start);

    Utils::Vector<LivenessInfo> livenessInfo;
    while (reader.Position() < rawLivenessInfo.end) {
        LivenessInfo info = {
            .cbcPos  = reader.ReadULEB(),
            .regMask = reader.ReadU16(),
        };

        uint32_t slotsN = reader.ReadULEB();
        Utils::Vector<uint32_t> slots;
        slots.Reserve(slotsN);

        for (uint32_t idx = 0; idx < slotsN; idx++) {
            slots.PushBack(reader.ReadULEB());
        }
        info.refSlotNums = std::move(slots);

        uint32_t pairsN = reader.ReadULEB();
        Utils::Vector<std::pair<uint32_t, uint32_t>> mutPairs;
        mutPairs.Reserve(pairsN);

        for (uint32_t idx = 0; idx < pairsN; idx++) {
            mutPairs.PushBack(std::pair(reader.ReadULEB(), reader.ReadULEB()));
        }
        info.mutPairs = std::move(mutPairs);

        livenessInfo.PushBack(std::move(info));
    }

    return livenessInfo;
}

Utils::Vector<StackPtrsInfo> Reader::GetStackPtrsInfo(Engine::Session& session, Code const& code)
{
    auto& rawStackPtrsInfo = code.rawStackPtrsInfo;
    IO::StreamFileReader reader(*session.FileOf(rawStackPtrsInfo.fileId), rawStackPtrsInfo.start);

    Utils::Vector<StackPtrsInfo> stackPtrsInfo;
    while (reader.Position() < rawStackPtrsInfo.end) {
        StackPtrsInfo info = {
            .cbcPos = reader.ReadULEB(),
        };

        uint32_t resourcesN = reader.ReadULEB();
        Utils::Vector<uint32_t> resources;
        resources.Reserve(resourcesN);

        for (uint32_t idx = 0; idx < resourcesN; idx++) {
            resources.PushBack(reader.ReadULEB());
        }
        info.resources = std::move(resources);

        stackPtrsInfo.PushBack(std::move(info));
    }

    return stackPtrsInfo;
}

template <> MethodReference Reader::Read(Engine::Session& session, Identifier<MethodReference> id)
{
    auto fileId = id.GetFileId();
    IO::StreamFileReader reader(
        *session.FileOf(fileId), session.CbcFileOf(fileId).GetMethodRefSectionOffs() + id.GetOffset()
    );

    auto nameOffset   = Identifier<String>(Offset<String>(reader.ReadU32()), fileId);
    auto parsedFlags  = reader.ReadU8();
    auto refTypeIdx   = Image::RefIdentifier(RefId<Image::TypeReference*>(reader.ReadULEB()), fileId);
    auto methodSigIdx = Image::RefIdentifier(RefId<Image::TypeReference*>(reader.ReadULEB()), fileId);

    MethodRefFlags flags;
    if (parsedFlags & 0x1)
        flags = flags.Or(MethodRefFlag::SRET);
    if (parsedFlags & 0x2)
        flags = flags.Or(MethodRefFlag::HAS_OUTER_TI);
    if (parsedFlags & 0x4)
        flags = flags.Or(MethodRefFlag::HAS_FTVARS);
    if (parsedFlags & 0x40)
        flags = flags.Or(MethodRefFlag::CJN_AOT);

    auto abiKindMask      = parsedFlags & 0x38;
    MethodAbiKind abiKind = [abiKindMask]() {
        switch (abiKindMask) {
            case 0x8 * 0: return MethodAbiKind::STATIC;
            case 0x8 * 1: return MethodAbiKind::HAS_THIS_TI;
            case 0x8 * 2: return MethodAbiKind::MUT;
            case 0x8 * 3: return MethodAbiKind::REC_RECEIVER;
            case 0x8 * 4: return MethodAbiKind::REF_RECEIVER;
            case 0x8 * 5: return MethodAbiKind::PRIM_RECEIVER;
            case 0x8 * 6: return MethodAbiKind::FPRIM_RECEIVER;
            default:      return Image::MethodAbiKind::STATIC; // FIXME: verify
        }
    }();

    static constexpr auto NIL_ID = RefId<Image::TypeReference*>((uint16_t)Engine::TermKind::NIL);

    RefIdentifier<Image::TypeReference*> tvars(NIL_ID, fileId);
    if (flags.Is(MethodRefFlag::HAS_FTVARS)) {
        tvars = Image::RefIdentifier(RefId<Image::TypeReference*>(reader.ReadULEB()), fileId);
    }

    MethodAotData aotData;
    if (flags.Is(MethodRefFlag::CJN_AOT)) {
        auto kind = reader.ReadU8();
        switch (kind) {
            case MethodAotData::DIRECT:
                new (&aotData.directCall)
                    DirectCallAotData { Identifier<String>(Offset<String>(reader.ReadU32()), fileId) };
                aotData.kind = MethodAotData::DIRECT;
                break;
            case MethodAotData::VIRTUAL:
                new (&aotData.virtualCall) VirtualCallAotData { reader.ReadU16(), reader.ReadU16() };
                aotData.kind = MethodAotData::VIRTUAL;
                break;
            case MethodAotData::INTERFACE:
                new (&aotData.interfaceCall) InterfaceCallAotData { reader.ReadU16() };
                aotData.kind = MethodAotData::INTERFACE;
                break;
            default: FATAL("Unknown method AOT data kind: %d", kind);
        }
    }
    return MethodReference { nameOffset, refTypeIdx, methodSigIdx, tvars, flags, abiKind, aotData };
}

template <> TypeReference* Reader::Read(Engine::Session& session, Identifier<TypeReference*> id)
{
    auto& allocator = session.Allocator();
    auto fileId = id.GetFileId();
    IO::StreamFileReader reader(
        *session.FileOf(fileId), session.CbcFileOf(fileId).GetTermSectionOffs() + id.GetOffset()
    );

    auto subtypes = [&session, &reader, &allocator, fileId](uint32_t arity) {
        TypeReference** references = (TypeReference**) allocator.Allocate(sizeof(TypeReference*) * arity, sizeof(TypeReference*));
        for (uint32_t i = 0; i < arity; i++) {
            auto idx = reader.ReadULEB();
            auto subtype = RefIdentifier<TypeReference*>(RefId<TypeReference*>(idx), fileId);
            references[i] = Reader::Read(session, subtype);
        }
        return references;
    };

    auto newTypeRef = [&allocator](TypeReference&& ref) {
        return allocator.New<TypeReference>(std::move(ref));
    };

    // Assume everything is already well-founded, verification will be performed separately (if needed).
    TypeReferenceTag encodedTag = (TypeReferenceTag) reader.ReadU8();
    switch (encodedTag) {
        case REC:
        case REF:
        case AOT_REC:
        case AOT_REF: {
            auto nameOffs = Offset<String>(reader.ReadULEB());
            auto name     = Identifier<String>(nameOffs, fileId);
            return newTypeRef({ .tag = encodedTag, .arity = 0, .subtypes = nullptr, .name = name });
        }
        case GENERIC_REFERENCE:
        case GENERIC_RECORD:
        case GENERIC_AOT_REC:
        case UNION_ENUM:
        case PRIMITIVE_ENUM:
        case OPTION:
        case GENERIC_AOT_REF: {
            auto nameOffs = Offset<String>(reader.ReadULEB());
            auto name     = Identifier<String>(nameOffs, fileId);
            auto arity    = reader.ReadU8();
            return newTypeRef({ .tag = encodedTag, .arity = arity, .subtypes = subtypes(arity), .name = name });
        }
        case FUNCTIONAL: {
            uint32_t arity = reader.ReadU8() + 1;
            return newTypeRef(TypeReference { .tag = encodedTag, .arity = arity, .subtypes = subtypes(arity), .raw = 0 });
        }
        case PACKED_TUPLE_HACK:
        case TUPLE: {
            auto arity = reader.ReadULEB();
            return newTypeRef(TypeReference { .tag = encodedTag, .arity = arity, .subtypes = subtypes(arity), .raw = 0 });
        }
        case VARRAY: {
            auto length = reader.ReadULEB();
            return newTypeRef(TypeReference { .tag = encodedTag, .arity = 1, .subtypes = subtypes(1), .vArrayLength = length });
        }
        case FUNC_TYPE_VAR:
        case CLASS_TYPE_VAR: {
            auto tv = reader.ReadU8();
            return newTypeRef(TypeReference { .tag = encodedTag, .arity = 0, .subtypes = nullptr, .typeVarIdx = tv });
        }
        case NULLABLE:
        case BOX:
        case FST:
        case CANGJIE_ARRAY:
        case C_POINTER: {
            return newTypeRef(TypeReference { .tag = encodedTag, .arity = 1, .subtypes = subtypes(1), .raw = 0 });
        }
        case NIL: case VOID: case UNIT: case NOTHING: case BOOLEAN: case I8: case U8:
        case I16: case U16: case I32: case U32: case UCHAR32: case I64: case U64:
        case IADDR: case UADDR: case BSTRING: case F16: case F32: case F64:
        case VARARGLABEL: ASSERTION(false, "must be handled separately by identifier id");

        default: FATAL("Verification error. Found type ref tag %d", encodedTag);
    }
}

template <> FieldReference Reader::Read(Engine::Session& session, Identifier<FieldReference> id)
{
    auto fileId = id.GetFileId();
    IO::StreamFileReader reader(
        *session.FileOf(fileId), session.CbcFileOf(fileId).GetFieldRefSectionOffs() + id.GetOffset()
    );

    uint8_t encodedTag = reader.ReadU8();
    uint8_t aotKind    = encodedTag & FieldReference::CJN_AOT;
    uint8_t tag        = encodedTag & ~FieldReference::CJN_AOT;
    switch (tag) {
        case SINGLE: {
            auto nameOffset   = Image::Identifier<String>(Offset<String>(reader.ReadU32()), fileId);
            auto refTypeIdx   = Image::RefIdentifier(RefId<Image::TypeReference*>(reader.ReadULEB()), fileId);
            auto fieldTypeIdx = Image::RefIdentifier(RefId<Image::TypeReference*>(reader.ReadULEB()), fileId);
            FieldReference ref(nameOffset, refTypeIdx, fieldTypeIdx);
            switch (aotKind) {
                case FieldAotData::STATIC:
                    new (&ref.aotData.staticField)
                        StaticFieldAotData { Identifier<String>(Offset<String>(reader.ReadU32()), fileId) };
                    ref.aotData.kind = FieldAotData::STATIC;
                    break;
                case FieldAotData::INSTANCE:
                    new (&ref.aotData.instanceField) InstanceFieldAotData { reader.ReadU32() };
                    ref.aotData.kind = FieldAotData::INSTANCE;
                    break;
                default: break;
            }
            return ref;
        }
        case CONST_INDEX: {
            auto idx          = reader.ReadU32();
            auto refTypeIdx   = Image::RefIdentifier(RefId<Image::TypeReference*>(reader.ReadULEB()), fileId);
            auto fieldTypeIdx = Image::RefIdentifier(RefId<Image::TypeReference*>(reader.ReadULEB()), fileId);
            return FieldReference(idx, refTypeIdx, fieldTypeIdx);
        }
        case MULTI: {
            uint32_t length = reader.ReadULEB();

            void* subRefsPtr = session.Allocator().Allocate(length * sizeof(FieldReference), alignof(FieldReference));
            auto subRefs     = reinterpret_cast<FieldReference*>(subRefsPtr);

            void* indicesPtr = session.Allocator().Allocate(length * sizeof(RefId<FieldReference>), alignof(uint32_t));
            auto indices     = reinterpret_cast<RefId<FieldReference>*>(indicesPtr);

            for (uint32_t i = 0; i < length; i++) {
                auto id    = RefId<FieldReference>(reader.ReadULEB());
                auto ident = Image::RefIdentifier(id, fileId);
                auto ref   = Reader::Read(session, ident);
                new (&subRefs[i]) FieldReference(ref);
                indices[i] = id;
            }

            return FieldReference(length, subRefs, indices);
        }
        case NONE: {
            auto sig = Image::RefIdentifier(RefId<Image::TypeReference*>(reader.ReadULEB()), fileId);
            return FieldReference(sig);
        }
        default: FATAL("Unknown field reference tag: %d", tag);
    }
}

template <typename Reference>
inline static Reference ParseReference(Engine::Session& session, RefIdentifier<Reference> identifier)
{
    return Reader::Read(session, session.Decoder().Resolve(identifier));
}

MethodReference Reader::Read(Engine::Session& session, RefIdentifier<MethodReference> identifier)
{
    return ParseReference(session, identifier);
}

#define BUILTIN(t) { .tag = t, .arity = 0, .subtypes = nullptr, .raw = 0 }

static TypeReference builtins[] = {
    BUILTIN(NIL),
    BUILTIN(VOID),
    BUILTIN(UNIT),
    BUILTIN(NOTHING),
    BUILTIN(BOOLEAN),
    BUILTIN(I8),
    BUILTIN(U8),
    BUILTIN(I16),
    BUILTIN(U16),
    BUILTIN(I32),
    BUILTIN(U32),
    BUILTIN(UCHAR32),
    BUILTIN(I64),
    BUILTIN(U64),
    BUILTIN(IADDR),
    BUILTIN(UADDR),
    BUILTIN(BSTRING),
    BUILTIN(F16),
    BUILTIN(F32),
    BUILTIN(F64),
    BUILTIN(VARARGLABEL),
};

TypeReference* Reader::Read(Engine::Session& session, RefIdentifier<TypeReference*> identifier)
{
    // TODO: caches for field/type/method references
    if (auto id = identifier.GetIndex().GetValue(); id < RegionData::FIRST_NON_PRIMITIVE_TERM_ID) {
        return &builtins[id];
    }
    return ParseReference(session, identifier);
}

FieldReference Reader::Read(Engine::Session& session, RefIdentifier<FieldReference> identifier)
{
    return ParseReference(session, identifier);
}

template <> String Reader::Read(Engine::Session& session, Image::FileId fileId, Offset<String> offset)
{
    IO::StreamFileReader reader(*session.FileOf(fileId), session.CbcFileOf(fileId).GetStringSectionOffs() + offset);

    uint32_t size = reader.ReadULEB();
    auto mem      = static_cast<char*>(session.Allocator().Allocate(size, alignof(char)));
    reader.Read(mem, size);
    return String(std::string_view(mem, size));
}

template <> String Reader::Read(Engine::Session& session, Image::Identifier<String> ident)
{
    return Reader::Read(session, ident.GetFileId(), ident.GetOffset());
}

template <> Code Reader::Read(Engine::Session& session, Image::FileId fileId, Offset<Code> offset)
{
    IO::StreamFileReader reader(*session.FileOf(fileId), session.CbcFileOf(fileId).GetCodeSectionOffs() + offset);

    uint32_t untypedSlotCount = reader.ReadULEB();

    uint32_t stackAllocSigsCount = reader.ReadULEB();
    uint32_t* stackAllocSigs =
        static_cast<uint32_t*>(session.Allocator().Allocate(stackAllocSigsCount * sizeof(uint32_t), alignof(uint32_t)));
    for (size_t i = 0; i < stackAllocSigsCount; i++) {
        stackAllocSigs[i] = reader.ReadULEB();
    }

    uint32_t ohmSlotCount = reader.ReadULEB(); // TODO: impl

    uint8_t usedNonVolIRegMask       = reader.ReadU8();
    uint8_t usedNonVolFRegMask       = reader.ReadU8();
    uint32_t maxCalleeStackArgsCount = reader.ReadULEB();

    bool mayHaveNativeCalls = static_cast<bool>(reader.ReadU8());

    uint32_t codeSize       = reader.ReadULEB();

    auto codePtr = static_cast<uint8_t*>(session.Allocator().Allocate(codeSize, alignof(uint8_t)));
    reader.Read(codePtr, codeSize);

    uint32_t sourceCodeInfoSize  = reader.ReadULEB();
    uint32_t sourceCodeInfoStart = reader.Position();
    reader.Advance(sourceCodeInfoSize);

    uint32_t exTableSize  = reader.ReadULEB();
    uint32_t exTableStart = reader.Position();
    reader.Advance(exTableSize);

    uint32_t livenessInfoSize  = reader.ReadULEB();
    uint32_t livenessInfoStart = reader.Position();
    reader.Advance(livenessInfoSize);

    uint32_t stackPtrsInfoSize  = reader.ReadULEB();
    uint32_t stackPtrsInfoStart = reader.Position();
    reader.Advance(stackPtrsInfoSize);

    return Code(
        untypedSlotCount,
        stackAllocSigsCount,
        stackAllocSigs,
        ohmSlotCount,
        usedNonVolIRegMask,
        usedNonVolFRegMask,
        maxCalleeStackArgsCount,
        mayHaveNativeCalls,
        codeSize,
        codePtr,
        { fileId, sourceCodeInfoStart, sourceCodeInfoStart + sourceCodeInfoSize },
        { fileId, exTableStart, exTableStart + exTableSize },
        { fileId, livenessInfoStart, livenessInfoStart + livenessInfoSize },
        { fileId, stackPtrsInfoStart, stackPtrsInfoStart + stackPtrsInfoSize }
    );
}

template <> TypeDefinition Reader::Read(Engine::Session& session, Image::FileId fileId, Offset<TypeDefinition> offset)
{
    IO::StreamFileReader reader(*session.FileOf(fileId), session.CbcFileOf(fileId).GetTypeDefSectionOffs() + offset);

    auto name        = Image::Identifier(Offset<String>(reader.ReadU32()), fileId);
    auto regionId    = reader.ReadU8();
    auto parsedFlags = reader.ReadU16();
    auto superType   = Image::RefIdentifier(RefId<Image::TypeReference*>(reader.ReadULEB()), fileId);

    auto methodIndex = Decode::ReadIndex(reader, fileId);
    auto dynMethods  = Reader::ReadOffsSeq<MethodDefinition>(reader, fileId);

    auto fieldIndex     = Decode::ReadIndex(reader, fileId);
    auto instanceFields = Reader::ReadOffsSeq<FieldDefinition>(reader, fileId);

    auto test = [parsedFlags](uint32_t bits) { return (parsedFlags & bits) != 0; };

    TypeFlags flags;
    flags = flags.With(TypeKind::CLASS);

    if (test(0x001))
        flags = flags.With(AccessKind::PUBLIC);
    if (test(0x002))
        flags = flags.Or(TypeFlag::FINAL);
    if (test(0x004))
        flags = flags.Or(TypeFlag::ABSTRACT);
    if (test(0x008))
        flags = flags.Or(TypeFlag::SEALED);
    if (test(0x010))
        flags = flags.With(TypeKind::INTERFACE);
    if (test(0x020))
        flags = flags.With(TypeKind::LAMBDA);
    if (test(0x040))
        flags = flags.With(TypeKind::RECORD);
    if (test(0x080))
        flags = flags.Or(TypeFlag::CJN_AOT);
    if (test(0x100))
        flags = flags.Or(TypeFlag::PATCH);
    if (test(0x200))
        flags = flags.With(TypeKind::ENUM);

    TypeDefinition::Content def {
        .identifier      = Image::Identifier(offset, fileId),
        .name            = name,
        .methods         = std::move(methodIndex),
        .fields          = std::move(fieldIndex),
        .virtualMethods  = dynMethods,
        .instanceFields  = instanceFields,
        .superOrEnumType = superType,
        .flags           = flags,
        .arity           = 0,
        .enumKind        = EnumKind::NOT_ENUM,
    };

    for (auto tag = reader.ReadU8(); tag != 0; tag = reader.ReadU8()) {
        switch (tag) {
            case 0x1: def.interfaces = Reader::ReadRefSeq<Image::TypeReference*>(reader, fileId); break;
            case 0x5: def.arity = reader.ReadULEB(); break; // TODO: check range
            case 0x6:
                def.unionFields = Reader::ReadRefSeq<Image::TypeReference*>(reader, fileId);
                def.enumKind    = EnumKind::UNION;
                break;
            case 0x7: def.enumKind = EnumKind::OPTION0; break;
            case 0x8: def.enumKind = EnumKind::OPTION1; break;
            case 0x9: def.enumKind = EnumKind::PRIMITIVE; break;
            default:  FATAL("unexpected tag: %d", tag);
        }
    }
    return TypeDefinition(std::move(def));
}

template <> TypeDefinition Reader::Read(Engine::Session& session, Image::Identifier<TypeDefinition> identifier)
{
    return Reader::Read(session, identifier.GetFileId(), identifier.GetOffset());
}

template <> FieldDefinition Reader::Read(Engine::Session& session, Image::FileId fileId, Offset<FieldDefinition> offset)
{
    IO::StreamFileReader reader(*session.FileOf(fileId), session.CbcFileOf(fileId).GetFieldDefSectionOffs() + offset);

    auto nameOffset   = Offset<String>(reader.ReadU32());
    auto regionId     = reader.ReadU8();
    auto fieldTypeIdx = reader.ReadULEB();
    auto parsedFlags  = reader.ReadU8();

    // TODO parse const value
    auto tag = reader.ReadU8();
    ASSERTION(tag == 0, "Const value is not supported yet");

    auto fieldType = Image::RefIdentifier(RefId<Image::TypeReference*>(fieldTypeIdx), fileId);

    auto test = [parsedFlags](uint32_t bits) { return (parsedFlags & bits) != 0; };

    auto testMask = [parsedFlags](uint32_t bits, uint32_t mask) { return (parsedFlags & mask) == bits; };

    FieldFlags flags;

    if (testMask(0b01, 0b11))
        flags = flags.With(AccessKind::PUBLIC);
    if (testMask(0b10, 0b11))
        flags = flags.With(AccessKind::PRIVATE);
    if (testMask(0b11, 0b11))
        flags = flags.With(AccessKind::PROTECTED);

    if (test(0x04))
        flags = flags.Or(FieldFlag::STATIC);
    if (test(0x08))
        flags = flags.Or(FieldFlag::FINAL);
    if (test(0x20))
        flags = flags.Or(FieldFlag::CJN_AOT);

    FieldDefinition::Content content {
        .identifier = Image::Identifier(offset, fileId),
        .nameOffset = nameOffset,
        .fieldType  = fieldType,
        .flags      = flags,
    };

    return FieldDefinition(std::move(content));
}

template <>
MethodDefinition Reader::Read(Engine::Session& session, Image::FileId fileId, Offset<MethodDefinition> offset)
{
    IO::StreamFileReader reader(*session.FileOf(fileId), session.CbcFileOf(fileId).GetMethodDefSectionOffs() + offset);

    auto nameOffset     = Offset<String>(reader.ReadU32());
    auto typeNameOffset = Offset<String>(reader.ReadU32());
    auto regionId       = reader.ReadU8();
    auto signature      = Image::RefIdentifier(RefId<Image::TypeReference*>(reader.ReadULEB()), fileId);
    auto parsedFlags    = reader.ReadU16();

    auto test = [parsedFlags](uint32_t bits) { return (parsedFlags & bits) == bits; };

    auto testMask = [parsedFlags](uint32_t bits, uint32_t mask) { return (parsedFlags & mask) == bits; };

    MethodFlags flags;

    if (testMask(0b01, 0b11))
        flags = flags.With(AccessKind::PUBLIC);
    if (testMask(0b10, 0b11))
        flags = flags.With(AccessKind::PRIVATE);
    if (testMask(0b11, 0b11))
        flags = flags.With(AccessKind::PROTECTED);

    if (test(0x0008))
        flags = flags.Or(MethodFlag::FINAL);
    if (test(0x0010))
        flags = flags.Or(MethodFlag::FOREIGN);
    if (test(0x0020))
        flags = flags.Or(MethodFlag::ABSTRACT);
    if (test(0x0040))
        flags = flags.Or(MethodFlag::SRET);
    if (test(0x0080))
        flags = flags.Or(MethodFlag::VIRTUAL);
    if (test(0x0100))
        flags = flags.Or(MethodFlag::CJN_AOT);
    if (test(0x0200))
        flags = flags.Or(MethodFlag::PKG_INIT);
    if (test(0x0400))
        flags = flags.Or(MethodFlag::LIT_INIT);
    if (test(0x0800))
        flags = flags.Or(MethodFlag::HAS_OUTER_TI);

    auto abiKindMask      = parsedFlags & 0x7000;
    MethodAbiKind abiKind = [abiKindMask]() {
        switch (abiKindMask) {
            case 0x1000 * 0: return MethodAbiKind::STATIC;
            case 0x1000 * 1: return MethodAbiKind::HAS_THIS_TI;
            case 0x1000 * 2: return MethodAbiKind::MUT;
            case 0x1000 * 3: return MethodAbiKind::REC_RECEIVER;
            case 0x1000 * 4: return MethodAbiKind::REF_RECEIVER;
            case 0x1000 * 5: return MethodAbiKind::PRIM_RECEIVER;
            case 0x1000 * 6: return MethodAbiKind::FPRIM_RECEIVER;
            default:         return Image::MethodAbiKind::STATIC; // FIXME: verify
        }
    }();

    MethodDefinition::Content def {
        Image::Identifier(offset, fileId), signature, typeNameOffset, nameOffset, flags, 0, abiKind
    };

    for (auto tag = reader.ReadU8(); tag != 0; tag = reader.ReadU8()) {
        switch (tag) {
            case 0x1: def.code = Image::Identifier(Offset<Code>(reader.ReadULEB()), fileId); break;
            case 0x2: def.sourceFullName = Image::Identifier(Offset<String>(reader.ReadULEB()), fileId); break;
            case 0x3: def.sourceFile = Image::Identifier(Offset<String>(reader.ReadULEB()), fileId); break;
            case 0x4: def.linkageName = Image::Identifier(Offset<String>(reader.ReadULEB()), fileId); break;
            case 0x5: def.arity = reader.ReadULEB(); break; // TODO: check range
            default:  FATAL("unexpected tag: %d", tag);
        }
    }

    return MethodDefinition(std::move(def));
}

template <> FieldDefinition Reader::Read(Engine::Session& session, Image::Identifier<FieldDefinition> identifier)
{
    return Reader::Read(session, identifier.GetFileId(), identifier.GetOffset());
}

template <> Code Reader::Read(Engine::Session& session, Image::Identifier<Code> identifier)
{
    return Reader::Read(session, identifier.GetFileId(), identifier.GetOffset());
}

template <> MethodDefinition Reader::Read(Engine::Session& session, Image::Identifier<MethodDefinition> identifier)
{
    return Reader::Read(session, identifier.GetFileId(), identifier.GetOffset());
}

template <> Extension Reader::Read(Engine::Session& session, Image::FileId fileId, Offset<Extension> offset)
{
    IO::StreamFileReader reader(*session.FileOf(fileId), session.CbcFileOf(fileId).GetTypeDefSectionOffs() + offset);

    auto extendedType = Image::RefIdentifier(RefId<Image::TypeReference*>(reader.ReadULEB()), fileId);

    auto dynMethods  = Reader::ReadOffsSeq<MethodDefinition>(reader, fileId);

    Extension::Content def {
        .identifier      = Image::Identifier(offset, fileId),
        .virtualMethods  = dynMethods,
        .extendedType    = extendedType,
        .arity           = 0,
    };

    for (auto tag = reader.ReadU8(); tag != 0; tag = reader.ReadU8()) {
        switch (tag) {
            case 0x1: def.interfaces = Reader::ReadRefSeq<Image::TypeReference*>(reader, fileId); break;
            case 0x5: def.arity = reader.ReadULEB(); break; // TODO: check range
            case 0xa: def.genericConstraints = Reader::ReadRefSeq<Image::TypeReference*>(reader, fileId); break;
            default: FATAL("unexpected tag: %d", tag);
        }
    }
    return Extension(std::move(def));
}

template <> Extension Reader::Read(Engine::Session& session, Image::Identifier<Extension> identifier)
{
    return Reader::Read(session, identifier.GetFileId(), identifier.GetOffset());
}

Image::RegionData Reader::ReadRegion(Image::FileId fileId, IO::RandomAccessFile& file, uint32_t offset)
{
    IO::StreamFileReader reader(file, offset);

    uint16_t typeIdxSize = reader.ReadU16(); // TODO: remove
    uint32_t typeIdxOffs = reader.ReadU32(); // TODO: remove

    uint16_t methodIndexSize = reader.ReadULEB();
    uint32_t methodIndexOffs = reader.ReadU32();

    uint16_t fieldIndexSize = reader.ReadULEB();
    uint32_t fieldIndexOffs = reader.ReadU32();

    uint32_t termIndexSize = reader.ReadULEB();
    uint32_t termIndexOffs = reader.ReadU32();

    OffsetPool<MethodReference> methods(fileId, methodIndexOffs, methodIndexSize);
    OffsetPool<FieldReference> fields(fileId, fieldIndexOffs, fieldIndexSize);
    OffsetPool<Image::TypeReference*, Engine::FIRST_NON_PRIMITIVE> terms(fileId, termIndexOffs, termIndexSize);

    return RegionData(methods, fields, terms);
}

} // namespace Decode
