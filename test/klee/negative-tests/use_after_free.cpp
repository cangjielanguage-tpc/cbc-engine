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
    return *p;
}

GENERIC_TEST(UseAfterFree, x)
{
    (void)Defect(x);
}
