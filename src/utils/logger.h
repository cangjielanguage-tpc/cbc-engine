#pragma once

#include "utils/ostream.h"

#include <cstdint>

namespace Logging {

/// Logging utilities.
/// The class consist of an base logger class, that provides either direct access or lambda-wrapped to underlying
/// stream.
///
/// There are an number of different log levels, which determine whether the log would be printed or not.
/// Loggers are represented as globals in corresponding modules.

#ifndef CBC_ENGINE_LOG_LEVEL
    #define CBC_ENGINE_LOG_LEVEL 6
#endif

#define LOG(level, log, ...)                                                                                           \
    do {                                                                                                               \
        (log).Log(level, [&](::Stream::Output& cbcLogOutput) { ::Logging::Write(cbcLogOutput, __VA_ARGS__); });        \
    } while (false)

#define LOGS(level, log, session, ...)                                                                                 \
    LOG(level, log, [&](::Stream::Output& cbcBaseOutput) {                                                              \
        ::Stream::ResolvingOutput cbcResolvedOutput((session), cbcBaseOutput);                                         \
        ::Logging::Write(cbcResolvedOutput, __VA_ARGS__);                                                              \
    })

#define CBC_LOG_DISABLED(...)                                                                                         \
    do {                                                                                                              \
    } while (false)

#if CBC_ENGINE_LOG_LEVEL >= 6
    #define LOG_TRACE(...) LOG(::Logging::TRACE, __VA_ARGS__)
    #define LOGS_TRACE(...) LOGS(::Logging::TRACE, __VA_ARGS__)
#else
    #define LOG_TRACE(...) CBC_LOG_DISABLED(__VA_ARGS__)
    #define LOGS_TRACE(...) CBC_LOG_DISABLED(__VA_ARGS__)
#endif
#if CBC_ENGINE_LOG_LEVEL >= 5
    #define LOG_DEBUG(...) LOG(::Logging::DEBUG, __VA_ARGS__)
    #define LOGS_DEBUG(...) LOGS(::Logging::DEBUG, __VA_ARGS__)
#else
    #define LOG_DEBUG(...) CBC_LOG_DISABLED(__VA_ARGS__)
    #define LOGS_DEBUG(...) CBC_LOG_DISABLED(__VA_ARGS__)
#endif
#if CBC_ENGINE_LOG_LEVEL >= 4
    #define LOG_INFO(...) LOG(::Logging::INFO, __VA_ARGS__)
    #define LOGS_INFO(...) LOGS(::Logging::INFO, __VA_ARGS__)
#else
    #define LOG_INFO(...) CBC_LOG_DISABLED(__VA_ARGS__)
    #define LOGS_INFO(...) CBC_LOG_DISABLED(__VA_ARGS__)
#endif
#if CBC_ENGINE_LOG_LEVEL >= 3
    #define LOG_WARN(...) LOG(::Logging::WARN, __VA_ARGS__)
    #define LOGS_WARN(...) LOGS(::Logging::WARN, __VA_ARGS__)
#else
    #define LOG_WARN(...) CBC_LOG_DISABLED(__VA_ARGS__)
    #define LOGS_WARN(...) CBC_LOG_DISABLED(__VA_ARGS__)
#endif
#if CBC_ENGINE_LOG_LEVEL >= 2
    #define LOG_ERROR(...) LOG(::Logging::ERROR, __VA_ARGS__)
    #define LOGS_ERROR(...) LOGS(::Logging::ERROR, __VA_ARGS__)
#else
    #define LOG_ERROR(...) CBC_LOG_DISABLED(__VA_ARGS__)
    #define LOGS_ERROR(...) CBC_LOG_DISABLED(__VA_ARGS__)
#endif
#if CBC_ENGINE_LOG_LEVEL >= 1
    #define LOG_FATAL(...) LOG(::Logging::FATAL, __VA_ARGS__)
    #define LOGS_FATAL(...) LOGS(::Logging::FATAL, __VA_ARGS__)
#else
    #define LOG_FATAL(...) CBC_LOG_DISABLED(__VA_ARGS__)
    #define LOGS_FATAL(...) CBC_LOG_DISABLED(__VA_ARGS__)
#endif

template <typename Out, typename Message, typename... Args>
inline void Write(Out& output, Message const& message, Args const&... args)
{
    if constexpr (sizeof...(Args) == 0 && std::is_invocable_v<Message const&, Out&>) {
        message(output);
    } else {
        output.PrintLn(message, args...);
    }
}

enum Level : int {
    NONE,
    FATAL,
    ERROR,
    WARN,
    INFO,
    DEBUG,
    TRACE,
    BLOCK,
    COUNT
};

class Logger {
public:
    Logger(Stream::Output* output, Level level = Level::NONE);
    Logger(Level level = Level::NONE);
    Stream::Output& Stream(Level level);
    void SetStream(Stream::Output* stream);
    void SetLogLevel(Level level);
    Level GetLogLevel();

    template <typename F> inline void Log(Level level, F const& logger)
    {
        if (GetLogLevel() >= level) {
            logger(*byLevel[(int)level]);
        }
    }

private:
    Stream::Output* output;
    Stream::Output* byLevel[(uint32_t)Level::COUNT];
    Stream::Descripted descriptedByLevel[(uint32_t)Level::COUNT];
    Level level;
};

} // namespace Logging
