/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include <limits>

#include "HoRWavePolicy.h"

namespace
{
using namespace HoRWave;

TEST(HoRWavePolicyTest, NativeWaveIndicesAndOriginalSpawnsOnly)
{
    EXPECT_EQ(8u, WaveNumber);
    for (unsigned wave = 0; wave <= 11; ++wave)
        EXPECT_EQ(wave != 0 && wave != 5 && wave < 10, Active(wave)) << wave;
    unsigned count = 0;
    for (unsigned spawn = 1971984; spawn <= 1972019; ++spawn)
    {
        unsigned matches = 0;
        for (auto entry : {38172, 38173, 38175, 38176, 38177})
            matches += !Script(entry, spawn).empty();
        EXPECT_EQ(spawn >= 1971985 && spawn <= 1972018 ? 1u : 0u, matches) << spawn;
        count += matches;
    }
    EXPECT_EQ(34u, count);
    EXPECT_EQ("npc_ghostly_priest", Script(38175, 1972007));
    EXPECT_EQ("npc_phantom_mage", Script(38172, 1972018));
    EXPECT_TRUE(Script(38175, 1972013).empty());
    EXPECT_TRUE(Script(38567, 1972013).empty());
    EXPECT_TRUE(Script(38175, 0).empty());
}

TEST(HoRWavePolicyTest, ActualInterruptableSpellsRespectDifficultyAndSource)
{
    for (bool heroic : {false, true})
    {
        auto mend = InterruptRank(38175, heroic ? 72324 : 72322, heroic);
        auto fear = InterruptRank(38175, 72321, heroic);
        auto flames = InterruptRank(38172, heroic ? 72170 : 72169, heroic);
        auto frost = InterruptRank(38172, heroic ? 72167 : 72166, heroic);
        auto fire = InterruptRank(38172, heroic ? 72164 : 72163, heroic);
        EXPECT_GT(mend, fear);
        EXPECT_GT(fear, flames);
        EXPECT_GT(flames, frost);
        EXPECT_GT(frost, fire);
        EXPECT_GT(fire, 0u);
        EXPECT_EQ(0u, InterruptRank(38175, heroic ? 72322 : 72324, heroic));
        EXPECT_EQ(0u, InterruptRank(38172, heroic ? 72324 : 72322, heroic));
        EXPECT_EQ(0u, InterruptRank(38176, heroic ? 72211 : 72208, heroic));
        EXPECT_EQ(0u, InterruptRank(38172, heroic ? 72121 : 72120, heroic));
    }
}

TEST(HoRWavePolicyTest, NoUnorderedHumanRetargetOrCcOverride)
{
    EXPECT_FALSE(MayFocus(8, false, true, 0));
    EXPECT_FALSE(MayFocus(8, false, true, 9));
    EXPECT_FALSE(MayFocus(8, true, true, 8));
    EXPECT_FALSE(MayFocus(8, true, false, 8));
    EXPECT_TRUE(MayFocus(8, false, true, 8));
    EXPECT_TRUE(MayFocus(8, false, false, 0));
    EXPECT_FALSE(MayFocus(8, false, false, 9));
    EXPECT_FALSE(MayFocus(0, false, false, 0));
    EXPECT_GT(FocusRank(38175, 5, false), FocusRank(38175, 0, true));
    EXPECT_GT(FocusRank(38175, 0, false), FocusRank(38177, 0, true));
    EXPECT_GT(FocusRank(38173, 0, true), FocusRank(38172, 3, false));
    EXPECT_GT(FocusRank(38172, 0, false), FocusRank(38177, 0, false));
    EXPECT_EQ(0u, FocusRank(38567, 5, true));
}

TEST(HoRWavePolicyTest, PressureAndObservedIncomingHealSuppressUnneededCasts)
{
    EXPECT_EQ(3u, HealRank(25, false, false, true));
    EXPECT_EQ(0u, HealRank(26, true, true, true));
    EXPECT_EQ(3u, HealRank(30, false, false, false));
    EXPECT_EQ(2u, HealRank(50, true, false, false));
    EXPECT_EQ(2u, HealRank(50, false, true, false));
    EXPECT_EQ(0u, HealRank(50, false, false, false));
    EXPECT_EQ(1u, HealRank(65, true, true, false));
    EXPECT_EQ(0u, HealRank(65, true, false, false));
    EXPECT_EQ(0u, HealRank(66, true, true, false));
    EXPECT_EQ(0u, HealRank(0, true, true, false));
    EXPECT_EQ(0u, HealRank(std::numeric_limits<float>::quiet_NaN(), true, true, false));
}

TEST(HoRWavePolicyTest, RankThenRemainingTimeOrHealthThenStableGuid)
{
    Priority first{2, 5, 2000};
    Priority second{1, 4, 100};
    EXPECT_TRUE(first.Better(second));
    second.Rank = 5;
    EXPECT_TRUE(second.Better(first));
    second.Urgency = first.Urgency;
    EXPECT_TRUE(second.Better(first));
    EXPECT_FALSE(first.Better(second));
    EXPECT_FALSE(second.Better(second));
    second.Guid = 0;
    EXPECT_FALSE(second.Better(first));
    second = {1, 0, 0};
    EXPECT_FALSE(second.Better({}));
}
}  // namespace
