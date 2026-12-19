// Companion of obj/atomic.cpp (add-plan.md row #11, MERGED COMMIT ORDER step 20): the 20
// ATOMIC_FETCH_* handlers -- every (add/sub/and/or/xor) x (8/16/32/64) opcode the ISA defines.
// Split from atomic.cpp because the full op/width matrix doubles the file past the ~150-line
// budget; the state product stays 1 either way (all handlers are value-branch-free).
//
// Semantics come straight from the interpreter: interpretation_loop.cpp's ATOMIC_FETCH_CASE maps
// each opcode to AtomicFetch<uintN_t> with fetch_add/fetch_sub/fetch_and/fetch_or/fetch_xor on a
// std::atomic<T>, where the operand is static_cast<T>(src.u64) and dst receives the OLD value.
// So the oracle is the op applied to both operands truncated to the width, mod 2^W in memory --
// computed here as mask -> op -> mask in plain uint64 arithmetic (wrap on +,- is well defined and
// congruent with mod 2^W). The load-back proves the memory effect; the old-value return is pinned
// by FetchAddDst64 (same Put as the swap/CAS handlers, cf. atomic.cpp).
//
// Register discipline follows memaccess.cpp: NewObj clobbers IR1 with the object reference and
// the mock seeds every other register with PRNG garbage, so only bytecode-written registers are
// read -- v is saved to IR11 before NewObj, the operand in IR2 survives it, and the load writes
// the returned register.

#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000000},
    {0x00000000000000ff, 0x0000000000000001},
    {0x0000000000000ff0, 0x00000000000000ff},
    {0x0000000000000142, 0x00000000000001ff},
    {0x00000000000000ff, 0x0000000000000ff0},
    {0x0000000000008000000000000000, 0x0000000000008000000000000000},
)

// atomic.st.W seeds the field with v (truncated), atomic.fetch.<op>.W returns the old value in
// dst and applies <op> to the truncated operand mod 2^W, atomic.ld.W reads the wrapped result
// back. mask -> op -> mask in uint64 is congruent with the engine's T-width arithmetic for every
// operator: unsigned wrap is mod 2^64, and the final mask reduces it to mod 2^W.
#define FETCH_CASE(NAME, STK, STK_MNEMONIC, LDK, LDK_MNEMONIC, OPCODE, OPMNEMONIC, MASK, OP)      \
    GENERIC_TEST(Fetch##NAME, v, s)                                                              \
    {                                                                                             \
        auto ti = NewTestTypeInfo(16);                                                            \
        Emitter e;                                                                                \
        e.Mov(IReg::IR11, IReg::IR1); /* save v: NewObj clobbers IR1 with the object reference */ \
        e.NewObj(ti);                                                                             \
        e.AtomicStore(IReg::IR11, StoreAccessKind::STK, IReg::IR1, 8);                            \
        e.AtomicOp(RT::Opcode::OPCODE, IReg::IR5, IReg::IR1, IReg::IR2, 8);                       \
        e.AtomicLoad(IReg::IR1, LoadAccessKind::LDK, IReg::IR1, 8);                               \
        e.Ret();                                                                                  \
                                                                                                  \
        auto code = e.Build(heap);                                                                \
        CHECK_DISASM(                                                                             \
            code,                                                                                 \
            "0x000: mov IR11 IR1",                                                                \
            "0x002: newobj IR1, " + Hex(ti),                                                      \
            "0x00b: atomic.st." STK_MNEMONIC " IR11 [IR1 0x8]",                                   \
            "0x00f: atomic." OPMNEMONIC " IR5 IR2 [IR1 0x8]",                                     \
            "0x014: atomic.ld." LDK_MNEMONIC " IR1 [IR1 0x8]",                                    \
            "0x018: ret"                                                                          \
        );                                                                                        \
                                                                                                  \
        auto res = Interpret(code, U64(v), U64(s));                                               \
        EXPECT_EQ(res.u64, (((v) & (MASK)) OP ((s) & (MASK))) & (MASK));                          \
    }

// add wraps mod 2^W: 0xff + 1 comes back as 0x00 at width 8
FETCH_CASE(Add8, ST_8, "8", LD_U8, "u8", ATOMIC_FETCH_ADD_8, "fetch.add.8", 0xff, +)
FETCH_CASE(Add16, ST_16, "16", LD_U16, "u16", ATOMIC_FETCH_ADD_16, "fetch.add.16", 0xffff, +)
FETCH_CASE(Add32, ST_32, "32", LD_32, "32", ATOMIC_FETCH_ADD_32, "fetch.add.32", 0xffffffff, +)
FETCH_CASE(Add64, ST_64, "64", LD_64, "64", ATOMIC_FETCH_ADD_64, "fetch.add.64", ~UINT64(0), +)
// sub borrows mod 2^W: 0x00 - 1 comes back as 0xff at width 8
FETCH_CASE(Sub8, ST_8, "8", LD_U8, "u8", ATOMIC_FETCH_SUB_8, "fetch.sub.8", 0xff, -)
FETCH_CASE(Sub16, ST_16, "16", LD_U16, "u16", ATOMIC_FETCH_SUB_16, "fetch.sub.16", 0xffff, -)
FETCH_CASE(Sub32, ST_32, "32", LD_32, "32", ATOMIC_FETCH_SUB_32, "fetch.sub.32", 0xffffffff, -)
FETCH_CASE(Sub64, ST_64, "64", LD_64, "64", ATOMIC_FETCH_SUB_64, "fetch.sub.64", ~UINT64(0), -)
// bitwise ops mask the operand to the width (0x1ff & 0xff == 0xff at width 8)
FETCH_CASE(And8, ST_8, "8", LD_U8, "u8", ATOMIC_FETCH_AND_8, "fetch.and.8", 0xff, &)
FETCH_CASE(And16, ST_16, "16", LD_U16, "u16", ATOMIC_FETCH_AND_16, "fetch.and.16", 0xffff, &)
FETCH_CASE(And32, ST_32, "32", LD_32, "32", ATOMIC_FETCH_AND_32, "fetch.and.32", 0xffffffff, &)
FETCH_CASE(And64, ST_64, "64", LD_64, "64", ATOMIC_FETCH_AND_64, "fetch.and.64", ~UINT64(0), &)
FETCH_CASE(Or8, ST_8, "8", LD_U8, "u8", ATOMIC_FETCH_OR_8, "fetch.or.8", 0xff, | )
FETCH_CASE(Or16, ST_16, "16", LD_U16, "u16", ATOMIC_FETCH_OR_16, "fetch.or.16", 0xffff, | )
FETCH_CASE(Or32, ST_32, "32", LD_32, "32", ATOMIC_FETCH_OR_32, "fetch.or.32", 0xffffffff, | )
FETCH_CASE(Or64, ST_64, "64", LD_64, "64", ATOMIC_FETCH_OR_64, "fetch.or.64", ~UINT64(0), | )
FETCH_CASE(Xor8, ST_8, "8", LD_U8, "u8", ATOMIC_FETCH_XOR_8, "fetch.xor.8", 0xff, ^)
FETCH_CASE(Xor16, ST_16, "16", LD_U16, "u16", ATOMIC_FETCH_XOR_16, "fetch.xor.16", 0xffff, ^)
FETCH_CASE(Xor32, ST_32, "32", LD_32, "32", ATOMIC_FETCH_XOR_32, "fetch.xor.32", 0xffffffff, ^)
FETCH_CASE(Xor64, ST_64, "64", LD_64, "64", ATOMIC_FETCH_XOR_64, "fetch.xor.64", ~UINT64(0), ^)

// every fetch op returns the PRE-modification old value in dst; pinned at width 64 where the old
// value is the full stored word
GENERIC_TEST(FetchAddDst64, v, s)
{
    auto ti = NewTestTypeInfo(16);
    Emitter e;
    e.Mov(IReg::IR11, IReg::IR1); /* save v: NewObj clobbers IR1 with the object reference */
    e.NewObj(ti);
    e.AtomicStore(IReg::IR11, StoreAccessKind::ST_64, IReg::IR1, 8);
    e.AtomicOp(RT::Opcode::ATOMIC_FETCH_ADD_64, IReg::IR5, IReg::IR1, IReg::IR2, 8);
    e.Mov(IReg::IR1, IReg::IR5);
    e.Ret();

    auto code = e.Build(heap);
    CHECK_DISASM(
        code,
        "0x000: mov IR11 IR1",
        "0x002: newobj IR1, " + Hex(ti),
        "0x00b: atomic.st.64 IR11 [IR1 0x8]",
        "0x00f: atomic.fetch.add.64 IR5 IR2 [IR1 0x8]",
        "0x014: mov IR1 IR5",
        "0x016: ret"
    );

    auto res = Interpret(code, U64(v), U64(s));
    EXPECT_EQ(res.u64, v);
}

} // namespace Emitter
} // namespace Cbc
