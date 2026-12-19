// Kleefication of test/memaccess_test.cpp (rewrite-plan.md rows #18 + #19, MERGED COMMIT ORDER
// step 17): heap-object store-then-load truncation/sign-extension per access width (TestU8/TestI8/
// TestI16/TestU32/TestI32) and the two allocation round trips (TestAlloc/TestAlloc2).
//
// Every test allocates through the mock's NewObj path, which is input-independent: the thunk
// allocates a zeroed object of the type info's size and puts the reference into IR1, clobbering the
// incoming IR1 -- hence the Mov-save before NewObj, exactly as in the originals. The mock
// interpreter seeds all other registers with a PRNG pattern instead of zeros, so every test reads
// only registers the bytecode itself writes (the arith/mov.cpp INITIAL[] machinery is not needed
// here): the store source is the saved copy, the base is the NewObj reference, and the result
// register is written by the load before Ret.
//
// The access paths are branch-free for the integer kinds: MemoryLocation::Store* truncates the
// source register to the store width and MemoryLocation::Load writes the destination as a full .u64
// primitive, zero-extended (LD_U8/LD_32) or sign-extended (LD_S8/LD_S16/LD_S32TO64), so res.u64 is
// fully defined and each oracle is the width's extend(load(store(v))) identity -- the boundary
// payoff (128 -> -128, 0xffff -> -1, 0x80000000 -> INT32_MIN) falls out symbolically instead of
// being hand-picked rows. 7 tests x 1 path = 7 terminal states, far under the ~320 per-file budget.
//
// TestAlloc/TestAlloc2 mirror the originals' exact bytecode: a 64-bit value round trip through the
// object (the original's res.u32 == 2 row is subsumed by the full-width res.u64 == b) and the
// two-store/two-load sum compared against a + b. The originals pin no disasm text; CHECK_DISASM
// pins opcode/widths with the newobj type-info pointer interpolated (cf. emit_test_simple.cpp:846).
//
// Not taken from row #19's optional set -- all three stay as ordinary gtests in memaccess_test.cpp:
// TestFrame/TestStruct run fixed 42/34 round trips through concrete host buffers (no input-driven
// branch to symbolize), and Fallback's long-offset encoding switch is decided by the concrete
// offset 4096 (> imm12), not by input values; that encode shape is already pinned by the staying
// EmitTest.LoadStoreObj_LongOffsets gtest.

#include "../../emit_test_common.h"
#include "../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000},
    {0x000000000000004d},
    {0x000000000000005b},
    {0x0000000000000080},
    {0x000000000000ffff},
    {0x0000000000000080000000},
    {0x0000000000000002},
    {0x0000000000000000, 0x0000000000000000},
    {0x000000000000004d, 0x000000000000005b},
)

// st.8/16/32 truncate the source register to the width; ld.u8/ld.32 zero-extend and
// ld.s8/s16/s32to64 sign-extend the stored word back into a full .u64
static uint64_t U8Oracle(uint64_t v)  { return UINT8(v); }
static uint64_t I8Oracle(uint64_t v)  { return static_cast<uint64_t>(INT8(v)); }
static uint64_t I16Oracle(uint64_t v) { return static_cast<uint64_t>(INT16(v)); }
static uint64_t U32Oracle(uint64_t v) { return UINT32(v); }
static uint64_t I32Oracle(uint64_t v) { return static_cast<uint64_t>(INT32(v)); }

// One store of v into a fresh object and one load of the stored word back; the width pair decides
// both the truncation on store and the extension on load. Same bytecode shape as the deleted
// originals, minus their second store/load and the trailing add (arith/basic.cpp covers add).
#define WIDTH_CASE(NAME, STK, STK_MNEMONIC, LDK, LDK_MNEMONIC, ORACLE)                             \
    GENERIC_TEST(NAME, v)                                                                         \
    {                                                                                             \
        auto ti = NewTestTypeInfo(16);                                                            \
        Emitter e;                                                                                \
        e.Mov(IReg::IR11, IReg::IR1); /* save v: NewObj clobbers IR1 with the object reference */ \
        e.NewObj(ti);                                                                             \
        e.StoreObj(StoreAccessKind::STK, IReg::IR11, IReg::IR1, 8);                               \
        e.LoadObj(LoadAccessKind::LDK, IReg::IR1, IReg::IR1, 8);                                  \
        e.Ret();                                                                                  \
                                                                                                  \
        auto code = e.Build(heap);                                                                \
        CHECK_DISASM(                                                                             \
            code,                                                                                 \
            "0x000: mov IR11 IR1",                                                                \
            "0x002: newobj IR1, " + Hex(ti),                                                      \
            "0x00b: st." STK_MNEMONIC " IR11 [IR1 0x8]",                                          \
            "0x00f: ld." LDK_MNEMONIC " IR1 [IR1 0x8]",                                           \
            "0x013: ret"                                                                          \
        );                                                                                        \
                                                                                                  \
        auto res = Interpret(code, U64(v), U64(0));                                               \
        EXPECT_EQ(res.u64, ORACLE(v));                                                            \
    }

// ld.u8 zero-extends the stored byte: every v comes back as its low byte (128 -> 128, 255 -> 255)
WIDTH_CASE(TestU8, ST_8, "8", LD_U8, "u8", U8Oracle);
// ld.s8 sign-extends the stored byte: the 128 -> -128 boundary falls out symbolically
WIDTH_CASE(TestI8, ST_8, "8", LD_S8, "s8", I8Oracle);
// ld.s16 sign-extends the stored halfword: 0xffff -> -1
WIDTH_CASE(TestI16, ST_16, "16", LD_S16, "s16", I16Oracle);
// ld.32 zero-extends the stored word: 0x80000000 stays unsigned
WIDTH_CASE(TestU32, ST_32, "32", LD_32, "32", U32Oracle);
// ld.s32to64 sign-extends the stored word: 0x80000000 -> INT32_MIN
WIDTH_CASE(TestI32, ST_32, "32", LD_S32TO64, "s32to64", I32Oracle);

// a full 64-bit round trip through the freshly allocated object (original fixed row: b = 2)
GENERIC_TEST(TestAlloc, b)
{
    auto ti = NewTestTypeInfo(16);
    Emitter e;
    e.Mov(IReg::IR10, IReg::IR2);
    e.NewObj(ti);
    e.StoreObj(StoreAccessKind::ST_64, IReg::IR10, IReg::IR1, 8);
    e.LoadObj(LoadAccessKind::LD_64, IReg::IR1, IReg::IR1, 8);
    e.Ret();

    auto code = e.Build(heap);
    CHECK_DISASM(
        code,
        "0x000: mov IR10 IR2",
        "0x002: newobj IR1, " + Hex(ti),
        "0x00b: st.64 IR10 [IR1 0x8]",
        "0x00f: ld.64 IR1 [IR1 0x8]",
        "0x013: ret"
    );

    auto res = Interpret(code, U64(0), U64(b));
    EXPECT_EQ(res.u64, b);
}

// two stores at two offsets, two loads, add.64: the sum of the stored values is a + b
GENERIC_TEST(TestAlloc2, a, b)
{
    auto ti = NewTestTypeInfo(24);
    Emitter e;
    e.Mov(IReg::IR11, IReg::IR1);
    e.Mov(IReg::IR12, IReg::IR2);
    e.NewObj(ti);
    e.Mov(IReg::IR5, IReg::IR1);
    e.StoreObj(StoreAccessKind::ST_64, IReg::IR12, IReg::IR5, 8);
    e.StoreObj(StoreAccessKind::ST_64, IReg::IR11, IReg::IR5, 16);
    e.LoadObj(LoadAccessKind::LD_64, IReg::IR9, IReg::IR5, 8);
    e.LoadObj(LoadAccessKind::LD_64, IReg::IR10, IReg::IR5, 16);
    e.Add(Width::W64, IReg::IR1, IReg::IR9, IReg::IR10);
    e.Ret();

    auto code = e.Build(heap);
    CHECK_DISASM(
        code,
        "0x000: mov IR11 IR1",
        "0x002: mov IR12 IR2",
        "0x004: newobj IR1, " + Hex(ti),
        "0x00d: mov IR5 IR1",
        "0x00f: st.64 IR12 [IR5 0x8]",
        "0x013: st.64 IR11 [IR5 0x10]",
        "0x017: ld.64 IR9 [IR5 0x8]",
        "0x01b: ld.64 IR10 [IR5 0x10]",
        "0x01f: add.64 IR1 IR9 IR10",
        "0x022: ret"
    );

    auto res = Interpret(code, U64(a), U64(b));
    EXPECT_EQ(res.u64, a + b);
}

} // namespace Emitter
} // namespace Cbc
