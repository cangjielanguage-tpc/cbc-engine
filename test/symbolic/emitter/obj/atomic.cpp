// Kleefication of add-plan.md row #11 (MERGED COMMIT ORDER step 20): the interpreter's atomic
// family at PRIMITIVE widths 8/16/32/64. REF variants are excluded on purpose: LD_REF/ST_REF/
// CAS_REF/ATOMIC_SWAP_REF FATAL in the mock (Execution::Atomic*Ref walk real reference fields),
// so the covered set is exactly the ISA's primitive atomic surface. The 20 ATOMIC_FETCH_* opcodes
// live in the companion obj/atomic_fetch.cpp.
//
// Semantics are read from src/interpreter/interpreter.h, not invented:
//   - AtomicStorePrim<T> stores static_cast<T>(src.u64): the store truncates to the width;
//   - AtomicLoadPrim<T> loads through the UNSIGNED T for both the u* and the s* encoding
//     (interpreter.h maps LD_S8 -> uint8_t, LD_S16 -> uint16_t), so atomic loads ZERO-extend at
//     every width -- unlike plain ld.s8/s16 in memaccess.cpp, 0x80 comes back as 128, not -128;
//   - AtomicSwapPrim<T>: dst = old value (T-wide), memory = truncated source;
//   - CASPrim<T>: dst = 1 iff T(memory) == T(expected), else 0; memory becomes T(new) on a swap,
//     stays put otherwise.
// compare_exchange_strong returns the CAS outcome as data -- no value branch -- so success and
// fail are both proven symbolically along one free path per case, the file explores a single path
// (state product 1), and the truncation/zero-extension payoffs (0x80 -> 128, 0x1ff matching 0xff
// at width 8) fall out symbolically, not as hand-picked rows.
//
// Register discipline follows memaccess.cpp: NewObj clobbers IR1 with the object reference and the
// mock seeds every other register with PRNG garbage, so only bytecode-written registers are read
// -- v is saved to IR11 before NewObj, the operands in IR2/IR3 survive it, and IR1/IR5 hold the
// returned value. x names the expected operand (e is the Emitter local). TAIL selects what the
// case returns: the loaded memory, or the dst old value (mov IR1 IR5 before Ret -- that variant
// pins the old-value/outcome return).
//
// The staying gtests are untouched on purpose: AtomicLoadStore and Disasm_AtomicOpsPrintAllOperands
// pin only the encoding/TEXT of the 64-bit forms; this file adds the runtime semantics at every
// width, with symbolic operand values.

#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000},
    {0x0000000000000080},
    {0x000000000000ffff},
    {0x0000000000008000000000000000},
    {0x0000000000000000, 0x0000000000000000},
    {0x0100000000000000, 0x0000000000000000},
    {0x0000000000000000, 0x0000000000000000, 0x0000000000000000},
    {0x0100000000000000, 0x0000000000000000, 0x0000000000000000},
    {0xffffffff00000000, 0xffffffff01000001, 0x0000000000000000},
    {0xffffffffffff0000, 0xffffffffffff0101, 0x0000000000000000},
    {0xffffffffffffff00, 0xffffffffffffff01, 0x0000000000000000},
    {0x00000000000001ff, 0x00000000000001ff},
    {0x00000000000000ff, 0x00000000000001ff},
    {0x00000000000000ff, 0x00000000000001ff, 0x00000000000001fe},
    {0x0000000000000142, 0x0000000000000142, 0x00000000000001ff},
    {0x00000000000000ff, 0x0000000000000ff0, 0x0000000000000fff},
)

// st.W truncates v to the width; every atomic load zero-extends the T-width value back into a
// full .u64 -- including the s* encodings, which share the unsigned handler with u*
#define ROUND_CASE(NAME, STK, STK_MNEMONIC, LDK, LDK_MNEMONIC, MASK)                              \
    GENERIC_TEST(NAME, v)                                                                        \
    {                                                                                             \
        auto ti = NewTestTypeInfo(16);                                                            \
        Emitter e;                                                                                \
        e.Mov(IReg::IR11, IReg::IR1); /* save v: NewObj clobbers IR1 with the object reference */ \
        e.NewObj(ti);                                                                             \
        e.AtomicStore(IReg::IR11, StoreAccessKind::STK, IReg::IR1, 8);                            \
        e.AtomicLoad(IReg::IR1, LoadAccessKind::LDK, IReg::IR1, 8);                               \
        e.Ret();                                                                                  \
                                                                                                  \
        auto code = e.Build(heap);                                                                \
        CHECK_DISASM(                                                                             \
            code,                                                                                 \
            "0x000: mov IR11 IR1",                                                                \
            "0x002: newobj IR1, " + Hex(ti),                                                      \
            "0x00b: atomic.st." STK_MNEMONIC " IR11 [IR1 0x8]",                                   \
            "0x00f: atomic.ld." LDK_MNEMONIC " IR1 [IR1 0x8]",                                    \
            "0x013: ret"                                                                          \
        );                                                                                        \
                                                                                                  \
        auto res = Interpret(code, U64(v), U64(0));                                               \
        EXPECT_EQ(res.u64, (v) & (MASK));                                                         \
    }

// 0x80 loads back as 128 (never -128): the s* atomic kinds are not sign-extending
ROUND_CASE(RoundU8, ST_8, "8", LD_U8, "u8", 0xff)
ROUND_CASE(RoundU16, ST_16, "16", LD_U16, "u16", 0xffff)
ROUND_CASE(RoundU32, ST_32, "32", LD_32, "32", 0xffffffff)
ROUND_CASE(RoundU64, ST_64, "64", LD_64, "64", ~UINT64(0))
ROUND_CASE(RoundS8, ST_8, "8", LD_S8, "s8", 0xff)
ROUND_CASE(RoundS16, ST_16, "16", LD_S16, "s16", 0xffff)

// atomic.swap.W leaves the truncated source in memory and the OLD value in dst; TAIL decides
// whether the case returns the loaded memory (masked s) or dst (mov IR1 IR5: the full stored word)
#define TAIL_LD(LDK) e.AtomicLoad(IReg::IR1, LoadAccessKind::LDK, IReg::IR1, 8)

#define SWAP_CASE(NAME, STK, STK_MNEMONIC, OPCODE, OPMNEMONIC, TAIL, TAILLINE, RETLINE, RES)      \
    GENERIC_TEST(Swap##NAME, v, s)                                                               \
    {                                                                                             \
        auto ti = NewTestTypeInfo(16);                                                            \
        Emitter e;                                                                                \
        e.Mov(IReg::IR11, IReg::IR1); /* save v: NewObj clobbers IR1 with the object reference */ \
        e.NewObj(ti);                                                                             \
        e.AtomicStore(IReg::IR11, StoreAccessKind::STK, IReg::IR1, 8);                            \
        e.AtomicOp(RT::Opcode::OPCODE, IReg::IR5, IReg::IR1, IReg::IR2, 8);                       \
        TAIL;                                                                                     \
        e.Ret();                                                                                  \
                                                                                                  \
        auto code = e.Build(heap);                                                                \
        CHECK_DISASM(                                                                             \
            code,                                                                                 \
            "0x000: mov IR11 IR1",                                                                \
            "0x002: newobj IR1, " + Hex(ti),                                                      \
            "0x00b: atomic.st." STK_MNEMONIC " IR11 [IR1 0x8]",                                   \
            "0x00f: " OPMNEMONIC " IR5 IR2 [IR1 0x8]",                                            \
            TAILLINE,                                                                             \
            RETLINE                                                                               \
        );                                                                                        \
                                                                                                  \
        auto res = Interpret(code, U64(v), U64(s));                                               \
        EXPECT_EQ(res.u64, RES);                                                                  \
    }

// 0x1ff lands as 0xff in the byte field -- the mask falls out symbolically
SWAP_CASE(Swap8, ST_8, "8", ATOMIC_SWAP_8, "atomic.swap.8", TAIL_LD(LD_U8),
          "0x014: atomic.ld.u8 IR1 [IR1 0x8]", "0x018: ret", (s) & 0xff)
SWAP_CASE(Swap16, ST_16, "16", ATOMIC_SWAP_16, "atomic.swap.16", TAIL_LD(LD_U16),
          "0x014: atomic.ld.u16 IR1 [IR1 0x8]", "0x018: ret", (s) & 0xffff)
SWAP_CASE(Swap32, ST_32, "32", ATOMIC_SWAP_32, "atomic.swap.32", TAIL_LD(LD_32),
          "0x014: atomic.ld.32 IR1 [IR1 0x8]", "0x018: ret", (s) & 0xffffffff)
SWAP_CASE(Swap64, ST_64, "64", ATOMIC_SWAP_64, "atomic.swap.64", TAIL_LD(LD_64),
          "0x014: atomic.ld.64 IR1 [IR1 0x8]", "0x018: ret", (s) & ~UINT64(0))
// the old-value return, pinned at width 64 where the old value is the full stored word
SWAP_CASE(SwapDst64, ST_64, "64", ATOMIC_SWAP_64, "atomic.swap.64", e.Mov(IReg::IR1, IReg::IR5),
          "0x014: mov IR1 IR5", "0x016: ret", v)

// cas.W compares T(memory) with T(expected) -- the comparison truncates both sides to the width,
// so an expected of 0x1ff matches a stored 0xff at width 8 -- and stores T(new) on success,
// keeping the old value on failure; dst receives the outcome as 0/1
#define CAS_CASE(NAME, STK, STK_MNEMONIC, OPCODE, OPMNEMONIC, TAIL, TAILLINE, RETLINE, RES)       \
    GENERIC_TEST(Cas##NAME, v, x, n)                                                             \
    {                                                                                             \
        auto ti = NewTestTypeInfo(16);                                                            \
        Emitter e;                                                                                \
        e.Mov(IReg::IR11, IReg::IR1); /* save v: NewObj clobbers IR1 with the object reference */ \
        e.NewObj(ti);                                                                             \
        e.AtomicStore(IReg::IR11, StoreAccessKind::STK, IReg::IR1, 8);                            \
        e.CAS(RT::Opcode::OPCODE, IReg::IR5, IReg::IR1, IReg::IR2, IReg::IR3, 8);                 \
        TAIL;                                                                                     \
        e.Ret();                                                                                  \
                                                                                                  \
        auto code = e.Build(heap);                                                                \
        CHECK_DISASM(                                                                             \
            code,                                                                                 \
            "0x000: mov IR11 IR1",                                                                \
            "0x002: newobj IR1, " + Hex(ti),                                                      \
            "0x00b: atomic.st." STK_MNEMONIC " IR11 [IR1 0x8]",                                   \
            "0x00f: " OPMNEMONIC " IR5 IR2 IR3 [IR1 0x8]",                                        \
            TAILLINE,                                                                             \
            RETLINE                                                                               \
        );                                                                                        \
                                                                                                  \
        auto res = Interpret(code, U64(v), U64(x), U64(n));                                       \
        EXPECT_EQ(res.u64, RES);                                                                  \
    }

// mem = expected matched (T-truncated) ? T(new) : old; CasDst64 returns the outcome instead
#define CAS_MEM(MASK) ((v) & (MASK)) == ((x) & (MASK)) ? (n) & (MASK) : (v) & (MASK)
CAS_CASE(Cas8, ST_8, "8", CAS_8, "cas.8", TAIL_LD(LD_U8),
         "0x014: atomic.ld.u8 IR1 [IR1 0x8]", "0x018: ret", CAS_MEM(0xff))
CAS_CASE(Cas16, ST_16, "16", CAS_16, "cas.16", TAIL_LD(LD_U16),
         "0x014: atomic.ld.u16 IR1 [IR1 0x8]", "0x018: ret", CAS_MEM(0xffff))
CAS_CASE(Cas32, ST_32, "32", CAS_32, "cas.32", TAIL_LD(LD_32),
         "0x014: atomic.ld.32 IR1 [IR1 0x8]", "0x018: ret", CAS_MEM(0xffffffff))
CAS_CASE(Cas64, ST_64, "64", CAS_64, "cas.64", TAIL_LD(LD_64),
         "0x014: atomic.ld.64 IR1 [IR1 0x8]", "0x018: ret", CAS_MEM(~UINT64(0)))
// the outcome as 0/1; new shares IR2 with expected -- the outcome does not read the new value, and
// the memory select is the Cas* oracles above
CAS_CASE(CasDst64, ST_64, "64", CAS_64, "cas.64", e.Mov(IReg::IR1, IReg::IR5),
         "0x014: mov IR1 IR5", "0x016: ret", v == x ? 1 : 0)

} // namespace Emitter
} // namespace Cbc
