/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "IccValithriaPolicy.h"
#include <gtest/gtest.h>

using namespace IccValithriaPolicy;

TEST(IccValithriaPolicyTest, TenPlayerPortalNeedsOneOutsideHealerWhoCanReachBothTanks)
{
    std::vector<Healer> raid{{1, 0, true, 1}, {2, 1, true, 2}, {3, 3, true, 3}};
    EXPECT_EQ(AssignOutside(raid, false, {1}, 3), (std::set<std::uint64_t>{3}));
    raid.pop_back();
    EXPECT_TRUE(AssignOutside(raid, false, {1}, 3).empty());
    EXPECT_FALSE(MayEnterPortal(2, 0, false, false));
}

TEST(IccValithriaPolicyTest, TwentyFivePlayerPortalPreservesComplementaryFlanks)
{
    std::vector<Healer> raid{{1, 0, true, 1}, {2, 0, true, 1}, {3, 3, true, 2}, {4, 3, true, 2}};
    auto expected = std::set<std::uint64_t>{1, 3};
    EXPECT_EQ(AssignOutside(raid, true, {1, 2}, 3), expected);
    std::reverse(raid.begin(), raid.end());
    EXPECT_EQ(AssignOutside(raid, true, {1, 2}, 3), expected);
    EXPECT_EQ(AssignOutside(raid, true, {2, 4}, 3), (std::set<std::uint64_t>{2, 4}));
}

TEST(IccValithriaPolicyTest, KitingOrUnfundedHealerDoesNotKeepAStaleOutsideSlot)
{
    std::vector<Healer> raid{{1, 0, false, 3}, {2, 0, true, 0}, {3, 2, true, 3}, {4, 3, true, 2}};
    EXPECT_EQ(AssignOutside(raid, true, {1, 2}, 3), (std::set<std::uint64_t>{3, 4}));
    raid.pop_back();
    EXPECT_TRUE(AssignOutside(raid, true, {1, 2}, 3).empty());
    EXPECT_TRUE(AssignOutside({{1, 0, true, 3}, {1, 0, true, 3}}, true, {}, 3).empty());
}

TEST(IccValithriaPolicyTest, PendingManaCannotBeSpentAgainOnTankCoverage)
{
    EXPECT_TRUE(CanFundNextHeal(1000, 400, 600));
    EXPECT_FALSE(CanFundNextHeal(999, 400, 600));
    EXPECT_FALSE(CanFundNextHeal(1000, 1001, 1));
    EXPECT_FALSE(CanFundNextHeal(1000, std::nullopt, 1));
    EXPECT_FALSE(CanFundNextHeal(1000, 1, 0xffffffffu));
}

TEST(IccValithriaPolicyTest, LiveLossOfOneFlankReturnsDragonHealersToTheRaid)
{
    RaidPressure pressure;
    pressure.Observe(true, 60.0f);
    EXPECT_TRUE(HealDragon(pressure, false, CanLeaveOutside(2, true, 3, 3), false));
    EXPECT_FALSE(HealDragon(pressure, false, CanLeaveOutside(2, true, 3, 1), false));
    EXPECT_FALSE(HealDragon(pressure, false, CanLeaveOutside(1, true, 3, 3), false));
    EXPECT_FALSE(CanLeaveOutside(2, true, 0, 0));
    EXPECT_FALSE(CanLeaveOutside(0, false, 1, 1));
    EXPECT_TRUE(CanLeaveOutside(1, false, 1, 1));
}

TEST(IccValithriaPolicyTest, SoleHealerKeepsOutsideDutyAndCannotEnter)
{
    EXPECT_EQ(AssignOutside({{1, 0, true}}, false), (std::set<std::uint64_t>{1}));
    EXPECT_FALSE(MayEnterPortal(1, 1, true, false));
    EXPECT_FALSE(MayEnterPortal(0, 1, false, false));
}

TEST(IccValithriaPolicyTest, LastDruidDoesNotConsumeTwoOutsidePlaces)
{
    std::vector<Healer> healers{{1, 3, true}, {2, 2, true}, {3, 3, true}, {99, 0, true}};
    EXPECT_EQ(AssignOutside(healers, true), (std::set<std::uint64_t>{2, 99}));
    EXPECT_EQ(AssignOutside(healers, false), (std::set<std::uint64_t>{99}));
}

TEST(IccValithriaPolicyTest, SameClassRosterStillHasPortalAndOutsideHealers)
{
    for (unsigned preference = 0; preference < 4; ++preference)
    {
        std::vector<Healer> healers{{1, preference, true}, {2, preference, true}, {3, preference, true}};
        EXPECT_EQ(AssignOutside(healers, false).size(), 1u);
        EXPECT_EQ(AssignOutside(healers, true).size(), 2u);
    }
}

TEST(IccValithriaPolicyTest, StableOutsideDutySurvivesRosterOrderAndReplacesDreamHealer)
{
    EXPECT_EQ(AssignOutside({{1, 0, true}, {2, 3, true}}, false, {2}), (std::set<std::uint64_t>{2}));
    EXPECT_EQ(AssignOutside({{1, 0, true}, {2, 3, false}}, false, {2}), (std::set<std::uint64_t>{1}));
    EXPECT_FALSE(MayEnterPortal(1, 2, false, false));
    EXPECT_FALSE(MayEnterPortal(2, 2, false, true));
    EXPECT_FALSE(MayEnterPortal(2, 2, false, false));
    EXPECT_TRUE(MayEnterPortal(3, 2, false, false));
    EXPECT_FALSE(MayEnterPortal(1, 0, false, false));
}

TEST(IccValithriaPolicyTest, TwoAvailableHealersInLargeRaidStayOutside)
{
    auto duty = AssignOutside({{1, 0, true}, {2, 1, true}, {3, 2, false}}, true);
    EXPECT_EQ(duty, (std::set<std::uint64_t>{1, 2}));
    EXPECT_EQ(AssignOutside({{1, 0, true}, {2, 1, true}}, true), duty);
    EXPECT_FALSE(MayEnterPortal(2, duty.size(), false, false));
}

TEST(IccValithriaPolicyTest, OnlyUnusedNativePortalMatchesDifficultyAndHumanChoice)
{
    EXPECT_TRUE(PortalUsable(false, 37945, true, true));
    EXPECT_TRUE(PortalUsable(true, 38430, true, true));
    EXPECT_FALSE(PortalUsable(true, 37945, true, true));
    EXPECT_FALSE(PortalUsable(false, 38186, true, true));
    EXPECT_FALSE(PortalUsable(true, 38429, true, true));
    EXPECT_FALSE(PortalUsable(false, 37945, false, true));
    EXPECT_FALSE(PortalUsable(true, 38430, true, false));
    EXPECT_TRUE(HumanClaim(true, false, 8.0f));
    EXPECT_TRUE(HumanClaim(false, true, 2.0f));
    EXPECT_FALSE(HumanClaim(false, true, 2.1f));
    EXPECT_FALSE(HumanClaim(false, false, 1.0f));
}

TEST(IccValithriaPolicyTest, OutsideHealerHandlesModerateInjuryWhileDragonHealingContinues)
{
    RaidPressure raid;
    EXPECT_TRUE(HealDragon(raid, true, true, false));
    EXPECT_FALSE(HealDragon(raid, false, true, true));
    raid.Observe(true, 84.0f);
    EXPECT_FALSE(HealDragon(raid, true, true, false));
    EXPECT_FALSE(HealDragon(raid, false, false, false));
    EXPECT_TRUE(HealDragon(raid, false, true, false));
    EXPECT_FALSE(MayEnterPortal(3, 1, false, raid.Injured));
    raid.Observe(true, 34.0f);
    EXPECT_FALSE(HealDragon(raid, false, true, false));
}

TEST(IccValithriaPolicyTest, MultipleCriticalPlayersRequireAllHealers)
{
    RaidPressure raid;
    raid.Observe(false, 20.0f);
    raid.Observe(false, 34.0f);
    EXPECT_TRUE(raid.NeedsAllHealers());
    EXPECT_FALSE(HealDragon(raid, false, true, false));
}
