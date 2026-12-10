#include <cstdint>
#include <gtest/gtest.h>

#include "../headers/klee_test.h"

SUITE_NAME(EmitTest)
SUITE_INPUT()

__attribute__((noinline))
static void Overwrite(const int* p, int v)
{
    *const_cast<int*>(p) = v;
}

static uint64_t Defect(uint64_t x)
{
    if (x == 0) {
        return 0;
    }
    static const int auth_level = 0;
    Overwrite(&auth_level, INT32(x));
    return 0;
}

GENERIC_TEST(ConstCastWrite, x)
{
    (void)Defect(x);
}
