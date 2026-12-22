#include "checked_shifts_common.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000000},
    {0x0000000000000000, 0x7fffffffffffffff},
    {0x0000000000000000, 0x8000000000000000},
)

CHECKED_SHIFT_REG_CASE(CLSL, Lsh, Clsl8,   W8,  8,  "clsl.8",  u32);
CHECKED_SHIFT_REG_CASE(CLSL, Lsh, Clsl16,  W16, 16, "clsl.16", u32);
CHECKED_SHIFT_REG_CASE(CLSL, Lsh, Clsl32,  W32, 32, "clsl.32", u32);
CHECKED_SHIFT_REG_CASE(CLSL, Lsh, Clsl64,  W64, 64, "clsl.64", u64);

} // namespace Emitter
} // namespace Cbc
