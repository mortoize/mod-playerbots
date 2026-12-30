/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "TocrStrategy.h"

namespace
{
using C = Tocr::Colour;

TEST(TocrTwinsTest, OnlyOriginalSelfClickRecords)
{
    EXPECT_TRUE(Tocr::EssenceRecord(34567, 65684, 3, 0));
    EXPECT_TRUE(Tocr::EssenceRecord(34568, 65686, 3, 0));
    EXPECT_FALSE(Tocr::EssenceRecord(34567, 65686, 3, 0));
    EXPECT_FALSE(Tocr::EssenceRecord(34568, 65686, 1, 0));
    EXPECT_FALSE(Tocr::EssenceRecord(34568, 65686, 3, 1));
}

TEST(TocrTwinsTest, SplitInitiallyAndWaitForAuraBeforeAttack)
{
    Tocr::TwinState state{};
    state.Initial = C::Dark;
    EXPECT_EQ(Tocr::Desired(state), C::Dark);
    EXPECT_EQ(Tocr::TwinTarget(state), C::None);
    state.Essence = C::Dark;
    EXPECT_EQ(Tocr::TwinTarget(state), C::Light);
    state.Initial = C::Light;
    EXPECT_EQ(Tocr::Desired(state), C::Dark);
}

TEST(TocrTwinsTest, VortexPrecedesTouchThenTakeMatchingTouch)
{
    Tocr::TwinState state{};
    state.Vortex = C::Light;
    state.Touch = C::Dark;
    EXPECT_EQ(Tocr::Desired(state), C::Light);
    state.Vortex = C::None;
    EXPECT_EQ(Tocr::Desired(state), C::Dark);
}

TEST(TocrTwinsTest, BreakShieldBeforeKickAndDoNotSpendPactRunning)
{
    Tocr::TwinState state{};
    state.Pact = C::Light;
    state.Essence = C::Light;
    EXPECT_EQ(Tocr::Desired(state), C::Dark);
    EXPECT_EQ(Tocr::TwinTarget(state), C::Light);
    EXPECT_FALSE(Tocr::MayLeavePosition(state));
    EXPECT_FALSE(Tocr::PactKick(true, true));
    EXPECT_FALSE(Tocr::PactKick(false, false));
    EXPECT_TRUE(Tocr::PactKick(true, false));
    state.Touch = C::Dark;
    EXPECT_TRUE(Tocr::MayLeavePosition(state));
}

TEST(TocrTwinsTest, TankKeepsOwnTwinThroughSisterPact)
{
    Tocr::TwinState state{};
    state.Tank = C::Dark;
    state.Pact = C::Light;
    EXPECT_EQ(Tocr::TwinTarget(state), C::Dark);
    state.Vortex = C::Light;
    EXPECT_EQ(Tocr::Desired(state), C::Light);
    EXPECT_FALSE(Tocr::MayLeavePosition(state));
}

TEST(TocrTwinsTest, ConflictingAndMissingColourAreNotAPositiveSignal)
{
    EXPECT_EQ(Tocr::ColourOf(false, false), C::None);
    EXPECT_EQ(Tocr::ColourOf(true, true), C::None);
    EXPECT_EQ(Tocr::Opposite(C::None), C::None);
    EXPECT_EQ(Tocr::Opposite(C::Light), C::Dark);
    EXPECT_EQ(Tocr::Opposite(C::Dark), C::Light);
}
}  // namespace
