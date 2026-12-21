#include <gtest/gtest.h>

#include "engine/decode/reader.h"
#include "engine/engine.h"
#include "engine/image/io/byte_array_random_access_file.h"
#include <cstring>
#include <vector>

namespace {

template <typename Reference> static Reference ReadReference(std::vector<uint8_t> const& reference)
{
    Utils::Vector<char> bytes(512);
    std::memset(bytes.Data(), 0, bytes.Size());
    std::memcpy(bytes.Data(), "CBC\1", 4);
    auto put32 = [&](size_t position, uint32_t value) {
        for (size_t index = 0; index < 4; ++index)
            bytes[position + index] = value >> (index * 8);
    };
    put32(4, 64);
    put32(8, 256);
    put32(12, 72);
    put32(16, 96);
    for (size_t position = 20; position <= 32; position += 4)
        put32(position, UINT32_MAX);
    std::memcpy(bytes.Data() + 256, reference.data(), reference.size());
    Engine::Loader loader;
    EXPECT_TRUE(loader.Load(std::make_unique<IO::ByteArrayRandomAccessFile>(std::move(bytes)), "reference.cbc"));
    auto& engine = loader.Build();
    Engine::Session session(engine);
    return Decode::Read<Reference>(
        session, Image::Identifier<Reference>(Image::Offset<Reference>(0), Image::FileId(0))
    );
}

TEST(InlineAotReference, MethodPayloads)
{
    auto plain = ReadReference<Image::MethodReference>({ 0, 0, 0, 0, 0, 9, 9 });
    EXPECT_EQ(plain.aotData.kind, Image::MethodAotData::NONE);
    auto direct = ReadReference<Image::MethodReference>({ 0, 0, 0, 0, 0x40, 9, 9, 0, 0x78, 0x56, 0x34, 0x12 });
    EXPECT_EQ(direct.aotData.directCall.linkangeName.GetOffset(), Image::Offset<Image::String>(0x12345678u));
    auto virt = ReadReference<Image::MethodReference>({ 0, 0, 0, 0, 0x40, 9, 9, 1, 0x34, 0x12, 0x78, 0x56 });
    EXPECT_EQ(virt.aotData.virtualCall.methodNum, 0x1234);
    EXPECT_EQ(virt.aotData.virtualCall.extDefNum, 0x5678);
    auto interf = ReadReference<Image::MethodReference>({ 0, 0, 0, 0, 0x40, 9, 9, 2, 0x34, 0x12 });
    EXPECT_EQ(interf.aotData.interfaceCall.inum, 0x1234);
    auto generic = ReadReference<Image::MethodReference>({ 0, 0, 0, 0, 0x44, 9, 9, 21, 2, 0x34, 0x12 });
    EXPECT_EQ(generic.tvars.GetIndex().GetValue(), 21u);
    EXPECT_EQ(generic.aotData.interfaceCall.inum, 0x1234);
}

TEST(InlineAotReference, FieldPayloads)
{
    auto plain = ReadReference<Image::FieldReference>({ 0, 0, 0, 0, 0, 9, 9 });
    EXPECT_EQ(plain.aotData.kind, Image::FieldAotData::NONE);
    auto stat = ReadReference<Image::FieldReference>({ 0x40, 0, 0, 0, 0, 9, 9, 0x78, 0x56, 0x34, 0x12 });
    EXPECT_EQ(stat.aotData.staticField.linkangeName.GetOffset(), Image::Offset<Image::String>(0x12345678u));
    auto instance = ReadReference<Image::FieldReference>({ 0x80, 0, 0, 0, 0, 9, 9, 0x78, 0x56, 0x34, 0x12 });
    EXPECT_EQ(instance.aotData.instanceField.ordinal, 0x12345678u);
}

TEST(InlineAotReference, IgnoresAotKindOnNonSingleFields)
{
    for (uint8_t upper : { 0x40, 0x80, 0xc0 }) {
        auto indexed = ReadReference<Image::FieldReference>({ uint8_t(upper | 1), 7, 0, 0, 0, 9, 9 });
        EXPECT_EQ(indexed.tag, Image::CONST_INDEX);
        EXPECT_EQ(indexed.constIndex.idx, 7u);
        EXPECT_EQ(indexed.aotData.kind, Image::FieldAotData::NONE);
        auto multi = ReadReference<Image::FieldReference>({ uint8_t(upper | 2), 0 });
        EXPECT_EQ(multi.tag, Image::MULTI);
        EXPECT_EQ(multi.multi.length, 0u);
        EXPECT_EQ(multi.aotData.kind, Image::FieldAotData::NONE);
        auto none = ReadReference<Image::FieldReference>({ uint8_t(upper | 3), 9 });
        EXPECT_EQ(none.tag, Image::NONE);
        EXPECT_EQ(none.none.sig.GetIndex().GetValue(), 9u);
        EXPECT_EQ(none.aotData.kind, Image::FieldAotData::NONE);
    }
}

TEST(InlineAotReference, RejectsInvalidMethodPayloadKinds)
{
    EXPECT_DEATH(
        ReadReference<Image::MethodReference>({ 0, 0, 0, 0, 0x40, 9, 9, 3, 0, 0, 0, 0 }), "Unknown method AOT data kind"
    );
    EXPECT_DEATH(
        ReadReference<Image::MethodReference>({ 0, 0, 0, 0, 0x40, 9, 9, 255 }), "Unknown method AOT data kind"
    );
}

}
