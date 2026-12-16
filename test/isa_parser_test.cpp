#include <gtest/gtest.h>

#include <cstdint>

#include "cbc/isa.h"
#include "cbc/isa_disasm_extended.h"
#include "utils/ostream.h"

template <size_t N> static void Parse(uint8_t (&code)[N])
{
    Stream::StringBuffer out;
    Cbc::RawDisasm(out, code, code + N);
}

TEST(IsaParserDeathTest, UnknownOpcode)
{
    uint8_t code[] = { 0xff };
    EXPECT_DEATH(Parse(code), "unknown CBC opcode 0xff");
}

TEST(IsaParserDeathTest, EndMarker)
{
    uint8_t code[] = { Cbc::Opcode::_END };
    EXPECT_DEATH(Parse(code), "invalid CBC opcode");
}

TEST(IsaParserDeathTest, RepeatedWidePrefix)
{
    uint8_t code[] = { Cbc::Opcode::WidePrefix, Cbc::Opcode::WidePrefix };
    EXPECT_DEATH(Parse(code), "invalid CBC opcode");
}
