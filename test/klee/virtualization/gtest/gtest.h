// KLEE-world gtest replacement
#pragma once
#define CBC_KLEE 1
#include <klee_test.h>

#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace testing {
class Test {
public:
    virtual ~Test() = default;
    virtual void SetUp() {}
    virtual void TearDown() {}
    virtual void TestBody() {}
};
class AssertionResult {
public:
    explicit AssertionResult(bool success) : success(success) {}
    explicit operator bool() const { return success; }
    template <class T> AssertionResult& operator<<(const T&) { return *this; }
private:
    bool success;
};
inline AssertionResult AssertionSuccess() { return AssertionResult(true); }
inline AssertionResult AssertionFailure() { return AssertionResult(false); }

inline std::vector<std::unique_ptr<Test>>& RegisteredTests()
{
    static std::vector<std::unique_ptr<Test>> tests;
    return tests;
}

inline int RunAllTests()
{
    for (const std::unique_ptr<Test>& test : RegisteredTests()) {
        test->SetUp();
        test->TestBody();
        test->TearDown();
    }
    return 0;
}
}

namespace klee_test {

inline void Check(bool condition, const char* message, int line)
{
    if (!condition) klee_report_error(__FILE__, line, message, "contract.err");
}

inline uint64_t MakeSymbolic(const char* name)
{
    uint64_t value = 0;
    klee_make_symbolic(&value, sizeof(value), name);
    return value;
}

class KleeTestCase : public testing::Test {
public:
    KleeTestCase(const char* suite_name, const char* test_name)
        : klee_prefix(std::string(suite_name) + "." + test_name + ".")
    {
    }
    void TestBody() final { Body(); }

protected:
    uint64_t BindArg(size_t index)
    {
        const std::string full_name = klee_prefix + std::to_string(index);
        return MakeSymbolic(full_name.c_str());
    }

private:
    virtual void Body() = 0;
    const std::string klee_prefix;
};

template <class Case>
inline bool RegisterCase()
{
    testing::RegisteredTests().emplace_back(new Case);
    return true;
}

} // namespace klee_test

#define EXPECT_TRUE(value) klee_test::Check(static_cast<bool>(value), "EXPECT_TRUE failed", __LINE__)
#define EXPECT_EQ(actual, expected) klee_test::Check((actual) == (expected), "EXPECT_EQ failed", __LINE__)
