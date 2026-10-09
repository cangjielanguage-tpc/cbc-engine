#include "utils/options.h"
#include "utils/assertion.h"
#include "utils/logger.h"
#include "utils/ostream.h"
#include "utils/span.h"

#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string_view>

namespace Options {

Stream::Descripted warn(Stream::cerr, "[WARNING] ");

void PrintError(std::string_view prefix, std::string_view str) { warn << prefix << " " << str << Stream::endl; };

bool SetLogLevelValue(Options::Table const&, Options::Option const& option, std::string_view value)
{
    auto loc = reinterpret_cast<Logging::Logger*>(option.location);

    struct Matcher {
        char const* str;
        Logging::Level level;
    };

    Matcher matchers[] = {
        { "none", Logging::Level::NONE },   { "fatal", Logging::Level::FATAL }, { "error", Logging::Level::ERROR },
        { "warn", Logging::Level::WARN },   { "info", Logging::Level::INFO },   { "debug", Logging::Level::DEBUG },
        { "trace", Logging::Level::TRACE },
    };

    for (auto& m : matchers) {
        if (value == m.str) {
            loc->SetLogLevel(m.level);
            return true;
        }
    }

    return false;
}

bool SetBoolValue(Options::Table const&, Options::Option const& option, std::string_view value)
{
    if (value == "true" || value == "1") {
        *(bool*)option.location = true;
        return true;
    } else if (value == "false" || value == "0") {
        *(bool*)option.location = false;
        return true;
    } else {
        return false;
    }
}

// TODO: remove after tests
bool SetBoolValueTrue(Options::Table const&, Options::Option const& option, std::string_view value)
{
    if (value == "true" || value == "1") {
        *(bool*)option.location = true;
        return true;
    } else if (value == "false" || value == "0") {
        *(bool*)option.location = false;
        return true;
    } else {
        return true;
    }
}

bool SetIntValue(Options::Table const&, Options::Option const& option, std::string_view value)
{
    char str[32];

    if (value.length() == 0 || value.length() >= sizeof(str)) {
        return false;
    }

    ASSERT(value.length() < sizeof(str));
    str[value.length()] = 0;
    memcpy(str, value.data(), value.size());

    char* endptr;
    errno = 0;
    long long parsedVal = std::strtoll(str, &endptr, 10);

    // out of range, invalid input, junk characters
    if (errno == ERANGE || endptr == str || *endptr != 0) {
        return false;
    }

    *(int64_t*)option.location = parsedVal;

    return true;
}

bool SetStringValue(Options::Table const&, Options::Option const& option, std::string_view value)
{
    *(std::string*)(option.location) = value;
    return true;
}

bool SetAllLogLevels(Table const& t, Option const&, std::string_view value)
{
    for (size_t i = 0; i < t.Size(); ++i) {
        auto& opt = t[i];
        if (opt.setter == &SetAllLogLevels) {
            continue;
        }
        if (opt.setter == &SetLogLevelValue) {
            if (!SetLogLevelValue(t, opt, value)) {
                return false;
            }
        }
    }
    return true;
}

Table::Status Table::Set(std::string_view key, std::string_view value) const
{
    for (size_t i = 0; i < size_; ++i) {
        if (options_[i].name == key) {
            if (!options_[i].setter(*this, options_[i], value)) {
                return Status::INVALID_OPTION;
            }
            return Status::OK;
        }
    }
    return Status::UNKNOWN_OPTION;
}

namespace {

struct KeyVal {
    std::string_view key;
    std::string_view val;
    std::string_view whole;
};

void ParseKeyVal(Utils::Vector<KeyVal>& parsedOpts, std::string_view kv)
{
    size_t eqPos = kv.find('=');
    if (eqPos != std::string::npos && eqPos + 1 < kv.size()) {
        auto key = kv.substr(0, eqPos);
        auto val = kv.substr(eqPos + 1);
        parsedOpts.EmplaceBack(KeyVal { key, val, kv });
    } else {
        PrintError("invalid option format", kv);
    }
};

void SetOptions(Utils::Span<KeyVal const> parsedOpts, const Table& opts)
{
    for (auto& parsedOpt : parsedOpts) {
        switch (opts.Set(parsedOpt.key, parsedOpt.val)) {
            case Table::Status::INVALID_OPTION: PrintError("invalid option", parsedOpt.whole); break;
            case Table::Status::UNKNOWN_OPTION: PrintError("unknown option", parsedOpt.whole); break;
            default:                            continue;
        }
    }
}

} // namespace

void Table::ParseAndSet(int size, const char* const* optStr) const
{
    if (optStr == nullptr) {
        return;
    }

    Utils::Vector<KeyVal> parsedOpts;
    for (size_t i = 0; i < size; ++i) {
        ParseKeyVal(parsedOpts, optStr[i]);
    }

    SetOptions(parsedOpts, *this);
}

void InitFromString(std::string_view optStr, const Table& opts)
{
    Utils::Vector<KeyVal> parsedOpts;

    size_t start = 0;
    size_t end   = 0;
    while ((end = optStr.find(' ', start)) != std::string_view::npos) {
        if (end > start) {
            ParseKeyVal(parsedOpts, optStr.substr(start, end - start));
        }
        start = end + 1;
    }

    if (start < optStr.size()) {
        ParseKeyVal(parsedOpts, optStr.substr(start));
    }

    SetOptions(parsedOpts, opts);
}

void AddTable(Table** head, Table* t)
{
    t->next = *head;
    *head = t;
}

Table::Status SetOption(Table* head, std::string_view key, std::string_view value)
{
    for (auto t = head; t; t = t->next) {
        auto status = t->Set(key, value);
        if (status != Table::Status::UNKNOWN_OPTION) {
            return status;
        }
    }
    return Table::Status::UNKNOWN_OPTION;
}

} // namespace Options
