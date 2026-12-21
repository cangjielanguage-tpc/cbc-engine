#include <gtest/gtest.h>

#include "engine/decode/reader.h"
#include "engine/terms.h"
#include <algorithm>
#include <cstring>
#include <vector>

namespace {

class TypeReferenceFile final : public IO::RandomAccessFile {
public:
    explicit TypeReferenceFile(std::vector<std::vector<uint8_t>> const& terms) : bytes(4096, 0)
    {
        std::memcpy(bytes.data(), "CBC\1", 4);
        Put32(4, 64);
        Put32(8, 256);
        Put32(12, 72);
        Put32(16, 96);
        for (size_t position = 20; position <= 32; position += 4) {
            Put32(position, UINT32_MAX);
        }
        bytes[112] = terms.size();
        Put32(113, 128);
        std::string_view name = "missing.Type";
        bytes[256] = name.size();
        std::memcpy(bytes.data() + 257, name.data(), name.size());
        size_t offset = 32;
        for (size_t index = 0; index < terms.size(); ++index) {
            Put32(128 + index * 4, offset);
            std::copy(terms[index].begin(), terms[index].end(), bytes.begin() + 256 + offset);
            offset += terms[index].size();
        }
    }

    size_t FileLength() const override { return bytes.size(); }

    size_t Peek(char* target, size_t position, size_t length) const override
    {
        if (position >= bytes.size()) {
            return 0;
        }
        length = std::min(length, bytes.size() - position);
        std::memcpy(target, bytes.data() + position, length);
        return length;
    }

private:
    void Put32(size_t position, uint32_t value)
    {
        for (size_t index = 0; index < 4; ++index) {
            bytes[position + index] = value >> (index * 8);
        }
    }

    std::vector<uint8_t> bytes;
};

class TypeReferenceResolutionTest : public testing::Test {
protected:
    Engine::Loader loader;

    void Load(std::vector<std::vector<uint8_t>> const& terms)
    {
        ASSERT_TRUE(loader.Load(std::make_unique<TypeReferenceFile>(terms), "types"));
    }

    Engine::Term Resolve(Engine::Session& session, uint32_t index)
    {
        return Engine::TermManager::Resolve(session, { Image::RefId<Engine::Term>(index), Image::FileId(0) });
    }
};

TEST_F(TypeReferenceResolutionTest, ResolvesEveryBuiltin)
{
    Load({});
    Engine::Session session(loader.Build());
    for (uint32_t index = 0; index < Engine::FIRST_NON_PRIMITIVE; ++index) {
        EXPECT_EQ(Resolve(session, index), Engine::Term::Predefined(Engine::TermKind(index))) << index;
    }
}

TEST_F(TypeReferenceResolutionTest, ResolvesNestedGenericChildren)
{
    Load({ { 0x12, 2, 22, 23 }, { 0x8, 3 }, { 0xc, 1, 9, 24 }, { 0x7, 2 } });
    Engine::Session session(loader.Build());
    auto term = Resolve(session, 21);
    ASSERT_EQ(term.GetKind(), Engine::TermKind::TUPLE);
    EXPECT_TRUE(term.IsRecord());
    EXPECT_TRUE(term.IsGeneric());
    EXPECT_EQ(term.Subterm(0), Engine::Term::ClassTypeVariable(3));
    EXPECT_EQ(term.Subterm(1).GetKind(), Engine::TermKind::FUNCTIONAL);
    EXPECT_TRUE(term.Subterm(1).IsReference());
    EXPECT_EQ(term.Subterm(1).Subterm(0), Engine::Term::Predefined(Engine::TermKind::I32));
    EXPECT_EQ(term.Subterm(1).Subterm(1), Engine::Term::FuncTypeVariable(2));
}

TEST_F(TypeReferenceResolutionTest, ResolvesAotFallbackFromTree)
{
    Load({ { 0x10, 0, 1, 22 }, { 0x12, 2, 9, 12 } });
    Engine::Session session(loader.Build());
    auto term = Resolve(session, 21);
    ASSERT_EQ(term.GetKind(), Engine::TermKind::AOT_TYPE);
    EXPECT_TRUE(term.IsReference());
    ASSERT_EQ(term.GetLength(), 1);
    EXPECT_EQ(term.Subterm(0).GetKind(), Engine::TermKind::TUPLE);
    EXPECT_EQ(term.Subterm(0).Subterm(1).GetKind(), Engine::TermKind::I64);
}

TEST_F(TypeReferenceResolutionTest, PropagatesUndefinedChildren)
{
    Load({ { 0x12, 1, 22 }, { 0x1, 0 } });
    Engine::Session session(loader.Build());
    EXPECT_EQ(Resolve(session, 21).GetKind(), Engine::TermKind::UNDEFINED);
}

TEST_F(TypeReferenceResolutionTest, ResolvesUnaryAndArrayPayloads)
{
    Load({ { 0xb, 9 }, { 0x4, 0xac, 2, 12 }, { 0x6, 9 }, { 0x13, 9 }, { 0x3, 9 }, { 0x18, 1, 9 } });
    Engine::Session session(loader.Build());
    EXPECT_EQ(Resolve(session, 21).GetKind(), Engine::TermKind::NULLABLE);
    auto array = Resolve(session, 22);
    EXPECT_EQ(array.GetKind(), Engine::TermKind::VARRAY);
    EXPECT_EQ(array.Subterm(0).GetKind(), Engine::TermKind::I64);
    EXPECT_EQ(Resolve(session, 23).GetKind(), Engine::TermKind::C_POINTER);
    EXPECT_TRUE(Resolve(session, 24).IsReference());
    EXPECT_TRUE(Resolve(session, 25).IsReference());
    EXPECT_EQ(Resolve(session, 26).GetKind(), Engine::TermKind::PACKED_TUPLE_HACK);
}

TEST_F(TypeReferenceResolutionTest, PreservesLargeTupleAndFunctionArities)
{
    std::vector<uint8_t> tuple { 0x12, 0xac, 2 };
    tuple.insert(tuple.end(), 300, 9);
    std::vector<uint8_t> function { 0xc, 255 };
    function.insert(function.end(), 256, 12);
    Load({ tuple, function });
    Engine::Session session(loader.Build());
    auto tupleTerm = Resolve(session, 21);
    ASSERT_EQ(tupleTerm.GetLength(), 300);
    EXPECT_EQ(tupleTerm.Subterm(299).GetKind(), Engine::TermKind::I32);
    auto functionTerm = Resolve(session, 22);
    ASSERT_EQ(functionTerm.GetLength(), 256);
    EXPECT_EQ(functionTerm.Subterm(255).GetKind(), Engine::TermKind::I64);
}

TEST_F(TypeReferenceResolutionTest, ParsesNamesWithoutResolvingDefinitions)
{
    Load({ { 0x1, 0 } });
    Engine::Session session(loader.Build());
    auto* ref = Decode::Read(session, Image::RefIdentifier<Image::TypeReference*>(Image::RefId<Image::TypeReference*>(21), Image::FileId(0)));
    EXPECT_EQ(ref->tag, Image::REF);
    EXPECT_EQ(Decode::Read(session, ref->name), "missing.Type");
    EXPECT_EQ(Resolve(session, 21).GetKind(), Engine::TermKind::UNDEFINED);
}

}
