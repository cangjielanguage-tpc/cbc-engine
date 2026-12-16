#include <gtest/gtest.h>

#include "interpreter/implicit_exceptions.h"

static void Thrower(int) {}

static void OtherThrower(int) {}

TEST(ImplicitThrowerDeathTest, MissingThrowerIsFatal)
{
    void (*slot)(int) = nullptr;
    Interpretation::SetImplicitThrower(slot, nullptr);
    ASSERT_NE(slot, nullptr);
    EXPECT_DEATH(slot(2), "implicit exception 2 .* no thrower is available");
}

TEST(ImplicitThrowerTest, ProvidedThrowerIsInstalledAndKept)
{
    void (*slot)(int) = nullptr;
    Interpretation::SetImplicitThrower(slot, nullptr);
    Interpretation::SetImplicitThrower(slot, reinterpret_cast<void*>(&Thrower));
    EXPECT_EQ(slot, &Thrower);
    Interpretation::SetImplicitThrower(slot, nullptr);
    EXPECT_EQ(slot, &Thrower);
    Interpretation::SetImplicitThrower(slot, reinterpret_cast<void*>(&OtherThrower));
    EXPECT_EQ(slot, &OtherThrower);
}
