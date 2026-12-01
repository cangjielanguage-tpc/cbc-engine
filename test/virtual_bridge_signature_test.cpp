#include <gtest/gtest.h>

#include "engine/engine.h"
#include "engine/terms.h"

namespace {

class VirtualBridgeSignatureTest : public testing::Test {
protected:
    Engine::Loader loader;
    Engine::Session session { loader.Build() };
    Engine::Term variable = Engine::Term::ClassTypeVariable(0);
    Engine::Term i64 = Engine::Term::Predefined(Engine::TermKind::I64);

    Engine::Term Make(Engine::TermKind kind, bool reference, std::initializer_list<Engine::Term> terms)
    {
        return Engine::TermManager::NewTermWithId(session, Engine::TagTermId(kind), reference,
                                                { terms.begin(), terms.size() });
    }

    Engine::Term Box(Engine::Term type) { return Make(Engine::TermKind::BOX, true, { type }); }
    Engine::Term Tuple(Engine::Term type) { return Make(Engine::TermKind::TUPLE, false, { type }); }
    Engine::Term Signature(Engine::Term parameter, Engine::Term result)
    {
        return Make(Engine::TermKind::FUNCTIONAL, true, { parameter, result });
    }

    Engine::Term Bridge(Engine::Term signature, Engine::Term argument)
    {
        auto context = Make(Engine::TermKind::GENERIC_CONTEXT, true, { argument });
        return Engine::VirtualBridgeSignature(session, signature, context);
    }
};

TEST_F(VirtualBridgeSignatureTest, BoxesWholeCompoundNotItsLeaves)
{
    EXPECT_EQ(Bridge(Signature(Tuple(variable), Tuple(variable)), i64),
              Signature(Box(Tuple(i64)), Box(Tuple(i64))));
    EXPECT_EQ(Bridge(Signature(Tuple(Tuple(variable)), i64), i64),
              Signature(Box(Tuple(Tuple(i64))), i64));
}

TEST_F(VirtualBridgeSignatureTest, KeepsUnchangedShapesAndGenericParameters)
{
    auto signature = Signature(Tuple(variable), Tuple(variable));
    EXPECT_EQ(Bridge(signature, variable), signature);
    auto local = Engine::Term::FuncTypeVariable(0);
    EXPECT_EQ(Bridge(Signature(local, local), i64), Signature(local, local));
    EXPECT_EQ(Bridge(Signature(Tuple(i64), i64), i64), Signature(Tuple(i64), i64));
}

TEST_F(VirtualBridgeSignatureTest, DistinguishesNativeReferenceAndRecordKinds)
{
    auto reference = Engine::TermManager::Of(session).NewAotTerm(session, "test.Ref", {}, true);
    auto record = Engine::TermManager::Of(session).NewAotTerm(session, "test.Record", {}, false);
    EXPECT_EQ(Bridge(Signature(variable, variable), reference), Signature(reference, reference));
    EXPECT_EQ(Bridge(Signature(variable, variable), record), Signature(Box(record), Box(record)));
    EXPECT_EQ(Bridge(Signature(Tuple(variable), i64), reference), Signature(Box(Tuple(reference)), i64));
}

TEST_F(VirtualBridgeSignatureTest, PreservesExistingBoxesAndExactSpecializedIdentity)
{
    auto signature = Signature(Box(Tuple(variable)), Box(Tuple(variable)));
    EXPECT_EQ(Bridge(signature, i64), Signature(Box(Tuple(i64)), Box(Tuple(i64))));
    EXPECT_NE(Bridge(Signature(Tuple(variable), i64), i64),
              Bridge(Signature(Tuple(variable), i64), Engine::Term::Predefined(Engine::TermKind::F64)));
}

} // namespace
