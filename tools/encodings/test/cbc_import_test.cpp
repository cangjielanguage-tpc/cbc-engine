#ifdef CBC_WIP_ENCODER
    #include "cbc_binary.h"
#endif
#include "cbc_decode.h"
#include "cbc_test_support.h"
#include "cbc_print.h"
#include "engine/engine.h"
#include "engine/image/io/filesystem.h"
#include "engine/options.h"
extern "C" {
#include "expr_encodings.h"
}
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <string>

#ifdef CBC_WIP_ENCODER
TEST_F(CbcApiTest, ImportPreservesBranchTargetsAndTerminalMetadata)
{
    auto code = cbc_code_create(file);
    auto start = cbc_code_new_label(code);
    auto forward = cbc_code_new_label(code);
    auto end = cbc_code_new_label(code);
    cbc_code_bind_label(code, start);
    cbc_code_emit_movi(code, CBC_WIDTH_64, 3, 16384);
    cbc_code_emit_bcc32i(code, CBC_BRANCH_EQ, 3, 128, forward);
    cbc_code_emit_bcc32_ireg(code, CBC_BRANCH_NE, 3, 5, forward);
    cbc_code_emit_jump(code, start);
    cbc_code_bind_label(code, forward);
    cbc_code_emit_return_ireg(code, CBC_RETURN_RET32, 3);
    cbc_code_bind_label(code, end);
    auto absent = CBC_INVALID_VALUE_HANDLE;
    auto metadata = cbc_code_metadata(code, end, absent, absent, absent, absent, absent, Number(42));
    auto root = File(List({Method(Body(code, empty, List({metadata})))}));
    ASSERT_EQ(CBC_SUCCESS, cbc_file_validate(file, root, nullptr));
    CbcBuffer binary{};
    char const* error = nullptr;
    ASSERT_TRUE(cbc_encode_binary(file, root, &binary, &error)) << (error ? error : "");
    std::unique_ptr<CbcBuffer, decltype(&cbc_buffer_release)> cleanup(&binary, cbc_buffer_release);
    auto path = std::filesystem::temp_directory_path() / "cbc-import-branch-boundaries.cbc";
    {
        std::ofstream stream(path, std::ios::binary);
        stream.write(reinterpret_cast<char const*>(binary.data), binary.size);
        ASSERT_TRUE(stream.good());
    }
    Options::SetOption(Engine::g_tables, "engine.cbc.only", "true");
    auto source = IO::OpenFile(path.string());
    ASSERT_TRUE(source);
    Engine::Loader loader;
    ASSERT_TRUE(loader.Load(std::move(*source), path.string()));
    std::unique_ptr<Engine::Engine> engine(&loader.Build());
    Engine::Session session(*engine);
    std::unique_ptr<CbcFile, decltype(&cbc_file_destroy)> decoded(cbc_file_create(), cbc_file_destroy);
    auto result = CbcEncoding::DecodeFile(decoded.get(), session, engine->Files()[0].Id());
    ASSERT_EQ(nullptr, result.error) << (result.error ? result.error : "");
    ASSERT_EQ(CBC_SUCCESS, cbc_file_validate(decoded.get(), result.root, nullptr));
    std::string text;
    cbc_file_print(decoded.get(), result.root, Append, &text);
    for (auto expected : {"16384", "128", "prop.source.line 42", "bcc32i", "bcc32", "jump"}) {
        EXPECT_NE(std::string::npos, text.find(expected)) << expected;
    }
    CbcBuffer repeated{};
    ASSERT_TRUE(cbc_encode_binary(decoded.get(), result.root, &repeated, &error)) << (error ? error : "");
    std::unique_ptr<CbcBuffer, decltype(&cbc_buffer_release)> repeatedCleanup(&repeated, cbc_buffer_release);
    ASSERT_EQ(binary.size, repeated.size);
    EXPECT_EQ(0, std::memcmp(binary.data, repeated.data, binary.size));
    std::filesystem::remove(path);
    Options::SetOption(Engine::g_tables, "engine.cbc.only", "false");
}

TEST(CbcImportTest, PublicCopyLocationsRoundtripWithoutSourceLifetime)
{
    Options::SetOption(Engine::g_tables, "engine.cbc.only", "true");
    std::unique_ptr<CbcFile, decltype(&cbc_file_destroy)> file(cbc_file_create(), cbc_file_destroy);
    auto empty = cbc_value_list(file.get(), nullptr, 0);
    auto none = cbc_value_none(file.get());
    auto zero = cbc_value_integer(file.get(), 0);
    auto integer = cbc_make_typesig(file.get(), CBC_SYMBOL_TYPE_I32, empty);
    auto signature = cbc_make_functional_typesig(file.get(), empty, integer);
    CbcValue members[] = {cbc_make_ireg(file.get(), 3), cbc_make_ireg(file.get(), 5)};
    auto location = cbc_value_list(file.get(), members, 2);
    auto code = cbc_code_create(file.get());
    cbc_code_emit_copy(code, location, location, integer);
    cbc_code_emit_copy_from_local(code, location, 7, integer);
    cbc_code_emit_copy_to_local(code, 7, location, integer);
    cbc_code_emit_return_ireg(code, CBC_RETURN_RET32, 1);
    auto body = cbc_make_method_code(file.get(), cbc_code_finish(code), zero, zero, zero, zero, zero, empty, empty);
    auto name = cbc_value_string(file.get(), "Demo", 4);
    auto method = cbc_make_method_def(file.get(), name, name, signature, body, empty, none, none, none, zero);
    auto methods = cbc_value_list(file.get(), &method, 1);
    cbc_file_add_type_def(file.get(), name, none, methods, empty, empty, zero,
                          cbc_value_symbol(file.get(), CBC_SYMBOL_ENUM_NOT_ENUM), empty, empty);
    cbc_file_set_file_version(file.get(), 1);
    CbcBuffer binary{};
    char const* error = nullptr;
    ASSERT_EQ(CBC_SUCCESS, cbc_file_validate(file.get(), cbc_file_root(file.get()), nullptr));
    ASSERT_TRUE(cbc_encode_binary(file.get(), cbc_file_root(file.get()), &binary, &error)) << (error ? error : "");
    std::unique_ptr<CbcBuffer, decltype(&cbc_buffer_release)> cleanup(&binary, cbc_buffer_release);
    file.reset();
    auto path = std::filesystem::temp_directory_path() / "cbc-public-copy-roundtrip.cbc";
    {
        std::ofstream stream(path, std::ios::binary);
        stream.write(reinterpret_cast<char const*>(binary.data), binary.size);
        ASSERT_TRUE(stream.good());
    }
    auto source = IO::OpenFile(path.string());
    ASSERT_TRUE(source);
    Engine::Loader loader;
    ASSERT_TRUE(loader.Load(std::move(*source), path.string()));
    std::unique_ptr<Engine::Engine> engine(&loader.Build());
    Engine::Session session(*engine);
    std::unique_ptr<CbcFile, decltype(&cbc_file_destroy)> decoded(cbc_file_create(), cbc_file_destroy);
    auto result = CbcEncoding::DecodeFile(decoded.get(), session, engine->Files()[0].Id());
    ASSERT_EQ(nullptr, result.error) << (result.error ? result.error : "");
    EXPECT_EQ(CBC_SUCCESS, cbc_file_validate(decoded.get(), result.root, nullptr));
    CbcBuffer repeated{};
    ASSERT_TRUE(cbc_encode_binary(decoded.get(), result.root, &repeated, &error)) << (error ? error : "");
    std::unique_ptr<CbcBuffer, decltype(&cbc_buffer_release)> repeatedCleanup(&repeated, cbc_buffer_release);
    ASSERT_EQ(binary.size, repeated.size);
    EXPECT_EQ(0, std::memcmp(binary.data, repeated.data, binary.size));
    auto badCode = cbc_code_create(decoded.get());
    auto badEmpty = cbc_value_list(decoded.get(), nullptr, 0);
    auto badInteger = cbc_make_typesig(decoded.get(), CBC_SYMBOL_TYPE_I32, badEmpty);
    auto field = cbc_make_field_ref_none(decoded.get(), badInteger);
    CbcValue badMembers[] = {cbc_make_ireg(decoded.get(), 3), cbc_make_field_operand(decoded.get(), field)};
    auto badLocation = cbc_value_list(decoded.get(), badMembers, 2);
    cbc_code_emit_copy(badCode, badLocation, badLocation, badInteger);
    auto badZero = cbc_value_integer(decoded.get(), 0);
    auto badNone = cbc_value_none(decoded.get());
    auto badBody = cbc_make_method_code(decoded.get(), cbc_code_finish(badCode), badZero, badZero, badZero,
                                        badZero, badZero, badEmpty, badEmpty);
    auto badName = cbc_value_string(decoded.get(), "Bad", 3);
    auto badSignature = cbc_make_functional_typesig(decoded.get(), badEmpty, badInteger);
    auto badMethod = cbc_make_method_def(decoded.get(), badName, badName, badSignature, badBody, badEmpty,
                                          badNone, badNone, badNone, badZero);
    auto badMethods = cbc_value_list(decoded.get(), &badMethod, 1);
    cbc_file_add_type_def(decoded.get(), badName, badNone, badMethods, badEmpty, badEmpty, badZero,
                          cbc_value_symbol(decoded.get(), CBC_SYMBOL_ENUM_NOT_ENUM), badEmpty, badEmpty);
    CbcValidationError rejected{};
    EXPECT_EQ(CBC_SEMANTIC_ERROR, cbc_file_validate(decoded.get(), cbc_file_root(decoded.get()), &rejected));
    EXPECT_EQ(CBC_INVALID_COMBINATION, rejected.code);
    std::filesystem::remove(path);
    Options::SetOption(Engine::g_tables, "engine.cbc.only", "false");
}
#endif

TEST(CbcImportTest, ToolchainImages)
{
    if (!*TEST_RESOURCE_DIR) {
        GTEST_SKIP() << "cbc-asm not found";
    }
    Options::SetOption(Engine::g_tables, "engine.cbc.only", "true");
    for (auto name : { "simple.cbc", "direct-call.cbc", "fib-rec.cbc", "cbc-virt-call.cbc", "inline_aot.cbc" }) {
        SCOPED_TRACE(name);
        std::string path = std::string(TEST_RESOURCE_DIR) + "/" + name;
        auto source      = IO::OpenFile(path);
        ASSERT_TRUE(source);
        Engine::Loader loader;
        ASSERT_TRUE(loader.Load(std::move(*source), path));
        std::unique_ptr<Engine::Engine> engine(&loader.Build());
        Engine::Session session(*engine);
        std::unique_ptr<CbcFile, decltype(&cbc_file_destroy)> output(cbc_file_create(), cbc_file_destroy);
        auto result = CbcEncoding::DecodeFile(output.get(), session, engine->Files()[0].Id());
        ASSERT_EQ(nullptr, result.error) << (result.error ? result.error : "");
        EXPECT_EQ(CBC_SUCCESS, cbc_file_validate(output.get(), result.root, nullptr));
        CbcBuffer buffer {};
        EXPECT_EQ(CBC_SUCCESS, cbc_generate(output.get(), result.root, &buffer));
        EXPECT_GT(buffer.size, 0u);
        Arena arena {};
        ExprUniverse universe {};
        expr_universe_init(&universe, &arena);
        Entity root = ILLEGAL_ENTITY;
        ASSERT_EQ(
            DECODE_OK, decode_expressions(reinterpret_cast<char const*>(buffer.data), buffer.size, &universe, &root)
        );
        std::string printed;
        auto append = [](void* context, void* bytes, size_t size) {
            static_cast<std::string*>(context)->append(static_cast<char const*>(bytes), size);
        };
        cbc_file_print(output.get(), result.root, append, &printed);
        EXPECT_NE(std::string::npos, printed.find("method.def"));
        if (std::string(name) == "inline_aot.cbc") {
            for (auto expected : {"aot.direct.call", "aot.virtual.call", "aot.interface.call",
                                  "aot.static.field", "aot.instance.field", "missing:External", "missing:Record"}) {
                EXPECT_NE(std::string::npos, printed.find(expected)) << expected;
            }
        }
#ifdef CBC_WIP_ENCODER
        CbcBuffer binary {};
        char const* encodeError = nullptr;
        ASSERT_TRUE(cbc_encode_binary(output.get(), result.root, &binary, &encodeError))
            << (encodeError ? encodeError : "");
        std::unique_ptr<CbcBuffer, decltype(&cbc_buffer_release)> binaryOwner(&binary, cbc_buffer_release);
        auto oldSize = std::filesystem::file_size(path);
        std::fprintf(
            stderr,
            "%s: old=%ju new=%u delta=%+jd bytes\n",
            name,
            static_cast<uintmax_t>(oldSize),
            binary.size,
            static_cast<intmax_t>(binary.size) - static_cast<intmax_t>(oldSize)
        );
        std::string rewritten = path + ".roundtrip";
        {
            std::ofstream stream(rewritten, std::ios::binary);
            stream.write(reinterpret_cast<char const*>(binary.data), binary.size);
            ASSERT_TRUE(stream.good());
        }
        auto reencodedSource = IO::OpenFile(rewritten);
        ASSERT_TRUE(reencodedSource);
        Engine::Loader reencodedLoader;
        ASSERT_TRUE(reencodedLoader.Load(std::move(*reencodedSource), rewritten));
        std::unique_ptr<Engine::Engine> reencodedEngine(&reencodedLoader.Build());
        Engine::Session reencodedSession(*reencodedEngine);
        std::unique_ptr<CbcFile, decltype(&cbc_file_destroy)> reimported(cbc_file_create(), cbc_file_destroy);
        auto reimport = CbcEncoding::DecodeFile(reimported.get(), reencodedSession, reencodedEngine->Files()[0].Id());
        ASSERT_EQ(nullptr, reimport.error) << (reimport.error ? reimport.error : "");
        EXPECT_EQ(CBC_SUCCESS, cbc_file_validate(reimported.get(), reimport.root, nullptr));
        if (std::string(name) == "inline_aot.cbc") {
            CbcBuffer semantic {};
            ASSERT_EQ(CBC_SUCCESS, cbc_generate(reimported.get(), reimport.root, &semantic));
            Entity reimportedRoot = ILLEGAL_ENTITY;
            ASSERT_EQ(
                DECODE_OK,
                decode_expressions(
                    reinterpret_cast<char const*>(semantic.data), semantic.size, &universe, &reimportedRoot
                )
            );
            std::string printed;
            cbc_file_print(reimported.get(), reimport.root, append, &printed);
            EXPECT_NE(std::string::npos, printed.find("string.literal"));
            EXPECT_NE(std::string::npos, printed.find("TYPE_NIL"));
            cbc_buffer_release(&semantic);
        }
        CbcBuffer second {};
        ASSERT_TRUE(cbc_encode_binary(output.get(), result.root, &second, &encodeError));
        std::fprintf(
            stderr,
            "%s (repeat): old=%u new=%u delta=%+jd bytes\n",
            name,
            binary.size,
            second.size,
            static_cast<intmax_t>(second.size) - binary.size
        );
        EXPECT_EQ(binary.size, second.size);
        if (binary.size == second.size) {
            EXPECT_EQ(0, std::memcmp(binary.data, second.data, binary.size));
        }
        cbc_buffer_release(&second);
        std::filesystem::remove(rewritten);
#endif
        arena_free(&arena);
        cbc_buffer_release(&buffer);
    }
    Options::SetOption(Engine::g_tables, "engine.cbc.only", "false");
}
