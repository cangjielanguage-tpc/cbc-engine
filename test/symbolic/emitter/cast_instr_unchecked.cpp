// Kleefication of test/emit_test_advanced.cpp (rewrite-plan.md row #21, MERGED COMMIT ORDER step 19):
// the `EmitTest/Cast_IntToInt` rows -- the unchecked `cast` instruction through emitter + interpreter
// -- verified against the same hand-written plain-C cast chains as the function-level predecessor
// test/symbolic/interpreter/casts_unchecked.cpp (interpreter/casts.h is never used as its own oracle).
// The FP rows of EmitTest (Cast_IntToFloat and friends) stay in test/emit_test_advanced.cpp.
//
// One GENERIC_TEST per int->int pair of `UncheckedCasts` (cbc/isa_rt.h, 13 pairs), one symbolic
// uint64_t word `x` each. The instruction path is branch-free on the value: the concrete pair is
// encoded into the opcode at emit time and dispatched through the cast function table at run time,
// so KLEE proves the identity over the whole 64-bit domain and generates a single corpus row per
// pair. What the instruction layer adds over the function-level test is the cast opcode encode/
// decode dispatch plus the full result transport (the interpreter stores the widened target value
// in `u64` -- PrimAs reads the source view out of that same word, which is exactly what the oracle's
// 32-bit source narrowing models). The SUITE_INPUT table seeds the ordinary-build regression with
// the classic truncation/sign-extension boundaries (the same shared row set as casts_unchecked.cpp,
// legal for every pair-case since every oracle is total on uint64_t -- no Assume).

#include "../../emit_test_common.h"
#include "../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000},
    {0x000000000000007f},
    {0x0000000000000080},
    {0x00000000000000ff},
    {0x0000000000000100},
    {0x0000000000007fff},
    {0x0000000000008000},
    {0x000000000000ffff},
    {0x0000000000010000},
    {0x0000000012345678},
    {0x000000007fffffff},
    {0x0000000080000000},
    {0x00000000ffffffff},
    {0x0000000100000000},
    {0x123456789abcdef0},
    {0xffffffffffffff80},
    {0xffffffffffff8000},
    {0xffffffffffffffff},
)

// One test per int->int pair of UncheckedCasts, in table order: the (from, to) pair is concrete, the
// input word is symbolic. ORACLE is a hand-written plain-C cast chain: narrow the word to the source
// type, then to the target type, then read the result back as uint64_t (the interpreter stores the
// result in `u64`): sign-extended targets go via int64_t (e.g. `(uint64_t)(int64_t)(int8_t)src`),
// zero-extended targets via the unsigned target type itself. TEXT pins the constant disassembly
// (cast <pair> IR1 IR1, ret at 0x003) the original rows asserted.
#define UNCHECKED_CAST_CASE(NAME, FROM, TO, TEXT, ORACLE)                                                          \
    GENERIC_TEST(NAME, x)                                                                                          \
    {                                                                                                              \
        Emitter e;                                                                                                 \
        e.Cast(CastOp::Make(CastType::FROM, CastType::TO), IReg::IR1, IReg::IR1);                                  \
        e.Ret();                                                                                                   \
        auto code = e.Build(heap);                                                                                 \
        CHECK_DISASM(code, "0x000: cast " TEXT " IR1 IR1", "0x003: ret");                                          \
        EXPECT_EQ(Interpret(code, U64(x), U64(0)).u64, (ORACLE));                                                  \
    }

// from I32
UNCHECKED_CAST_CASE(FromI32ToI8, I32, I8, "I32->I8", static_cast<uint64_t>(static_cast<int64_t>(INT8(INT32(x)))))
UNCHECKED_CAST_CASE(FromI32ToU8, I32, U8, "I32->U8", static_cast<uint64_t>(UINT8(INT32(x))))
UNCHECKED_CAST_CASE(FromI32ToI16, I32, I16, "I32->I16", static_cast<uint64_t>(static_cast<int64_t>(INT16(INT32(x)))))
UNCHECKED_CAST_CASE(FromI32ToU16, I32, U16, "I32->U16", static_cast<uint64_t>(UINT16(INT32(x))))
UNCHECKED_CAST_CASE(FromI32ToI64, I32, I64, "I32->I64", static_cast<uint64_t>(INT64(INT32(x))))

// from U32
UNCHECKED_CAST_CASE(FromU32ToI8, U32, I8, "U32->I8", static_cast<uint64_t>(static_cast<int64_t>(INT8(UINT32(x)))))
UNCHECKED_CAST_CASE(FromU32ToU8, U32, U8, "U32->U8", static_cast<uint64_t>(UINT8(UINT32(x))))
UNCHECKED_CAST_CASE(FromU32ToI16, U32, I16, "U32->I16", static_cast<uint64_t>(static_cast<int64_t>(INT16(UINT32(x)))))
UNCHECKED_CAST_CASE(FromU32ToU16, U32, U16, "U32->U16", static_cast<uint64_t>(UINT16(UINT32(x))))
UNCHECKED_CAST_CASE(FromU32ToI64, U32, I64, "U32->I64", static_cast<uint64_t>(UINT32(x)))

// from I64/U64 (narrowing to I32/U32; both 64-bit sources share the I32 oracle -- narrowing to a
// signed type consumes only the low 32 bits and forgets the source signedness)
UNCHECKED_CAST_CASE(FromI64ToI32, I64, I32, "I64->I32", static_cast<uint64_t>(static_cast<int64_t>(INT32(x))))
UNCHECKED_CAST_CASE(FromU64ToI32, U64, I32, "U64->I32", static_cast<uint64_t>(static_cast<int64_t>(INT32(x))))
UNCHECKED_CAST_CASE(FromU64ToU32, U64, U32, "U64->U32", static_cast<uint64_t>(UINT32(x)))

} // namespace Emitter
} // namespace Cbc
