// Kleefication of add-plan.md row #13 (MERGED COMMIT ORDER step 22): the copy family's LOCAL
// surface, CopyTypeSlot and LeaStackParam. Semantics are read from the source:
//   - CopyLocal(dst, src, ti) memcpy's MetaInfo::GetTypeSize(ti) bytes from the address held in
//     src into the address held in dst (interpreter.h). The addresses must exist before the copy,
//     and LEA_STACK_PARAM materializes them in bytecode: its handler is MovI(dst, frameBot +
//     offset), frameBot being the mock's internal stack-args buffer (mock/interpreter.cpp
//     DoInterpretationLoop) -- so lea.stack.param hands the copy two real writable addresses.
//   - Every destination is pre-filled with a symbolic marker m before the copy, which makes the
//     oracle (v & mask) | (m & ~mask) byte-precise (exactly GetTypeSize(ti) bytes must move) and
//     removes any dependence on the stack-args buffer being zero-initialized -- the filter's
//     zeroed-state caveat does not apply: no oracle input comes from the buffer's reset value.
//   - CopyToLocal/CopyFromLocal dispatch through GetStructLocationKind(base, derived); the mock
//     returns LOCAL iff base.value == 0, so emitting base = IRZ selects the LOCAL memcpy arm.
//     The HEAP arm calls Execution::Read/WriteStructField -- FATAL in the mock -- and GLOBAL is
//     unreachable with base = IRZ; per add-plan #13 only the LOCAL branch is in mock scope.
//   - CopyTypeSlot(dstOffset, srcOffset, ti) memcpy's within the interpreter frame, which the
//     zero Frame of the plain Interpret cannot back: it needs the Frame-variant Interpret (the
//     memaccess_test.cpp TestFrame harness -- a host buffer as frame.start). It works cleanly
//     under both worlds; the negative-offset case pins the sign-extension of the imm32 fields.
//   - LeaStackParam's offset semantics get one dedicated probe: st.rec.32 through lea(4) over the
//     word stored through lea(0) must touch exactly bytes 4..7, so a slot-indexed, mis-scaled or
//     dropped offset fails the mixed-word oracle.
// Every oracle is branch-free in v and m: 8 tests x 1 path, far under the ~320 per-file budget.
// Out of mock scope: the HEAP/GLOBAL copy arms (FATAL/absent in the mock), CopyDerived's
// four-register heap-object form, and the *Generic variants (same handlers, ti from a register).

#include "../../../emit_test_common.h"
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000000},
    {0x00000000000000ff, 0xffffffffffffffff},
    {0x0000000000000080, 0xff00ff00ff00ff00},
    {0x8000000000000000, 0x0000000000000000},
    {0x123456789abcdef0, 0x0fedcba987654321},
    {0xffffffffffffffff, 0x000000005a5a5a5a},
)

// One LOCAL copy round trip: lea the source and destination buffers on the mock stack-args area,
// fill the source with v and the destination with the marker m, run COPY, load the destination
// back as a full word. COPY/COPYLINE are the per-flavor emitter call and disasm text; the
// instruction length differs per flavor, so the tail disasm lines are passed through.
#define LOCAL_COPY_CASE(NAME, COPY, COPYLINE, TI, MASK, ...)                                       \
    GENERIC_TEST(NAME, v, m)                                                                       \
    {                                                                                              \
        auto ti = NewTestTypeInfo(TI);                                                             \
        Emitter e;                                                                                 \
        e.LeaStackParam(IReg::IR9, 8);  /* src buffer: stack-args byte offset 8 */                 \
        e.LeaStackParam(IReg::IR10, 0); /* dst buffer: stack-args byte offset 0 */                 \
        e.StoreRec(StoreAccessKind::ST_64, IReg::IR1, IReg::IR9, 0);                               \
        e.StoreRec(StoreAccessKind::ST_64, IReg::IR2, IReg::IR10, 0);                              \
        COPY;                                                                                      \
        e.LoadRec(LoadAccessKind::LD_64, IReg::IR1, IReg::IR10, 0);                                \
        e.Ret();                                                                                   \
                                                                                                   \
        auto code = e.Build(heap);                                                                 \
        CHECK_DISASM(                                                                              \
            code,                                                                                  \
            "0x000: lea.stack.param IR9 0x8",                                                      \
            "0x004: lea.stack.param IR10 0x0",                                                     \
            "0x008: st.rec.64 IR1 [IR9 0x0]",                                                      \
            "0x00c: st.rec.64 IR2 [IR10 0x0]",                                                     \
            "0x010: " COPYLINE + Hex(ti),                                                          \
            __VA_ARGS__                                                                            \
        );                                                                                         \
                                                                                                   \
        auto res = Interpret(code, U64(v), U64(m));                                                \
        EXPECT_EQ(res.u64, (v & (UINT64(MASK))) | (m & ~(UINT64(MASK))));                          \
    }

// exactly one byte moves: 0x80 stays the low byte, nothing above it is touched
LOCAL_COPY_CASE(
    CopyLocal1, e.CopyLocal(IReg::IR10, IReg::IR9, ti), "copy.local IR10 IR9 ", 1, 0xff,
    "0x01a: ld.rec.64 IR1 [IR10 0x0]",                                                                          \
    "0x01e: ret"
)
// a 4-byte copy keeps the marker in the upper half (an 8-byte overcopy would return v)
LOCAL_COPY_CASE(
    CopyLocal4, e.CopyLocal(IReg::IR10, IReg::IR9, ti), "copy.local IR10 IR9 ", 4, 0xffffffff,
    "0x01a: ld.rec.64 IR1 [IR10 0x0]",                                                                          \
    "0x01e: ret"
)
// full-word copy is the identity: the marker is completely overwritten
LOCAL_COPY_CASE(
    CopyLocal8, e.CopyLocal(IReg::IR10, IReg::IR9, ti), "copy.local IR10 IR9 ", 8, ~UINT64(0),
    "0x01a: ld.rec.64 IR1 [IR10 0x0]",                                                                          \
    "0x01e: ret"
)
// copy.to.local with base = IRZ: GetStructLocationKind(0, ...) -> LOCAL memcpy arm
LOCAL_COPY_CASE(
    CopyToLocal4, e.CopyToLocal(IReg::IR10, IReg::IRZ, IReg::IR9, ti), "copy.to.local IR10 IRZ IR9 ", 4,
    0xffffffff,                                                                                                 \
    "0x01b: ld.rec.64 IR1 [IR10 0x0]",                                                                          \
    "0x01f: ret"
)
// copy.from.local with base = IRZ: the mirrored LOCAL dispatch arm
LOCAL_COPY_CASE(
    CopyFromLocal4, e.CopyFromLocal(IReg::IRZ, IReg::IR10, IReg::IR9, ti), "copy.from.local IRZ IR10 IR9 ", 4,
    0xffffffff,                                                                                                 \
    "0x01b: ld.rec.64 IR1 [IR10 0x0]",                                                                          \
    "0x01f: ret"
)

// copy.typed copies GetTypeSize(ti) bytes between two frame slots: slot 1 keeps its own upper
// half (marker m) and receives v's lower half. The Frame-variant Interpret backs frame.start
// with a host buffer, exactly like memaccess_test.cpp TestFrame.
GENERIC_TEST(CopyTypeSlotFrame4, v, m)
{
    uint64_t frameSlots[4] = {};
    Interpretation::Frame frame { reinterpret_cast<uintptr_t>(frameSlots) };
    auto ti = NewTestTypeInfo(4);
    Emitter e;
    e.StoreFrame(StoreAccessKind::ST_64, IReg::IR1, 0); /* slot 0 <- v */
    e.StoreFrame(StoreAccessKind::ST_64, IReg::IR2, 8); /* slot 1 <- marker m */
    e.CopyTypeSlot(8, 0, ti);
    e.LoadFrame(LoadAccessKind::LD_64, IReg::IR1, 8);
    e.Ret();

    auto code = e.Build(heap);
    CHECK_DISASM(
        code,
        "0x000: st.frame.64 IR1 [IRZ 0]",
        "0x004: st.frame.64 IR2 [IRZ 8]",
        "0x008: copy.typed 8 0 " + Hex(ti),
        "0x019: ld.frame.64 IR1 [IRZ 8]",
        "0x01d: ret"
    );

    auto res = Interpret(code, frame, U64(v), U64(m));
    EXPECT_EQ(res.u64, (v & UINT64(0xffffffff)) | (m & UINT64(0xffffffff00000000)));
}

// same copy with negative offsets: the imm32 fields round-trip as signed int32 -- frame.start
// sits one slot into the buffer, so -16/-8 stay inside the host array
GENERIC_TEST(CopyTypeSlotFrameNeg4, v, m)
{
    uint64_t frameSlots[4] = {};
    Interpretation::Frame frame { reinterpret_cast<uintptr_t>(frameSlots) + 16 };
    auto ti = NewTestTypeInfo(4);
    Emitter e;
    e.StoreFrame(StoreAccessKind::ST_64, IReg::IR1, -16); /* frame.start - 16 <- v */
    e.StoreFrame(StoreAccessKind::ST_64, IReg::IR2, -8);  /* frame.start - 8 <- marker m */
    e.CopyTypeSlot(-8, -16, ti);
    e.LoadFrame(LoadAccessKind::LD_64, IReg::IR1, -8);
    e.Ret();

    auto code = e.Build(heap);
    CHECK_DISASM(
        code,
        "0x000: st.frame.64 IR1 [IRZ -16]",
        "0x004: st.frame.64 IR2 [IRZ -8]",
        "0x008: copy.typed -8 -16 " + Hex(ti),
        "0x019: ld.frame.64 IR1 [IRZ -8]",
        "0x01d: ret"
    );

    auto res = Interpret(code, frame, U64(v), U64(m));
    EXPECT_EQ(res.u64, (v & UINT64(0xffffffff)) | (m & UINT64(0xffffffff00000000)));
}

// lea.stack.param's offset is a byte offset, not a slot index: st.rec.32 through lea(4) lands in
// bytes 4..7 of the word stored through lea(0), so the loaded word is v's low half under m's low
// half. A dropped offset (same address) or slot scaling (4 slots = 32 bytes away) fails it.
GENERIC_TEST(LeaStackParamMid4, v, m)
{
    Emitter e;
    e.LeaStackParam(IReg::IR9, 0);  /* base of the stack-args area   */
    e.LeaStackParam(IReg::IR10, 4); /* base + 4 bytes                */
    e.StoreRec(StoreAccessKind::ST_64, IReg::IR1, IReg::IR9, 0);
    e.StoreRec(StoreAccessKind::ST_32, IReg::IR2, IReg::IR10, 0);
    e.LoadRec(LoadAccessKind::LD_64, IReg::IR1, IReg::IR9, 0);
    e.Ret();

    auto code = e.Build(heap);
    CHECK_DISASM(
        code,
        "0x000: lea.stack.param IR9 0x0",
        "0x004: lea.stack.param IR10 0x4",
        "0x008: st.rec.64 IR1 [IR9 0x0]",
        "0x00c: st.rec.32 IR2 [IR10 0x0]",
        "0x010: ld.rec.64 IR1 [IR9 0x0]",
        "0x014: ret"
    );

    auto res = Interpret(code, U64(v), U64(m));
    EXPECT_EQ(res.u64, (v & UINT64(0xffffffff)) | ((m & UINT64(0xffffffff)) << 32));
}

} // namespace Emitter
} // namespace Cbc
