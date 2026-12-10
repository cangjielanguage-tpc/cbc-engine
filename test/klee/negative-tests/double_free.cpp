#include <gtest/gtest.h>
#include "../headers/klee_test.h"

SUITE_NAME(EmitTest)
SUITE_INPUT()

static uint64_t Defect(uint64_t x)
{
    uint64_t* p = new uint64_t{x};
    if ((x & UINT64(1)) != 0) {
        delete p;
    }
    delete p;
    return x;
}

GENERIC_TEST(DoubleFree, x)
{
    (void)Defect(x);
}
