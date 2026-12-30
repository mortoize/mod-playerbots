/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "RsNativePolicy.h"

namespace
{
using namespace RsNativePolicy;

TEST(RsNativePolicyTest, PortalRequiresCorrectRealmEntryAndSpell)
{
    EXPECT_TRUE(Portal(false, 202794, 74807));
    EXPECT_TRUE(Portal(false, 202795, 74807));
    EXPECT_TRUE(Portal(true, 202796, 74812));
    EXPECT_FALSE(Portal(false, 193988, 57620));
    EXPECT_FALSE(Portal(false, 202796, 74812));
    EXPECT_FALSE(Portal(true, 202794, 74807));
    EXPECT_FALSE(Portal(true, 202796, 74807));
}

TEST(RsNativePolicyTest, CrossingOrGrazingEitherCutterIsUnsafe)
{
    EXPECT_TRUE(ClearBeam(-12, -9, 7));
    EXPECT_TRUE(ClearBeam(12, 9, 7));
    EXPECT_FALSE(ClearBeam(12, -9, 7));
    EXPECT_FALSE(ClearBeam(12, 7, 7));
    EXPECT_FALSE(ClearBeam(-3, -9, 7));
}

TEST(RsNativePolicyTest, BreathRequiresCorrectRealmAndDifficulty)
{
    for (unsigned id : {74525, 74526, 74527, 74528})
    {
        EXPECT_TRUE(Threatening(false, false, false, id));
        EXPECT_FALSE(Threatening(false, false, true, id));
    }
    for (unsigned id : {74806, 75954, 75955, 75956})
    {
        EXPECT_TRUE(Threatening(false, false, true, id));
        EXPECT_FALSE(Threatening(false, false, false, id));
    }
    EXPECT_FALSE(Threatening(false, false, false, 68970));
    EXPECT_FALSE(Threatening(false, false, true, 74807));
    EXPECT_FALSE(Threatening(true, false, false, 74525));
    EXPECT_TRUE(Threatening(true, false, false, 75125));
    EXPECT_TRUE(Threatening(true, true, false, 0));
}

TEST(RsNativePolicyTest, NoUnnecessaryMitigation)
{
    EXPECT_TRUE(Mitigate(true, true, 70, false));
    EXPECT_FALSE(Mitigate(true, true, 71, false));
    EXPECT_FALSE(Mitigate(true, true, 40, true));
    EXPECT_FALSE(Mitigate(true, false, 40, false));
    EXPECT_FALSE(Mitigate(false, true, 40, false));
}

TEST(RsNativePolicyTest, OnlyZarithrianTauntHandoffWithCleanBotTank)
{
    EXPECT_TRUE(Swap(39746, 5, 0, true));
    EXPECT_FALSE(Swap(39746, 4, 0, true));
    EXPECT_FALSE(Swap(39746, 5, 1, true));
    EXPECT_FALSE(Swap(39746, 5, 0, false));
    EXPECT_FALSE(Swap(39863, 5, 0, true));
}

TEST(RsNativePolicyTest, DispelOnlyObservedIsolatedMarkAtEdge)
{
    EXPECT_TRUE(Dispel(true, true, true, true, true));
    EXPECT_FALSE(Dispel(false, true, true, true, true));
    EXPECT_FALSE(Dispel(true, false, true, true, true));
    EXPECT_FALSE(Dispel(true, true, false, true, true));
    EXPECT_FALSE(Dispel(true, true, true, false, true));
    EXPECT_FALSE(Dispel(true, true, true, true, false));
}
}  // namespace
