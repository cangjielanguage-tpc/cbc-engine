#include "cbc_test_support.h"

TEST_F(CbcApiTest, MissingRequiredPropertyIdentifiesTheRecord) {
    auto root = List({List({Text("prop.etag"), Text("cbc.file")})});
    CbcValidationError error{};
    EXPECT_EQ(CBC_SEMANTIC_ERROR, cbc_file_validate(file, root, &error));
    EXPECT_EQ(CBC_MISSING_PROPERTY, error.code);
    EXPECT_EQ(root, error.entity);
}

TEST_F(CbcApiTest, MalformedPropertyPairIsRejected) {
    auto bad = List({Text("prop.main.type")});
    auto root = List({List({Text("prop.etag"), Text("cbc.file")}), bad});
    Reject(root, CBC_INVALID_PAIR);
}

TEST_F(CbcApiTest, DuplicatePropertiesAreRejectedBeforeFieldTraversal) {
    auto etag = List({Text("prop.etag"), Text("cbc.file")});
    auto root = List({etag, etag});
    Reject(root, CBC_DUPLICATE_PROPERTY);
}

TEST_F(CbcApiTest, UnknownPropertiesAreRejected) {
    auto root = List({List({Text("prop.etag"), Text("cbc.file")}), List({Text("prop.file.version"), Number(1)}),
                      List({Text("prop.main.type"), none}), List({Text("prop.deps"), none}),
                      List({Text("prop.aot.deps"), none}), List({Text("prop.foreign.libs"), none}),
                      List({Text("prop.types"), empty}), List({Text("prop.extensions"), empty}),
                      List({Text("prop.unexpected"), zero})});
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
    EXPECT_NE(std::string::npos, text.find("(prop.name \"none\")"));
    EXPECT_NE(std::string::npos, text.find("(prop.super none)"));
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
