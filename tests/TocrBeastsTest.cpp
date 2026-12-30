/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "TocrStrategy.h"

TEST(TocrBeastsTest, EachDifficultyUsesTheOriginalImpale)
{
    EXPECT_EQ(Tocr::Impale[0], 66331u);
    EXPECT_EQ(Tocr::Impale[1], 67477u);
    EXPECT_EQ(Tocr::Impale[2], 67478u);
    EXPECT_EQ(Tocr::Impale[3], 67479u);
}

TEST(TocrBeastsTest, NeverTakeBackWithBleedOrBeforeSecondStack)
{
    EXPECT_EQ(Tocr::NextTank(0, 1, {false, true, true}), -1);
    EXPECT_EQ(Tocr::NextTank(0, 2, {false, true, true}), 1);
    EXPECT_EQ(Tocr::NextTank(1, 3, {false, true, false}), -1);
    EXPECT_EQ(Tocr::NextTank(1, 3, {true, true, false}), 0);
    EXPECT_EQ(Tocr::NextTank(-1, 5, {true, true, true}), -1);
}

TEST(TocrBeastsTest, SingleCyclicReplacementAcrossThreeTanks)
{
    EXPECT_EQ(Tocr::NextTank(1, 2, {true, false, true}), 2);
    EXPECT_EQ(Tocr::NextTank(2, 2, {true, true, false}), 0);
    EXPECT_EQ(Tocr::NextTank(2, 2, {false, true, false}), 1);
    EXPECT_EQ(Tocr::NextTank(0, 2, {false, false, true}), 2);
}

TEST(TocrBeastsTest, IcehowlUsesFixedGazeNotTheMovingPlayersLocation)
{
    auto lane = Tocr::ChargeLane(Tocr::CenterX + 40, Tocr::CenterY);
    ASSERT_TRUE(lane);
    auto point = Tocr::Sidestep(*lane, Tocr::CenterX + 40, Tocr::CenterY - 5, 1, 0);
    ASSERT_TRUE(point);
    EXPECT_LT(lane->Side((*point)[0], (*point)[1]), -14);
    EXPECT_FALSE(Tocr::Sidestep(*lane, Tocr::CenterX, Tocr::CenterY + 15, 1, 0));
    EXPECT_FALSE(Tocr::ChargeLane(Tocr::CenterX, Tocr::CenterY));
    EXPECT_FALSE(Tocr::ChargeLane(Tocr::CenterX + 60, Tocr::CenterY));
}

TEST(TocrBeastsTest, JumpSideAndGateEndpointsHaveRoomForTrample)
{
    auto lane = Tocr::ChargeLane(Tocr::CenterX, Tocr::CenterY + 40);
    ASSERT_TRUE(lane);
    for (float distance : {-35.0f, 0.0f, 46.0f, 50.0f})
        for (int side : {-1, 1})
        {
            auto point = Tocr::Sidestep(*lane, Tocr::CenterX, Tocr::CenterY + distance, side, 0);
            ASSERT_TRUE(point);
            EXPECT_GT(side * lane->Side((*point)[0], (*point)[1]), 14);
            EXPECT_LT(std::hypot((*point)[0] - Tocr::CenterX, (*point)[1] - Tocr::CenterY), 45);
        }
}
