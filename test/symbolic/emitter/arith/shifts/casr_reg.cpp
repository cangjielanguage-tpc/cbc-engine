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

CHECKED_SHIFT_REG_CASE(CASR, Ash, Casr8,   W8,  8,  "casr.8",  u32);
CHECKED_SHIFT_REG_CASE(CASR, Ash, Casr16,  W16, 16, "casr.16", u32);
CHECKED_SHIFT_REG_CASE(CASR, Ash, Casr32,  W32, 32, "casr.32", u32);
CHECKED_SHIFT_REG_CASE(CASR, Ash, Casr64,  W64, 64, "casr.64", u64);

} // namespace Emitter
} // namespace Cbc
