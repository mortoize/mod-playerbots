/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include <limits>
#include <vector>

#include "PveOnyxiaWarderPolicy.h"

namespace
{
using namespace PlayerbotPve::OnyxiaWarder;

TEST(PveOnyxiaWarderTest, CloseTwoLegGapBeforeAnotherTankAdvanceOnlyInThrowRange)
{
    EXPECT_TRUE(RallyAtTank(true, 10.732f));
    EXPECT_TRUE(RallyAtTank(true, 12.0f));
    EXPECT_FALSE(RallyAtTank(false, 10.732f));
    EXPECT_FALSE(RallyAtTank(true, 6.0f));
    EXPECT_FALSE(RallyAtTank(true, 12.01f));
    EXPECT_FALSE(RallyAtTank(true, std::numeric_limits<float>::quiet_NaN()));
}

TEST(PveOnyxiaWarderTest, FrostboltRequiresExactBaseAndModifiedDistanceEvenWithNativeCombatReach)
{
    EXPECT_TRUE(SpellInReach(30, 0, 30, 30, true, true, false, true));
    EXPECT_FALSE(SpellInReach(30.01f, 0, 30, 36, true, true, false, true));
    EXPECT_FALSE(SpellInReach(27.01f, 0, 30, 27, true, true, false, true));
    EXPECT_TRUE(SpellInReach(27, 0, 30, 27, true, true, false, true));
    EXPECT_FALSE(SpellInReach(2, 3, 30, 27, true, true, false, true));
    EXPECT_FALSE(SpellInReach(25, 0, 30, std::nullopt, true, true, false, true));
    for (auto invalid : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -1.0f})
    {
        EXPECT_FALSE(SpellInReach(invalid, 0, 30, 27, true, true, false, true));
        EXPECT_FALSE(SpellInReach(25, invalid, 30, 27, true, true, false, true));
        EXPECT_FALSE(SpellInReach(25, 0, invalid, 27, true, true, false, true));
        EXPECT_FALSE(SpellInReach(25, 0, 30, invalid, true, true, false, true));
    }
}

TEST(PveOnyxiaWarderTest, DirectHealsRequireSightAndMapRangeButOnlyHostileCastsNeedFacing)
{
    for (bool friendly : {false, true})
    {
        EXPECT_FALSE(SpellInReach(25, 0, 30, 30, false, true, friendly, true));
        EXPECT_FALSE(SpellInReach(25, 0, 30, 30, true, false, friendly, true));
        EXPECT_FALSE(SpellInReach(25, 0, 30, 24, true, true, friendly, true));
        EXPECT_EQ(SpellInReach(25, 0, 30, 30, true, true, friendly, false), friendly);
        EXPECT_TRUE(SpellInReach(25, 0, 30, 30, true, true, friendly, true));
    }
}

TEST(PveOnyxiaWarderTest, ThreePatrolsOneStationaryAndTheExactDifficulty)
{
    EXPECT_TRUE(Layout(12550, 12129, 0, 12129, 125500, 147));
    EXPECT_TRUE(Layout(12551, 12129, 1, 36572, 125510, 83));
    EXPECT_TRUE(Layout(12552, 12129, 1, 36572, 125520, 75));
    EXPECT_TRUE(Layout(12553, 12129, 0, 12129, 0, 0));
    EXPECT_FALSE(Layout(12552, 12129, 0, 12129, 0, 0));
    EXPECT_FALSE(Layout(12550, 12129, 1, 12129, 125500, 147));
    EXPECT_FALSE(Layout(12550, 12129, 1, 36572, 125510, 147));
    EXPECT_FALSE(Layout(12551, 12129, 1, 36572, 125510, 82));
    EXPECT_FALSE(Layout(47572, 10184, 0, 10184, 0, 0));
}

std::vector<Slot> WarderParty(unsigned size)
{
    std::vector<Slot> result;
    for (unsigned i = 0; i < size; ++i)
        result.push_back({i + 1, i < 2, i >= 2 && i < (size == 10 ? 5u : 8u), i == 0});
    return result;
}

TEST(PveOnyxiaWarderTest, MainAndReserveAreStableAcrossMapIterationOrder)
{
    for (unsigned size : {10u, 25u})
    {
        auto members = WarderParty(size);
        std::reverse(members.begin(), members.end());
        auto result = Tanks(size == 25, members);
        ASSERT_TRUE(result);
        EXPECT_TRUE((*result)[0] == 1 && (*result)[1] == 2);
        EXPECT_FALSE(Tanks(size != 25, members));
    }
}

TEST(PveOnyxiaWarderTest, RejectSwappedMainDuplicateActorsAndRoleDrift)
{
    auto members = WarderParty(25);
    members[1].Main = true;
    EXPECT_FALSE(Tanks(1, members));
    members[0].Main = false;
    EXPECT_FALSE(Tanks(1, members));
    members = WarderParty(25);
    members[4].Guid = members[9].Guid;
    EXPECT_FALSE(Tanks(1, members));
    members = WarderParty(25);
    members[18].Tank = true;
    EXPECT_FALSE(Tanks(1, members));
    members[18].Tank = false;
    members[2].Healer = false;
    EXPECT_FALSE(Tanks(1, members));
}

TEST(PveOnyxiaWarderTest, AssistanceDelayAndRelativeMovementExpandTheSweep)
{
    EXPECT_TRUE(Sweep(24, 10, 7, 1000).value_or(false));
    EXPECT_FALSE(Sweep(25, 10, 7, 1000).value_or(true));
    EXPECT_TRUE(Sweep(25, 10, 14, 1000).value_or(false));
    EXPECT_FALSE(Sweep(11, 10, 0, 5000).value_or(true));
    EXPECT_FALSE(Sweep(15, 10, -1, 0));
    EXPECT_FALSE(Sweep(15, 10, 8, 10001));
}

TEST(PveOnyxiaWarderTest, OnlyOneReserveWithDirectRiskBeforeAssistAndPredictions)
{
    std::array<unsigned, 4> risks{3, 0, 0, 0};
    EXPECT_FALSE(Reserve(risks));
    risks[1] = Risk(false, false, false, true);
    EXPECT_TRUE(Reserve(risks) == 1);
    risks[2] = Risk(false, true, false, false);
    EXPECT_TRUE(Reserve(risks) == 2);
    risks[3] = Risk(true, false, false, false);
    EXPECT_TRUE(Reserve(risks) == 3);
    risks[1] = Risk(true, true, true, false);
    EXPECT_TRUE(Reserve(risks) == 1);
}
}  // namespace
