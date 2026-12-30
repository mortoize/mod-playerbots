/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "TocrStrategy.h"

TEST(TocrWormsTest, OriginalDifficultyLinksAndBothModels)
{
    EXPECT_EQ(Tocr::Toxin, (std::array<unsigned, 4>{66823, 67618, 67619, 67620}));
    EXPECT_EQ(Tocr::Pulse, (std::array<unsigned, 4>{66870, 67621, 67622, 67623}));
    EXPECT_TRUE(Tocr::WormModel(true, 29815) && Tocr::WormModel(true, 29816));
    EXPECT_TRUE(Tocr::WormModel(false, 26935) && Tocr::WormModel(false, 24564));
    EXPECT_FALSE(Tocr::WormModel(true, 24564));
    EXPECT_FALSE(Tocr::WormModel(false, 29816));
}

TEST(TocrWormsTest, LastRealPulseIsNotAuraExpiry)
{
    EXPECT_EQ(Tocr::LastBilePulse(7400, 900, 2000), 6900);
    EXPECT_EQ(Tocr::LastBilePulse(899, 900, 2000), 0);
    EXPECT_EQ(Tocr::LastBilePulse(7400, 900, 1500), 0);
    EXPECT_EQ(Tocr::LastBilePulse(24000, 2000, 2000), 24000);
}

TEST(TocrWormsTest, FreeCarrierRescuesParalysedHumanBeforeMobilePlayer)
{
    std::array<Tocr::Patient, 3> party{
        {{1, 0, 0, 0, 8000, false, true, 7}, {2, 15, 0, 60, 0, false, true, 3}, {3, 25, 0, 100, 0, false, false, 0}}};
    auto pairs = Tocr::PairWorms(party);
    ASSERT_EQ(pairs.size(), 1u);
    EXPECT_EQ(pairs[0].Mover, 1u);
    EXPECT_EQ(pairs[0].Anchor, 3u);
    EXPECT_FALSE(pairs[0].InRange);
    std::reverse(party.begin(), party.end());
    auto reversed = Tocr::PairWorms(party);
    ASSERT_EQ(reversed.size(), 1u);
    EXPECT_EQ(reversed.front().Anchor, 3u);
}

TEST(TocrWormsTest, CarrierTankHoldsPositionAndMultiplePatientsApproach)
{
    std::array<Tocr::Patient, 3> party{
        {{1, 0, 0, 0, 8000, true, true, 7}, {2, 12, 0, 60, 0, false, true, 3}, {3, 18, 0, 30, 0, false, true, 4}}};
    auto pairs = Tocr::PairWorms(party);
    ASSERT_EQ(pairs.size(), 2u);
    EXPECT_EQ(pairs[0].Mover, 2u);
    EXPECT_EQ(pairs[1].Mover, 3u);
    EXPECT_EQ(pairs[0].Anchor, 1u);
    EXPECT_EQ(pairs[1].Anchor, 1u);
    party[1].Tank = true;
    party[2].Mobile = false;
    EXPECT_TRUE(Tocr::PairWorms(party).empty());
}

TEST(TocrWormsTest, KeepCarrierInPulseRangeAndRejectLateArrival)
{
    std::array<Tocr::Patient, 3> party{
        {{1, 0, 0, 0, 8000, false, true, 7}, {2, 8, 0, 20, 0, false, true, 6}, {3, 25, 0, 100, 0, false, false, 0}}};
    auto pairs = Tocr::PairWorms(party);
    ASSERT_EQ(pairs.size(), 1u);
    EXPECT_TRUE(pairs[0].InRange);
    EXPECT_EQ(pairs[0].Poisoned, 2u);
    party[1].Slow = 0;
    party[0].BileMs = 1000;
    EXPECT_TRUE(Tocr::PairWorms(party).empty());
}

TEST(TocrWormsTest, APathWithBothEndpointsOutsideCanStillCrossThePool)
{
    EXPECT_FLOAT_EQ(Tocr::PoolMargin(0), 3.6f);
    EXPECT_FLOAT_EQ(Tocr::PoolMargin(60), 21.0f);
    EXPECT_FLOAT_EQ(Tocr::PoolSegment(-10, 0, 10, 0), 0);
    EXPECT_FLOAT_EQ(Tocr::PoolSegment(4, 3, 10, 3), 5);
    EXPECT_FLOAT_EQ(Tocr::PoolSegment(-10, 8, 10, 8), 8);
}

TEST(TocrWormsTest, NoDoubleTankAfterThreatReset)
{
    EXPECT_EQ(Tocr::WormSlot(false, true, {true, true, true}), 0);
    EXPECT_EQ(Tocr::WormSlot(true, true, {true, true, true}), 1);
    EXPECT_EQ(Tocr::WormSlot(true, true, {true, false, false}), -1);
    EXPECT_EQ(Tocr::WormSlot(false, false, {false, true, false}), 1);
    EXPECT_EQ(Tocr::WormSlot(true, false, {false, false, false}), -1);
}
