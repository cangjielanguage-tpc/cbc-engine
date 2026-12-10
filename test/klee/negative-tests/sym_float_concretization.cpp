#include <gtest/gtest.h>
#include "../headers/klee_test.h"

SUITE_NAME(EmitTest)
SUITE_INPUT()

// KLEE 3.3 has no symbolic floating-point solving: we treat that as an error
static uint64_t Defect(uint64_t)
{
    double ratio;
    klee_make_symbolic(&ratio, sizeof(ratio), "ratio");
    if (ratio > 0.5 && ratio < 0.6) {
        int* p = nullptr;
        *p = 42; // never explored: ratio was concretized before the branch
    }
    return 0;
}

GENERIC_TEST(SymFloatConcretization, x)
{
    (void)Defect(x);
}
