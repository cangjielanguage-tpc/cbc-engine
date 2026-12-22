#include "wrapping_shifts_common.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000000},
    {0x8000000080000003, 0x0000000000000041},
)

WRAP_SHIFT_REG_CASE(LSL, Lsl, Lsl32,  W32, 32, "lsl.32",  u32);
WRAP_SHIFT_REG_CASE(LSL, Lsl, Lsl64,  W64, 64, "lsl.64",  u64);

} // namespace Emitter
} // namespace Cbc
