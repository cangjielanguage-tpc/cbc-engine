// Kleefication of add-plan.md row #12 (MERGED COMMIT ORDER step 21): the interpreter's array
// family at the primitive integer widths -- LoadArray/StoreArray with symbolic value and symbolic
// index. Every semantic below is read from the source, not invented:
//   - the offset is MetaInfo::ArrayBodyOffset() + idx.u32 * elemSize (CalcLoadArrayOffset /
//     CalcStoreArrayOffset in interpreter/internal/operations.h), with ArrayBodyOffset() =
//     sizeof(void*) + sizeof(uint64_t) = 16 (runtime.h). The mock object's first 8 bytes hold the
//     type-info pointer and the next 8 the zeroed length, so the body starts at 16 and
//     NewTestTypeInfo(16 + N*elem) models an N-element array; the elem size comes from the access
//     kind alone (1/2/4/8), never from the type info;
//   - the instruction itself does NOT bounds-check: LoadArray/StoreArray only null-check the
//     base; arr.ic is the separate guard instruction and is already covered by checks.cpp;
//   - MemoryLocation::Store<P> truncates the source register to P (uint8/16/32/64 per store kind);
//   - MemoryLocation::Load<P> widens through P itself: ld.u8/u16/32/64 zero-extend, while
//     ld.s8/s16 load through int8/int16_t and SIGN-extend -- unlike the atomic family
//     (obj/atomic.cpp), whose s* kinds share the unsigned handler and come back zero-extended.
// idx is a runtime register (B3xrrr rr.y), not an immediate, so all disasm text is constant and
// CHECK_DISASM stays everywhere (the binary_imm.cpp drop-rule only applies to symbolic imms).
//
// Excluded on purpose, mirroring obj/atomic.cpp: LD_REF/ST_REF route through
// Execution::Read/WriteArrayElem -- the real Cangjie native interface, FATAL in the mock -- and
// the float kinds would need symbolic FP; LD_LEA has no elem size and FATALs in the offset calc.
// Runtime-verified discovery: LD_S32TO64 is also FATAL for arrays -- CalcLoadArrayOffset's switch
// (operations.h) has no arm for it, so ld.arr.s32to64 is encoded-but-uninterpretable (plain
// ld.s32to64 exists for the obj/rec/frame/addr forms only) and no word-width sign extension
// exists on the array surface. The staying gtests ArrayAccess/IndexAddressing pin encoding/TEXT
// only (register forms, no Interpret); this file adds the runtime semantics at every width.
//
// Budget: the round trips fork once at Assume(idx < 4) (the out-of-range half-space is pruned;
// natural alignment of 16 + idx*elem holds for every idx, so no other fork source exists), the
// offset cases run one concrete path -- measured: KLEE discharges every oracle along a single
// path (1 completed path, 1 generated row), nowhere near the ~320 budget.
// Register discipline follows memaccess.cpp/atomic.cpp: NewObj clobbers IR1 with the object
// reference and the mock seeds every other register with PRNG garbage, so only bytecode-written
// registers are read -- u/v are saved to IR11/IR10 before NewObj, the symbolic idx travels in
// IR3 (3-arg Interpret), the concrete pair is IRZ (= 0) and movi IR9 (= 1), and IR1 takes the
// loaded value. SUITE_INPUT rows are shared: every row's second field is a legal index (< 4) for
// the round trips and doubles as the second stored value for the offset cases.

#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000000},
    {0x00000000000000ff, 0x0000000000000001},
    {0x0000000000000080, 0x0000000000000002},
    {0x000000000000ffff, 0x0000000000000003},
    {0x0000000000000080000000, 0x0000000000000001},
    {0x00000000000001ff, 0x0000000000000003},
    {0x8000000000000000, 0x0000000000000002},
    {0xffffffffffffffff, 0x0000000000000003},
)

// st.W truncates v to the width; ld.u*/32/64 zero-extend the stored word back, ld.s8/s16
// sign-extend it (0x80 -> -128, 0xffff -> -1)
static uint64_t U8Oracle(uint64_t v)  { return UINT8(v); }
static uint64_t I8Oracle(uint64_t v)  { return static_cast<uint64_t>(INT8(v)); }
static uint64_t U16Oracle(uint64_t v) { return UINT16(v); }
static uint64_t I16Oracle(uint64_t v) { return static_cast<uint64_t>(INT16(v)); }
static uint64_t U32Oracle(uint64_t v) { return UINT32(v); }
static uint64_t VOracle(uint64_t v)   { return v; }

// One symbolic store of v and one symbolic load through a 4-element array: both the store and the
// load offset scale by elem and start at the body, for every index the Assume admits. The store
// width fixes the legal load widths: st.8 pairs with ld.u8/ld.s8, st.16 with ld.u16/ld.s16,
// st.32 with ld.32 only (ld.s32to64 FATALs on arrays), st.64 with ld.64.
#define ROUND_CASE(NAME, STK, STK_MNEMONIC, LDK, LDK_MNEMONIC, ELEM, ORACLE)                       \
    GENERIC_TEST(NAME, v, idx)                                                                     \
    {                                                                                              \
        klee_test::Assume(idx < 4); /* N = 4: every access stays inside the object */               \
        auto ti = NewTestTypeInfo(16 + 4 * (ELEM));                                                 \
        Emitter e;                                                                                  \
        e.Mov(IReg::IR11, IReg::IR1); /* save v: NewObj clobbers IR1 with the object reference */   \
        e.NewObj(ti);                                                                               \
        e.StoreArray(StoreAccessKind::STK, IReg::IR11, IReg::IR1, IReg::IR3);                       \
        e.LoadArray(LoadAccessKind::LDK, IReg::IR1, IReg::IR1, IReg::IR3);                          \
        e.Ret();                                                                                    \
                                                                                                    \
        auto code = e.Build(heap);                                                                  \
        CHECK_DISASM(                                                                               \
            code,                                                                                   \
            "0x000: mov IR11 IR1",                                                                  \
            "0x002: newobj IR1, " + Hex(ti),                                                        \
            "0x00b: st.arr." STK_MNEMONIC " IR11 IR1 IR3]",                                         \
            "0x00e: ld.arr." LDK_MNEMONIC " IR1 IR1 IR3",                                           \
            "0x011: ret"                                                                            \
        );                                                                                          \
                                                                                                    \
        auto res = Interpret(code, U64(v), U64(0), U64(idx));                                       \
        EXPECT_EQ(res.u64, ORACLE(v));                                                              \
    }

// ld.u8 zero-extends the stored byte (0x1ff lands as 0xff -- the store truncates)
ROUND_CASE(ArrRoundU8, ST_8, "8", LD_U8, "u8", 1, U8Oracle);
// ld.s8 sign-extends: the 0x80 -> -128 boundary falls out symbolically
ROUND_CASE(ArrRoundS8, ST_8, "8", LD_S8, "s8", 1, I8Oracle);
// ld.u16 zero-extends the stored halfword: 0xffff stays 65535, never -1
ROUND_CASE(ArrRoundU16, ST_16, "16", LD_U16, "u16", 2, U16Oracle);
// ld.s16 sign-extends the halfword: 0xffff -> -1
ROUND_CASE(ArrRoundS16, ST_16, "16", LD_S16, "s16", 2, I16Oracle);
// ld.32 zero-extends the stored word: 0x80000000 stays unsigned (no word-width sign extension
// exists on arrays -- ld.s32to64 FATALs in CalcLoadArrayOffset)
ROUND_CASE(ArrRoundU32, ST_32, "32", LD_32, "32", 4, U32Oracle);
// the full-width round trip is the identity
ROUND_CASE(ArrRound64, ST_64, "64", LD_64, "64", 8, VOracle);

// The offset oracle: two elements of one array are disjoint fields. u is stored at idx 0 (offset
// body + 0) and v at idx 1 (offset body + elem); loading elem 0 must return u and none of v. Any
// offset-formula defect is caught symbolically: dropping the idx*elem scaling lands elem 1's
// bytes inside elem 0 for every elem > 1, dropping the +16 body offset lands them in the
// type-info header. Indices are concrete (IRZ = 0, movi IR9 = 1) so the fields cannot alias; the
// load kind matches the elem width so the whole element is compared.
#define OFFSET_CASE(NAME, STK, STK_MNEMONIC, LDK, LDK_MNEMONIC, ELEM, MASK)                        \
    GENERIC_TEST(NAME, u, v)                                                                       \
    {                                                                                              \
        auto ti = NewTestTypeInfo(16 + 2 * (ELEM)); /* two-element array */                         \
        Emitter e;                                                                                  \
        e.Mov(IReg::IR11, IReg::IR1); /* save u: NewObj clobbers IR1 with the object reference */   \
        e.Mov(IReg::IR10, IReg::IR2); /* save v */                                                  \
        e.NewObj(ti);                                                                               \
        e.MovImm(Width::W64, IReg::IR9, 1); /* idx = 1 */                                           \
        e.StoreArray(StoreAccessKind::STK, IReg::IR11, IReg::IR1, IReg::IRZ);                       \
        e.StoreArray(StoreAccessKind::STK, IReg::IR10, IReg::IR1, IReg::IR9);                       \
        e.LoadArray(LoadAccessKind::LDK, IReg::IR1, IReg::IR1, IReg::IRZ);                          \
        e.Ret();                                                                                    \
                                                                                                    \
        auto code = e.Build(heap);                                                                  \
        CHECK_DISASM(                                                                               \
            code,                                                                                   \
            "0x000: mov IR11 IR1",                                                                  \
            "0x002: mov IR10 IR2",                                                                  \
            "0x004: newobj IR1, " + Hex(ti),                                                        \
            "0x00d: movi IR9 1",                                                                    \
            "0x00f: st.arr." STK_MNEMONIC " IR11 IR1 IRZ]",                                         \
            "0x012: st.arr." STK_MNEMONIC " IR10 IR1 IR9]",                                         \
            "0x015: ld.arr." LDK_MNEMONIC " IR1 IR1 IRZ",                                           \
            "0x018: ret"                                                                            \
        );                                                                                          \
                                                                                                    \
        auto res = Interpret(code, U64(u), U64(v));                                                 \
        EXPECT_EQ(res.u64, (u) & (MASK));                                                           \
    }

// elem0 keeps its own value: st.8 truncation + ld.u8 zero-extension, disjoint from elem 1
OFFSET_CASE(ArrOffset8, ST_8, "8", LD_U8, "u8", 1, 0xff);
OFFSET_CASE(ArrOffset16, ST_16, "16", LD_U16, "u16", 2, 0xffff);
OFFSET_CASE(ArrOffset32, ST_32, "32", LD_32, "32", 4, 0xffffffff);
OFFSET_CASE(ArrOffset64, ST_64, "64", LD_64, "64", 8, ~UINT64(0));

} // namespace Emitter
} // namespace Cbc
