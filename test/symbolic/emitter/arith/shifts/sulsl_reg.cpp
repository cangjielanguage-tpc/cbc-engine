#include "saturating_shifts_common.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000000},
    {0x0000000000000000, 0x0000000000000008},
    {0x0000000000000000, 0x0000000000000010},
    {0x0000000000000000, 0x0000000000000020},
    {0x0000000000000000, 0x0000000000000040},
    {0x0000000000000000, 0x8000000000000000},
)

SAT_SHIFT_REG_CASE(SULSL, Sulsl, Sulsl8,  W8,  8,  "sulsl.8", u32);
SAT_SHIFT_REG_CASE(SULSL, Sulsl, Sulsl16, W16, 16, "sulsl.16",u32);
SAT_SHIFT_REG_CASE(SULSL, Sulsl, Sulsl32, W32, 32, "sulsl.32",u32);
SAT_SHIFT_REG_CASE(SULSL, Sulsl, Sulsl64, W64, 64, "sulsl.64",u64);

} // namespace Emitter
} // namespace Cbc
