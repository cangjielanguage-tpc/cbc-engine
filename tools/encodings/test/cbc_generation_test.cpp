#include "cbc.h"
#include "cbc_print.h"
#include "cbc_validate.h"
#include "expr_validate.h"
#include <cstring>
#include <gtest/gtest.h>
#include <memory>
#include <string>
extern "C" {
#include "expr_encodings.h"
}

TEST(CbcGenerationTest, EncodedUniverseDecodesAndValidatesWithBinaryStrings)
{
    CbcFile* file    = cbc_file_create();
    CbcValue empty   = cbc_value_list(file, nullptr, 0);
    CbcValue none    = cbc_value_none(file);
    CbcValue zero    = cbc_value_integer(file, 0);
    CbcValue integer = cbc_make_typesig(file, CBC_SYMBOL_TYPE_I32, empty);
    CbcCode* code    = cbc_code_create(file);
    auto label       = cbc_code_new_label(code);
    cbc_code_emit_jump(code, label);
    cbc_code_emit_movi(code, CBC_WIDTH_32, 1, -42);
    cbc_code_bind_label(code, label);
    cbc_code_emit_return_ireg(code, CBC_RETURN_RET32, 1);
    CbcValue slot     = cbc_value_integer(file, 0);
    CbcValue slots    = cbc_value_list(file, &slot, 1);
    CbcValue pair     = cbc_make_derived_pointer(file, 1, 15);
    CbcValue pairs    = cbc_value_list(file, &pair, 1);
    CbcValue metadata = cbc_code_metadata(
        code,
        label,
        cbc_value_integer(file, 2),
        slots,
        cbc_value_integer(file, 8192),
        slots,
        pairs,
        cbc_value_integer(file, 42)
    );
    CbcValue entries = cbc_value_list(file, &metadata, 1);
    CbcValue body    = cbc_make_method_code_with_metadata(
        file, cbc_code_finish(code), cbc_value_integer(file, 2), zero, zero, zero, zero, empty, empty, empty, entries
    );
    CbcValue method = cbc_make_method_def(
        file,
        cbc_value_string(file, "method", 6),
        cbc_value_string(file, "Demo", 4),
        integer,
        body,
        empty,
        none,
        none,
        none,
        zero
    );
    CbcValue methods = cbc_value_list(file, &method, 1);
    cbc_file_add_type_def(
        file,
        cbc_value_string(file, "Demo", 4),
        none,
        methods,
        empty,
        empty,
        zero,
        cbc_value_symbol(file, CBC_SYMBOL_ENUM_NOT_ENUM),
        empty,
        empty
    );
    cbc_make_raw_data(file, reinterpret_cast<uint8_t const*>("a\0b"), 3);
    CbcValue root = cbc_file_root(file);
    CbcBuffer output {};
    ASSERT_EQ(CBC_SUCCESS, cbc_generate(file, root, &output, nullptr, nullptr));
    Arena arena {};
    ExprUniverse universe {};
    expr_universe_init(&universe, &arena);
    Entity decoded = ILLEGAL_ENTITY;
    ASSERT_EQ(
        DECODE_OK, decode_expressions(reinterpret_cast<char const*>(output.data), output.size, &universe, &decoded)
    );
    EXPECT_EQ(EXPR_VALID, expr_validate(&universe, decoded, nullptr, nullptr, nullptr));
    EXPECT_EQ(CBC_VALID, cbc_validate_file(&universe, decoded, nullptr, nullptr));
    EXPECT_NE(ILLEGAL_ENTITY, expr_find_string(&universe, "a\0b", 3));
    EXPECT_NE(ILLEGAL_ENTITY, expr_find_string(&universe, "AAAAAA==", 8));
    char const* text = nullptr;
    size_t size      = 0;
    EXPECT_EQ(EXPR_OK, cbc_print_string(&universe, decoded, nullptr, &arena, &text, &size));
    EXPECT_NE(nullptr, std::strstr(text, "operand.int.immediate -42"));
    for (auto expected : { "prop.live.refs.mask 2",
                           "prop.live.refs.slots (0)",
                           "prop.live.stack.mask 8192",
                           "prop.live.stack.slots (0)",
                           "derived.pointer",
                           "prop.source.line 42" }) {
        EXPECT_NE(nullptr, std::strstr(text, expected)) << expected;
    }
    cbc_buffer_release(&output);
    cbc_file_destroy(file);
    arena_free(&arena);
}

TEST(CbcGenerationTest, PublicApiFileMatchesPrintedEtalon)
{
    std::unique_ptr<CbcFile, decltype(&cbc_file_destroy)> owner(cbc_file_create(), cbc_file_destroy);
    CbcFile* file      = owner.get();
    auto textValue     = [file](char const* text) { return cbc_value_string(file, text, std::strlen(text)); };
    CbcValue empty     = cbc_value_list(file, nullptr, 0);
    CbcValue none      = cbc_value_none(file);
    CbcValue zero      = cbc_value_integer(file, 0);
    CbcValue integer   = cbc_make_typesig(file, CBC_SYMBOL_TYPE_I32, empty);
    CbcValue signature = cbc_make_functional_typesig(file, empty, integer);
    CbcCode* code      = cbc_code_create(file);
    cbc_code_emit_return_ireg(code, CBC_RETURN_RET32, 1);
    CbcValue body   = cbc_make_method_code(file, cbc_code_finish(code), zero, zero, zero, zero, zero, empty, empty);
    CbcValue method = cbc_make_method_def(
        file,
        textValue("main"),
        textValue("Demo"),
        signature,
        body,
        empty,
        textValue("demo.main"),
        textValue("demo.cj"),
        none,
        zero
    );
    CbcValue field = cbc_make_field_def(
        file,
        textValue("answer"),
        integer,
        empty,
        cbc_make_constant(file, CBC_SYMBOL_CONST_SIGNED, static_cast<uint64_t>(-42))
    );
    cbc_file_add_type_def(
        file,
        textValue("Demo"),
        none,
        cbc_value_list(file, &method, 1),
        cbc_value_list(file, &field, 1),
        empty,
        zero,
        cbc_value_symbol(file, CBC_SYMBOL_ENUM_NOT_ENUM),
        empty,
        empty
    );
    cbc_file_add_extension(file, integer, empty, empty, zero, empty);
    cbc_file_set_file_version(file, 1);
    cbc_file_set_main_type_name(file, "Demo");
    cbc_file_set_deps(file, "std");
    CbcValue root = cbc_file_root(file);
    ASSERT_EQ(CBC_SUCCESS, cbc_file_validate(file, root, nullptr, nullptr));
    CbcBuffer output {};
    ASSERT_EQ(CBC_SUCCESS, cbc_generate(file, root, &output, nullptr, nullptr));
    std::unique_ptr<CbcBuffer, decltype(&cbc_buffer_release)> outputOwner(&output, cbc_buffer_release);
    Arena arena {};
    std::unique_ptr<Arena, decltype(&arena_free)> arenaOwner(&arena, arena_free);
    ExprUniverse universe {};
    expr_universe_init(&universe, &arena);
    Entity decoded = ILLEGAL_ENTITY;
    ASSERT_EQ(
        DECODE_OK, decode_expressions(reinterpret_cast<char const*>(output.data), output.size, &universe, &decoded)
    );
    owner.reset();
    ExprPrintOptions options {};
    options.indented = 1;
    char const* text = nullptr;
    size_t size      = 0;
    ASSERT_EQ(EXPR_OK, cbc_print_string(&universe, decoded, &options, &arena, &text, &size));
    std::string expected = std::string(R"(
(cbc.file
  (prop.file.version 1)
  (prop.main.type "Demo")
  (prop.aot.deps none)
  (prop.foreign.libs none)
  (prop.deps "std")
  (prop.types
    ((type.def
        (prop.name "Demo")
        (prop.super none)
        (prop.methods
          ((method.def
              (prop.name "main")
              (prop.type.name "Demo")
              (prop.signature
                (type.sig
                  (prop.type type.functional)
                  (prop.type.args ())
                  (prop.result
                    (type.sig
                      (prop.type TYPE_I32)))))
              (prop.code
                (method.code
                  (prop.segment
                    (segment
                      (prop.instructions
                        ((instr.return.ireg (operand.return.op RET32) (operand.ireg 1))))))
                  (prop.untyped.stack.slots 0)
                  (prop.nonvol.i.regs 0)
                  (prop.nonvol.f.regs 0)
                  (prop.max.callee.stack.args 0)
                  (prop.native.calls 0)
                  (prop.stack.allocated.types ())
                  (prop.variable.size.types ())
                  (prop.exceptions ())
                  (prop.code.metadata ())))
              (prop.flags ())
              (prop.source.full.name "demo.main")
              (prop.source.file.name "demo.cj")
              (prop.linkage.name none)
              (prop.arity 0))))
        (prop.fields
          ((field.def
              (prop.name "answer")
              (prop.type
                (type.sig
                  (prop.type TYPE_I32)))
              (prop.flags ())
              (prop.value
                (constant
                  (prop.kind constant.signed)
                  (prop.value -42))))))
        (prop.interfaces ())
        (prop.arity 0)
        (prop.flags ())
        (prop.enum.kind enum.none)
        (prop.union.fields ()))))
  (prop.extensions
    ((extension
        (prop.extended.type
          (type.sig
            (prop.type TYPE_I32)))
        (prop.methods ())
        (prop.interfaces ())
        (prop.arity 0)
        (prop.constraints ()))))))")
                               .substr(1);
    EXPECT_EQ(expected, std::string(text, size));
}
