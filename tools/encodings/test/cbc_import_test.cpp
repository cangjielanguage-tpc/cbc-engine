#include "cbc_decode.h"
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
        EXPECT_EQ(CBC_SUCCESS, cbc_file_validate(output.get(), result.root, nullptr, nullptr));
        CbcBuffer buffer {};
        EXPECT_EQ(CBC_SUCCESS, cbc_generate(output.get(), result.root, &buffer, nullptr, nullptr));
        EXPECT_GT(buffer.size, 0u);
        Arena arena {};
        ExprUniverse universe {};
        expr_universe_init(&universe, &arena);
        Entity root = ILLEGAL_ENTITY;
        ASSERT_EQ(
            DECODE_OK, decode_expressions(reinterpret_cast<char const*>(buffer.data), buffer.size, &universe, &root)
        );
        char const* text = nullptr;
        size_t size      = 0;
        ASSERT_EQ(EXPR_OK, cbc_print_string(&universe, root, nullptr, &arena, &text, &size));
        EXPECT_NE(nullptr, std::strstr(text, "method.def"));
        if (std::string(name) == "inline_aot.cbc") {
            std::string printed(text, size);
            auto extension = printed.find("(extension (prop.extended.type");
            ASSERT_NE(std::string::npos, extension);
            auto bounds = printed.substr(extension);
            EXPECT_NE(std::string::npos, bounds.find("type.class.variable"));
            EXPECT_NE(std::string::npos, bounds.find("(prop.constraints ((type.sig (prop.type TYPE_I64))))"));
            for (auto expected : { "aot.direct.call",
                                   "aot.virtual.call",
                                   "aot.interface.call",
                                   "aot.static.field",
                                   "aot.instance.field",
                                   "test_direct",
                                   "test_static",
                                   "missing:External",
                                   "missing:Record",
                                   "missing:AotRecord",
                                   "type.record",
                                   "type.aot.record",
                                   "(prop.type.args ((type.sig (prop.type type.named) (prop.name "
                                   "\"missing:External\")) (type.sig (prop.type TYPE_I64))))" }) {
                EXPECT_NE(nullptr, std::strstr(text, expected)) << expected;
            }
        }
        arena_free(&arena);
        cbc_buffer_release(&buffer);
    }
    Options::SetOption(Engine::g_tables, "engine.cbc.only", "false");
}
