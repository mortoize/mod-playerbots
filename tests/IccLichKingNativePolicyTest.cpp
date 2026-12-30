/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "IccLichKingNativePolicy.h"

namespace
{
using namespace IccLichKingNativePolicy;

TEST(IccLichKingNativePolicyTest, RequiresShadowguardPassengerAndMatchingVehicleAura)
{
    EXPECT_FALSE(Carrying(false, true, true, false, false));
    EXPECT_FALSE(Carrying(true, false, true, false, false));
    EXPECT_FALSE(Carrying(true, true, false, false, false));
    EXPECT_TRUE(Carrying(true, true, true, false, true));
    EXPECT_TRUE(Carrying(true, true, true, true, false));
    EXPECT_FALSE(Carrying(true, true, true, true, true));
}

TEST(IccLichKingNativePolicyTest, RealFocusCountsOnceAndBotsFillUncoveredCarriers)
{
    EXPECT_FALSE(Assignment({}, 0));
    EXPECT_EQ(Assignment({0}, 4), 0u);
    EXPECT_EQ(Assignment({1, 0, 0}, 0), 1u);
    EXPECT_EQ(Assignment({1, 0, 0}, 1), 2u);
    EXPECT_EQ(Assignment({1, 0, 0}, 2), 0u);
    EXPECT_EQ(Assignment({0, 0, 0}, 4), 1u);
}

TEST(IccLichKingNativePolicyTest, ExposedPlayersMoveOutwardWithoutCrossingAnotherTrap)
{
    Point center{0, 0};
    EXPECT_TRUE(SafeEscape(center, {13, 0}, center, {{0, 0}}));
    EXPECT_TRUE(SafeEscape({2, 0}, {13, 0}, center, {{0, 0}}));
    EXPECT_FALSE(SafeEscape({2, 0}, {-13, 0}, center, {{0, 0}}));
    EXPECT_FALSE(SafeEscape({-14, 0}, {14, 0}, center, {{0, 0}}));
    EXPECT_FALSE(SafeEscape({2, 0}, {20, 0}, center, {{0, 0}, {9, 0}}));
    EXPECT_FALSE(SafeEscape({2, 0}, {11, 0}, center, {{0, 0}}));
}

TEST(IccLichKingNativePolicyTest, RefusesPlatformEdgeAndStationaryEscape)
{
    EXPECT_FALSE(SafeEscape({32, 0}, {46, 0}, {0, 0}, {{32, 0}}));
    EXPECT_TRUE(SafeEscape({32, 0}, {18, 0}, {0, 0}, {{32, 0}}));
    EXPECT_FALSE(SafeEscape({0, 0}, {0, 0}, {0, 0}, {}));
}
}  // namespace
