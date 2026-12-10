#include <gtest/gtest.h>
#include "../headers/klee_test.h"

SUITE_NAME(EmitTest)
SUITE_INPUT()

static int64_t Defect(uint64_t x, uint64_t y)
{
    return INT64(x) + INT64(y);
}

GENERIC_TEST(SignedOverflow, x, y)
{
    (void)Defect(x, y);
}
