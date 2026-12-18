// Kleefication of test/store_frame_imm_decode_test.cpp (rewrite-plan.md row #17, MERGED COMMIT ORDER
// step 5): encoder+decoder round trip for the STORE_FRAME_IMM_{1,2,4,8} family. The original file
// contained nothing but eight hand-built byte arrays decoded with StoreFrameImm::Decode (decode-result
// assertions only -- no exact-byte-layout or disassembly checks), so it is deleted; this file is its
// complete replacement.
//
// One GENERIC_TEST per imm field width, two symbolic vars (imm, offs):
//   - `imm` is width-masked to the imm field size of the instruction (imm & FieldMask(bits)) -- the
//     same normalization math.cpp applies with ClampBits. SUITE_INPUT rows are shared by every case
//     of the file in the ordinary build, so per-width legal ranges cannot be expressed with Assume
//     (a corpus row generated for the 64-bit case would violate the Assume of the 8-bit case and vice
//     versa); masking keeps every row legal for every case while the width decides how much of the
//     symbolic word is the field.
//   - `offs` is constrained with Assume to the legal range derived from the source: the encoder writes
//     any 32-bit pattern (buf.AddW32(uint32(offs))) and the decoder reads it back as int32, so the
//     offs field spans the full int32 range -- offs <= UINT32_MAX -- and the oracle sign-interprets it
//     (the original tests encoded -4 as the little-endian pattern FC FF FF FF).
//
// Oracles (hand-written, the round-trip identity):
//   dec.imm == masked imm: the emitter stores the low bits of the imm in the narrowest opcode whose
//     signed width fits it and the decoder sign-extends them back, so the composition is the identity
//     for every imm word (negative corners included: a 0x80..0xFF first byte decodes to a negative imm).
//   dec.opc == ExpectedOpcode(immField): pins the documented narrowest-fitting-width policy of the
//     emitter for ST_64 (the original Positive1 row asserted the opcode explicitly); FitsSigned is a
//     two's complement range check written from C semantics, not the emitter's own predicate.
//   dec.stk == ST_64 and dec.offs == int32 offs field: constant echo / sign-interpretation of the field.
// The regression rows keep the original tests' exact constants (0x7F, 0x1234, 0x12345678,
// 0x1122334455667788, all-ones imm, offs -4) as ordinary-build samples; KLEE adds the branch corners.

#include <cstdint>

#include "../../emit_test_common.h"
#include "../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

SUITE_NAME(EmitTest)

SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000000},
    {0x0000000000000080, 0x0000000000000000},
    {0x0000000000008000, 0x0000000000000000},
    {0x0000000080000000, 0x0000000000000000},
    {0x0100000000000000, 0x0000000000000000},
    {0x000000000000007f, 0x00000000fffffffc},
    {0x00000000000000ff, 0x00000000fffffffc},
    {0x0000000000008000, 0x00000000fffffffc},
    {0x0000000000001234, 0x00000000fffffffc},
    {0x0000000012345678, 0x00000000fffffffc},
    {0x1122334455667788, 0x00000000fffffffc},
    {0xffffffff80000000, 0x00000000fffffffc},
    {0xffffffffffff8000, 0x00000000fffffffc},
    {0xffffffffffffffff, 0x00000000fffffffc},
)

// lowest `bits` bits set (bits == 64 -> the full word)
static constexpr uint64_t FieldMask(uint32_t bits) { return bits >= 64 ? UINT64_MAX : (UINT64_C(1) << bits) - 1; }

// value fits into `bits` signed bits (two's complement word): inside the non-negative range
// [0, 2^(bits-1)) or inside the mirrored negative range [2^64 - 2^(bits-1), 2^64)
static constexpr bool FitsSigned(uint64_t value, uint32_t bits)
{
    const uint64_t half = UINT64_C(1) << (bits - 1);
    return (value < half) | (value >= (UINT64_C(0) - half));
}

// documented emitter policy for ST_64: the narrowest signed imm width that fits
static constexpr RT::Opcode ExpectedOpcode(uint64_t imm)
{
    if (FitsSigned(imm, 8)) {
        return RT::Opcode::STORE_FRAME_IMM_1;
    } else if (FitsSigned(imm, 16)) {
        return RT::Opcode::STORE_FRAME_IMM_2;
    } else if (FitsSigned(imm, 32)) {
        return RT::Opcode::STORE_FRAME_IMM_4;
    }
    return RT::Opcode::STORE_FRAME_IMM_8;
}

// the encoded offs field is a full 32-bit word: AddW32(uint32(offs)) -> int32(Read32())
static void AssumeOffsDomain(uint64_t offs) { klee_test::Assume(offs <= UINT32_MAX); }

#define STORE_FRAME_IMM_CASE(NAME, BITS)                                                       \
    GENERIC_TEST(NAME, imm, offs)                                                              \
    {                                                                                          \
        AssumeOffsDomain(offs);                                                                \
        constexpr uint64_t kMask = FieldMask(BITS);                                            \
        const uint64_t immField = imm & kMask;                                                 \
        const int32_t offsField = INT32(UINT32(offs));                                         \
                                                                                               \
        Emitter e;                                                                             \
        e.StoreFrameImm(StoreAccessKind::ST_64, immField, offsField);                          \
        auto code = e.Build(heap);                                                             \
                                                                                               \
        Decoder::ByteReader reader = MakeReader(code);                                         \
        const auto dec = RT::StoreFrameImm::Decode(reader);                                    \
        EXPECT_EQ(dec.opc, ExpectedOpcode(immField));                                          \
        EXPECT_EQ(dec.stk, StoreAccessKind::ST_64);                                            \
        EXPECT_EQ(dec.imm, immField);                                                          \
        EXPECT_EQ(dec.offs, offsField);                                                        \
    }

// the imm field of st.frame.imm.N is N bytes wide (U8/U16/U32/U64 in the ISA table)
STORE_FRAME_IMM_CASE(Imm1, 8)
STORE_FRAME_IMM_CASE(Imm2, 16)
STORE_FRAME_IMM_CASE(Imm4, 32)
STORE_FRAME_IMM_CASE(Imm8, 64)

} // namespace Emitter
} // namespace Cbc
