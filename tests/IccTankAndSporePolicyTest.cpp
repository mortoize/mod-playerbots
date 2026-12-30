/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "IccTankAndSporePolicy.h"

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
