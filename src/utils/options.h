#pragma once

#include <cstddef>
#include <string_view>

namespace Options {

struct Table;

struct Option {
    std::string_view name;
    void* location;
    bool (*setter)(const Table&, const Option&, std::string_view value);
};

struct Table {
    template <size_t N> constexpr Table(Option const (&arr)[N]) : options_(arr), size_(N) {}

    const Option& operator[](size_t i) const { return options_[i]; }

    enum class Status {
        OK,
        UNKNOWN_OPTION,
        INVALID_OPTION
    };

    Status Set(std::string_view key, std::string_view value) const;
    void ParseAndSet(int size, const char* const* optStr) const;
    size_t Size() const { return size_; }


    Option const* options_;
    size_t size_;
    Table* next = nullptr;

    friend class Tables;
};

void InitFromString(std::string_view optStr, const Table& opts);

bool SetLogLevelValue(Table const&, Option const&, std::string_view value);
bool SetBoolValue(Table const&, Option const&, std::string_view value);
bool SetBoolValueTrue(Table const&, Option const&, std::string_view value);
bool SetIntValue(Table const&, Option const&, std::string_view value);
bool SetStringValue(Table const&, Option const&, std::string_view value);
bool SetAllLogLevels(Table const&, Option const&, std::string_view value);

// Routines for working with global instance of options.
Table::Status SetOption(Table* head, std::string_view key, std::string_view value);
void AddTable(Table** head, Table* t);

#define OPTIONS_CONSTRUCTOR __attribute__((constructor)) __attribute__((used))

} // namespace Options
