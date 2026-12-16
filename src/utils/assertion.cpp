
#include "assertion.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#if defined(__ANDROID__)
    #include <android/log.h>
    #include <dlfcn.h>

namespace {

using AndroidLogPrint = int (*)(int, const char*, const char*, ...);

// liblog is loaded at run time, so that applications linking libcbcengine.a do not have to link it.
AndroidLogPrint GetAndroidLogPrint()
{
    static AndroidLogPrint print = []() -> AndroidLogPrint {
        void* lib = dlopen("liblog.so", RTLD_NOW);
        return lib != nullptr ? reinterpret_cast<AndroidLogPrint>(dlsym(lib, "__android_log_print")) : nullptr;
    }();
    return print;
}

} // namespace
#endif

[[noreturn]]
void ReportFailure(const char* filename, int line, const char* fmt, ...)
{
    fprintf(stderr, "%s:%d: assertion failed: ", filename, line);
    va_list args;
    va_start(args, fmt);
#if ASSERTION_IOS_OS_LOG
    va_list logArgs;
    va_copy(logArgs, args);
#endif
    vfprintf(stderr, fmt, args);
    va_end(args);
    fprintf(stderr, "\n");
    fflush(stderr);

#if defined(__ANDROID__)
    // The stderr of an Android app goes nowhere; logcat is the only place where the message can be read.
    if (auto androidLogPrint = GetAndroidLogPrint()) {
        char androidMessage[1024];
        va_list androidArgs;
        va_start(androidArgs, fmt);
        vsnprintf(androidMessage, sizeof(androidMessage), fmt, androidArgs);
        va_end(androidArgs);
        androidLogPrint(ANDROID_LOG_FATAL, "cbc-engine", "%s:%d: assertion failed: %s", filename, line, androidMessage);
    }
#endif

#if ASSERTION_IOS_OS_LOG
    constexpr size_t messageSize = 4096;
    char* messageBuffer          = static_cast<char*>(malloc(messageSize));
    if (messageBuffer != nullptr) {
        int written = vsnprintf(messageBuffer, messageSize, fmt, logArgs);
        if (written < 0) {
            snprintf(messageBuffer, messageSize, "<failed to format assertion message>");
        }
    }
    va_end(logArgs);

    const char* message = messageBuffer != nullptr ? messageBuffer : "<failed to allocate assertion message>";

    os_log_error(OS_LOG_DEFAULT, "%{public}s:%d: assertion failed: %{public}s", filename, line, message);
    free(messageBuffer);
#endif

    ASSERTION_TRAP();
}
