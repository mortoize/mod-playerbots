/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "IccLichKingPolicy.h"
#include <gtest/gtest.h>

using namespace IccLichKingPolicy;

TEST(IccLichKingPolicyTest, WinterStagingStartsMovementBeforeNoncriticalCasts)
{
    EXPECT_FALSE(StagingAllowsCast(false, true, false, false));
    EXPECT_FALSE(StagingAllowsCast(true, false, false, false));
    EXPECT_TRUE(StagingAllowsCast(true, true, false, false));
    EXPECT_TRUE(StagingAllowsCast(false, false, true, false));
    EXPECT_TRUE(StagingAllowsCast(false, false, false, true));
}

TEST(IccLichKingPolicyTest, InfestNeedsStrictlyMoreThanNinetyPercent)
{
    EXPECT_TRUE(NeedsInfestHeal(true, 85.0f));
    EXPECT_TRUE(NeedsInfestHeal(true, 90.0f));
    EXPECT_FALSE(NeedsInfestHeal(true, 90.01f));
    EXPECT_FALSE(NeedsInfestHeal(false, 50.0f));
}

TEST(IccLichKingPolicyTest, AnotherUndeliveredPlayerDoesNotBlockThisTargetsCure)
{
    EXPECT_TRUE(MayDispelPlague(2.0f, 4.0f, 4000, true));
    EXPECT_FALSE(MayDispelPlague(12.0f, 4.0f, 4000, true));
    EXPECT_FALSE(MayDispelPlague(2.0f, 1.0f, 4000, true));
    EXPECT_TRUE(MayDispelPlague(12.0f, 20.0f, 1000, true));
    EXPECT_FALSE(MayDispelPlague(12.0f, 2.0f, 1000, true));
    EXPECT_TRUE(MayDispelPlague(12.0f, 2.0f, 300, true));
    EXPECT_FALSE(MayDispelPlague(12.0f, 20.0f, 4000, false));
}

TEST(IccLichKingPolicyTest, DefileUsesRuntimeScaleInsteadOfStackCount)
{
    EXPECT_FLOAT_EQ(DefileRadius(1.0f), 10.0f);
    EXPECT_FLOAT_EQ(DefileRadius(2.5f), 25.0f);
}

TEST(IccLichKingPolicyTest, VileWaveKeepsSafeSlotAndNeverChoosesUnsafeFallback)
{
    EXPECT_EQ(VileSlot(-1, {true, true, true}), 0);
    EXPECT_EQ(VileSlot(2, {true, true, true}), 2);
    EXPECT_EQ(VileSlot(0, {false, true, true}), 2);
    EXPECT_EQ(VileSlot(2, {false, true, false}), 1);
    EXPECT_EQ(VileSlot(1, {false, false, false}), -1);
}
