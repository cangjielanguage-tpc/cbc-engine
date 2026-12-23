#include "cbc_decode.h"
#include "engine/engine.h"
#include "engine/image/io/filesystem.h"
#include "engine/options.h"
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
    CbcValidationError error {};
    if (cbc_file_validate(file.get(), imported.root, &error) != CBC_SUCCESS) {
        std::fprintf(stderr, "%s: invalid CBC entity %u (error %u)\n", argv[1], error.entity, error.code);
        return 1;
    }
    auto write = [](void* context, void* bytes, size_t size) {
        std::fwrite(bytes, 1, size, static_cast<FILE*>(context));
    };
    cbc_file_print(file.get(), imported.root, write, stdout);
    return std::ferror(stdout) || std::fflush(stdout) ? 1 : 0;
}
