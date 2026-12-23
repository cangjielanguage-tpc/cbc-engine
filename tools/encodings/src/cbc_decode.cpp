#include "cbc_decode.h"
#include "cbc/isa_parser.h"
#include "engine/decode/reader.h"
#include <cassert>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace CbcEncoding {
namespace {

namespace Format = Cbc::Format;
using Cbc::FReg;
using Cbc::IReg;
using Cbc::Location;

struct Importer {
    CbcFile* output;
    Engine::Session& session;
    Image::CbcFile const& image;
    char const* error = nullptr;
    std::map<uint64_t, CbcValue> types;

    /* Retain the first unsupported image feature without discarding it silently. */
    void Fail(char const* message)
    {
        if (!error) {
            error = message;
        }
    }

    /* Copy an ordered value collection into the destination universe. */
    CbcValue List(std::vector<CbcValue> const& values)
    {
        return cbc_value_list(output, values.data(), values.size());
    }

    /* Construct the shared empty collection. */
    CbcValue Empty()
    {
        return cbc_value_list(output, nullptr, 0);
    }

    /* Construct semantic absence, distinct from a nil type signature. */
    CbcValue None()
    {
        return cbc_value_none(output);
    }

    /* Intern a numeric metadata value. */
    CbcValue Number(uint64_t value)
    {
        return cbc_value_integer(output, value);
    }

    /* Copy engine-owned text before the engine session is released. */
    CbcValue Text(Image::Identifier<Image::String> identifier)
    {
        auto text             = Decode::Read(session, identifier);
        std::string_view view = text;
        return cbc_value_string(output, view.data(), view.size());
    }

    /* Preserve absent source and linkage metadata. */
    CbcValue Text(std::optional<Image::Identifier<Image::String>> identifier)
    {
        return identifier ? Text(*identifier) : None();
    }

    Image::TypeReference* Reference(Image::RefIdentifier<Engine::Term> identifier)
    {
        return Decode::Read(
            session,
            Image::RefIdentifier(
                Image::RefId<Image::TypeReference*>(identifier.GetIndex().GetValue()), identifier.GetFileId()
            )
        );
    }

    Image::TypeReference* Reference(uint32_t index)
    {
        return Reference(Image::RefIdentifier(Image::RefId<Engine::Term>(index), image.Id()));
    }

    static bool IsFloat(Image::TypeReference const* reference)
    {
        while (reference->tag == Image::FST) {
            reference = reference->subtypes[0];
        }
        return reference->tag == Image::F16 || reference->tag == Image::F32 || reference->tag == Image::F64;
    }

    static bool IsRecord(Image::TypeReference const* reference)
    {
        switch (reference->tag) {
            case Image::REC:
            case Image::AOT_REC:
            case Image::GENERIC_RECORD:
            case Image::GENERIC_AOT_REC:
            case Image::VARRAY:
            case Image::TUPLE:
            case Image::PACKED_TUPLE_HACK:
            case Image::OPTION:
            case Image::UNION_ENUM:        return true;
            case Image::FST:               return IsRecord(reference->subtypes[0]);
            default:                       return false;
        }
    }

    CbcValue Type(Image::TypeReference const* reference)
    {
        using namespace Image;
        static CbcSymbol const PRIMITIVES[] = {
            CBC_SYMBOL_TYPE_VOID, CBC_SYMBOL_TYPE_UNIT,  CBC_SYMBOL_TYPE_NOTHING, CBC_SYMBOL_TYPE_BOOLEAN,
            CBC_SYMBOL_TYPE_I8,   CBC_SYMBOL_TYPE_U8,    CBC_SYMBOL_TYPE_I16,     CBC_SYMBOL_TYPE_U16,
            CBC_SYMBOL_TYPE_I32,  CBC_SYMBOL_TYPE_U32,   CBC_SYMBOL_TYPE_UCHAR32, CBC_SYMBOL_TYPE_I64,
            CBC_SYMBOL_TYPE_U64,  CBC_SYMBOL_TYPE_IADDR, CBC_SYMBOL_TYPE_UADDR,   CBC_SYMBOL_TYPE_BSTRING,
            CBC_SYMBOL_TYPE_F16,  CBC_SYMBOL_TYPE_F32,   CBC_SYMBOL_TYPE_F64,     CBC_SYMBOL_TYPE_VAR_ARG_LABEL
        };
        auto tag = reference->tag;
        if (tag == NIL) {
            return cbc_make_typesig(output, CBC_SYMBOL_TYPE_NIL, Empty());
        }
        if (tag >= VOID && tag <= VARARGLABEL) {
            return cbc_make_typesig(output, PRIMITIVES[tag - VOID], Empty());
        }
        std::vector<CbcValue> arguments;
        for (uint32_t index = 0; index < reference->arity; ++index) {
            arguments.push_back(Type(reference->subtypes[index]));
        }
        switch (tag) {
            case REF:
            case GENERIC_REFERENCE:
            case REC:
            case GENERIC_RECORD:
            case AOT_REF:
            case GENERIC_AOT_REF:
            case AOT_REC:
            case GENERIC_AOT_REC:
            case OPTION:
            case UNION_ENUM:
            case PRIMITIVE_ENUM:    {
                auto symbol = tag == REC || tag == GENERIC_RECORD        ? CBC_SYMBOL_TYPE_RECORD
                              : tag == AOT_REC || tag == GENERIC_AOT_REC ? CBC_SYMBOL_TYPE_AOT_RECORD
                              : tag == AOT_REF || tag == GENERIC_AOT_REF ? CBC_SYMBOL_TYPE_AOT_NAMED
                              : tag == OPTION                            ? CBC_SYMBOL_TYPE_OPTION
                              : tag == UNION_ENUM                        ? CBC_SYMBOL_TYPE_UNION_ENUM
                              : tag == PRIMITIVE_ENUM                    ? CBC_SYMBOL_TYPE_PRIMITIVE_ENUM
                                                                         : CBC_SYMBOL_TYPE_NAMED;
                return cbc_make_named_typesig(output, symbol, Text(reference->name), List(arguments));
            }
            case FUNCTIONAL: {
                auto result = arguments.back();
                arguments.pop_back();
                return cbc_make_functional_typesig(output, List(arguments), result);
            }
            case VARRAY: return cbc_make_varray_typesig(output, arguments[0], Number(reference->vArrayLength));
            case CLASS_TYPE_VAR:
            case FUNC_TYPE_VAR:
                return cbc_make_type_variable(
                    output,
                    tag == FUNC_TYPE_VAR ? CBC_SYMBOL_TYPE_FUNC_VARIABLE : CBC_SYMBOL_TYPE_CLASS_VARIABLE,
                    Number(reference->typeVarIdx)
                );
            case TUPLE:
            case PACKED_TUPLE_HACK:
                return cbc_make_typesig(
                    output, tag == TUPLE ? CBC_SYMBOL_TYPE_TUPLE : CBC_SYMBOL_TYPE_PACKED_TUPLE, List(arguments)
                );
            case CANGJIE_ARRAY:
            case BOX:
            case C_POINTER:
            case FST:
            case NULLABLE:
                return cbc_make_unary_typesig(
                    output,
                    tag == CANGJIE_ARRAY ? CBC_SYMBOL_TYPE_ARRAY
                    : tag == BOX         ? CBC_SYMBOL_TYPE_BOX
                    : tag == C_POINTER   ? CBC_SYMBOL_TYPE_CPOINTER
                    : tag == FST         ? CBC_SYMBOL_TYPE_FST
                                         : CBC_SYMBOL_TYPE_NULLABLE,
                    arguments[0]
                );
            default: Fail("type reference has no semantic representation"); return None();
        }
    }

    CbcValue Type(Image::RefIdentifier<Engine::Term> identifier)
    {
        auto key   = identifier.Pack();
        auto found = types.find(key);
        if (found != types.end()) {
            return found->second;
        }
        return types[key] = Type(Reference(identifier));
    }

    /* Qualify instruction-local type pool indices with the source file. */
    CbcValue Type(uint32_t index)
    {
        return Type(Image::RefIdentifier(Image::RefId<Engine::Term>(index), image.Id()));
    }

    /* Preserve ordered type-reference sequences exposed by engine readers. */
    CbcValue Types(Image::RefSequence<Engine::Term> sequence)
    {
        std::vector<CbcValue> values;
        for (auto identifier : Decode::Resolve(session, sequence)) {
            values.push_back(Type(identifier));
        }
        return List(values);
    }

    /* Translate access metadata rather than depending on physical flag encodings. */
    void Access(std::vector<CbcValue>& values, Image::AccessKind access)
    {
        switch (access) {
            case Image::AccessKind::PUBLIC:  values.push_back(cbc_value_symbol(output, CBC_SYMBOL_FLAG_PUBLIC)); break;
            case Image::AccessKind::PRIVATE: values.push_back(cbc_value_symbol(output, CBC_SYMBOL_FLAG_PRIVATE)); break;
            case Image::AccessKind::PROTECTED:
                values.push_back(cbc_value_symbol(output, CBC_SYMBOL_FLAG_PROTECTED));
                break;
            default: break;
        }
    }

    /* Translate the engine ABI classification to semantic flags. */
    void Abi(std::vector<CbcValue>& values, Image::MethodAbiKind abi)
    {
        static CbcSymbol const SYMBOLS[] = { CBC_SYMBOL_FLAG_STATIC,        CBC_SYMBOL_FLAG_HAS_THIS_TI,
                                             CBC_SYMBOL_FLAG_MUT,           CBC_SYMBOL_FLAG_REC_RECEIVER,
                                             CBC_SYMBOL_FLAG_REF_RECEIVER,  CBC_SYMBOL_FLAG_PRIM_RECEIVER,
                                             CBC_SYMBOL_FLAG_FPRIM_RECEIVER };
        values.push_back(cbc_value_symbol(output, SYMBOLS[static_cast<unsigned>(abi)]));
    }

    /* Copy a method-reference record and its explicit AOT invocation data. */
    CbcValue MethodRef(uint32_t index, unsigned = 0)
    {
        auto identifier = Image::RefIdentifier(Image::RefId<Image::MethodReference>(index), image.Id());
        auto reference  = Decode::Read(session, identifier);
        std::vector<CbcValue> flags;
        Abi(flags, reference.abiKind);
        if (reference.flags.Is(Image::MethodRefFlag::SRET)) {
            flags.push_back(cbc_value_symbol(output, CBC_SYMBOL_FLAG_SRET));
        }
        if (reference.flags.Is(Image::MethodRefFlag::HAS_OUTER_TI)) {
            flags.push_back(cbc_value_symbol(output, CBC_SYMBOL_FLAG_HAS_OUTER_TI));
        }
        if (reference.flags.Is(Image::MethodRefFlag::HAS_FTVARS)) {
            flags.push_back(cbc_value_symbol(output, CBC_SYMBOL_FLAG_HAS_FTVARS));
        }
        CbcValue aot = None();
        if (reference.flags.Is(Image::MethodRefFlag::CJN_AOT)) {
            flags.push_back(cbc_value_symbol(output, CBC_SYMBOL_FLAG_CJN_AOT));
            switch (reference.aotData.kind) {
                case Image::MethodAotData::DIRECT:
                    aot = cbc_make_aot_direct_call(output, Text(reference.aotData.directCall.linkangeName));
                    break;
                case Image::MethodAotData::VIRTUAL:
                    aot = cbc_make_aot_virtual_call(
                        output,
                        Number(reference.aotData.virtualCall.methodNum),
                        Number(reference.aotData.virtualCall.extDefNum)
                    );
                    break;
                case Image::MethodAotData::INTERFACE:
                    aot = cbc_make_aot_interface_call(output, Number(reference.aotData.interfaceCall.inum));
                    break;
                default: Fail("AOT method reference has no attached metadata"); break;
            }
        }
        CbcValue variables = Empty();
        if (reference.flags.Is(Image::MethodRefFlag::HAS_FTVARS)) {
            auto signature = Reference(reference.tvars);
            while (signature->tag == Image::FST) {
                signature = signature->subtypes[0];
            }
            std::vector<CbcValue> entries;
            for (uint32_t index = 0; index < signature->arity; ++index) {
                entries.push_back(Type(signature->subtypes[index]));
            }
            variables = List(entries);
        }
        return cbc_make_method_ref(
            output,
            Type(reference.refType),
            Text(reference.name),
            Type(reference.methodSig),
            List(flags),
            aot,
            variables
        );
    }

    /* Copy a field-reference tree using the existing engine reference reader. */
    CbcValue FieldRef(uint32_t index)
    {
        auto identifier = Image::RefIdentifier(Image::RefId<Image::FieldReference>(index), image.Id());
        auto reference  = Decode::Read(session, identifier);
        CbcValue aot    = None();
        switch (reference.aotData.kind) {
            case Image::FieldAotData::STATIC:
                aot = cbc_make_aot_static_field(output, Text(reference.aotData.staticField.linkangeName));
                break;
            case Image::FieldAotData::INSTANCE:
                aot = cbc_make_aot_instance_field_aot(output, Number(reference.aotData.instanceField.ordinal));
                break;
            default: break;
        }
        switch (reference.tag) {
            case Image::SINGLE:
                return cbc_make_field_ref_single(
                    output,
                    Type(reference.single.refType),
                    Text(reference.single.name),
                    Type(reference.single.fieldType),
                    aot
                );
            case Image::CONST_INDEX:
                return cbc_make_field_ref_const_index(
                    output,
                    Type(reference.constIndex.refType),
                    Number(reference.constIndex.idx),
                    Type(reference.constIndex.fieldType)
                );
            case Image::MULTI: {
                std::vector<CbcValue> entries;
                for (uint32_t child = 0; child < reference.multi.length; child++) {
                    entries.push_back(FieldRef(reference.multi.indices[child].GetValue()));
                }
                return cbc_make_field_ref_multi(output, List(entries));
            }
            case Image::NONE: return cbc_make_field_ref_none(output, Type(reference.none.sig));
        }
        Fail("unsupported field reference");
        return None();
    }

    CbcValue Code(Image::Code& code);

    /* Copy declared methods without resolving their referenced signatures. */
    CbcValue Method(Image::Identifier<Image::MethodDefinition> identifier)
    {
        auto method = Decode::Read(session, identifier);
        std::vector<CbcValue> flags;
        Access(flags, method.GetFlags().GetAccessKind());
        Abi(flags, method->abiKind);
        static Image::MethodFlag::Value const KINDS[] = { Image::MethodFlag::FINAL,       Image::MethodFlag::FOREIGN,
                                                          Image::MethodFlag::ABSTRACT,    Image::MethodFlag::VIRTUAL,
                                                          Image::MethodFlag::CJN_AOT,     Image::MethodFlag::PKG_INIT,
                                                          Image::MethodFlag::LIT_INIT,    Image::MethodFlag::SRET,
                                                          Image::MethodFlag::HAS_OUTER_TI };
        static CbcSymbol const SYMBOLS[]              = { CBC_SYMBOL_FLAG_FINAL,       CBC_SYMBOL_FLAG_FOREIGN,
                                                          CBC_SYMBOL_FLAG_ABSTRACT,    CBC_SYMBOL_FLAG_VIRTUAL,
                                                          CBC_SYMBOL_FLAG_CJN_AOT,     CBC_SYMBOL_FLAG_PKG_INIT,
                                                          CBC_SYMBOL_FLAG_LIT_INIT,    CBC_SYMBOL_FLAG_SRET,
                                                          CBC_SYMBOL_FLAG_HAS_OUTER_TI };
        for (unsigned index = 0; index < sizeof(KINDS) / sizeof(*KINDS); index++) {
            if (method.GetFlags().Is(KINDS[index])) {
                flags.push_back(cbc_value_symbol(output, SYMBOLS[index]));
            }
        }
        CbcValue body = None();
        if (method.MethodCode()) {
            auto code = Decode::Read(session, *method.MethodCode());
            body      = Code(code);
        }
        return cbc_make_method_def(
            output,
            Text(method.Name()),
            Text(method.TypeName()),
            Type(method.Signature()),
            body,
            List(flags),
            Text(method.SourceFullName()),
            Text(method.SourceFile()),
            Text(method.LinkageName()),
            Number(method->arity)
        );
    }

    /* Copy fields and preserve flags available in the engine image model. */
    CbcValue Field(Image::Identifier<Image::FieldDefinition> identifier)
    {
        auto field = Decode::Read(session, identifier);
        std::vector<CbcValue> flags;
        Access(flags, field.Flags().GetAccessKind());
        if (field.Flags().Is(Image::FieldFlag::STATIC)) {
            flags.push_back(cbc_value_symbol(output, CBC_SYMBOL_FLAG_STATIC));
        }
        if (field.Flags().Is(Image::FieldFlag::FINAL)) {
            flags.push_back(cbc_value_symbol(output, CBC_SYMBOL_FLAG_FINAL));
        }
        if (field.Flags().Is(Image::FieldFlag::CJN_AOT)) {
            flags.push_back(cbc_value_symbol(output, CBC_SYMBOL_FLAG_CJN_AOT));
        }
        return cbc_make_field_def(output, Text(field.GetName()), Type(field.FieldType()), List(flags), None());
    }

    /* Register types with ordered instance/virtual members before remaining declarations. */
    void Definition(Image::Identifier<Image::TypeDefinition> identifier)
    {
        auto type = Decode::Read(session, identifier);
        std::vector<CbcValue> methods, fields, flags;
        std::set<uint64_t> seen;
        for (auto member : Decode::Resolve(session, type.GetVirtualMethods())) {
            methods.push_back(Method(member));
            seen.insert(member.Pack());
        }
        for (auto member : Decode::AllEntries(session, type.GetMethods())) {
            if (seen.insert(member.Pack()).second) {
                methods.push_back(Method(member));
            }
        }
        seen.clear();
        for (auto member : Decode::Resolve(session, type.GetInstanceFields())) {
            fields.push_back(Field(member));
            seen.insert(member.Pack());
        }
        for (auto member : Decode::AllEntries(session, type.GetFields())) {
            if (seen.insert(member.Pack()).second) {
                fields.push_back(Field(member));
            }
        }
        Access(flags, type.GetFlags().GetAccessKind());
        static Image::TypeFlag::Value const KINDS[] = { Image::TypeFlag::FINAL,
                                                        Image::TypeFlag::ABSTRACT,
                                                        Image::TypeFlag::SEALED,
                                                        Image::TypeFlag::CJN_AOT,
                                                        Image::TypeFlag::PATCH };
        static CbcSymbol const SYMBOLS[]            = { CBC_SYMBOL_FLAG_FINAL,
                                                        CBC_SYMBOL_FLAG_ABSTRACT,
                                                        CBC_SYMBOL_FLAG_SEALED,
                                                        CBC_SYMBOL_FLAG_CJN_AOT,
                                                        CBC_SYMBOL_FLAG_PATCH };
        for (unsigned index = 0; index < sizeof(KINDS) / sizeof(*KINDS); index++) {
            if (type.GetFlags().Is(KINDS[index])) {
                flags.push_back(cbc_value_symbol(output, SYMBOLS[index]));
            }
        }
        switch (type.GetFlags().GetTypeKind()) {
            case Image::TypeKind::INTERFACE:
                flags.push_back(cbc_value_symbol(output, CBC_SYMBOL_FLAG_INTERFACE));
                break;
            case Image::TypeKind::RECORD: flags.push_back(cbc_value_symbol(output, CBC_SYMBOL_FLAG_RECORD)); break;
            case Image::TypeKind::LAMBDA: flags.push_back(cbc_value_symbol(output, CBC_SYMBOL_FLAG_LAMBDA)); break;
            case Image::TypeKind::ENUM:   flags.push_back(cbc_value_symbol(output, CBC_SYMBOL_FLAG_ENUM)); break;
            default:                      break;
        }
        static CbcSymbol const ENUM_KINDS[] = { CBC_SYMBOL_ENUM_NOT_ENUM,
                                                CBC_SYMBOL_ENUM_UNION,
                                                CBC_SYMBOL_ENUM_OPTION0,
                                                CBC_SYMBOL_ENUM_OPTION1,
                                                CBC_SYMBOL_ENUM_PRIMITIVE };
        auto super = type->superOrEnumType.GetIndex().GetValue() == 0 ? None() : Type(type->superOrEnumType);
        cbc_file_add_type_def(
            output,
            Text(type.GetName()),
            super,
            List(methods),
            List(fields),
            Types(type.GetInterfaces()),
            Number(type->arity),
            cbc_value_symbol(output, ENUM_KINDS[static_cast<unsigned>(type->enumKind)]),
            Types(type->unionFields),
            List(flags)
        );
    }
};

struct InstructionState {
    Importer& importer;
    CbcCode* code;
    std::map<uint32_t, CbcLabel const*> labels;
    std::set<uint32_t> boundaries;

    explicit InstructionState(Importer& importer)
        : importer(importer), code(cbc_code_create(importer.output))
    {}

    CbcLabel const* Label(uint32_t position)
    {
        auto& label = labels[position];
        if (!label) {
            label = cbc_code_new_label(code);
        }
        return label;
    }
};

struct InstructionParser : Cbc::IsaParser {
    InstructionState& state;
    Importer& importer;
    CbcCode* code;

    InstructionParser(InstructionState& state, Image::Code& source)
        : IsaParser(source), state(state), importer(state.importer), code(state.code)
    {}

    CbcLabel const* Target(int64_t delta)
    {
        int64_t position = reader.Cursor() - reader.Start() + delta;
        if (position < 0 || position > reader.End() - reader.Start()) {
            importer.Fail("branch target outside method");
            return state.Label(0);
        }
        return state.Label(static_cast<uint32_t>(position));
    }
};

struct InstructionCollector : InstructionParser {
    using InstructionParser::InstructionParser;

    void ParseOne() override
    {
        state.boundaries.insert(static_cast<uint32_t>(reader.Cursor() - reader.Start()));
        IsaParser::ParseOne();
    }

    void End() override
    {
        state.boundaries.insert(static_cast<uint32_t>(reader.End() - reader.Start()));
    }

    void Bcc(Format::Width, Format::CC, AnyReg, AnyReg, int64_t delta) override { Target(delta); }
    void BccImm(Format::Width, Format::CC, IReg, uint64_t, int64_t delta) override { Target(delta); }
    void Jump(int64_t delta) override { Target(delta); }
    void Nop() override {}
    void Mov(Format::Width, IReg, IReg) override {}
    void FMov(Format::Width, FReg, FReg) override {}
    void FloatToInt(Format::Width, IReg, FReg) override {}
    void IntToFloat(Format::Width, FReg, IReg) override {}
    void MovRef(IReg, IReg) override {}
    void MovImm(Format::Width, IReg, uint64_t) override {}
    void Binary(Format::Common, Format::Width, IReg, IReg, IReg) override {}
    void BinaryImm(Format::Common, Format::Width, IReg, IReg, uint64_t) override {}
    void CBinary(Format::Checked, Format::Width, IReg, IReg, IReg) override {}
    void CBinaryImm(Format::Checked, Format::Width, IReg, IReg, uint64_t) override {}
    void SBinary(Format::Saturating, Format::Width, IReg, IReg, IReg) override {}
    void SBinaryImm(Format::Saturating, Format::Width, IReg, IReg, uint64_t) override {}
    void FMovImm(FReg, Utils::Float16) override {}
    void FMovImm(Format::Width, FReg, double) override {}
    void FBinary(Format::FloatOperations, Format::Width, FReg, FReg, FReg) override {}
    void FUnary(Format::FloatOperations, Format::Width, FReg, FReg) override {}
    void Cast(Format::CastType::Pair, AnyReg, AnyReg) override {}
    void CheckedCast(Format::CastType::Pair, AnyReg, AnyReg) override {}
    void MovBasePtr(IReg, bool) override {}
    void BFX(IReg, IReg, Format::Width, Format::Width, bool, uint8_t, uint8_t) override {}
    void PrepareRecord(uint16_t) override {}
    void NewArr(IReg, IReg, uint32_t) override {}
    void NewArrGeneric(IReg, IReg, IReg) override {}
    void GcPoint() override {}
    void LoadTailParam(AnyReg, IReg, int64_t, Format::LoadAccessKind) override {}
    void LoadRawMemory(AnyReg, IReg, int64_t, Format::LoadAccessKind) override {}
    void StoreRawMemory(AnyReg, IReg, int64_t, Format::StoreAccessKind) override {}
    void TypeSize(IReg, IReg) override {}
    void TypeAlign(IReg, IReg) override {}
    void TypeSizeSig(IReg, uint32_t) override {}
    void TypeAlignSig(IReg, uint32_t) override {}
    void LoadStackRec(IReg, uint16_t) override {}
    void LoadStatic(AnyReg, uint32_t) override {}
    void StoreStatic(AnyReg, uint32_t) override {}
    void LoadField(IReg, AnyReg, uint32_t) override {}
    void StoreField(IReg, AnyReg, uint32_t) override {}
    void AssignGeneric(IReg, IReg, IReg) override {}
    void InstanceOfGeneric(IReg, IReg, IReg) override {}
    void LoadTypeInfoGeneric(IReg, uint32_t) override {}
    void LoadTypeInfoSig(IReg, uint32_t) override {}
    void NewObj(IReg, uint32_t) override {}
    void CallDirect(uint32_t, Utils::Span<const Location>) override {}
    void CallVirtual(uint32_t, Utils::Span<const Location>) override {}
    void CallInterf(uint32_t, Utils::Span<const Location>) override {}
    void CallInterfGeneric(uint16_t, uint32_t, Utils::Span<const Location>) override {}
    void Spawn(IReg, uint32_t) override {}
    void SpawnFuture(IReg, uint32_t) override {}
    void CallClosure(uint32_t, bool, Utils::Span<const Location>) override {}
    void NewClosure(IReg, uint32_t) override {}
    void NewClosureGeneric(IReg, uint32_t) override {}
    void NewObjGeneric(IReg, uint32_t) override {}
    void Scc(Format::Width, Format::CC, IReg, AnyReg, AnyReg) override {}
    void SccImm(Format::Width, Format::CC, IReg, IReg, uint64_t) override {}
    void Ret(Format::Width, IReg) override {}
    void FRet(Format::Width, FReg) override {}
    void RetRef(IReg) override {}
    void DivCheck(IReg) override {}
    void NullCheck(IReg) override {}
    void Catch(IReg) override {}
    void Throw(IReg) override {}
    void InstanceOf(IReg, IReg, uint32_t) override {}
    void LoadTypeInfoObj(IReg, IReg) override {}
    void InitObj(uint16_t) override {}
    void InitString(uint16_t, uint32_t) override {}
    void ArrayLength(IReg, IReg) override {}
    void ArrayIndexCheck(IReg, IReg) override {}
    void LoadUntyped(AnyReg, Format::LoadAccessKind, uint16_t) override {}
    void StoreUntyped(AnyReg, Format::StoreAccessKind, uint16_t) override {}
    void StoreUntypedImm(uint64_t, uint16_t) override {}
    void LoadTyped(AnyReg, uint16_t, uint16_t) override {}
    void StoreTyped(AnyReg, uint16_t, uint16_t) override {}
    void StoreTypedImm(uint64_t, uint16_t, uint16_t) override {}
    void LoadArray(AnyReg, Format::LoadAccessKind, IReg, IReg) override {}
    void StoreArray(AnyReg, Format::StoreAccessKind, IReg, IReg) override {}
    void TypeArg(IReg, int, IReg) override {}
    void Box(AnyReg, IReg, uint32_t) override {}
    void BoxGeneric(IReg, IReg, IReg) override {}
    void BoxT(uint16_t, IReg) override {}
    void BoxTGeneric(uint16_t, IReg, IReg) override {}
    void Unbox(AnyReg, IReg, uint32_t) override {}
    void UnboxT(uint16_t, IReg) override {}
    void Offset(IReg, IReg, uint32_t, bool) override {}
    void TagGeneric(IReg, IReg, IReg, uint32_t) override {}
    void PayloadGeneric(IReg, IReg, IReg, IReg, uint32_t) override {}
    void NewNoneGeneric(IReg, IReg, IReg, uint32_t) override {}
    void NewSomeGeneric(IReg, IReg, IReg, IReg, uint32_t) override {}
    void AtomicLoad(IReg, IReg, uint32_t) override {}
    void AtomicStore(IReg, IReg, uint32_t) override {}
    void CAS(IReg, IReg, IReg, IReg, uint32_t) override {}
    void AtomicSwap(IReg, IReg, IReg, uint32_t) override {}
    void AtomicFetchAdd(IReg, IReg, IReg, uint32_t) override {}
    void AtomicFetchSub(IReg, IReg, IReg, uint32_t) override {}
    void AtomicFetchAnd(IReg, IReg, IReg, uint32_t) override {}
    void AtomicFetchOr(IReg, IReg, IReg, uint32_t) override {}
    void AtomicFetchXor(IReg, IReg, IReg, uint32_t) override {}
    void Ld(AnyReg, IReg, uint32_t) override {}
    void LdStatic(AnyReg, uint32_t) override {}
    void LdTyped(AnyReg, uint16_t, uint32_t) override {}
    void LdDerived(AnyReg, IReg, IReg, uint32_t) override {}
    void LdGeneric(IReg, IReg, IReg, IReg, uint32_t) override {}
    void Lea(IReg, IReg, uint32_t) override {}
    void LeaStatic(IReg, IReg, uint32_t) override {}
    void LeaGeneric(IReg, IReg, IReg, uint32_t) override {}
    void LeaBox(IReg, IReg) override {}
    void LeaCForeign(IReg, uint32_t) override {}
    void CallCFunc(IReg, uint32_t, Utils::Span<const Location>) override {}
    void St(AnyReg, IReg, uint32_t) override {}
    void StStatic(AnyReg, uint32_t) override {}
    void StTyped(AnyReg, uint16_t, uint32_t) override {}
    void StDerived(AnyReg, IReg, IReg, uint32_t) override {}
    void StGeneric(IReg, IReg, IReg, IReg, uint32_t) override {}
    void Copy(IReg, IReg, IReg, IReg, uint32_t) override {}
    void CopyGeneric(IReg, IReg, IReg, IReg, IReg) override {}
    void CopyLocal(IReg, IReg, uint32_t) override {}
    void CopyToLocal(IReg, IReg, IReg, uint32_t) override {}
    void CopyFromLocal(IReg, IReg, IReg, uint32_t) override {}
    void CopyLocalGeneric(IReg, IReg, IReg) override {}
    void CopyToLocalGeneric(IReg, IReg, IReg, IReg) override {}
    void CopyFromLocalGeneric(IReg, IReg, IReg, IReg) override {}
    void CopyTypeSlot(uint16_t, uint16_t) override {}
    void CopyToTypeSlot(uint16_t, IReg, IReg) override {}
    void CopyFromTypeSlot(IReg, IReg, uint16_t) override {}
    void CopyTypeSlotGeneric(uint16_t, uint16_t, IReg) override {}
    void CopyToTypeSlotGeneric(uint16_t, IReg, IReg, IReg) override {}
    void CopyFromTypeSlotGeneric(IReg, IReg, uint16_t, IReg) override {}
    void LeaIndex(IReg, IReg, IReg, uint32_t) override {}
    void LeaIndexGeneric(IReg, IReg, IReg, IReg) override {}
    void LeaConstIndexGeneric(IReg, IReg, int64_t, IReg) override {}
    void ZeroVal(AnyReg, IReg) override {}
    void FMathUnary16(Format::FloatMathOp, FReg, FReg) override {}
    void FMathUnary32(Format::FloatMathOp, FReg, FReg) override {}
    void FMathUnary64(Format::FloatMathOp, FReg, FReg) override {}
    void FPowi32(FReg, FReg, IReg) override {}
    void FPowi64(FReg, FReg, IReg) override {}
};

struct InstructionEmitter : InstructionParser {
    using InstructionParser::InstructionParser;

    void ParseOne() override
    {
        auto position = static_cast<uint32_t>(reader.Cursor() - reader.Start());
        auto label = state.labels.find(position);
        if (label != state.labels.end()) {
            cbc_code_bind_label(code, label->second);
        }
        IsaParser::ParseOne();
    }

    void End() override
    {
        auto position = static_cast<uint32_t>(reader.End() - reader.Start());
        auto label = state.labels.find(position);
        if (label != state.labels.end()) {
            cbc_code_bind_label(code, label->second);
        }
    }

    /* Convert a physical condition selector without relying on enum ordering. */
    CbcBranchOp Condition(Cbc::Format::CC condition)
    {
        static CbcBranchOp const VALUES[] = { CBC_BRANCH_EQ,  CBC_BRANCH_NE,   CBC_BRANCH_LT,    CBC_BRANCH_GE,
                                              CBC_BRANCH_ULT, CBC_BRANCH_UGE,  CBC_BRANCH_REQ,   CBC_BRANCH_RNE,
                                              CBC_BRANCH_FEQ, CBC_BRANCH_FNE,  CBC_BRANCH_FLT,   CBC_BRANCH_FNLT,
                                              CBC_BRANCH_FGE, CBC_BRANCH_FNGE, CBC_BRANCH_TESTZ, CBC_BRANCH_TESTNZ };
        return VALUES[static_cast<Cbc::Format::CC::Value>(condition)];
    }

    /* Copy parser-owned call argument arrays immediately. */
    CbcValue Arguments(Utils::Span<Cbc::Location const> arguments)
    {
        std::vector<CbcValue> values;
        for (auto argument : arguments) {
            if (argument.Kind() == Cbc::Location::IREG) {
                values.push_back(cbc_make_ireg(importer.output, argument.IRegIdx()));
            } else if (argument.Kind() == Cbc::Location::FREG) {
                values.push_back(cbc_make_freg(importer.output, argument.FRegIdx()));
            } else {
                values.push_back(cbc_make_untyped_slot(importer.output, argument.SlotIdx()));
            }
        }
        return importer.List(values);
    }

    /* Wrap base and address registers as a location payload. */
    CbcValue LocationValue(Cbc::IReg base, Cbc::IReg address)
    {
        return importer.List(
            { cbc_make_ireg(importer.output, base.Raw()), cbc_make_ireg(importer.output, address.Raw()) }
        );
    }

    /* Infer register class from an unresolved field signature, not runtime resolution. */
    bool FloatField(uint32_t index)
    {
        auto reference = Decode::Read(
            importer.session, Image::RefIdentifier(Image::RefId<Image::FieldReference>(index), importer.image.Id())
        );
        while (reference.tag == Image::MULTI && reference.multi.length) {
            reference = reference.multi.subRefs[reference.multi.length - 1];
        }
        uint32_t type = reference.tag == Image::SINGLE        ? reference.single.fieldType.GetIndex().GetValue()
                        : reference.tag == Image::CONST_INDEX ? reference.constIndex.fieldType.GetIndex().GetValue()
                        : reference.tag == Image::NONE        ? reference.none.sig.GetIndex().GetValue()
                                                              : 0;
        return Importer::IsFloat(importer.Reference(type));
    }

    void Bcc(Format::Width width, Format::CC cc, AnyReg left, AnyReg right, int64_t delta) override
    {
        auto target = Target(delta);
        if (cc.IsFloatingPoint()) {
            if (width == Format::Width::W16) {
                cbc_code_emit_bcc16(code, Condition(cc), left, right, target);
            } else if (width == Format::Width::W32) {
                cbc_code_emit_bcc32_freg(code, Condition(cc), left, right, target);
            } else {
                cbc_code_emit_bcc64_freg(code, Condition(cc), left, right, target);
            }
        } else if (width == Format::Width::W32) {
            cbc_code_emit_bcc32_ireg(code, Condition(cc), left, right, target);
        } else {
            cbc_code_emit_bcc64_ireg(code, Condition(cc), left, right, target);
        }
    }

    void BccImm(Format::Width width, Format::CC cc, IReg l, uint64_t imm, int64_t delta) override
    {
        auto target = Target(delta);
        if (width == Cbc::Format::Width::W32) {
            cbc_code_emit_bcc32i(code, Condition(cc), l.Raw(), imm, target);
        } else {
            cbc_code_emit_bcc64i(code, Condition(cc), l.Raw(), imm, target);
        }
    }

    void Jump(int64_t delta) override
    {
        cbc_code_emit_jump(code, Target(delta));
    }

    void Nop() override
    {
        cbc_code_emit_nop(code);
    }

    void Mov(Format::Width width, IReg d, IReg s) override
    {
        cbc_code_emit_mov(code, static_cast<CbcWidth>(static_cast<Cbc::Format::Width::Value>(width)), d.Raw(), s.Raw());
    }

    void FMov(Format::Width width, FReg d, FReg s) override
    {
        cbc_code_emit_fmov(
            code, static_cast<CbcWidth>(static_cast<Cbc::Format::Width::Value>(width)), d.Raw(), s.Raw()
        );
    }

    void FloatToInt(Format::Width width, IReg d, FReg s) override
    {
        cbc_code_emit_f2i(code, static_cast<CbcWidth>(static_cast<Cbc::Format::Width::Value>(width)), d.Raw(), s.Raw());
    }

    void IntToFloat(Format::Width width, FReg d, IReg s) override
    {
        cbc_code_emit_i2f(code, static_cast<CbcWidth>(static_cast<Cbc::Format::Width::Value>(width)), d.Raw(), s.Raw());
    }

    void MovRef(IReg d, IReg s) override
    {
        cbc_code_emit_mov_ref(code, d.Raw(), s.Raw());
    }

    void MovImm(Format::Width width, IReg d, uint64_t value) override
    {
        cbc_code_emit_movi(code, static_cast<CbcWidth>(static_cast<Cbc::Format::Width::Value>(width)), d.Raw(), value);
    }

    void Binary(Format::Common op, Format::Width width, IReg d, IReg l, IReg r) override
    {
        cbc_code_emit_common(
            code,
            static_cast<CbcCommonOp>(static_cast<Cbc::Format::Common::Value>(op)),
            static_cast<CbcWidth>(static_cast<Cbc::Format::Width::Value>(width)),
            d.Raw(),
            l.Raw(),
            r.Raw()
        );
    }

    void BinaryImm(Format::Common op, Format::Width width, IReg d, IReg l, uint64_t value) override
    {
        cbc_code_emit_commoni(
            code,
            static_cast<CbcCommonOp>(static_cast<Cbc::Format::Common::Value>(op)),
            static_cast<CbcWidth>(static_cast<Cbc::Format::Width::Value>(width)),
            d.Raw(),
            l.Raw(),
            value
        );
    }

    void CBinary(Format::Checked op, Format::Width width, IReg d, IReg l, IReg r) override
    {
        cbc_code_emit_checked(
            code,
            static_cast<CbcCheckedOp>(static_cast<Cbc::Format::Checked::Value>(op)),
            static_cast<CbcWidth>(static_cast<Cbc::Format::Width::Value>(width)),
            d.Raw(),
            l.Raw(),
            r.Raw()
        );
    }

    void CBinaryImm(Format::Checked op, Format::Width width, IReg d, IReg l, uint64_t value) override
    {
        cbc_code_emit_checkedi(
            code,
            static_cast<CbcCheckedOp>(static_cast<Cbc::Format::Checked::Value>(op)),
            static_cast<CbcWidth>(static_cast<Cbc::Format::Width::Value>(width)),
            d.Raw(),
            l.Raw(),
            value
        );
    }

    void SBinary(Format::Saturating op, Format::Width width, IReg d, IReg l, IReg r) override
    {
        cbc_code_emit_saturating(
            code,
            static_cast<CbcSaturatingOp>(static_cast<Cbc::Format::Saturating::Value>(op)),
            static_cast<CbcWidth>(static_cast<Cbc::Format::Width::Value>(width)),
            d.Raw(),
            l.Raw(),
            r.Raw()
        );
    }

    void SBinaryImm(Format::Saturating op, Format::Width width, IReg d, IReg l, uint64_t value) override
    {
        cbc_code_emit_saturatingi(
            code,
            static_cast<CbcSaturatingOp>(static_cast<Cbc::Format::Saturating::Value>(op)),
            static_cast<CbcWidth>(static_cast<Cbc::Format::Width::Value>(width)),
            d.Raw(),
            l.Raw(),
            value
        );
    }

    void FMovImm(FReg d, Utils::Float16 value) override
    {
        uint16_t bits = Utils::Float16Bits(value);
        double widened;
        if ((bits & 0x7c00) == 0x7c00 && (bits & 0x03ff)) {
            uint64_t raw = (static_cast<uint64_t>(bits & 0x8000) << 48) | UINT64_C(0x7ff0000000000000) |
                           (static_cast<uint64_t>(bits & 0x03ff) << 42);
            std::memcpy(&widened, &raw, sizeof(widened));
        } else {
            widened = static_cast<double>(value);
        }
        cbc_code_emit_fmovi(code, CBC_WIDTH_16, d.Raw(), widened);
    }

    void FMovImm(Format::Width width, FReg d, double value) override
    {
        cbc_code_emit_fmovi(code, static_cast<CbcWidth>(static_cast<Cbc::Format::Width::Value>(width)), d.Raw(), value);
    }

    void FBinary(Format::FloatOperations op, Format::Width width, FReg d, FReg l, FReg r) override
    {
        cbc_code_emit_fbin(
            code,
            op == Cbc::Format::FloatOperations::FPOW
                ? CBC_FBIN_POW
                : static_cast<CbcFbinOp>(static_cast<Cbc::Format::FloatOperations::Value>(op)),
            static_cast<CbcWidth>(static_cast<Cbc::Format::Width::Value>(width)),
            d.Raw(),
            l.Raw(),
            r.Raw()
        );
    }

    void FUnary(Format::FloatOperations op, Format::Width width, FReg d, FReg s) override
    {
        cbc_code_emit_funary(
            code,
            op == Cbc::Format::FloatOperations::FNEG   ? CBC_FUNARY_NEG
            : op == Cbc::Format::FloatOperations::FABS ? CBC_FUNARY_ABS
                                                       : CBC_FUNARY_SQRT,
            static_cast<CbcWidth>(static_cast<Cbc::Format::Width::Value>(width)),
            d.Raw(),
            s.Raw()
        );
    }

    void Cast(Format::CastType::Pair cast, AnyReg to, AnyReg from) override
    {
        auto fromType = static_cast<CbcCastType>(cast.from);
        auto toType   = static_cast<CbcCastType>(cast.to);
        if (Cbc::Format::CastType::IsFloatingPoint(cast.to)) {
            if (Cbc::Format::CastType::IsFloatingPoint(cast.from)) {
                cbc_code_emit_cast_freg_freg(code, fromType, toType, to, from);
            } else {
                cbc_code_emit_cast_freg_ireg(code, fromType, toType, to, from);
            }
        } else if (Cbc::Format::CastType::IsFloatingPoint(cast.from)) {
            cbc_code_emit_cast_ireg_freg(code, fromType, toType, to, from);
        } else {
            cbc_code_emit_cast_ireg_ireg(code, fromType, toType, to, from);
        }
    }

    void CheckedCast(Format::CastType::Pair cast, AnyReg to, AnyReg from) override
    {
        auto fromType = static_cast<CbcCastType>(cast.from);
        auto toType   = static_cast<CbcCastType>(cast.to);
        if (Cbc::Format::CastType::IsFloatingPoint(cast.from)) {
            cbc_code_emit_checked_cast_ireg_freg(code, fromType, toType, to, from);
        } else {
            cbc_code_emit_checked_cast_ireg_ireg(code, fromType, toType, to, from);
        }
    }

    void MovBasePtr(IReg dst, bool local) override
    {
        if (local) {
            cbc_code_emit_mov_bp_local(code, dst.Raw());
        } else {
            cbc_code_emit_mov_bp(code, dst.Raw());
        }
    }

    void BFX(IReg dst, IReg src, Format::Width resW, Format::Width argW, bool sx, uint8_t offset, uint8_t size) override
    {
        cbc_code_emit_bfx(
            code,
            dst.Raw(),
            src.Raw(),
            importer.List(
                { cbc_make_int_immediate(importer.output, resW.NBits()),
                  cbc_make_int_immediate(importer.output, argW.NBits()),
                  cbc_make_int_immediate(importer.output, sx),
                  cbc_make_int_immediate(importer.output, offset),
                  cbc_make_int_immediate(importer.output, size) }
            )
        );
    }

    void PrepareRecord(uint16_t ts) override
    {
        cbc_code_emit_prepare_record(code, ts);
    }

    void NewArr(IReg dst, IReg len, uint32_t type) override
    {
        assert(dst == Cbc::IReg::IR1 && len == Cbc::IReg::IR2);
        cbc_code_emit_new_array(code, importer.Type(type));
    }

    void NewArrGeneric(IReg dst, IReg len, IReg ti) override
    {
        assert(dst == Cbc::IReg::IR1 && len == Cbc::IReg::IR2);
        cbc_code_emit_new_array_generic(code, ti.Raw());
    }

    void GcPoint() override
    {
        cbc_code_emit_gc_point(code);
    }

    void LoadTailParam(AnyReg dst, IReg tailReg, int64_t number, Format::LoadAccessKind ldk) override
    {
        if (ldk.IsFloat()) {
            cbc_code_emit_load_tail_param_freg(
                code,
                static_cast<CbcLoadAccessKind>(static_cast<Cbc::Format::LoadAccessKind::Value>(ldk)),
                dst,
                tailReg.Raw(),
                number
            );
        } else {
            cbc_code_emit_load_tail_param_ireg(
                code,
                static_cast<CbcLoadAccessKind>(static_cast<Cbc::Format::LoadAccessKind::Value>(ldk)),
                dst,
                tailReg.Raw(),
                number
            );
        }
    }

    void LoadRawMemory(AnyReg dst, IReg base, int64_t offset, Format::LoadAccessKind ldk) override
    {
        if (ldk.IsFloat()) {
            cbc_code_emit_load_raw_memory_freg(
                code,
                static_cast<CbcLoadAccessKind>(static_cast<Cbc::Format::LoadAccessKind::Value>(ldk)),
                dst,
                base.Raw(),
                offset
            );
        } else {
            cbc_code_emit_load_raw_memory_ireg(
                code,
                static_cast<CbcLoadAccessKind>(static_cast<Cbc::Format::LoadAccessKind::Value>(ldk)),
                dst,
                base.Raw(),
                offset
            );
        }
    }

    void StoreRawMemory(AnyReg src, IReg base, int64_t offset, Format::StoreAccessKind stk) override
    {
        if (stk.IsFloat()) {
            cbc_code_emit_store_raw_memory_freg(
                code,
                static_cast<CbcStoreAccessKind>(static_cast<Cbc::Format::StoreAccessKind::Value>(stk)),
                src,
                base.Raw(),
                offset
            );
        } else {
            cbc_code_emit_store_raw_memory_ireg(
                code,
                static_cast<CbcStoreAccessKind>(static_cast<Cbc::Format::StoreAccessKind::Value>(stk)),
                src,
                base.Raw(),
                offset
            );
        }
    }

    void TypeSize(IReg dst, IReg ti) override
    {
        cbc_code_emit_type_size(code, dst.Raw(), ti.Raw());
    }

    void TypeAlign(IReg dst, IReg ti) override
    {
        cbc_code_emit_type_align(code, dst.Raw(), ti.Raw());
    }

    void TypeSizeSig(IReg dst, uint32_t typeId) override
    {
        cbc_code_emit_type_size_sig(code, dst.Raw(), importer.Type(typeId));
    }

    void TypeAlignSig(IReg dst, uint32_t typeId) override
    {
        cbc_code_emit_type_align_sig(code, dst.Raw(), importer.Type(typeId));
    }

    void LoadStackRec(IReg r, uint16_t ts) override
    {
        cbc_code_emit_load_stack_rec(code, r.Raw(), ts);
    }

    void LoadStatic(AnyReg r, uint32_t field) override
    {
        if (FloatField(field)) {
            cbc_code_emit_ld_static_freg(code, r, importer.FieldRef(field));
        } else {
            cbc_code_emit_ld_static_ireg(code, r, importer.FieldRef(field));
        }
    }

    void StoreStatic(AnyReg r, uint32_t field) override
    {
        if (FloatField(field)) {
            cbc_code_emit_st_static_freg(code, r, importer.FieldRef(field));
        } else {
            cbc_code_emit_st_static_ireg(code, r, importer.FieldRef(field));
        }
    }

    void LoadField(IReg rb, AnyReg rs, uint32_t field) override
    {
        if (FloatField(field)) {
            cbc_code_emit_ld_freg(code, rs, rb.Raw(), importer.FieldRef(field));
        } else {
            cbc_code_emit_ld_ireg(code, rs, rb.Raw(), importer.FieldRef(field));
        }
    }

    void StoreField(IReg rb, AnyReg rd, uint32_t field) override
    {
        if (FloatField(field)) {
            cbc_code_emit_st_freg(code, rd, rb.Raw(), importer.FieldRef(field));
        } else {
            cbc_code_emit_st_ireg(code, rd, rb.Raw(), importer.FieldRef(field));
        }
    }

    void AssignGeneric(IReg dst, IReg src, IReg ti) override
    {
        cbc_code_emit_assign_generic(code, dst.Raw(), src.Raw(), ti.Raw());
    }

    void InstanceOfGeneric(IReg dst, IReg obj, IReg ti) override
    {
        cbc_code_emit_instance_of_generic(code, dst.Raw(), obj.Raw(), ti.Raw());
    }

    void LoadTypeInfoGeneric(IReg dst, uint32_t typeId) override
    {
        cbc_code_emit_load_type_info_generic(code, dst.Raw(), importer.Type(typeId));
    }

    void LoadTypeInfoSig(IReg dst, uint32_t type) override
    {
        cbc_code_emit_load_type_info_sig(code, dst.Raw(), importer.Type(type));
    }

    void NewObj(IReg dst, uint32_t type) override
    {
        assert(dst == Cbc::IReg::IR1);
        cbc_code_emit_new_obj(code, importer.Type(type));
    }

    void CallDirect(uint32_t method, Utils::Span<const Location> args) override
    {
        cbc_code_emit_call_direct(code, importer.MethodRef(method, 0), Arguments(args));
    }

    void CallVirtual(uint32_t method, Utils::Span<const Location> args) override
    {
        cbc_code_emit_call_virt(code, importer.MethodRef(method, 1), Arguments(args));
    }

    void CallInterf(uint32_t method, Utils::Span<const Location> args) override
    {
        cbc_code_emit_call_interf(code, importer.MethodRef(method, 2), Arguments(args));
    }

    void CallInterfGeneric(uint16_t argNum, uint32_t method, Utils::Span<const Location> args) override
    {
        cbc_code_emit_call_interf_generic(code, importer.MethodRef(method, 2), Arguments(args));
    }

    void Spawn(IReg closure, uint32_t type) override
    {
        cbc_code_emit_spawn(code, closure.Raw(), importer.Type(type));
    }

    void SpawnFuture(IReg future, uint32_t type) override
    {
        cbc_code_emit_spawn_future(code, future.Raw(), importer.Type(type));
    }

    void CallClosure(uint32_t type, bool generic, Utils::Span<const Location> args) override
    {
        if (generic) {
            cbc_code_emit_call_closure_generic(code, importer.Type(type), Arguments(args));
        } else {
            cbc_code_emit_call_closure(code, importer.Type(type), Arguments(args));
        }
    }

    void NewClosure(IReg dst, uint32_t type) override
    {
        cbc_code_emit_new_closure(code, dst.Raw(), importer.Type(type));
    }

    void NewClosureGeneric(IReg ti, uint32_t typeId) override
    {
        cbc_code_emit_new_closure_generic(code, ti.Raw(), importer.Type(typeId));
    }

    void NewObjGeneric(IReg ti, uint32_t typeId) override
    {
        cbc_code_emit_new_obj_generic(code, ti.Raw(), importer.Type(typeId));
    }

    void Scc(Format::Width width, Format::CC cc, IReg d, AnyReg l, AnyReg r) override
    {
        if (cc.IsFloatingPoint()) {
            if (width == Cbc::Format::Width::W16) {
                cbc_code_emit_scc16(code, Condition(cc), d.Raw(), l, r);
            } else if (width == Cbc::Format::Width::W32) {
                cbc_code_emit_scc32_freg(code, Condition(cc), d.Raw(), l, r);
            } else {
                cbc_code_emit_scc64_freg(code, Condition(cc), d.Raw(), l, r);
            }
        } else if (width == Cbc::Format::Width::W32) {
            cbc_code_emit_scc32_ireg(code, Condition(cc), d.Raw(), l, r);
        } else {
            cbc_code_emit_scc64_ireg(code, Condition(cc), d.Raw(), l, r);
        }
    }

    void SccImm(Format::Width width, Format::CC cc, IReg d, IReg l, uint64_t imm) override
    {
        if (width == Cbc::Format::Width::W32) {
            cbc_code_emit_scc32i(code, Condition(cc), d.Raw(), l.Raw(), imm);
        } else {
            cbc_code_emit_scc64i(code, Condition(cc), d.Raw(), l.Raw(), imm);
        }
    }

    void Ret(Format::Width width, IReg src) override
    {
        cbc_code_emit_return_ireg(
            code, width == Cbc::Format::Width::W32 ? CBC_RETURN_RET32 : CBC_RETURN_RET64, src.Raw()
        );
    }

    void FRet(Format::Width width, FReg src) override
    {
        cbc_code_emit_return_freg(
            code,
            width == Cbc::Format::Width::W16   ? CBC_RETURN_FRET16
            : width == Cbc::Format::Width::W32 ? CBC_RETURN_FRET32
                                               : CBC_RETURN_FRET64,
            src.Raw()
        );
    }

    void RetRef(IReg src) override
    {
        cbc_code_emit_return_ireg(code, CBC_RETURN_RET_REF, src.Raw());
    }

    void DivCheck(IReg reg) override
    {
        cbc_code_emit_divisor_check(code, reg.Raw());
    }

    void NullCheck(IReg reg) override
    {
        cbc_code_emit_null_check(code, reg.Raw());
    }

    void Catch(IReg reg) override
    {
        cbc_code_emit_catch(code, reg.Raw());
    }

    void Throw(IReg reg) override
    {
        cbc_code_emit_throw(code, reg.Raw());
    }

    void InstanceOf(IReg dst, IReg obj, uint32_t type) override
    {
        cbc_code_emit_instance_of(code, dst.Raw(), obj.Raw(), importer.Type(type));
    }

    void LoadTypeInfoObj(IReg dst, IReg obj) override
    {
        cbc_code_emit_load_type_info_obj(code, dst.Raw(), obj.Raw());
    }

    void InitObj(uint16_t ts) override
    {
    }

    void InitString(uint16_t ts, uint32_t offset) override
    {
        auto value = importer.Text(Image::Identifier(Image::Offset<Image::String>(offset), importer.image.Id()));
        cbc_code_emit_init_string(code, ts, cbc_make_string_literal(importer.output, value));
    }

    void ArrayLength(IReg dst, IReg arr) override
    {
        cbc_code_emit_array_length(code, dst.Raw(), arr.Raw());
    }

    void ArrayIndexCheck(IReg length, IReg index) override
    {
        cbc_code_emit_array_index_check(code, length.Raw(), index.Raw());
    }

    void LoadUntyped(AnyReg dst, Format::LoadAccessKind ldk, uint16_t us) override
    {
        if (ldk.IsFloat()) {
            cbc_code_emit_load_untyped_freg(
                code, static_cast<CbcLoadAccessKind>(static_cast<Cbc::Format::LoadAccessKind::Value>(ldk)), dst, us
            );
        } else {
            cbc_code_emit_load_untyped_ireg(
                code, static_cast<CbcLoadAccessKind>(static_cast<Cbc::Format::LoadAccessKind::Value>(ldk)), dst, us
            );
        }
    }

    void StoreUntyped(AnyReg src, Format::StoreAccessKind stk, uint16_t us) override
    {
        if (stk.IsFloat()) {
            cbc_code_emit_store_untyped_freg(
                code, static_cast<CbcStoreAccessKind>(static_cast<Cbc::Format::StoreAccessKind::Value>(stk)), src, us
            );
        } else {
            cbc_code_emit_store_untyped_ireg(
                code, static_cast<CbcStoreAccessKind>(static_cast<Cbc::Format::StoreAccessKind::Value>(stk)), src, us
            );
        }
    }

    void StoreUntypedImm(uint64_t imm, uint16_t us) override
    {
        cbc_code_emit_store_untyped_imm(code, imm, us);
    }

    void LoadTyped(AnyReg dst, uint16_t ts, uint16_t field) override
    {
        if (FloatField(field)) {
            cbc_code_emit_ld_typed_freg(code, dst, ts, importer.FieldRef(field));
        } else {
            cbc_code_emit_ld_typed_ireg(code, dst, ts, importer.FieldRef(field));
        }
    }

    void StoreTyped(AnyReg src, uint16_t ts, uint16_t field) override
    {
        if (FloatField(field)) {
            cbc_code_emit_st_typed_freg(code, src, ts, importer.FieldRef(field));
        } else {
            cbc_code_emit_st_typed_ireg(code, src, ts, importer.FieldRef(field));
        }
    }

    void StoreTypedImm(uint64_t imm, uint16_t ts, uint16_t field) override
    {
    }

    void LoadArray(AnyReg dst, Format::LoadAccessKind ldk, IReg arr, IReg idx) override
    {
        if (ldk.IsFloat()) {
            cbc_code_emit_load_array_freg(
                code,
                static_cast<CbcLoadAccessKind>(static_cast<Cbc::Format::LoadAccessKind::Value>(ldk)),
                dst,
                arr.Raw(),
                idx.Raw()
            );
        } else {
            cbc_code_emit_load_array_ireg(
                code,
                static_cast<CbcLoadAccessKind>(static_cast<Cbc::Format::LoadAccessKind::Value>(ldk)),
                dst,
                arr.Raw(),
                idx.Raw()
            );
        }
    }

    void StoreArray(AnyReg src, Format::StoreAccessKind stk, IReg arr, IReg idx) override
    {
        if (stk.IsFloat()) {
            cbc_code_emit_store_array_freg(
                code,
                static_cast<CbcStoreAccessKind>(static_cast<Cbc::Format::StoreAccessKind::Value>(stk)),
                src,
                arr.Raw(),
                idx.Raw()
            );
        } else {
            cbc_code_emit_store_array_ireg(
                code,
                static_cast<CbcStoreAccessKind>(static_cast<Cbc::Format::StoreAccessKind::Value>(stk)),
                src,
                arr.Raw(),
                idx.Raw()
            );
        }
    }

    void TypeArg(IReg ti, int idx, IReg dst) override
    {
        cbc_code_emit_type_arg(code, ti.Raw(), idx, dst.Raw());
    }

    void Box(AnyReg src, IReg dst, uint32_t type) override
    {
        auto reference = importer.Reference(type);
        auto signature = importer.Type(type);
        if (Importer::IsFloat(reference)) {
            cbc_code_emit_box_freg(code, src, dst.Raw(), signature);
        } else if (Importer::IsRecord(reference)) {
            cbc_code_emit_box_rec(code, src, dst.Raw(), signature);
        } else {
            cbc_code_emit_box_ireg(code, src, dst.Raw(), signature);
        }
    }

    void BoxGeneric(IReg src, IReg dst, IReg ti) override
    {
        cbc_code_emit_box_generic(code, src.Raw(), dst.Raw(), ti.Raw());
    }

    void BoxT(uint16_t srcTs, IReg dst) override
    {
        cbc_code_emit_box_typed(code, srcTs, dst.Raw());
    }

    void BoxTGeneric(uint16_t srcTs, IReg dst, IReg ti) override
    {
        cbc_code_emit_box_typed_generic(code, srcTs, dst.Raw(), ti.Raw());
    }

    void Unbox(AnyReg dst, IReg src, uint32_t type) override
    {
        auto reference = importer.Reference(type);
        auto signature = importer.Type(type);
        if (Importer::IsFloat(reference)) {
            cbc_code_emit_unbox_freg(code, dst, src.Raw(), signature);
        } else if (Importer::IsRecord(reference)) {
            cbc_code_emit_unbox_rec(code, dst, src.Raw(), signature);
        } else {
            cbc_code_emit_unbox_ireg(code, dst, src.Raw(), signature);
        }
    }

    void UnboxT(uint16_t dstTs, IReg src) override
    {
        cbc_code_emit_unbox_typed(code, dstTs, src.Raw());
    }

    void Offset(IReg dst, IReg ti, uint32_t field, bool accumulate) override
    {
        if (accumulate) {
            cbc_code_emit_add_offset(code, dst.Raw(), importer.FieldRef(field), ti.Raw());
        } else {
            cbc_code_emit_offset(code, dst.Raw(), importer.FieldRef(field), ti.Raw());
        }
    }

    void TagGeneric(IReg dst, IReg src, IReg tiReg, uint32_t typeId) override
    {
        cbc_code_emit_tag_generic(code, dst.Raw(), src.Raw(), tiReg.Raw(), importer.Type(typeId));
    }

    void PayloadGeneric(
        IReg dst, IReg src, IReg underlyingTypeInfo, IReg optionTypeInfo, uint32_t optionTypeInfoId
    ) override
    {
        cbc_code_emit_payload_generic(
            code,
            dst.Raw(),
            src.Raw(),
            importer.List(
                { cbc_make_ireg(importer.output, underlyingTypeInfo.Raw()),
                  cbc_make_ireg(importer.output, optionTypeInfo.Raw()) }
            ),
            importer.Type(optionTypeInfoId)
        );
    }

    void NewNoneGeneric(IReg dst, IReg underlyingTypeInfo, IReg optionTypeInfo, uint32_t optionTypeInfoId) override
    {
        cbc_code_emit_new_none_generic(
            code, dst.Raw(), underlyingTypeInfo.Raw(), optionTypeInfo.Raw(), importer.Type(optionTypeInfoId)
        );
    }

    void NewSomeGeneric(
        IReg dst, IReg src, IReg underlyingTypeInfo, IReg optionTypeInfo, uint32_t optionTypeInfoId
    ) override
    {
        cbc_code_emit_new_some_generic(
            code,
            dst.Raw(),
            src.Raw(),
            importer.List(
                { cbc_make_ireg(importer.output, underlyingTypeInfo.Raw()),
                  cbc_make_ireg(importer.output, optionTypeInfo.Raw()) }
            ),
            importer.Type(optionTypeInfoId)
        );
    }

    void AtomicLoad(IReg dst, IReg obj, uint32_t fieldId) override
    {
        cbc_code_emit_atomic_load(code, dst.Raw(), obj.Raw(), importer.FieldRef(fieldId));
    }

    void AtomicStore(IReg src, IReg obj, uint32_t fieldId) override
    {
        cbc_code_emit_atomic_store(code, src.Raw(), obj.Raw(), importer.FieldRef(fieldId));
    }

    void CAS(IReg dst, IReg obj, IReg expected, IReg newVal, uint32_t fieldId) override
    {
        cbc_code_emit_cas(
            code,
            dst.Raw(),
            importer.List(
                { cbc_make_ireg(importer.output, obj.Raw()),
                  cbc_make_field_operand(importer.output, importer.FieldRef(fieldId)) }
            ),
            expected.Raw(),
            newVal.Raw()
        );
    }

    void AtomicSwap(IReg dst, IReg obj, IReg src, uint32_t fieldId) override
    {
        cbc_code_emit_atomic_swap(code, dst.Raw(), obj.Raw(), src.Raw(), importer.FieldRef(fieldId));
    }

    void AtomicFetchAdd(IReg dst, IReg obj, IReg src, uint32_t fieldId) override
    {
        cbc_code_emit_atomic_fetch_add(code, dst.Raw(), obj.Raw(), src.Raw(), importer.FieldRef(fieldId));
    }

    void AtomicFetchSub(IReg dst, IReg obj, IReg src, uint32_t fieldId) override
    {
        cbc_code_emit_atomic_fetch_sub(code, dst.Raw(), obj.Raw(), src.Raw(), importer.FieldRef(fieldId));
    }

    void AtomicFetchAnd(IReg dst, IReg obj, IReg src, uint32_t fieldId) override
    {
        cbc_code_emit_atomic_fetch_and(code, dst.Raw(), obj.Raw(), src.Raw(), importer.FieldRef(fieldId));
    }

    void AtomicFetchOr(IReg dst, IReg obj, IReg src, uint32_t fieldId) override
    {
        cbc_code_emit_atomic_fetch_or(code, dst.Raw(), obj.Raw(), src.Raw(), importer.FieldRef(fieldId));
    }

    void AtomicFetchXor(IReg dst, IReg obj, IReg src, uint32_t fieldId) override
    {
        cbc_code_emit_atomic_fetch_xor(code, dst.Raw(), obj.Raw(), src.Raw(), importer.FieldRef(fieldId));
    }

    void Ld(AnyReg dst, IReg base, uint32_t field) override
    {
        if (FloatField(field)) {
            cbc_code_emit_ld_freg(code, dst, base.Raw(), importer.FieldRef(field));
        } else {
            cbc_code_emit_ld_ireg(code, dst, base.Raw(), importer.FieldRef(field));
        }
    }

    void LdStatic(AnyReg dst, uint32_t field) override
    {
        if (FloatField(field)) {
            cbc_code_emit_ld_static_freg(code, dst, importer.FieldRef(field));
        } else {
            cbc_code_emit_ld_static_ireg(code, dst, importer.FieldRef(field));
        }
    }

    void LdTyped(AnyReg dst, uint16_t slot, uint32_t field) override
    {
        if (FloatField(field)) {
            cbc_code_emit_ld_typed_freg(code, dst, slot, importer.FieldRef(field));
        } else {
            cbc_code_emit_ld_typed_ireg(code, dst, slot, importer.FieldRef(field));
        }
    }

    void LdDerived(AnyReg dst, IReg baseRef, IReg derived, uint32_t field) override
    {
        if (FloatField(field)) {
            cbc_code_emit_ld_derived_freg(code, dst, baseRef.Raw(), derived.Raw(), importer.FieldRef(field));
        } else {
            cbc_code_emit_ld_derived_ireg(code, dst, baseRef.Raw(), derived.Raw(), importer.FieldRef(field));
        }
    }

    void LdGeneric(IReg dst, IReg baseRef, IReg derived, IReg ti, uint32_t field) override
    {
        cbc_code_emit_ld_generic_ireg(
            code, dst.Raw(), LocationValue(baseRef, derived), ti.Raw(), importer.FieldRef(field)
        );
    }

    void Lea(IReg dst, IReg base, uint32_t field) override
    {
        cbc_code_emit_lea(code, dst.Raw(), base.Raw(), importer.FieldRef(field));
    }

    void LeaStatic(IReg dst, IReg dstBaseRef, uint32_t field) override
    {
        cbc_code_emit_lea_static(code, dst.Raw(), dstBaseRef.Raw(), importer.FieldRef(field));
    }

    void LeaGeneric(IReg dst, IReg base, IReg ti, uint32_t field) override
    {
        cbc_code_emit_lea_generic(code, dst.Raw(), base.Raw(), ti.Raw(), importer.FieldRef(field));
    }

    void LeaBox(IReg dst, IReg base) override
    {
        cbc_code_emit_lea_box(code, dst.Raw(), base.Raw());
    }

    void LeaCForeign(IReg dst, uint32_t methodId) override
    {
        cbc_code_emit_lea_cforeign(code, dst.Raw(), importer.MethodRef(methodId));
    }

    void CallCFunc(IReg target, uint32_t methodId, Utils::Span<const Location> args) override
    {
        cbc_code_emit_call_indirect(code, target.Raw(), importer.MethodRef(methodId), Arguments(args));
    }

    void St(AnyReg src, IReg base, uint32_t field) override
    {
        if (FloatField(field)) {
            cbc_code_emit_st_freg(code, src, base.Raw(), importer.FieldRef(field));
        } else {
            cbc_code_emit_st_ireg(code, src, base.Raw(), importer.FieldRef(field));
        }
    }

    void StStatic(AnyReg src, uint32_t field) override
    {
        if (FloatField(field)) {
            cbc_code_emit_st_static_freg(code, src, importer.FieldRef(field));
        } else {
            cbc_code_emit_st_static_ireg(code, src, importer.FieldRef(field));
        }
    }

    void StTyped(AnyReg src, uint16_t slot, uint32_t field) override
    {
        if (FloatField(field)) {
            cbc_code_emit_st_typed_freg(code, src, slot, importer.FieldRef(field));
        } else {
            cbc_code_emit_st_typed_ireg(code, src, slot, importer.FieldRef(field));
        }
    }

    void StDerived(AnyReg src, IReg baseRef, IReg derived, uint32_t field) override
    {
        if (FloatField(field)) {
            cbc_code_emit_st_derived_freg(code, src, baseRef.Raw(), derived.Raw(), importer.FieldRef(field));
        } else {
            cbc_code_emit_st_derived_ireg(code, src, baseRef.Raw(), derived.Raw(), importer.FieldRef(field));
        }
    }

    void StGeneric(IReg src, IReg baseRef, IReg derived, IReg ti, uint32_t field) override
    {
        cbc_code_emit_st_generic_ireg(
            code, src.Raw(), LocationValue(baseRef, derived), ti.Raw(), importer.FieldRef(field)
        );
    }

    void Copy(IReg dstBase, IReg dst, IReg dstSrc, IReg src, uint32_t typeId) override
    {
        cbc_code_emit_copy(code, LocationValue(dstBase, dst), LocationValue(dstSrc, src), importer.Type(typeId));
    }

    void CopyGeneric(IReg dstBase, IReg dst, IReg dstSrc, IReg src, IReg ti) override
    {
        cbc_code_emit_copy_generic(code, LocationValue(dstBase, dst), LocationValue(dstSrc, src), ti.Raw());
    }

    void CopyLocal(IReg dst, IReg src, uint32_t typeId) override
    {
        cbc_code_emit_copy_local(code, dst.Raw(), src.Raw(), importer.Type(typeId));
    }

    void CopyToLocal(IReg dst, IReg srcBase, IReg src, uint32_t typeId) override
    {
        cbc_code_emit_copy_to_local(code, dst.Raw(), LocationValue(srcBase, src), importer.Type(typeId));
    }

    void CopyFromLocal(IReg dstBase, IReg dst, IReg src, uint32_t typeId) override
    {
        cbc_code_emit_copy_from_local(code, LocationValue(dstBase, dst), src.Raw(), importer.Type(typeId));
    }

    void CopyLocalGeneric(IReg dst, IReg src, IReg ti) override
    {
        cbc_code_emit_copy_local_generic(code, dst.Raw(), src.Raw(), ti.Raw());
    }

    void CopyToLocalGeneric(IReg dst, IReg srcBase, IReg src, IReg ti) override
    {
        cbc_code_emit_copy_to_local_generic(code, dst.Raw(), LocationValue(srcBase, src), ti.Raw());
    }

    void CopyFromLocalGeneric(IReg dstBase, IReg dst, IReg src, IReg ti) override
    {
        cbc_code_emit_copy_from_local_generic(code, LocationValue(dstBase, dst), src.Raw(), ti.Raw());
    }

    void CopyTypeSlot(uint16_t dst, uint16_t src) override
    {
        cbc_code_emit_copy_type_slot(code, dst, src);
    }

    void CopyToTypeSlot(uint16_t dst, IReg srcBase, IReg src) override
    {
        cbc_code_emit_copy_to_type_slot(code, dst, LocationValue(srcBase, src));
    }

    void CopyFromTypeSlot(IReg dstBase, IReg dst, uint16_t src) override
    {
        cbc_code_emit_copy_from_type_slot(code, LocationValue(dstBase, dst), src);
    }

    void CopyTypeSlotGeneric(uint16_t dst, uint16_t src, IReg ti) override
    {
        cbc_code_emit_copy_type_slot_generic(code, dst, src, ti.Raw());
    }

    void CopyToTypeSlotGeneric(uint16_t dst, IReg srcBase, IReg src, IReg ti) override
    {
        cbc_code_emit_copy_to_type_slot_generic(code, dst, LocationValue(srcBase, src), ti.Raw());
    }

    void CopyFromTypeSlotGeneric(IReg dstBase, IReg dst, uint16_t src, IReg ti) override
    {
        cbc_code_emit_copy_from_type_slot_generic(code, LocationValue(dstBase, dst), src, ti.Raw());
    }

    void LeaIndex(IReg dst, IReg src, IReg idx, uint32_t typeId) override
    {
        cbc_code_emit_index(code, dst.Raw(), src.Raw(), idx.Raw(), importer.Type(typeId));
    }

    void LeaIndexGeneric(IReg dst, IReg src, IReg idx, IReg ti) override
    {
        cbc_code_emit_index_generic(code, dst.Raw(), src.Raw(), idx.Raw(), ti.Raw());
    }

    void LeaConstIndexGeneric(IReg dst, IReg src, int64_t idx, IReg ti) override
    {
        cbc_code_emit_const_index_generic(code, dst.Raw(), src.Raw(), idx, ti.Raw());
    }

    void ZeroVal(AnyReg dst, IReg ti) override
    {
        cbc_code_emit_zero_value_ireg(code, dst, ti.Raw());
    }

    void FMathUnary16(Format::FloatMathOp op, FReg dst, FReg src) override
    {
        cbc_code_emit_funary(
            code,
            static_cast<CbcFunaryOp>(3 + static_cast<Cbc::Format::FloatMathOp::Value>(op)),
            CBC_WIDTH_16,
            dst.Raw(),
            src.Raw()
        );
    }

    void FMathUnary32(Format::FloatMathOp op, FReg dst, FReg src) override
    {
        cbc_code_emit_funary(
            code,
            static_cast<CbcFunaryOp>(3 + static_cast<Cbc::Format::FloatMathOp::Value>(op)),
            CBC_WIDTH_32,
            dst.Raw(),
            src.Raw()
        );
    }

    void FMathUnary64(Format::FloatMathOp op, FReg dst, FReg src) override
    {
        cbc_code_emit_funary(
            code,
            static_cast<CbcFunaryOp>(3 + static_cast<Cbc::Format::FloatMathOp::Value>(op)),
            CBC_WIDTH_64,
            dst.Raw(),
            src.Raw()
        );
    }

    void FPowi32(FReg dst, FReg base, IReg exp) override
    {
        cbc_code_emit_fpowi(code, CBC_WIDTH_32, dst.Raw(), base.Raw(), exp.Raw());
    }

    void FPowi64(FReg dst, FReg base, IReg exp) override
    {
        cbc_code_emit_fpowi(code, CBC_WIDTH_64, dst.Raw(), base.Raw(), exp.Raw());
    }
};

CbcValue Importer::Code(Image::Code& source)
{
    InstructionState instructions(*this);
    InstructionCollector(instructions, source).ParseAll();
    std::vector<CbcValue> exceptions, metadata, allocated;

    struct PositionMetadata {
        CbcValue refsMask   = CBC_INVALID_VALUE_HANDLE;
        CbcValue refsSlots  = CBC_INVALID_VALUE_HANDLE;
        CbcValue stackMask  = CBC_INVALID_VALUE_HANDLE;
        CbcValue stackSlots = CBC_INVALID_VALUE_HANDLE;
        CbcValue derived    = CBC_INVALID_VALUE_HANDLE;
        CbcValue line       = CBC_INVALID_VALUE_HANDLE;
    };

    std::map<uint32_t, PositionMetadata> positions;
    for (auto const& region : Decode::GetExceptionRegions(session, source)) {
        exceptions.push_back(cbc_code_exception_region(
            instructions.code,
            instructions.Label(region.start),
            instructions.Label(region.end),
            instructions.Label(region.target)
        ));
    }
    for (auto const& map : Decode::GetLivenessInfo(session, source)) {
        std::vector<CbcValue> slots, derived;
        for (auto slot : map.refSlotNums) {
            slots.push_back(Number(slot));
        }
        for (auto pair : map.mutPairs) {
            derived.push_back(cbc_make_derived_pointer(output, pair.first, pair.second));
        }
        auto& entry     = positions[map.cbcPos];
        entry.refsMask  = Number(map.regMask);
        entry.refsSlots = List(slots);
        entry.derived   = List(derived);
    }
    for (auto const& map : Decode::GetStackPtrsInfo(session, source)) {
        std::vector<CbcValue> slots;
        uint16_t mask = 0;
        for (auto resource : map.resources) {
            if (resource > 0 && resource < 14) {
                mask |= uint16_t(1u << resource);
            } else if (resource >= 14) {
                slots.push_back(Number(resource - 14));
            } else {
                Fail("invalid stack pointer resource");
            }
        }
        auto& entry      = positions[map.cbcPos];
        entry.stackMask  = Number(mask);
        entry.stackSlots = List(slots);
    }
    auto lines = Decode::GetSourceCodeInfo(session, source);
    for (size_t index = 0; index < lines.cbcBcPositions.Size(); ++index) {
        positions[lines.cbcBcPositions[index]].line = Number(lines.sourceLineNumbers[index]);
    }
    for (auto const& position : positions) {
        auto const& entry = position.second;
        metadata.push_back(cbc_code_metadata(
            instructions.code,
            instructions.Label(position.first),
            entry.refsMask,
            entry.refsSlots,
            entry.stackMask,
            entry.stackSlots,
            entry.derived,
            entry.line
        ));
    }
    for (auto const& label : instructions.labels) {
        if (!instructions.boundaries.count(label.first)) {
            Fail("metadata or branch target is not an instruction boundary");
        }
    }
    for (uint32_t index = 0; index < source.stackAllocSigsCount; ++index) {
        allocated.push_back(Type(source.stackAllocSigs[index]));
    }
    if (error) {
        return None();
    }
    InstructionEmitter(instructions, source).ParseAll();
    return cbc_make_method_code_with_metadata(
        output,
        cbc_code_finish(instructions.code),
        Number(source.untypedSlotCount),
        Number(source.usedNonVolIRegMask),
        Number(source.usedNonVolFRegMask),
        Number(source.maxCalleeStackArgsCount),
        Number(source.mayHaveNativeCalls),
        List(allocated),
        Empty(),
        List(exceptions),
        List(metadata)
    );
}

} // namespace

DecodeResult DecodeFile(CbcFile* destination, Engine::Session& session, Image::FileId fileId)
{
    auto const& image = session.CbcFileOf(fileId);
    Importer importer { destination, session, image, nullptr, {} };
    auto setText = [&](auto identifier, auto setter) {
        if (!identifier) {
            return;
        }
        std::string_view view = Decode::Read(session, *identifier);
        if (view.find('\0') != std::string_view::npos) {
            importer.Fail("embedded NUL in file metadata");
            return;
        }
        std::string text(view);
        setter(destination, text.c_str());
    };
    cbc_file_set_file_version(destination, 1);
    setText(image.GetMainTypeName(), cbc_file_set_main_type_name);
    auto copyDependency = [&](auto offset, auto setter) {
        std::optional<Image::Identifier<Image::String>> identifier;
        if (offset) {
            identifier = Image::Identifier(*offset, fileId);
        }
        setText(identifier, setter);
    };
    copyDependency(image.CbcDependencies(), cbc_file_set_deps);
    copyDependency(image.AotDependencies(), cbc_file_set_aot_deps);
    copyDependency(image.ForeignLibs(), cbc_file_set_foreign_libs);
    for (auto identifier : Decode::AllEntries(session, image.GetTypeIndex())) {
        importer.Definition(identifier);
    }
    for (auto identifier : Decode::Resolve(session, image.extensions)) {
        auto extension = Decode::Read(session, identifier);
        std::vector<CbcValue> methods;
        for (auto method : Decode::Resolve(session, extension.GetVirtualMethods())) {
            methods.push_back(importer.Method(method));
        }
        std::vector<CbcValue> constraints;
        for (auto constraint : Decode::Resolve(session, extension.GetGenericConstraints())) {
            constraints.push_back(importer.Type(constraint));
        }
        if (constraints.empty()) {
            constraints.resize(extension->arity, cbc_make_typesig(destination, CBC_SYMBOL_TYPE_NIL, importer.Empty()));
        }
        cbc_file_add_extension(
            destination,
            importer.Type(extension.GetExtendedType()),
            importer.List(methods),
            importer.Types(extension.GetInterfaces()),
            importer.Number(extension->arity),
            importer.List(constraints)
        );
    }
    return { importer.error ? CBC_INVALID_VALUE_HANDLE : cbc_file_root(destination), importer.error };
}

} // namespace CbcEncoding
