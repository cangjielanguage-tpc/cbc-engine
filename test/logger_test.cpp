#include "engine/engine.h"
#include "engine/resolving_output.h"
#include "utils/logger.h"
#include <gtest/gtest.h>

TEST(LoggerMacros, DisabledRuntimeDoesNotEvaluateArguments)
{
    Stream::StringBuffer buffer;
    Logging::Logger logger(&buffer, Logging::NONE);
    int evaluations = 0;
    LOG_INFO(logger, "{}", ++evaluations);
    LOG_INFO(logger, [value = ++evaluations](Stream::Output& output) { output << value; });
    LOGS_ERROR(logger, (++evaluations, *static_cast<Engine::Session*>(nullptr)), "{}", ++evaluations);
    EXPECT_EQ(evaluations, 0);
    EXPECT_TRUE(buffer.ToString().empty());
}

TEST(LoggerMacros, FormattedMessagesAndCallbacks)
{
    Stream::StringBuffer buffer;
    Logging::Logger logger(&buffer, Logging::TRACE);
    int evaluations = 0;
    auto getLogger  = [&]() -> Logging::Logger& {
        ++evaluations;
        return logger;
    };
    if (true)
        LOG_INFO(getLogger(), "value={}", 7);
    else
        ADD_FAILURE();
    LOG_INFO(logger, [first = 3, second = 4](Stream::Output& output) { output << first << second; });
#if CBC_ENGINE_LOG_LEVEL >= 4
    EXPECT_EQ(evaluations, 1);
    EXPECT_EQ(buffer.ToString(), "[INFO] value=7\n[INFO] 34");
#else
    EXPECT_EQ(evaluations, 0);
    EXPECT_TRUE(buffer.ToString().empty());
#endif
}

TEST(LoggerMacros, ResolvingCallbacksAreLazy)
{
    Stream::StringBuffer buffer;
    Logging::Logger logger(&buffer, Logging::TRACE);
    Engine::Loader loader;
    Engine::Session session(loader.Build());
    int evaluations = 0;
    LOGS_ERROR(logger, (++evaluations, session), "value={}", 7);
    LOGS_ERROR(logger, session, [](Stream::ResolvingOutput& output) { output << "callback"; });
#if CBC_ENGINE_LOG_LEVEL >= 2
    EXPECT_EQ(evaluations, 1);
    EXPECT_NE(buffer.ToString().find("value=7"), std::string::npos);
    EXPECT_NE(buffer.ToString().find("callback"), std::string::npos);
#else
    EXPECT_EQ(evaluations, 0);
    EXPECT_TRUE(buffer.ToString().empty());
#endif
}

TEST(LoggerMacros, CompileDisabledArgumentsNeedNotExist)
{
#if CBC_ENGINE_LOG_LEVEL < 6
    LOG_TRACE(undefinedLogger, undefinedMessage, undefinedValue);
    LOGS_TRACE(undefinedLogger, undefinedSession, undefinedMessage);
#endif
#if CBC_ENGINE_LOG_LEVEL == 0
    LOG_FATAL(undefinedLogger, undefinedMessage);
    LOG_ERROR(undefinedLogger, undefinedMessage);
    LOG_WARN(undefinedLogger, undefinedMessage);
    LOG_INFO(undefinedLogger, undefinedMessage);
    LOG_DEBUG(undefinedLogger, undefinedMessage);
    LOGS_FATAL(undefinedLogger, undefinedSession, undefinedMessage);
#endif
    SUCCEED();
}
