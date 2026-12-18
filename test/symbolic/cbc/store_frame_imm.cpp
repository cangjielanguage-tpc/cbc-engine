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
)

static constexpr uint64_t FieldMask(uint32_t bits) { return bits >= 64 ? UINT64_MAX : (UINT64_C(1) << bits) - 1; }

static constexpr bool FitsSigned(uint64_t value, uint32_t bits)
{
    const uint64_t half = UINT64_C(1) << (bits - 1);
    return (value < half) | (value >= (UINT64_C(0) - half));
}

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

static void AssumeOffsDomain(uint64_t offs) { klee_test::Assume(offs <= UINT32_MAX); }

#define STORE_FRAME_IMM_CASE(NAME, BITS)                                                       \
    GENERIC_TEST(NAME, imm, offs)                                                              \
    {                                                                                          \
        AssumeOffsDomain(offs);                                                                \
        constexpr uint64_t mask = FieldMask(BITS);                                             \
        const uint64_t immField = imm & mask;                                                  \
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

STORE_FRAME_IMM_CASE(Imm1, 8)
STORE_FRAME_IMM_CASE(Imm2, 16)
STORE_FRAME_IMM_CASE(Imm4, 32)
STORE_FRAME_IMM_CASE(Imm8, 64)

} // namespace Emitter
} // namespace Cbc
