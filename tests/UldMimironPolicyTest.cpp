/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "UldMimironPolicy.h"

TEST(UldMimironPolicyTest, AvoidsMineOnTheWayAndLeavesAnOverlappingRocketOutward)
{
    using namespace UldMimiron;
    Danger mine{{2.5f, 0}, 2.0f};
    EXPECT_FALSE(Clear({0, 0}, {5, 0}, mine));
    EXPECT_TRUE(Clear({0, 0}, {0, 5}, mine));
    EXPECT_FALSE(Clear({0, 2}, {5, 2}, mine));
    Danger strike{{0, 0}, 5};
    EXPECT_TRUE(Clear({1, 0}, {6, 0}, strike));
    EXPECT_FALSE(Clear({1, 0}, {-6, 0}, strike));
    EXPECT_FALSE(Clear({1, 0}, {6, 0}, mine));
}

TEST(UldMimironPolicyTest, NativeTrackerMovesClockwiseAndIsRelativeToTheVehicle)
{
    using namespace UldMimiron;
    Barrage spin{{2744.65f, 2569.46f}, {2854.65f, 2569.46f}, 4};
    EXPECT_TRUE(std::abs(Bearing(spin, 0)) < 0.001f);
    EXPECT_TRUE(Bearing(spin, spin.WindupSeconds) < -0.7f);
    EXPECT_TRUE(Margin(spin, {2764.65f, 2569.46f}, 0) < 0);
    EXPECT_TRUE(Margin(spin, {2724.65f, 2569.46f}, 0) > 0);
    EXPECT_TRUE(Margin(spin, {2764.65f, 2569.46f}, 4) > 0);
    spin.Source.Y += 30;
    EXPECT_TRUE(Bearing(spin, 0) < -0.25f);
    EXPECT_TRUE(Margin(spin, {2764.65f, 2594.0f}, 0) < 0);
}

TEST(UldMimironPolicyTest, PhaseFourBalancesPercentAndDoesNotInterruptSelfRepair)
{
    using namespace UldMimiron;
    std::array<Part, 3> parts{{{200, 1000}, {100, 300}, {90, 100}}};
    EXPECT_EQ(Focus(parts, true, false), 0u);
    EXPECT_EQ(Focus(parts, false, true), 2u);
    EXPECT_EQ(Focus(parts, false, false), 1u);
    parts[2].Repairing = true;
    EXPECT_EQ(Focus(parts, false, true), 1u);
    parts[0].Repairing = true;
    EXPECT_EQ(Focus(parts, true, false), 3u);
    parts[1].Repairing = true;
    EXPECT_EQ(Focus(parts, false, true), 3u);
}

TEST(UldMimironPolicyTest, CollectsOnlyAnUnclaimedAuthorizedCore)
{
    using namespace UldMimiron;
    EXPECT_TRUE(CoreRights(true, false, false, false, false));
    EXPECT_FALSE(CoreRights(false, false, false, false, false));
    EXPECT_FALSE(CoreRights(true, true, false, false, false));
    EXPECT_FALSE(CoreRights(true, false, true, false, false));
    EXPECT_FALSE(CoreRights(true, false, false, true, false));
    EXPECT_FALSE(CoreRights(true, false, false, false, true));
    EXPECT_EQ(DecideCore(true, false, false, false, true, 20), CoreTask::Collect);
    EXPECT_EQ(DecideCore(true, false, false, false, false, 20), CoreTask::None);
}

TEST(UldMimironPolicyTest, OnlyDeploysUnderExposedAirborneHead)
{
    using namespace UldMimiron;
    EXPECT_EQ(DecideCore(true, false, false, true, false, 6), CoreTask::Deploy);
    EXPECT_EQ(DecideCore(true, false, false, true, true, 6.1f), CoreTask::None);
    EXPECT_EQ(DecideCore(false, false, false, true, true, 0), CoreTask::None);
    EXPECT_EQ(DecideCore(true, true, false, true, true, 0), CoreTask::None);
    EXPECT_EQ(DecideCore(true, false, true, true, true, 0), CoreTask::None);
    EXPECT_EQ(DecideCore(true, false, false, true, true, NAN), CoreTask::None);
}

TEST(UldMimironPolicyTest, CarrierReobservesAfterShortStepsAndNeverChasesADistantHead)
{
    using namespace UldMimiron;
    Point from{0, 0};
    EXPECT_FLOAT_EQ(Distance(from, CoreStep(from, {12, 16})), 5);
    EXPECT_FLOAT_EQ(CoreStep(from, {7, 0}).X, 4);
    EXPECT_FLOAT_EQ(CoreStep(from, {6, 0}).X, 0);
    EXPECT_FLOAT_EQ(CoreStep(from, {36, 0}).X, 0);
    EXPECT_FLOAT_EQ(CoreStep(from, {0, NAN}).Y, 0);
}
