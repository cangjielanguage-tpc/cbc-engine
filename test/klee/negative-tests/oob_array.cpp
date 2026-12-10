#include <gtest/gtest.h>
#include "../headers/klee_test.h"

SUITE_NAME(EmitTest)
SUITE_INPUT()

static uint64_t arr[4];

static uint64_t Defect(uint64_t x)
{
    arr[x & UINT64(7)] = x;
    return arr[0];
}

GENERIC_TEST(OutOfBoundsAccess, x)
{
    (void)Defect(x);
}
