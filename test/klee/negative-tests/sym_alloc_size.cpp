#include <cassert>
#include <gtest/gtest.h>
#include <vector>

#include "../headers/klee_test.h"

SUITE_NAME(EmitTest)
SUITE_INPUT()

// A symbolic allocation size cannot be modelled: 
// KLEE aborts with "concretized symbolic size" error
static uint64_t Defect(uint64_t x)
{
    std::size_t n = x;
    if (n < 1 || n > 1000) {
        return 0;
    }
    std::vector<int> buf(n);
    if (n == 512) {
        buf.data()[10000] = 0x41414141;
    }
    return 0;
}

GENERIC_TEST(SymAllocSize, x)
{
    (void)Defect(x);
}
