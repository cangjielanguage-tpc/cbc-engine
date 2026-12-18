#include <gtest/gtest.h>
#include "interpreter/casts.h"
#include "../../klee/headers/klee_test.h"

class CastsUncheckedSuite : public testing::Test {};

SUITE_NAME(CastsUncheckedSuite)

SUITE_INPUT(
    {0x0000000000000000},
)

namespace {

using Interpretation::CastOp;
using Interpretation::CastType;
using Interpretation::Value::Primitive;

#define UNCHECKED_CAST_CASE(FROM, TO, EXPECTED)                            \
    GENERIC_TEST(From##FROM##To##TO, x)                                    \
    {                                                                      \
        const Primitive in { .u64 = x };                                   \
        const auto op = CastOp::Make(CastType::FROM, CastType::TO);        \
        EXPECT_EQ(Interpretation::CastPrim(op, in).u64, UINT64(EXPECTED)); \
    }

UNCHECKED_CAST_CASE(I32, I8 , INT8(x))
UNCHECKED_CAST_CASE(I32, U8 , UINT8(x))
UNCHECKED_CAST_CASE(I32, I16, INT16(x))
UNCHECKED_CAST_CASE(I32, U16, UINT16(x))
UNCHECKED_CAST_CASE(I32, I64, INT32(x))

UNCHECKED_CAST_CASE(U32, I8 , INT8(x))
UNCHECKED_CAST_CASE(U32, U8 , UINT8(x))
UNCHECKED_CAST_CASE(U32, I16, INT16(x))
UNCHECKED_CAST_CASE(U32, U16, UINT16(x))
UNCHECKED_CAST_CASE(U32, I64, UINT32(x))

UNCHECKED_CAST_CASE(I64, I32, INT32(x))
UNCHECKED_CAST_CASE(U64, I32, INT32(x))
UNCHECKED_CAST_CASE(U64, U32, UINT32(x))

} // namespace
