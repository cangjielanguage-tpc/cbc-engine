#include "cbc_binary.h"
#include "cbc_test_support.h"

TEST_F(CbcApiTest, BinaryEncodingIsDeterministicAndOutputOutlivesTheFile) {
    auto code = cbc_code_create(file);
    auto end = cbc_code_new_label(code);
    cbc_code_emit_movi(code, CBC_WIDTH_32, 1, 42);
    cbc_code_emit_jump(code, end);
    cbc_code_bind_label(code, end);
    cbc_code_emit_return_ireg(code, CBC_RETURN_RET32, 1);
    auto root = Program(code);
    ASSERT_EQ(CBC_SUCCESS, cbc_file_validate(file, root, nullptr));
    CbcBuffer first{}, second{};
    char const* error = nullptr;
    ASSERT_TRUE(cbc_encode_binary(file, root, &first, &error)) << (error ? error : "");
    ASSERT_TRUE(cbc_encode_binary(file, root, &second, &error)) << (error ? error : "");
    ASSERT_GE(first.size, 37u);
    ASSERT_EQ(first.size, second.size);
    EXPECT_EQ(0, std::memcmp(first.data, second.data, first.size));
    EXPECT_EQ(0, std::memcmp(first.data, "CBC\1", 4));
    cbc_file_destroy(file);
    file = nullptr;
    EXPECT_EQ(0, std::memcmp(first.data, "CBC\1", 4));
    cbc_buffer_release(&first);
    cbc_buffer_release(&second);
}

TEST_F(CbcApiTest, UnsupportedPhysicalVersionIsARecoverableEncodingFailure) {
    cbc_file_set_file_version(file, 2);
    auto root = cbc_file_root(file);
    ASSERT_EQ(CBC_SUCCESS, cbc_file_validate(file, root, nullptr));
    CbcBuffer output{};
    char const* error = nullptr;
    EXPECT_FALSE(cbc_encode_binary(file, root, &output, &error));
    EXPECT_EQ(nullptr, output.data);
    EXPECT_EQ(0u, output.size);
    ASSERT_NE(nullptr, error);
    EXPECT_NE(nullptr, std::strstr(error, "version 1"));
    cbc_file_set_file_version(file, 1);
    root = cbc_file_root(file);
    ASSERT_EQ(CBC_SUCCESS, cbc_file_validate(file, root, nullptr));
    EXPECT_TRUE(cbc_encode_binary(file, root, &output, &error));
    cbc_buffer_release(&output);
}

TEST_F(CbcApiTest, UnsupportedFieldConstantRemainsARecoverableEncodingFailure) {
    auto constant = cbc_make_constant(file, CBC_SYMBOL_CONST_SIGNED, 37);
    auto field = cbc_make_field_def(file, Text("constant"), integer, empty, constant);
    auto root = File(empty, List({field}));
    ASSERT_EQ(CBC_SUCCESS, cbc_file_validate(file, root, nullptr));
    CbcBuffer output{};
    char const* error = nullptr;
    EXPECT_FALSE(cbc_encode_binary(file, root, &output, &error));
    EXPECT_EQ(nullptr, output.data);
    ASSERT_NE(nullptr, error);
    EXPECT_NE(nullptr, std::strstr(error, "field constants"));
}

TEST_F(CbcApiTest, BinaryMethodArityAcceptsTheLargestEncodableValue) {
    auto signature = cbc_make_typesig(file, CBC_SYMBOL_TYPE_UNIT, empty);
    auto method =
        cbc_make_method_def(file, Text("generic"), Text("Demo"), signature, none, empty, none, none, none, Number(127));
    auto root = File(List({method}));
    ASSERT_EQ(CBC_SUCCESS, cbc_file_validate(file, root, nullptr));
    CbcBuffer output{};
    char const* error = nullptr;
    ASSERT_TRUE(cbc_encode_binary(file, root, &output, &error)) << (error ? error : "");
    EXPECT_GT(output.size, 37u);
    cbc_buffer_release(&output);
}

TEST_F(CbcApiTest, MethodArityOverflowIsRejectedBeforeCallingTheEncoder) {
    auto method =
        cbc_make_method_def(file, Text("generic"), Text("Demo"), integer, none, empty, none, none, none, Number(128));
    Reject(File(List({method})), CBC_INVALID_VALUE);
}

TEST_F(CbcApiTest, BinaryNamesPreserveEmbeddedNulAndLiteralNone) {
    char const bytes[] = {'a', '\0', 'b'};
    auto binaryName = cbc_value_string(file, bytes, sizeof(bytes));
    for (auto name : {binaryName, Text("none")}) {
        cbc_file_add_type_def(file, name, none, empty, empty, empty, zero, Symbol(CBC_SYMBOL_ENUM_NOT_ENUM), empty,
                              empty);
    }
    cbc_file_set_file_version(file, 1);
    auto root = cbc_file_root(file);
    ASSERT_EQ(CBC_SUCCESS, cbc_file_validate(file, root, nullptr));
    CbcBuffer output{};
    ASSERT_TRUE(cbc_encode_binary(file, root, &output, nullptr));
    std::string bytesOut(reinterpret_cast<char const*>(output.data), output.size);
    EXPECT_NE(std::string::npos, bytesOut.find(std::string(bytes, sizeof(bytes))));
    EXPECT_NE(std::string::npos, bytesOut.find("none"));
    cbc_buffer_release(&output);
}
