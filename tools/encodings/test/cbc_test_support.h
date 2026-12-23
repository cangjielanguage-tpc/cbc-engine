#ifndef CBC_TEST_SUPPORT_H
#define CBC_TEST_SUPPORT_H

#include "cbc.h"
#include <cstring>
#include <gtest/gtest.h>
#include <initializer_list>
#include <string>

class CbcApiTest : public testing::Test {
  protected:
    CbcFile* file = cbc_file_create();
    CbcValue empty = List({});
    CbcValue none = cbc_value_none(file);
    CbcValue zero = Number(0);
    CbcValue integer = cbc_make_typesig(file, CBC_SYMBOL_TYPE_I32, empty);

    ~CbcApiTest() override { cbc_file_destroy(file); }

    CbcValue List(std::initializer_list<CbcValue> values) {
        return cbc_value_list(file, values.begin(), static_cast<uint32_t>(values.size()));
    }

    CbcValue Map(std::initializer_list<CbcValue> entries) {
        return cbc_value_map(file, entries.begin(), static_cast<uint32_t>(entries.size()));
    }

    CbcValue Text(char const* text) { return cbc_value_string(file, text, static_cast<uint32_t>(std::strlen(text))); }

    CbcValue Number(uint64_t value) { return cbc_value_integer(file, value); }
    CbcValue Symbol(CbcSymbol symbol) { return cbc_value_symbol(file, symbol); }

    CbcValue Body(CbcCode* code, CbcValue exceptions = CBC_INVALID_VALUE_HANDLE,
                  CbcValue metadata = CBC_INVALID_VALUE_HANDLE, unsigned slots = 0) {
        return cbc_make_method_code_with_metadata(file, cbc_code_finish(code), Number(slots), zero, zero, zero, zero,
                                                  empty, empty,
                                                  exceptions == CBC_INVALID_VALUE_HANDLE ? empty : exceptions,
                                                  metadata == CBC_INVALID_VALUE_HANDLE ? empty : metadata);
    }

    CbcValue Method(CbcValue body) {
        auto signature = cbc_make_functional_typesig(file, empty, integer);
        return cbc_make_method_def(file, Text("main"), Text("Demo"), signature, body, empty, none, none, none, zero);
    }

    CbcValue File(CbcValue methods, CbcValue fields = CBC_INVALID_VALUE_HANDLE) {
        cbc_file_add_type_def(file, Text("Demo"), none, methods, fields == CBC_INVALID_VALUE_HANDLE ? empty : fields,
                              empty, zero, Symbol(CBC_SYMBOL_ENUM_NOT_ENUM), empty, empty);
        cbc_file_set_file_version(file, 1);
        cbc_file_set_main_type_name(file, "Demo");
        return cbc_file_root(file);
    }

    CbcValue Program(CbcCode* code) { return File(List({Method(Body(code))})); }

    static void Append(void* context, void* bytes, size_t size) {
        static_cast<std::string*>(context)->append(static_cast<char const*>(bytes), size);
    }

    std::string Print(CbcValue root) {
        std::string text;
        cbc_file_print(file, root, Append, &text);
        return text;
    }

    void Reject(CbcValue root, CbcValidationStatus expected) {
        CbcValidationError error{};
        EXPECT_EQ(CBC_SEMANTIC_ERROR, cbc_file_validate(file, root, &error));
        EXPECT_EQ(expected, error.code);
        EXPECT_NE(CBC_INVALID_VALUE_HANDLE, error.entity);
    }
};

#endif
