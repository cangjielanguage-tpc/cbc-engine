// Kleefication of test/float16_test.cpp (rewrite-plan.md row #20, MERGED COMMIT ORDER step 18):
// Float16EmitTest.Float16RegisterAndMemoryTransport -- F16 bits travel as an integer pattern through
// the register file and a record slot: i2f/f2i move the whole 64-bit primitive between the register
// files, st.rec.f16/ld.rec.f16 are memcpy specializations of the two value bytes
// (MemoryLocation::Store/Load<Utils::Float16>), and bfxz extracts bits [0, 16). No FP arithmetic or
// FP conversion touches the value on any step, so the symbolic bits never become a float (symbolic
// FP is forbidden per the KLEE README limitations -- here it never occurs) and the whole 16-bit
// domain is verified in a single straight-line path.
//
// The mock interpreter seeds registers with PRNG garbage, but every register read is either an
// Interpret input (IR1 = memory pointer, IR2 = pattern) or written by the bytecode before use
// (FR0/FR1), so the arith/mov.cpp INITIAL[] machinery is not needed. The 0xdeadbeef00000000 high
// half of IR2 mirrors the original: the transport must deliver only the low 16 bits.
//
// The SUITE_INPUT rows keep the original's 9 fixed samples (+0/-0, smallest subnormal, -1.5, max
// finite, +/-inf, quiet/signaling NaNs) as ordinary-build regression rows; KLEE generates a witness
// for the rest of the 16-bit domain. The identity oracle plus the guard-byte compares (0xa5/0x5a
// around the two-byte slot at offset 1) are exactly the original's expectations.

#include <array>

#include "../../emit_test_common.h"
#include "../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000}, // +0.0
    {0x0000000000008000}, // -0.0
    {0x0000000000000001}, // 0x1p-24, the smallest subnormal
    {0x000000000000be00}, // -1.5
    {0x0000000000007bff}, // 65504.0, the max finite
    {0x0000000000007c00}, // +inf
    {0x000000000000fc00}, // -inf
    {0x0000000000007e55}, // quiet NaN
    {0x000000000000fd55}, // negative signaling NaN
)

// One half round trip: register -> record slot -> register, bit-preserving at every step
GENERIC_TEST(Float16RegisterAndMemoryTransport, bits)
{
    klee_test::Assume(bits <= 0xffff);
    Emitter e;
    e.Mov(FReg::FR0, IReg::IR2);                 // the pattern enters the FP register file as raw bits
    e.Mov(FReg::FR1, FReg::FR0);
    e.FMovI16(FReg::FR0, Utils::Float16 { 42 }); // overwrite the input so the reload must supply the result
    e.StoreRec(StoreAccessKind::ST_F16, FReg::FR1, IReg::IR1, 1);
    e.LoadRec(LoadAccessKind::LD_F16, FReg::FR0, IReg::IR1, 1);
    e.Mov(IReg::IR1, FReg::FR0);
    e.BFXZ(IReg::IR1, IReg::IR1, 0, 16);         // extract the F16 bits from the register value
    e.Ret();
    auto code = e.Build(heap);
    CHECK_DISASM(
        code,
        "0x000: i2f FR0 IR2",
        "0x002: fmov FR1 FR0",
        "0x004: fmovi.16 FR0 bits=0x5140",
        "0x008: st.rec.f16 FR1 [IR1 0x1]",
        "0x00c: ld.rec.f16 FR0 [IR1 0x1]",
        "0x010: f2i IR1 FR0",
        "0x012: bfxz IR1 IR1 0x0 0x10",
        "0x016: ret"
    );

    // the half at offset 1 overwrites bytes 1-2; 0x55/0xaa detect a missing store, the outer
    // 0xa5/0x5a bytes catch writes beyond the two-byte value
    std::array<uint8_t, 4> memory { 0xa5, 0x55, 0xaa, 0x5a };
    auto result =
        Interpret(code, U64(reinterpret_cast<uintptr_t>(memory.data())), U64(0xdeadbeef00000000ULL | bits));
    EXPECT_EQ(result.u64, bits);
    EXPECT_EQ(memory[0], 0xa5);
    EXPECT_EQ(memory[3], 0x5a);
}

} // namespace Emitter
} // namespace Cbc
