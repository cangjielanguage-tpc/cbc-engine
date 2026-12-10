#include <gtest/gtest.h>
#include "../headers/klee_test.h"

SUITE_NAME(EmitTest)
SUITE_INPUT()

static uint64_t Defect(uint64_t x)
{
    return x << ((x & UINT64(1)) * 64);
}

GENERIC_TEST(InvalidShift, x)
{
    (void)Defect(x);
}
