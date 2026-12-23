#include "wrapping_shifts_common.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000000},
    {0x0000000000000000, 0x0100000000000000},
    {0x8000000000000000, 0x0000000000000004},
    {0x8000000080000003, 0x0100000000000041},
)

WRAP_SHIFT_IMM_CASE(LSR, Lsr, Lsr32,  W32, 32, u32);
WRAP_SHIFT_IMM_CASE(LSR, Lsr, Lsr64,  W64, 64, u64);

} // namespace Emitter
} // namespace Cbc
