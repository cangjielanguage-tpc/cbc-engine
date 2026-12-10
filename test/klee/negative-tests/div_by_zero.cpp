#include <gtest/gtest.h>
#include "../headers/klee_test.h"

SUITE_NAME(EmitTest)
SUITE_INPUT()

static uint64_t Defect(uint64_t x)
{
    return UINT64(42) / (x % 7);
}

GENERIC_TEST(DivideByZero, x)
{
    (void)Defect(x);
}
