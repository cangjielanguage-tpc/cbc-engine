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
    {0x80ffffffffffffff, 0x0000000000000001},
)

SAT_SHIFT_REG_CASE(SULSR, Sulsr, Sulsr8,  W8,  8,  "sulsr.8",   u32);
SAT_SHIFT_REG_CASE(SULSR, Sulsr, Sulsr16, W16, 16, "sulsr.16", u32);
SAT_SHIFT_REG_CASE(SULSR, Sulsr, Sulsr32, W32, 32, "sulsr.32", u32);
SAT_SHIFT_REG_CASE(SULSR, Sulsr, Sulsr64, W64, 64, "sulsr.64", u64);

} // namespace Emitter
} // namespace Cbc
