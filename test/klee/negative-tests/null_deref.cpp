#include <gtest/gtest.h>
#include "../headers/klee_test.h"

SUITE_NAME(EmitTest)
SUITE_INPUT()

static uint64_t Defect(uint64_t x)
{
    uint64_t temporal = 0;
    uint64_t* p = &temporal;
    if ((x & UINT64(1)) != 0) {
        p = nullptr;
    }
    *p = x;
    return 0;
}

GENERIC_TEST(NullDereference, x)
{
    (void)Defect(x);
}
