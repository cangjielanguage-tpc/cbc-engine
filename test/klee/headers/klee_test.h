#pragma once
// DSL for writing test/symbolic/*.cpp tests
//   - runnable under KLEE model checking framework (CBC_KLEE == 1)
//   - runnable under gtest as ordinary sanitized tests with concrete inputs (CBC_KLEE == 0)

#include "klee_test_internal.h"

// Helpers, pretty-print
template <class T> constexpr uint8_t  UINT8(T value)  { return static_cast<uint8_t>(value); }
template <class T> constexpr uint16_t UINT16(T value) { return static_cast<uint16_t>(value); }
template <class T> constexpr uint32_t UINT32(T value) { return static_cast<uint32_t>(value); }
template <class T> constexpr uint64_t UINT64(T value) { return static_cast<uint64_t>(value); }
template <class T> constexpr int8_t   INT8(T value)   { return static_cast<int8_t>(value); }
template <class T> constexpr int16_t  INT16(T value)  { return static_cast<int16_t>(value); }
template <class T> constexpr int32_t  INT32(T value)  { return static_cast<int32_t>(value); }
template <class T> constexpr int64_t  INT64(T value)  { return static_cast<int64_t>(value); }

// Per-file suite declaration (used by gtest to group tests)
#define SUITE_NAME(suite)                                                                          \
    namespace {                                                                                    \
        CBC_SUITE_DECL(suite)                                                                      \
        const char* const CBC_SUITE_NAME_STR = #suite;                                             \
    }

// Per-file input table
//   used by gtest to run TEST_P
//   ignored by KLEE verification phase, KLEE generates data for this table
#define SUITE_INPUT(...) static constexpr auto CBC_SUITE_ROWS = klee_test::ConcatRows({__VA_ARGS__});

// GENERIC_TEST(name, x, y, ...) -- one test case, shared by both worlds
#define GENERIC_TEST(name, ...)                                                                    \
    class CBC_TEST_CASE_##name : public CBC_TEST_BASE {                                            \
    public:                                                                                        \
        KLEE_FOR_EACH(CBC_MEMBER_DECL_, , __VA_ARGS__)                                             \
        void Body() override;                                                                      \
        CBC_TEST_CTOR(CBC_TEST_CASE_##name, #name)                                                 \
        {                                                                                          \
            CBC_BIND(__VA_ARGS__)                                                                  \
        }                                                                                          \
    };                                                                                             \
    [[maybe_unused]] static const bool CBC_TEST_REG_##name =                                       \
        CBC_TEST_REGISTER(CBC_TEST_CASE_##name, #name);                                            \
    void CBC_TEST_CASE_##name::Body()


namespace klee_test {

inline void Assume(bool condition)
{
#ifdef CBC_KLEE
    klee_assume(condition);
#else
    ASSERT_TRUE(condition) << "Assume violation, semantic mismatch b/w test and input data";
#endif
}

} // namespace klee_test
