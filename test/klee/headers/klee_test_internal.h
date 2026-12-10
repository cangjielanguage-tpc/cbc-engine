#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#ifdef CBC_KLEE
extern "C" void klee_make_symbolic(void* address, size_t size, const char* name);
extern "C" void klee_assume(std::uintptr_t condition);
extern "C" [[noreturn]] void klee_report_error(const char* file, int line, const char* message, const char* suffix);
#else
#include <gtest/gtest.h>
#endif

namespace klee_test {

inline std::string FileStem(const char* path)
{
    std::string s = path;
    const size_t slash = s.find_last_of("/\\");
    if (slash != std::string::npos) {
        s.erase(0, slash + 1);
    }
    const size_t dot = s.find_last_of('.');
    if (dot != std::string::npos) {
        s.erase(dot);
    }
    return s;
}

struct KleeInputRow {
    uint64_t x = 0;
    uint64_t y = 0;
    uint64_t z = 0;
};

template <size_t N>
constexpr std::array<KleeInputRow, N> ConcatRows(const KleeInputRow (&rows)[N])
{
    std::array<KleeInputRow, N> result{};
    for (size_t i = 0; i < N; ++i) {
        result[i] = rows[i];
    }
    return result;
}

constexpr std::array<KleeInputRow, 0> ConcatRows(std::nullptr_t = nullptr) { return {}; }

inline uint64_t RowField(const KleeInputRow& row, size_t index)
{
    const std::array<uint64_t, 3> fields{row.x, row.y, row.z};
    return fields.at(index);
}

} // namespace klee_test


// Variadic expansion over operand name lists: used by GENERIC_TEST (ordinary
// world) and by the shim's GENERIC_TEST macro (KLEE world)
#define KLEE_FE_0(W, P)
#define KLEE_FE_1(W, P, A) W(P, A)
#define KLEE_FE_2(W, P, A, ...) W(P, A) KLEE_FE_1(W, P, __VA_ARGS__)
#define KLEE_FE_3(W, P, A, ...) W(P, A) KLEE_FE_2(W, P, __VA_ARGS__)
#define KLEE_FE_N(_0, _1, _2, _3, N, ...) KLEE_FE_##N
#define KLEE_FOR_EACH(W, P, ...) KLEE_FE_N(__VA_ARGS__, 4, 3, 2, 1, 0)(W, P, __VA_ARGS__)

// GENERIC_TEST operand member declaration (one uint64_t per operand name).
#define CBC_MEMBER_DECL_(ignored, name) uint64_t name;

// GENERIC_TEST operand binding: one uint64_t member per operand (declared
// by CBC_MEMBER_DECL_), assigned by CBC_BIND in the case ctor. CBC_MAKE_VALUE
// (index) is supplied per world in klee_test.h (KLEE instantiates a named
// symbolic variable "<suite>.<test>.<index>", the ordinary build reads the
// INPUT row field by position); it resolves at expansion time.
#define CBC_BIND_0()
#define CBC_BIND_1(a)       a = CBC_MAKE_VALUE(0);
#define CBC_BIND_2(a, b)    CBC_BIND_1(a) b = CBC_MAKE_VALUE(1);
#define CBC_BIND_3(a, b, c) CBC_BIND_2(a, b) c = CBC_MAKE_VALUE(2);
#define CBC_BIND_N(_0, _1, _2, _3, N, ...) CBC_BIND_##N
#define CBC_BIND(...) CBC_BIND_N(__VA_ARGS__, 4, 3, 2, 1, 0)(__VA_ARGS__)

#ifdef CBC_KLEE

#define CBC_SUITE_DECL(suite)
#define CBC_MAKE_VALUE(index) BindArg(index)
#define CBC_TEST_BASE klee_test::KleeTestCase
#define CBC_TEST_CTOR(type, test_name) type() : klee_test::KleeTestCase(CBC_SUITE_NAME_STR, test_name)
#define CBC_TEST_REGISTER(type, test_name) klee_test::RegisterCase<type>()

#else


namespace klee_test {

template <class Case, size_t N>
inline bool RegisterRowTests(const char* suite_name, const char* file,
                             const char* test_name,
                             const std::array<KleeInputRow, N>& rows)
{
    const std::string test_suite = std::string(suite_name) + "/" + FileStem(file);
    for (size_t i = 0; i < N; ++i) {
        ::testing::RegisterTest(
            test_suite.c_str(),
            (std::string(test_name) + "/" + std::to_string(i)).c_str(),
            nullptr, nullptr, file, 0,
            [rows, i]() -> ::testing::Test* { return new Case(&rows[i]); });
    }
    return true;
}

} // namespace klee_test

#define CBC_SUITE_DECL(suite)                                                                      \
    struct CBC_SUITE_FIXTURE : suite {                                                             \
        const klee_test::KleeInputRow* cbc_row = nullptr;                                          \
        explicit CBC_SUITE_FIXTURE(const klee_test::KleeInputRow* row) : cbc_row(row) {}           \
        void TestBody() final { Body(); }                                                          \
                                                                                                   \
    private:                                                                                       \
        virtual void Body() = 0;                                                                   \
    };                                                                                             \
    const char* const CBC_SUITE_FILE = __FILE__;


#define CBC_TEST_BASE CBC_SUITE_FIXTURE
#define CBC_MAKE_VALUE(index) klee_test::RowField(*cbc_row, index)
#define CBC_TEST_CTOR(type, test_name) explicit type(const klee_test::KleeInputRow* row) : CBC_SUITE_FIXTURE(row)
#define CBC_TEST_REGISTER(type, test_name)                                                         \
    klee_test::RegisterRowTests<type>(CBC_SUITE_NAME_STR, CBC_SUITE_FILE, test_name, CBC_SUITE_ROWS)

#endif
