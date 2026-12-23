#include "cbc_test_support.h"

TEST_F(CbcApiTest, MissingRequiredPropertyIdentifiesTheRecord) {
    auto root = Map({Text("prop.etag"), Text("cbc.file")});
    CbcValidationError error{};
    EXPECT_EQ(CBC_SEMANTIC_ERROR, cbc_file_validate(file, root, &error));
    EXPECT_EQ(CBC_MISSING_PROPERTY, error.code);
    EXPECT_EQ(root, error.entity);
}

TEST_F(CbcApiTest, LegacyPropertyListsAreNotRecords) {
    auto root = List({List({Text("prop.etag"), Text("cbc.file")})});
    Reject(root, CBC_INVALID_RECORD);
}

TEST_F(CbcApiTest, DuplicateMapKeysAreProgrammerErrors) {
    auto key = Text("prop.etag");
    EXPECT_DEATH(Map({key, Text("cbc.file"), key, zero}), "duplicate map key");
}

TEST_F(CbcApiTest, UnknownPropertiesAreRejected) {
    auto root = Map({Text("prop.etag"), Text("cbc.file"), Text("prop.file.version"), Number(1),
                     Text("prop.main.type"), none, Text("prop.deps"), none,
                     Text("prop.aot.deps"), none, Text("prop.foreign.libs"), none,
                     Text("prop.types"), empty, Text("prop.extensions"), empty,
                     Text("prop.unexpected"), zero});
    Reject(root, CBC_UNKNOWN_PROPERTY);
}

TEST_F(CbcApiTest, FilePropertiesCannotContainARecordOfTheWrongKind) {
    cbc_file_add_type_def(file, Text("WrongSuper"), Number(1), empty, empty, empty, zero,
                          Symbol(CBC_SYMBOL_ENUM_NOT_ENUM), empty, empty);
    Reject(cbc_file_root(file), CBC_INVALID_RECORD);
}

TEST_F(CbcApiTest, DeepTypeSignaturesFailWithAFixedDepthError) {
    auto signature = integer;
    for (unsigned depth = 0; depth < 300; depth++) {
        signature = cbc_make_unary_typesig(file, CBC_SYMBOL_TYPE_ARRAY, signature);
    }
    auto field = cbc_make_field_def(file, Text("deep"), signature, empty, none);
    Reject(File(empty, List({field})), CBC_VALIDATION_DEPTH);
}

TEST_F(CbcApiTest, LargeTupleTypeArgumentsAreNotMistakenForInstructionArity) {
    CbcValue components[64];
    for (auto& component : components) {
        component = integer;
    }
    auto args = cbc_value_list(file, components, 64);
    auto tuple = cbc_make_typesig(file, CBC_SYMBOL_TYPE_TUPLE, args);
    auto field = cbc_make_field_def(file, Text("tuple"), tuple, empty, none);
    EXPECT_EQ(CBC_SUCCESS, cbc_file_validate(file, File(empty, List({field})), nullptr));
}

TEST_F(CbcApiTest, OptionalNoneAndTheLiteralStringNoneRemainDifferent) {
    auto named = cbc_make_named_typesig(file, CBC_SYMBOL_TYPE_NAMED, Text("none"), empty);
    auto field = cbc_make_field_def(file, Text("none"), named, empty, none);
    auto root = File(empty, List({field}));
    ASSERT_EQ(CBC_SUCCESS, cbc_file_validate(file, root, nullptr));
    auto text = Print(root);
    EXPECT_NE(std::string::npos, text.find(":prop.name \"none\""));
    EXPECT_NE(std::string::npos, text.find(":prop.super none"));
}

TEST_F(CbcApiTest, IndependentBuildersPreserveTheirOwnInstructionOrder) {
    auto first = cbc_code_create(file);
    auto second = cbc_code_create(file);
    cbc_code_emit_movi(first, CBC_WIDTH_32, 1, 11);
    cbc_code_emit_movi(second, CBC_WIDTH_32, 1, 22);
    cbc_code_emit_movi(first, CBC_WIDTH_32, 1, 33);
    auto root = File(List({Method(Body(first)), Method(Body(second))}));
    ASSERT_EQ(CBC_SUCCESS, cbc_file_validate(file, root, nullptr));
    auto text = Print(root);
    auto eleven = text.find("operand.int.immediate 11");
    auto thirtyThree = text.find("operand.int.immediate 33");
    auto twentyTwo = text.find("operand.int.immediate 22");
    EXPECT_NE(std::string::npos, eleven);
    EXPECT_NE(std::string::npos, thirtyThree);
    EXPECT_NE(std::string::npos, twentyTwo);
    EXPECT_LT(eleven, thirtyThree);
    EXPECT_LT(thirtyThree, twentyTwo);
}

TEST_F(CbcApiTest, MetadataPositionBytemapIncludesTerminalAliasesAndPreservesEarlierErrors) {
    auto code = cbc_code_create(file);
    auto first = cbc_code_new_label(code);
    auto alias = cbc_code_new_label(code);
    cbc_code_emit_return_ireg(code, CBC_RETURN_RET32, 1);
    cbc_code_bind_label(code, first);
    cbc_code_bind_label(code, alias);
    auto one = cbc_code_metadata(code, first, zero, List({Number(1)}), zero, empty, empty, zero);
    auto two = cbc_code_metadata(code, alias, zero, empty, zero, empty, empty, zero);
    auto root = File(List({Method(Body(code, empty, List({one, two}), 1))}));
    CbcValidationError error{};
    ASSERT_EQ(CBC_SEMANTIC_ERROR, cbc_file_validate(file, root, &error));
    EXPECT_EQ(CBC_INVALID_VALUE, error.code);
    EXPECT_EQ(Number(1), error.entity);
}

TEST_F(CbcApiTest, MetadataPositionBytemapRejectsTerminalAliases) {
    auto code = cbc_code_create(file);
    auto first = cbc_code_new_label(code);
    auto alias = cbc_code_new_label(code);
    cbc_code_emit_return_ireg(code, CBC_RETURN_RET32, 1);
    cbc_code_bind_label(code, first);
    cbc_code_bind_label(code, alias);
    auto one = cbc_code_metadata(code, first, zero, empty, zero, empty, empty, zero);
    auto two = cbc_code_metadata(code, alias, zero, empty, zero, empty, empty, zero);
    auto root = File(List({Method(Body(code, empty, List({one, two})))}));
    CbcValidationError error{};
    ASSERT_EQ(CBC_SEMANTIC_ERROR, cbc_file_validate(file, root, &error));
    EXPECT_EQ(CBC_INVALID_COMBINATION, error.code);
    EXPECT_EQ(two, error.entity);
}

TEST_F(CbcApiTest, MetadataRejectsDuplicateSlots) {
    auto code = cbc_code_create(file);
    auto position = cbc_code_new_label(code);
    cbc_code_bind_label(code, position);
    auto metadata = cbc_code_metadata(code, position, zero, List({zero, zero}), zero, empty, empty, zero);
    Reject(File(List({Method(Body(code, empty, List({metadata}), 1))})), CBC_INVALID_COMBINATION);
}

TEST_F(CbcApiTest, MetadataRejectsReservedRegisterMaskBits) {
    auto code = cbc_code_create(file);
    auto position = cbc_code_new_label(code);
    cbc_code_bind_label(code, position);
    auto metadata = cbc_code_metadata(code, position, Number(1), empty, zero, empty, empty, zero);
    Reject(File(List({Method(Body(code, empty, List({metadata})))})), CBC_INVALID_VALUE);
}

TEST_F(CbcApiTest, ArgumentIntegerRegistersExcludeTheAccumulator) {
    auto owner = cbc_make_named_typesig(file, CBC_SYMBOL_TYPE_NAMED, Text("External"), empty);
    auto signature = cbc_make_functional_typesig(file, empty, integer);
    auto method = cbc_make_method_ref(file, owner, Text("call"), signature, empty, none, empty);
    auto code = cbc_code_create(file);
    cbc_code_emit_call_direct(code, method, List({cbc_make_ireg(file, 14)}));
    Reject(Program(code), CBC_INVALID_VALUE);
}

TEST_F(CbcApiTest, SourceLineMustFitTheWireRange) {
    auto code = cbc_code_create(file);
    auto position = cbc_code_new_label(code);
    cbc_code_bind_label(code, position);
    auto absent = CBC_INVALID_VALUE_HANDLE;
    auto metadata = cbc_code_metadata(code, position, absent, absent, absent, absent, absent, Number(UINT64_MAX));
    Reject(File(List({Method(Body(code, empty, List({metadata})))})), CBC_INVALID_VALUE);
}
