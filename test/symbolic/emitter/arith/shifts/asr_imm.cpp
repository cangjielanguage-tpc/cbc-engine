#include "wrapping_shifts_common.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000000},
    {0x0000000000000000, 0x0100000000000000},
    {0x8000000080000003, 0x0100000000000041},
    {0xfffffffffffffff0, 0x0000000000000002},
)

WRAP_SHIFT_IMM_CASE(ASR, Asr, Asr32,  W32, 32, u32);
WRAP_SHIFT_IMM_CASE(ASR, Asr, Asr64,  W64, 64, u64);

} // namespace Emitter
} // namespace Cbc
