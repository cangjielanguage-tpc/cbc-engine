#include "cbc_binary.h"
#include "cbc_decode.h"
#include "engine/engine.h"
#include "engine/image/io/filesystem.h"
#include "engine/options.h"
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <sys/resource.h>
#include <system_error>
#include <unistd.h>

int main(int argc, char** argv)
{
    if (argc != 3) {
        std::fprintf(stderr, "Usage: cbc-reencode INPUT.cbc OUTPUT.cbc\n");
        return 2;
    }
    using Clock = std::chrono::steady_clock;
    auto started = Clock::now();
    auto phaseStarted = started;
    auto statistics = [&](char const* phase) {
        auto now = Clock::now();
        rusage usage {};
        if (getrusage(RUSAGE_SELF, &usage) != 0) {
            std::perror("Cannot measure peak RSS");
            return;
        }
        auto peakRss = usage.ru_maxrss;
#ifdef __APPLE__
        peakRss /= 1024;
#endif
        std::fprintf(stderr, "stats phase=%s phase_ms=%.3f elapsed_ms=%.3f max_rss_kib=%ld\n", phase,
                     std::chrono::duration<double, std::milli>(now - phaseStarted).count(),
                     std::chrono::duration<double, std::milli>(now - started).count(), peakRss);
        phaseStarted = now;
    };
    namespace Fs = std::filesystem;
    std::error_code failure;
    auto oldSize = Fs::file_size(argv[1], failure);
    if (failure) {
        std::fprintf(stderr, "%s: %s\n", argv[1], failure.message().c_str());
        return 1;
    }
    Options::SetOption(Engine::g_tables, "engine.cbc.only", "true");
    Engine::Loader loader;
    auto source = IO::OpenFile(argv[1]);
    if (!source || !loader.Load(std::move(*source), argv[1])) {
        std::fprintf(
            stderr,
            "%s: old=%ju new=unavailable delta=unavailable: load failed\n",
            argv[1],
            static_cast<uintmax_t>(oldSize)
        );
        return 1;
    }
    std::unique_ptr<Engine::Engine> engine(&loader.Build());
    Engine::Session session(*engine);
    std::unique_ptr<CbcFile, decltype(&cbc_file_destroy)> file(cbc_file_create(), cbc_file_destroy);
    auto imported = CbcEncoding::DecodeFile(file.get(), session, engine->Files()[0].Id());
    if (!imported.error) {
        statistics("decode");
    }
    CbcBuffer buffer {};
    std::unique_ptr<CbcBuffer, decltype(&cbc_buffer_release)> owner(&buffer, cbc_buffer_release);
    char const* error = imported.error;
    if (!error && cbc_file_validate(file.get(), imported.root, nullptr) != CBC_SUCCESS) {
        error = "imported representation failed validation";
    }
    if (error || !cbc_encode_binary(file.get(), imported.root, &buffer, &error)) {
        std::fprintf(
            stderr,
            "%s: old=%ju new=unavailable delta=unavailable: %s\n",
            argv[1],
            static_cast<uintmax_t>(oldSize),
            error
        );
        return 1;
    }
    auto delta = static_cast<int64_t>(buffer.size) - static_cast<int64_t>(oldSize);
    std::fprintf(
        stderr,
        "%s: old=%ju new=%u delta=%+jd bytes\n",
        argv[1],
        static_cast<uintmax_t>(oldSize),
        buffer.size,
        static_cast<intmax_t>(delta)
    );
    std::string temporary = std::string(argv[2]) + ".tmp.XXXXXX";
    int descriptor        = mkstemp(temporary.data());
    if (descriptor < 0) {
        std::perror("Cannot create output");
        return 1;
    }
    FILE* output = fdopen(descriptor, "wb");
    if (!output) {
        close(descriptor);
        std::remove(temporary.c_str());
        std::perror("Cannot open output");
        return 1;
    }
    bool written = std::fwrite(buffer.data, 1, buffer.size, output) == buffer.size;
    bool closed  = std::fclose(output) == 0;
    if (!written || !closed) {
        std::remove(temporary.c_str());
        std::fprintf(stderr, "Cannot write output\n");
        return 1;
    }
    Fs::rename(temporary, argv[2], failure);
    if (failure) {
        std::remove(temporary.c_str());
        std::fprintf(stderr, "Cannot replace output: %s\n", failure.message().c_str());
        return 1;
    }
    statistics("encode");
    return 0;
}
