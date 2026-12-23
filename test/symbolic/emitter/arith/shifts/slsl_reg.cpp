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
    {0x8000000000000000, 0x0000000000000040},
    {0xbffffffffffffff0, 0x000000000000003b},
    {0xffffffff80000000, 0x0000000000000020},
    {0xffffffffdffffff0, 0x000000000000001b},
    {0xffffffffffff8000, 0x0000000000000010},
    {0xffffffffffffbff0, 0x000000000000000b},
    {0xffffffffffffff80, 0x0000000000000008},
    {0xffffffffffffffdc, 0x0000000000000005},
)

SAT_SHIFT_REG_CASE(SLSL, Slsl, Slsl8,   W8,  8,  "slsl.8",  u32);
SAT_SHIFT_REG_CASE(SLSL, Slsl, Slsl16,  W16, 16, "slsl.16", u32);
SAT_SHIFT_REG_CASE(SLSL, Slsl, Slsl32,  W32, 32, "slsl.32", u32);
SAT_SHIFT_REG_CASE(SLSL, Slsl, Slsl64,  W64, 64, "slsl.64", u64);

} // namespace Emitter
} // namespace Cbc
