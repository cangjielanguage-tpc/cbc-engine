#include "cbc_decode.h"
#include "cbc_print.h"
#include "engine/engine.h"
#include "engine/image/io/filesystem.h"
#include "engine/options.h"
extern "C" {
#include "expr_encodings.h"
}
#include <cstdio>
#include <memory>
#include <string>

int main(int argc, char** argv)
{
    if (argc != 2) {
        std::fprintf(stderr, "Usage: disasm input.cbc\n");
        return 2;
    }
    Options::SetOption(Engine::g_tables, "engine.cbc.only", "true");
    Engine::Loader loader;
    auto source = IO::OpenFile(argv[1]);
    if (!source || !loader.Load(std::move(*source), argv[1])) {
        std::fprintf(stderr, "Cannot load %s\n", argv[1]);
        return 1;
    }
    std::unique_ptr<Engine::Engine> engine(&loader.Build());
    Engine::Session session(*engine);
    std::unique_ptr<CbcFile, decltype(&cbc_file_destroy)> file(cbc_file_create(), cbc_file_destroy);
    auto imported = CbcEncoding::DecodeFile(file.get(), session, engine->Files()[0].Id());
    if (imported.error) {
        std::fprintf(stderr, "%s: %s\n", argv[1], imported.error);
        return 1;
    }
    CbcBuffer buffer {};
    std::unique_ptr<CbcBuffer, decltype(&cbc_buffer_release)> bufferOwner(&buffer, cbc_buffer_release);
    if (cbc_generate(file.get(), imported.root, &buffer, nullptr, nullptr) != CBC_SUCCESS) {
        std::fprintf(stderr, "%s: imported representation failed validation\n", argv[1]);
        return 1;
    }
    Arena arena {};
    std::unique_ptr<Arena, decltype(&arena_free)> arenaOwner(&arena, arena_free);
    ExprUniverse universe {};
    expr_universe_init(&universe, &arena);
    Entity root = ILLEGAL_ENTITY;
    if (decode_expressions(reinterpret_cast<char const*>(buffer.data), buffer.size, &universe, &root) != DECODE_OK) {
        return 1;
    }
    char const* text = nullptr;
    size_t size      = 0;
    if (cbc_print_string(&universe, root, nullptr, &arena, &text, &size) != EXPR_OK) {
        return 1;
    }
    return std::fwrite(text, 1, size, stdout) == size && std::fflush(stdout) == 0 ? 0 : 1;
}
