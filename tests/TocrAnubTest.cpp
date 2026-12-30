/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include <limits>

#include "TocrStrategy.h"

TEST(TocrAnubTest, NativeSwarmFloorAndCurrentHealth)
{
    EXPECT_EQ(Tocr::SwarmTick(500, 10), 250u);
    EXPECT_EQ(Tocr::SwarmTick(9000, 10), 900u);
    EXPECT_EQ(Tocr::SwarmTick(9000, 20), 1800u);
    EXPECT_EQ(Tocr::SwarmTick(9000, 30), 2700u);
    EXPECT_EQ(Tocr::SwarmTick(9000, 0), 0u);
}

TEST(TocrAnubTest, HealingDependsOnRealColdAndDrainTiming)
{
    EXPECT_EQ(Tocr::ColdNeed(3500, 3500, 1500, 3000, 0, 0), 1u);
    EXPECT_EQ(Tocr::ColdNeed(3501, 3500, 1500, 3000, 0, 0), 0u);
    EXPECT_EQ(Tocr::ColdNeed(8000, 6000, 1000, 3000, 30, 1000), 651u);
    EXPECT_EQ(Tocr::ColdNeed(8000, 6000, 999, 3000, 30, 1000), 0u);
    EXPECT_EQ(Tocr::ColdNeed(10000, 6000, 2000, 3000, 30, 1000), 1351u);
}

TEST(TocrAnubTest, NoUnprovenTickOrExpiredCold)
{
    EXPECT_EQ(Tocr::ColdNeed(41, 3500, 2000, 1999, 0, 0), 0u);
    EXPECT_EQ(Tocr::ColdNeed(41, 3500, -1, 3000, 10, 0), 0u);
    EXPECT_EQ(Tocr::ColdNeed(41, 3500, 1000, 3000, 10, 1001), 0u);
    EXPECT_EQ(Tocr::ColdNeed(41, 0, 1000, 3000, 0, 0), 0u);
}

TEST(TocrAnubTest, ConserveFiniteHeroicSpheresAndWaitForLanding)
{
    EXPECT_TRUE(Tocr::NeedSphere(true, false, false, 0));
    EXPECT_FALSE(Tocr::NeedSphere(true, false, true, 0));
    EXPECT_FALSE(Tocr::NeedSphere(true, false, false, 1));
    EXPECT_TRUE(Tocr::NeedSphere(true, false, false, 1, true));
    EXPECT_FALSE(Tocr::NeedSphere(true, false, false, 2, true));
    EXPECT_TRUE(Tocr::NeedSphere(false, false, false, 1));
    EXPECT_FALSE(Tocr::NeedSphere(false, true, false, 0));
}

TEST(TocrAnubTest, LeadSpikeThroughIceAndRemainBeyondImpale)
{
    auto point = Tocr::BeyondIce(10, 20, 40, 20);
    ASSERT_TRUE(point);
    EXPECT_FLOAT_EQ((*point)[0], 50.0f);
    EXPECT_FLOAT_EQ((*point)[1], 20.0f);
    EXPECT_TRUE(Tocr::HoldsLane(10, 20, 50, 20, 40, 20));
    EXPECT_FALSE(Tocr::HoldsLane(10, 20, 30, 20, 40, 20));
    EXPECT_FALSE(Tocr::HoldsLane(10, 20, 50, 20, 40, 32));
}

TEST(TocrAnubTest, RejectUnusableOrAlreadyCollidingSpike)
{
    EXPECT_FALSE(Tocr::BeyondIce(0, 0, 8, 0));
    EXPECT_FALSE(Tocr::BeyondIce(0, 0, 151, 0));
    EXPECT_FALSE(Tocr::BeyondIce(0, 0, std::numeric_limits<float>::quiet_NaN(), 0));
    EXPECT_FALSE(Tocr::HoldsLane(0, 0, 8, 0, 5, 0));
}

TEST(TocrAnubTest, SplitHeroicBurrowersAndKeepSingleTankFallback)
{
    EXPECT_EQ(Tocr::BurrowerSlot(0, 0), -1);
    EXPECT_EQ(Tocr::BurrowerSlot(2, 1), 0);
    EXPECT_EQ(Tocr::BurrowerSlot(0, 2), 0);
    EXPECT_EQ(Tocr::BurrowerSlot(1, 2), 1);
    EXPECT_EQ(Tocr::BurrowerSlot(2, 2), 0);
    EXPECT_EQ(Tocr::BurrowerSlot(3, 2), 1);
}

TEST(TocrAnubTest, NoSubmergedBossOrPrePullScarabs)
{
    EXPECT_EQ(Tocr::AnubRank(34564, true, false, true, false), 0);
    EXPECT_EQ(Tocr::AnubRank(35763, true, false, false, true), 0);
    EXPECT_EQ(Tocr::AnubRank(34607, false, false, false, false), 0);
    EXPECT_LT(Tocr::AnubRank(34605, true, false, false, true), Tocr::AnubRank(34607, true, false, true, false));
    EXPECT_LT(Tocr::AnubRank(34607, false, false, true, false), Tocr::AnubRank(34564, false, false, true, false));
    EXPECT_LT(Tocr::AnubRank(34564, false, true, true, false), Tocr::AnubRank(34607, false, true, true, false));
}
