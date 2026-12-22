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

CHECKED_SHIFT_REG_CASE(CLSR, Rsh, Clsr8,   W8,  8,  "clsr.8",  u32);
CHECKED_SHIFT_REG_CASE(CLSR, Rsh, Clsr16,  W16, 16, "clsr.16", u32);
CHECKED_SHIFT_REG_CASE(CLSR, Rsh, Clsr32,  W32, 32, "clsr.32", u32);
CHECKED_SHIFT_REG_CASE(CLSR, Rsh, Clsr64,  W64, 64, "clsr.64", u64);

} // namespace Emitter
} // namespace Cbc
