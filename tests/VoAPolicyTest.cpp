/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include <array>
#include <limits>

#include "VoAPolicy.h"

TEST(VoAPolicyTest, OriginalOverchargePrecedesFirstStackAndBlastIsTooLate)
{
    std::array<VoAPolicy::Minion, 4> wave{{{8, false, 0, true}, {4, true}, {6}, {1}}};
    EXPECT_EQ(VoAPolicy::Select(wave, false), 4u);
    EXPECT_EQ(VoAPolicy::Select(wave, true), 8u);
    wave[2].Stacks = 9;
    EXPECT_EQ(VoAPolicy::Select(wave, false), 6u);
    wave[2].Stacks = 10;
    EXPECT_EQ(VoAPolicy::Select(wave, false), 4u);
    wave[1] = {23, false, 0, true};
    EXPECT_EQ(VoAPolicy::Select(wave, false), 0u);
    EXPECT_EQ(VoAPolicy::Select(wave, true), 8u);
}

TEST(VoAPolicyTest, PickupUsesOnlyLooseSummonsAndStableIdentity)
{
    std::array<VoAPolicy::Minion, 4> wave{{{22, false, 0, true}, {9, true, 6}, {14, false, 0, true}, {1}}};
    EXPECT_EQ(VoAPolicy::Select(wave, true), 14u);
    wave[1].Loose = true;
    EXPECT_EQ(VoAPolicy::Select(wave, true), 9u);
    wave[1].Loose = wave[0].Loose = wave[2].Loose = false;
    EXPECT_EQ(VoAPolicy::Select(wave, true), 0u);
    std::array<VoAPolicy::Minion, 5> stale{{{11, true, 1, true}}};
    EXPECT_EQ(VoAPolicy::Select(stale, true), 0u);
    EXPECT_EQ(VoAPolicy::Select(stale, false), 0u);
}

TEST(VoAPolicyTest, NovaUsesActualCastAndKeepsTankStationary)
{
    EXPECT_TRUE(VoAPolicy::Retreat(64216, 20, false));
    EXPECT_FALSE(VoAPolicy::Retreat(64216, 24, false));
    EXPECT_TRUE(VoAPolicy::Retreat(65279, 24, false));
    EXPECT_FALSE(VoAPolicy::Retreat(65279, 34, false));
    EXPECT_FALSE(VoAPolicy::Retreat(65279, 8, true));
    EXPECT_FALSE(VoAPolicy::Retreat(64213, 8, false));
    EXPECT_FALSE(VoAPolicy::Retreat(64216, std::numeric_limits<float>::quiet_NaN(), false));
}

TEST(VoAPolicyTest, FloorRecoveryOnlyProbesALandedLivingRoute)
{
    EXPECT_TRUE(VoAPolicy::GroundRecovery(78, 91.65f, false));
    EXPECT_FALSE(VoAPolicy::GroundRecovery(78, 91.65f, true));
    EXPECT_FALSE(VoAPolicy::GroundRecovery(80, 91.65f, false));
    EXPECT_FALSE(VoAPolicy::GroundRecovery(40, 91.65f, false));
}

TEST(VoAPolicyTest, ToravonRequiresAssignedCleanAutomaticPartner)
{
    EXPECT_TRUE(VoAPolicy::Swap(3, 0, true, true));
    EXPECT_FALSE(VoAPolicy::Swap(2, 0, true, true));
    EXPECT_FALSE(VoAPolicy::Swap(5, 1, true, true));
    EXPECT_FALSE(VoAPolicy::Swap(4, 0, false, true));
    EXPECT_FALSE(VoAPolicy::Swap(4, 0, true, false));
}
