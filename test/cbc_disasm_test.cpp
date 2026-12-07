#include <gtest/gtest.h>
#include <sstream>

#include "cbc/formater_rt.h"
#include "cbc/isa_disasm.h"
#include "cbc/isa_parser.h"
#include "cbc/isa_rt.h"
#include "engine/engine.h"
#include "engine/image/reader.h"
#include "interpreter/function_handle.h"
#include "interpreter/loggers.h"

#include "engine/options.h"
#include "testutils.h"
#include "utils/ostream.h"

static LimitedHeap<16384> heap;

class CbcDisasmTest : public testing::Test {
    void SetUp() override
    {
        heap.Reset();
    }

    void TearDown() override {}
};

static void CompareWith(std::string_view fileName, std::string const& expected)
{
    Engine::Loader loader;

    auto file       = OpenAsm(std::string(fileName));
    bool successful = loader.Load(std::move(file), fileName);
    ASSERT_TRUE(successful);

    auto& engine = loader.Build();
    Engine::Session session(engine);

    auto mainId = engine.FindMain(session, fileName);
    ASSERT_TRUE(mainId.has_value());

    auto def  = Decode::Read(session, mainId.value());
    auto code = Decode::Read(session, def.MethodCode().value());

    Resolution::Resolver resolver(session, mainId.value());

    Stream::StringBuffer stream;
    Cbc::TryDisasm(stream, code, &resolver);

    ASSERT_EQ(expected, stream.ToString());
}

TEST_ASM(CbcDisasmTest, VirtCall)
{
    std::string expected = "0: newobj IR1, @default:Foo\n"
                           "3: call.virtual @default:Foo.foo()Void (1, 1) [IR1]\n"
                           "7: ret.W64 IR1\n";
    CompareWith("cbc-virt-call.asm", expected);
}

TEST_ASM(CbcDisasmTest, Cast)
{
    std::string expected = " 0: mov.W64 IR1, 1\n"
                           " 3: cast I64, I32, IR1, IR1\n"
                           " 6: cast U32, U64, IR1, IR1\n"
                           " 9: checked.cast I8, I32, IR1, IR1\n"
                           "12: ret.W64 IR1\n";
    CompareWith("cast.asm", expected);
}

// Direct disasm of the InitOption Option opcodes via Cbc::RT::Log.
// These verify the ISA-RT opcode-table format strings round-trip:
//   INIT_NONE_GENERIC_OPT0 -> "init.none.g0 $1ir"
//   INIT_SOME_GENERIC_OPT0 -> "init.some.g0 $0ir $1ir"
// where $0 = option (src), $1 = underlyingTi.
static std::string RtLog(Cbc::RT::InitOption args)
{
    Stream::StringBuffer stream;
    uint8_t bytecode[] = { static_cast<uint8_t>(args.opc),
                           static_cast<uint8_t>((args.underlyingTi.Raw() << 4) | args.src.Raw()) };
    Cbc::RT::Log(nullptr, stream, bytecode, bytecode, Interpretation::Log::skipThreshold + 1);
    return stream.ToString();
}

TEST(CbcRtDisasmTest, InitNoneGeneric)
{
    // operands = { option, underlyingTi }; only $1 (underlyingTi) used.
    Cbc::RT::InitOption args {
        .opc          = Cbc::RT::Opcode::INIT_NONE_GENERIC_OPT0,
        .src          = Cbc::IReg::IRZ,
        .underlyingTi = Cbc::IReg::IR1,
    };
    EXPECT_EQ("0x000: init.none.g0 IR1\n", RtLog(args));
}

TEST(CbcRtDisasmTest, InitSomeGeneric)
{
    Cbc::RT::InitOption args {
        .opc          = Cbc::RT::Opcode::INIT_SOME_GENERIC_OPT0,
        .src          = Cbc::IReg::IR2,
        .underlyingTi = Cbc::IReg::IR1,
    };
    EXPECT_EQ("0x000: init.some.g0 IR2 IR1\n", RtLog(args));
}

TEST(CbcRtDisasmTest, SingleInstructionAtOffset)
{
    uint8_t bytecode[] = { Cbc::RT::Opcode::NOP, Cbc::RT::Opcode::INIT_SOME_GENERIC_OPT0, 0x12, Cbc::RT::Opcode::RET };
    Stream::StringBuffer stream;
    Cbc::RT::Log(nullptr, stream, bytecode + 1, bytecode, Interpretation::Log::skipThreshold + 1);
    EXPECT_EQ("0x001: init.some.g0 IR2 IR1\n", stream.ToString());
    EXPECT_EQ(Cbc::RT::Opcode::RET, bytecode[3]);
}

TEST(CbcRtDisasmTest, SkipsAtThreshold)
{
    Stream::StringBuffer stream;
    Cbc::RT::Log(nullptr, stream, nullptr, nullptr, Interpretation::Log::skipThreshold);
    EXPECT_TRUE(stream.ToString().empty());
}
