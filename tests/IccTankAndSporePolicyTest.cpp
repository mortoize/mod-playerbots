/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "IccGunshipPolicy.h"
#include "IccTankAndSporePolicy.h"

TEST(IccTankAndSporePolicyTest, GunshipCaptainKeepsNativeFuryAndTankCoversWithdrawal)
{
    using namespace IccGunshipPolicy;
    EXPECT_EQ(FuryPercent(69637, 1), 0u);
    EXPECT_EQ(FuryPercent(69638, 6), 60u);
    EXPECT_EQ(FuryPercent(72306, 5), 50u);
    EXPECT_EQ(FuryPercent(72307, 5), 60u);
    EXPECT_EQ(FuryPercent(72308, 4), 48u);
    EXPECT_EQ(Decide(true, false, false, true, false, false, 0), Order::Board);
    EXPECT_EQ(Decide(true, false, false, true, false, false, 10), Order::Stay);
    EXPECT_EQ(Decide(true, false, true, true, false, true, 60), Order::Engage);
    EXPECT_EQ(Decide(true, false, true, true, false, false, 60), Order::Return);
    EXPECT_EQ(Decide(true, false, true, false, false, true, 0), Order::Engage);
    EXPECT_EQ(Decide(true, false, true, false, false, false, 0), Order::Return);
}

TEST(IccTankAndSporePolicyTest, GunshipBoardersNeedTankThreatAndCurrentFreeze)
{
    using namespace IccGunshipPolicy;
    EXPECT_EQ(Decide(false, true, false, true, false, false, 0), Order::Stay);
    EXPECT_EQ(Decide(false, true, false, true, true, false, 10), Order::Board);
    EXPECT_EQ(Decide(false, true, true, true, true, false, 50), Order::Engage);
    EXPECT_EQ(Decide(false, true, true, true, false, false, 10), Order::Return);
    EXPECT_EQ(Decide(false, true, true, true, true, false, 60), Order::Return);
    EXPECT_EQ(Decide(false, true, true, false, true, false, 10), Order::Return);
    EXPECT_EQ(Decide(false, false, false, true, true, false, 0), Order::Stay);
    EXPECT_FALSE(OnEnemyDeck(true, false, 2477.2f));
    EXPECT_FALSE(OnEnemyDeck(true, true, 2445));
    EXPECT_TRUE(OnEnemyDeck(true, true, 2449.27f));
    EXPECT_FALSE(OnEnemyDeck(false, true, 2025));
    EXPECT_TRUE(OnEnemyDeck(false, true, 2022.8f));
}

TEST(IccTankAndSporePolicyTest, GunshipUsesReachableDeckLegsAndWaitsWithoutPackRange)
{
    using namespace IccGunshipPolicy;
    EXPECT_EQ(NextLeg(56, 24, 0, 39.5f), Leg::Middle);
    EXPECT_EQ(NextLeg(32.3f, 0, 25, 39.5f), Leg::Finish);
    EXPECT_EQ(NextLeg(60, 43, 20, 39.5f), Leg::Stage);
    EXPECT_EQ(NextLeg(60, 42, 0, 39.5f), Leg::Wait);
    EXPECT_EQ(NextLeg(33, 5, 0, 0), Leg::Wait);
    EXPECT_EQ(NextLeg(12, 23, 28, 41), Leg::Wait);
}

namespace
{
using namespace IccTankAndSporePolicy;
constexpr Point melee{0, 0};
constexpr Point near{25, 0};
constexpr Point far{25, 20};

TEST(IccTankAndSporePolicyTest, OnlyCleanPartnerTakesObservedRuneOrBloat)
{
    EXPECT_TRUE(NeedHandoff(37813, 1, 0));
    EXPECT_FALSE(NeedHandoff(37813, 1, 1));
    EXPECT_FALSE(NeedHandoff(37813, 0, 0));
    EXPECT_FALSE(NeedHandoff(36626, 5, 0));
    EXPECT_TRUE(NeedHandoff(36626, 6, 0));
    EXPECT_TRUE(NeedHandoff(36626, 9, 0));
    EXPECT_FALSE(NeedHandoff(36626, 9, 1));
    EXPECT_FALSE(NeedHandoff(36626, 10, 0));
    EXPECT_FALSE(NeedHandoff(1234, 8, 0));
}

TEST(IccTankAndSporePolicyTest, LowestGuidHumanStaysPutAndMovableBotCoversTank)
{
    Point human{22, 6};
    auto stations = Stations({{1, human, false, 60}, {2, near, true, 60}}, melee, {near, far});
    ASSERT_EQ(stations.size(), 2u);
    EXPECT_FLOAT_EQ(Destination(stations, 1, human, melee, 60).Distance(human), 0);
    EXPECT_FLOAT_EQ(Destination(stations, 2, near, near, 60).Distance(melee), 0);
    EXPECT_FLOAT_EQ(Destination(stations, 3, near, near, 60).Distance(human), 0);
}

TEST(IccTankAndSporePolicyTest, HumanAtSporeEdgeFreesTheOtherCarrierForRanged)
{
    for (float distance : {7.0f, 8.0f, 8.1f})
    {
        Point human{distance, 0};
        std::vector<Carrier> carriers{{1, human, false, 60}, {2, near, true, 60}};
        for (int order = 0; order < 2; ++order)
        {
            auto stations = Stations(carriers, melee, {near, far});
            ASSERT_EQ(stations.size(), 2u);
            EXPECT_FLOAT_EQ(Destination(stations, 1, human, melee, 60).Distance(human), 0);
            auto expected = distance <= 8.0f ? near : melee;
            EXPECT_FLOAT_EQ(Destination(stations, 2, near, near, 60).Distance(expected), 0);
            if (distance <= 8.0f)
                EXPECT_FLOAT_EQ(Destination(stations, 3, near, near, 60).Distance(near), 0);
            std::reverse(carriers.begin(), carriers.end());
        }
    }
}

TEST(IccTankAndSporePolicyTest, ThreeCarriersCoverTankAndTwoRangedStations)
{
    auto stations = Stations({{4, melee, false, 0}, {2, melee, true, 80}, {3, melee, true, 80}}, melee, {near, far});
    ASSERT_EQ(stations.size(), 3u);
    EXPECT_FLOAT_EQ(stations[0].Location.Distance(melee), 0);
    EXPECT_FLOAT_EQ(stations[1].Location.Distance(near), 0);
    EXPECT_FLOAT_EQ(stations[2].Location.Distance(far), 0);
}

TEST(IccTankAndSporePolicyTest, LateCarrierDoesNotPromiseUnreachableCoverage)
{
    auto stations = Stations({{1, near, true, 0}, {2, far, false, 0}}, melee, {});
    ASSERT_EQ(stations.size(), 2u);
    EXPECT_FLOAT_EQ(Destination(stations, 1, near, melee, 0).Distance(near), 0);
    EXPECT_FLOAT_EQ(Destination(stations, 7, far, near, 0).Distance(far), 0);
    EXPECT_FLOAT_EQ(Destination({}, 7, far, melee, 20).Distance(far), 0);
}

TEST(IccTankAndSporePolicyTest, ContaminatedTankPositionDoesNotDrawFreshCarrierIntoGoo)
{
    auto stations = Stations({{1, near, true, 60}, {2, far, true, 60}}, melee, {near, far}, false);
    ASSERT_EQ(stations.size(), 2u);
    EXPECT_FLOAT_EQ(stations[0].Location.Distance(near), 0);
    EXPECT_FLOAT_EQ(stations[1].Location.Distance(far), 0);
}

TEST(IccTankAndSporePolicyTest, GooLeavesOnlyUncontaminatedAnchor)
{
    auto stations = Stations({{1, melee, false, 0}, {2, near, true, 30}}, melee, {far});
    ASSERT_EQ(stations.size(), 2u);
    EXPECT_FLOAT_EQ(stations[1].Location.Distance(far), 0);
}
}  // namespace
