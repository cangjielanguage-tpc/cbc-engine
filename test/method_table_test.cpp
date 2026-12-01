#include <gtest/gtest.h>

#include "engine/decode/reader.h"
#include "engine/engine.h"
#include "engine/method_table.h"
#include "engine/terms.h"
#include "testutils.h"

namespace {

class MethodTableTest : public testing::Test {};

TEST_ASM(MethodTableTest, SpecializedBridgeRetainsSlotAndOverloadIdentity)
{
    Engine::Loader loader;
    ASSERT_TRUE(loader.Load(OpenAsm("virtual-bridge.asm"), "virtual-bridge.asm"));
    auto& engine = loader.Build();
    Engine::Session session(engine);
    auto make = [&](Engine::TermKind kind, std::initializer_list<Engine::Term> args) {
        return Engine::TermManager::NewTermWithId(session, Engine::TagTermId(kind),
            kind != Engine::TermKind::TUPLE, { args.begin(), args.size() });
    };
    auto i64 = Engine::Term::Predefined(Engine::TermKind::I64);
    auto tuple = make(Engine::TermKind::TUPLE, { i64 });
    auto pair = make(Engine::TermKind::TUPLE, { i64, i64 });
    auto box = make(Engine::TermKind::BOX, { tuple });
    auto signature = [&](Engine::Term type) { return make(Engine::TermKind::FUNCTIONAL, { type, type }); };
    auto& terms = Engine::TermManager::Of(session);
    auto& tables = Engine::MethodTableManager::Of(session);
    for (auto typeName : { "Concrete", "Derived" }) {
        auto type = terms.NewAotTerm(session, typeName, {}, true);
        auto table = tables.GetMethodTable(session, type);
        ASSERT_TRUE(table.has_value());
        auto inherited = (*table)->Resolve(session, { "roundtrip", signature(tuple) });
        auto bridge = (*table)->Resolve(session, { "roundtrip", signature(box) });
        auto overload = (*table)->Resolve(session, { "roundtrip", signature(pair) });
        ASSERT_TRUE(inherited.has_value());
        ASSERT_TRUE(bridge.has_value());
        ASSERT_TRUE(overload.has_value());
        EXPECT_EQ(inherited->method, bridge->method);
        EXPECT_NE(inherited->method, overload->method);
        EXPECT_NE(inherited->slotMethod, inherited->method);
        auto method = Decode::Read(session, inherited->method);
        EXPECT_EQ(Decode::Read(session, method.TypeName()), typeName);
        EXPECT_FALSE(method.GetFlags().Is(Image::MethodFlag::ABSTRACT));
        size_t count = 0;
        for (auto st : (*table)->Interfaces()) {
            for (auto entry : st.Entries()) {
                if (entry.method == inherited->method) ++count;
            }
        }
        EXPECT_EQ(count, 2u);
    }
    auto incompatible = tables.GetMethodTable(session, terms.NewAotTerm(session, "Incompatible", {}, true));
    ASSERT_TRUE(incompatible.has_value());
    auto slot = (*incompatible)->Resolve(session, { "roundtrip", signature(tuple) });
    ASSERT_TRUE(slot.has_value());
    EXPECT_TRUE(Decode::Read(session, slot->method).GetFlags().Is(Image::MethodFlag::ABSTRACT));
}

} // namespace
