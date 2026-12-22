#include "cbc.h"
#include <cstring>
#include <gtest/gtest.h>
#include <initializer_list>
#include <vector>

extern "C" int cbc_public_c_smoke(void);

class PublicCbcTest : public testing::Test {
protected:
    CbcFile* file = nullptr;

    void SetUp() override
    {
        file = cbc_file_create();
    }

    void TearDown() override
    {
        cbc_file_destroy(file);
    }

    CbcValue List(std::initializer_list<CbcValue> values)
    {
        return cbc_value_list(file, values.begin(), values.size());
    }

    CbcValue Text(char const* text)
    {
        return cbc_value_string(file, text, std::strlen(text));
    }

    CbcValue CompleteFile(bool maps)
    {
        CbcValue empty     = List({});
        CbcValue none      = cbc_value_none(file);
        CbcValue zero      = cbc_value_integer(file, 0);
        CbcValue integer   = cbc_make_typesig(file, CBC_SYMBOL_TYPE_I32, empty);
        CbcValue signature = cbc_make_functional_typesig(file, empty, integer);
        CbcCode* code      = cbc_code_create(file);
        auto start         = cbc_code_new_label(code);
        auto state         = cbc_code_new_label(code);
        auto end           = cbc_code_new_label(code);
        auto handler       = cbc_code_new_label(code);
        cbc_code_bind_label(code, start);
        cbc_code_emit_movi(code, CBC_WIDTH_32, 1, 42);
        cbc_code_emit_gc_point(code);
        cbc_code_bind_label(code, state);
        cbc_code_emit_jump(code, end);
        cbc_code_bind_label(code, handler);
        cbc_code_emit_catch(code, 2);
        cbc_code_bind_label(code, end);
        cbc_code_emit_return_ireg(code, CBC_RETURN_RET32, 1);
        CbcValue exceptions = maps ? List({ cbc_code_exception_region(code, start, state, handler) }) : empty;
        CbcValue metadata   = maps ? List(
                                       { cbc_code_metadata(
                                           code,
                                           state,
                                           cbc_value_integer(file, 2),
                                           empty,
                                           cbc_value_integer(file, 2),
                                           empty,
                                           empty,
                                           cbc_value_integer(file, 42)
                                       ) }
                                   )
                                   : empty;
        CbcValue body       = cbc_make_method_code_with_metadata(
            file, cbc_code_finish(code), zero, zero, zero, zero, zero, empty, empty, exceptions, metadata
        );
        CbcValue method =
            cbc_make_method_def(file, Text("main"), Text("Demo"), signature, body, empty, none, none, none, zero);
        CbcValue field = cbc_make_field_def(
            file, Text("answer"), integer, empty, cbc_make_constant(file, CBC_SYMBOL_CONST_SIGNED, 42)
        );
        cbc_file_add_type_def(
            file,
            Text("Demo"),
            none,
            List({ method }),
            List({ field }),
            empty,
            zero,
            cbc_value_symbol(file, CBC_SYMBOL_ENUM_NOT_ENUM),
            empty,
            empty
        );
        cbc_file_add_extension(file, integer, empty, empty, zero, empty);
        cbc_file_set_file_version(file, 1);
        cbc_file_set_main_type_name(file, "Demo");
        return cbc_file_root(file);
    }
};

TEST_F(PublicCbcTest, BuildsValidatesAndGeneratesCompleteFile)
{
    CbcValue root = CompleteFile(true);
    EXPECT_EQ(CBC_SUCCESS, cbc_file_validate(file, root, nullptr, nullptr));
    CbcBuffer first {};
    CbcBuffer second {};
    ASSERT_EQ(CBC_SUCCESS, cbc_generate(file, root, &first, nullptr, nullptr));
    ASSERT_GE(first.size, 16u);
    EXPECT_EQ(0, std::memcmp("EFMT:CBC", first.data, 8));
    ASSERT_EQ(CBC_SUCCESS, cbc_generate(file, root, &second, nullptr, nullptr));
    ASSERT_EQ(first.size, second.size);
    EXPECT_EQ(0, std::memcmp(first.data, second.data, first.size));
    cbc_file_destroy(file);
    file = nullptr;
    EXPECT_EQ(0, std::memcmp("EFMT:CBC", first.data, 8));
    cbc_buffer_release(&first);
    cbc_buffer_release(&second);
    EXPECT_EQ(nullptr, first.data);
    EXPECT_EQ(0u, first.size);
    cbc_buffer_release(&first);
}

TEST_F(PublicCbcTest, LabelsAreGeneratedPerSegmentAndSnapshotsSurviveClear)
{
    CbcCode* first  = cbc_code_create(file);
    CbcCode* second = cbc_code_create(file);
    auto label      = cbc_code_new_label(first);
    auto other      = cbc_code_new_label(second);
    EXPECT_NE(label, other);
    cbc_code_emit_jump(first, label);
    EXPECT_EQ(CBC_SEMANTIC_ERROR, cbc_value_validate(file, cbc_code_finish(first), nullptr, nullptr));
    cbc_code_bind_label(first, label);
    EXPECT_EQ(CBC_SUCCESS, cbc_value_validate(file, cbc_code_finish(first), nullptr, nullptr));
    CbcValue snapshot = cbc_code_finish(first);
    cbc_code_clear(first);
    EXPECT_EQ(0u, cbc_code_instruction_count(first));
    EXPECT_EQ(CBC_SUCCESS, cbc_value_validate(file, snapshot, nullptr, nullptr));
    auto replacement = cbc_code_new_label(first);
    cbc_code_bind_label(first, replacement);
    EXPECT_EQ(CBC_SUCCESS, cbc_value_validate(file, cbc_code_finish(first), nullptr, nullptr));
    cbc_code_bind_label(second, other);
    EXPECT_EQ(CBC_SUCCESS, cbc_value_validate(file, cbc_code_finish(second), nullptr, nullptr));
}

TEST_F(PublicCbcTest, FailedValidationReportsDiagnosticsAndClearsOutput)
{
    CbcCode* code = cbc_code_create(file);
    cbc_code_emit_jump(code, cbc_code_new_label(code));
    std::vector<CbcDiagnostic> diagnostics;
    auto report = [](void* context, CbcDiagnostic const* diagnostic) {
        static_cast<std::vector<CbcDiagnostic>*>(context)->push_back(*diagnostic);
    };
    EXPECT_EQ(CBC_SEMANTIC_ERROR, cbc_value_validate(file, cbc_code_finish(code), report, &diagnostics));
    ASSERT_FALSE(diagnostics.empty());
    EXPECT_EQ(CBC_SEMANTIC_ERROR, diagnostics[0].status);
    CbcBuffer output {};
    diagnostics.clear();
    EXPECT_EQ(CBC_SEMANTIC_ERROR, cbc_generate(file, cbc_code_finish(code), &output, report, &diagnostics));
    EXPECT_EQ(nullptr, output.data);
    EXPECT_EQ(0u, output.size);
    ASSERT_FALSE(diagnostics.empty());
    EXPECT_EQ(CBC_SEMANTIC_ERROR, diagnostics[0].status);
}

TEST_F(PublicCbcTest, TypeDefinitionsUseArityInsteadOfBounds)
{
    CbcValue empty = List({});
    CbcValue none  = cbc_value_none(file);
    CbcValue kind  = cbc_value_symbol(file, CBC_SYMBOL_ENUM_NOT_ENUM);
    CbcValue arity = cbc_value_integer(file, 2);
    CbcValue definition =
        cbc_make_type_def(file, Text("Generic"), none, empty, empty, empty, arity, kind, empty, empty);
    EXPECT_EQ(CBC_SUCCESS, cbc_value_validate(file, definition, nullptr, nullptr));
    cbc_file_add_type_def(file, Text("Generic"), none, empty, empty, empty, arity, kind, empty, empty);
    EXPECT_EQ(CBC_SUCCESS, cbc_file_validate(file, cbc_file_root(file), nullptr, nullptr));
    CbcValue invalid = cbc_make_type_def(file, Text("Invalid"), none, empty, empty, empty, empty, kind, empty, empty);
    EXPECT_EQ(CBC_SEMANTIC_ERROR, cbc_value_validate(file, invalid, nullptr, nullptr));
}

TEST_F(PublicCbcTest, ReferencesAndTypeVariantsUsePublicConstructors)
{
    CbcValue empty    = List({});
    CbcValue none     = cbc_value_none(file);
    CbcValue zero     = cbc_value_integer(file, 0);
    CbcValue integer  = cbc_make_typesig(file, CBC_SYMBOL_TYPE_I32, empty);
    CbcValue function = cbc_make_functional_typesig(file, List({ integer }), integer);
    CbcValue named    = cbc_make_named_typesig(file, CBC_SYMBOL_TYPE_NAMED, Text("Demo"), List({ integer }));
    CbcValue direct   = cbc_make_aot_direct_call(file, Text("target"));
    CbcValue field    = cbc_make_field_ref_single(file, named, Text("field"), integer, none);
    for (CbcValue value :
         { integer,
           function,
           named,
           direct,
           field,
           cbc_make_named_typesig(file, CBC_SYMBOL_TYPE_RECORD, Text("missing:Record"), List({ integer })),
           cbc_make_named_typesig(file, CBC_SYMBOL_TYPE_AOT_RECORD, Text("missing:AotRecord"), empty),
           cbc_make_unary_typesig(file, CBC_SYMBOL_TYPE_NULLABLE, named),
           cbc_make_unary_typesig(file, CBC_SYMBOL_TYPE_FST, named),
           cbc_make_unary_typesig(file, CBC_SYMBOL_TYPE_ARRAY, integer),
           cbc_make_varray_typesig(file, integer, cbc_value_integer(file, 3)),
           cbc_make_type_variable(file, CBC_SYMBOL_TYPE_FUNC_VARIABLE, zero),
           cbc_make_field_ref_const_index(file, named, zero, integer),
           cbc_make_field_ref_multi(file, List({ field })),
           cbc_make_field_ref_none(file, integer),
           cbc_make_method_ref(file, named, Text("method"), function,
                               List({ cbc_value_symbol(file, CBC_SYMBOL_FLAG_CJN_AOT) }), direct, empty),
           cbc_make_aot_virtual_call(file, zero, zero),
           cbc_make_aot_interface_call(file, zero),
           cbc_make_aot_static_field(file, Text("field")),
           cbc_make_aot_instance_field_aot(file, zero),
           cbc_make_indexed_aot_data(file, zero, direct),
           cbc_make_string_literal(file, Text("text")),
           cbc_make_raw_data(file, reinterpret_cast<uint8_t const*>("a\0b"), 3) }) {
        EXPECT_EQ(CBC_SUCCESS, cbc_value_validate(file, value, nullptr, nullptr));
    }
}

TEST_F(PublicCbcTest, MetadataCannotAliasLabelsFromOtherSegmentsOrBeforeClear)
{
    CbcValue empty     = List({});
    CbcValue zero      = cbc_value_integer(file, 0);
    CbcCode* first     = cbc_code_create(file);
    CbcCode* second    = cbc_code_create(file);
    auto start         = cbc_code_new_label(first);
    auto end           = cbc_code_new_label(first);
    auto handler       = cbc_code_new_label(first);
    CbcValue exception = cbc_code_exception_region(first, start, end, handler);
    CbcValue absent    = CBC_INVALID_VALUE_HANDLE;
    CbcValue gc    = cbc_code_metadata(first, start, cbc_value_integer(file, 2), empty, absent, absent, empty, absent);
    CbcValue stack = cbc_code_metadata(first, start, absent, absent, zero, empty, absent, absent);
    CbcValue line  = cbc_code_metadata(first, start, absent, absent, absent, absent, absent, zero);
    auto bindThree = [&](CbcCode* code) {
        for (unsigned index = 0; index < 3; index++) {
            cbc_code_bind_label(code, cbc_code_new_label(code));
            cbc_code_emit_nop(code);
        }
    };
    auto checkMetadata = [&](CbcCode* code) {
        for (unsigned kind = 0; kind < 4; kind++) {
            CbcValue body = cbc_make_method_code_with_metadata(
                file,
                cbc_code_finish(code),
                zero,
                zero,
                zero,
                zero,
                zero,
                empty,
                empty,
                kind == 0 ? List({ exception }) : empty,
                kind == 0 ? empty
                          : List(
                                { kind == 1   ? gc
                                  : kind == 2 ? stack
                                              : line }
                            )
            );
            EXPECT_EQ(CBC_SEMANTIC_ERROR, cbc_value_validate(file, body, nullptr, nullptr));
        }
    };
    bindThree(second);
    checkMetadata(second);
    cbc_code_clear(first);
    bindThree(first);
    checkMetadata(first);
}

TEST_F(PublicCbcTest, DuplicateGeneratedLabelBindingsFailValidation)
{
    CbcCode* code = cbc_code_create(file);
    auto label    = cbc_code_new_label(code);
    cbc_code_bind_label(code, label);
    cbc_code_bind_label(code, label);
    EXPECT_EQ(CBC_SEMANTIC_ERROR, cbc_value_validate(file, cbc_code_finish(code), nullptr, nullptr));
}

TEST_F(PublicCbcTest, GenerationTraversesUnusedSharedExpressionsWithoutExpansion)
{
    CbcValue value = cbc_value_integer(file, 123);
    for (unsigned depth = 0; depth < 40; depth++) {
        value = List({ value, value });
    }
    CbcBuffer output {};
    ASSERT_EQ(CBC_SUCCESS, cbc_generate(file, cbc_file_root(file), &output, nullptr, nullptr));
    EXPECT_GT(output.size, 16u);
    cbc_buffer_release(&output);
}

TEST_F(PublicCbcTest, CompoundOperandsUseOnlyPublicConstructors)
{
    CbcValue empty    = List({});
    CbcValue integer  = cbc_make_typesig(file, CBC_SYMBOL_TYPE_I32, empty);
    CbcValue function = cbc_make_functional_typesig(file, empty, integer);
    CbcValue named    = cbc_make_named_typesig(file, CBC_SYMBOL_TYPE_NAMED, Text("Demo"), empty);
    CbcValue method   = cbc_make_method_ref(
        file,
        named,
        Text("method"),
        function,
        List({ cbc_value_symbol(file, CBC_SYMBOL_FLAG_CJN_AOT) }),
        cbc_make_aot_interface_call(file, cbc_value_integer(file, 0)),
        empty
    );
    CbcValue field     = cbc_make_field_ref_none(file, integer);
    CbcValue location  = List({ cbc_make_ireg(file, 1), cbc_make_ireg(file, 3) });
    CbcValue arguments = List({ cbc_make_ireg(file, 1), cbc_make_freg(file, 2), cbc_make_untyped_slot(file, 0) });
    CbcValue bitfield  = List(
        { cbc_make_int_immediate(file, 32),
           cbc_make_int_immediate(file, 32),
           cbc_make_int_immediate(file, 0),
           cbc_make_int_immediate(file, 0),
           cbc_make_int_immediate(file, 8) }
    );
    CbcCode* code = cbc_code_create(file);
    cbc_code_emit_call_interf_generic(code, method, arguments);
    cbc_code_emit_call_interf_generic(code, method, empty);
    cbc_code_emit_copy(code, location, location, integer);
    cbc_code_emit_payload_generic(code, 1, 2, List({ cbc_make_ireg(file, 3), cbc_make_ireg(file, 4) }), integer);
    cbc_code_emit_bfx(code, 1, 2, bitfield);
    EXPECT_EQ(CBC_SUCCESS, cbc_value_validate(file, cbc_code_finish(code), nullptr, nullptr));
}

TEST_F(PublicCbcTest, VerificationRejectsArityOverflowAndDiscardedMetadata)
{
    auto empty = List({});
    auto none = cbc_value_none(file);
    auto zero = cbc_value_integer(file, 0);
    auto integer = cbc_make_typesig(file, CBC_SYMBOL_TYPE_I32, empty);
    auto signature = cbc_make_functional_typesig(file, empty, integer);
    auto owner = cbc_make_named_typesig(file, CBC_SYMBOL_TYPE_NAMED, Text("Demo"), empty);
    auto aot = cbc_make_aot_direct_call(file, Text("target"));
    auto aotFlags = List({cbc_value_symbol(file, CBC_SYMBOL_FLAG_CJN_AOT)});
    auto typevarFlags = List({cbc_value_symbol(file, CBC_SYMBOL_FLAG_HAS_FTVARS)});
    for (uint64_t arity : {UINT64_C(255), UINT64_C(256), UINT64_MAX}) {
        auto definition = cbc_make_type_def(file, Text("Demo"), none, empty, empty, empty,
                                            cbc_value_integer(file, arity),
                                            cbc_value_symbol(file, CBC_SYMBOL_ENUM_NOT_ENUM), empty, empty);
        EXPECT_EQ(arity <= 255 ? CBC_SUCCESS : CBC_SEMANTIC_ERROR,
                  cbc_value_validate(file, definition, nullptr, nullptr));
    }
    for (auto reference : {
             cbc_make_method_ref(file, owner, Text("missingFlag"), signature, empty, aot, empty),
             cbc_make_method_ref(file, owner, Text("missingPayload"), signature, aotFlags, none, empty),
             cbc_make_method_ref(file, owner, Text("missingTypevarFlag"), signature, empty, none, List({integer})),
             cbc_make_method_ref(file, owner, Text("wrongPayload"), signature, aotFlags,
                                 cbc_make_aot_static_field(file, Text("field")), empty),
             cbc_make_field_ref_single(file, owner, Text("field"), integer, aot),
             cbc_make_method_ref(file, owner, Text("conflictingAbi"), signature,
                                 List({cbc_value_symbol(file, CBC_SYMBOL_FLAG_STATIC),
                                       cbc_value_symbol(file, CBC_SYMBOL_FLAG_MUT)}), none, empty)}) {
        EXPECT_EQ(CBC_SEMANTIC_ERROR, cbc_value_validate(file, reference, nullptr, nullptr));
    }
    EXPECT_EQ(CBC_SUCCESS, cbc_value_validate(file,
        cbc_make_method_ref(file, owner, Text("aot"), signature, aotFlags, aot, empty), nullptr, nullptr));
    EXPECT_EQ(CBC_SUCCESS, cbc_value_validate(file,
        cbc_make_method_ref(file, owner, Text("emptyTypevars"), signature, typevarFlags, none, empty), nullptr, nullptr));
    EXPECT_EQ(CBC_SUCCESS, cbc_value_validate(file,
        cbc_make_method_def(file, Text("method"), Text("Demo"), signature, none, empty, none, none, none, zero), nullptr, nullptr));
}

TEST_F(PublicCbcTest, CHeaderOnlyConsumerLinks)
{
    EXPECT_EQ(0, cbc_public_c_smoke());
}
