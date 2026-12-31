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

TEST(HoRWavePolicyTest, BossIdentityIncludesActualEngagementAndPredecessor)
{
    EXPECT_TRUE(BossWindow(5, 38112, 1971983, true, false));
    EXPECT_TRUE(BossWindow(10, 38113, 1971984, true, true));
    EXPECT_FALSE(BossWindow(5, 38112, 1971983, false, false));
    EXPECT_FALSE(BossWindow(5, 38112, 1971983, true, true));
    EXPECT_FALSE(BossWindow(10, 38113, 1971984, true, false));
    EXPECT_FALSE(BossWindow(10, 38113, 1971983, true, true));
    EXPECT_FALSE(BossWindow(9, 38113, 1971984, true, true));
    EXPECT_FALSE(BossWindow(10, 36954, 1971984, true, true));
}

TEST(HoRWavePolicyTest, OnlyAutomaticMagicDispelThatCanReachSharedIsHeld)
{
    EXPECT_TRUE(ProtectShared(true, false, true, true));
    EXPECT_TRUE(ProtectShared(true, true, false, true));
    EXPECT_FALSE(ProtectShared(false, false, true, true));
    EXPECT_FALSE(ProtectShared(true, false, false, true));
    EXPECT_FALSE(ProtectShared(true, true, false, false));
}

TEST(HoRWavePolicyTest, DespairPrioritizesHealerAndCursePrioritizesSuffering)
{
    auto victim = CleanseRank(true, false, true, false, 3000, false, false);
    EXPECT_GT(CleanseRank(true, true, false, false, 3000, false, false), victim);
    EXPECT_GT(CleanseRank(false, false, false, true, 3000, false, false), victim);
    EXPECT_GT(victim, CleanseRank(false, true, false, false, 3000, false, false));
    EXPECT_EQ(0u, CleanseRank(true, true, false, false, 0, false, false));
    EXPECT_EQ(0u, CleanseRank(true, true, false, false, 1000, true, false));
    EXPECT_EQ(0u, CleanseRank(false, false, false, true, 3000, false, true));
}

TEST(HoRWavePolicyTest, DoNotChaseExpiredOrDifferentFloorWell)
{
    EXPECT_TRUE(NeedsWellExit(3, 0, 0, 8000));
    EXPECT_TRUE(NeedsWellExit(3, 3.5f, 0, 1));
    EXPECT_FALSE(NeedsWellExit(3, 0, 0, 0));
    EXPECT_FALSE(NeedsWellExit(3, 3.6f, 0, 8000));
    EXPECT_FALSE(NeedsWellExit(3, 0, 4, 8000));
    EXPECT_FALSE(NeedsWellExit(std::numeric_limits<float>::quiet_NaN(), 0, 0, 8000));
    EXPECT_TRUE(SafeExit(3, 0, 5, 5, 0.1f));
    EXPECT_FALSE(SafeExit(3, 0, 3.2f, 5, 0));
    EXPECT_FALSE(SafeExit(3, 0, 5, 9, 0));
    EXPECT_FALSE(SafeExit(3, 0, 5, 5, 3));
    EXPECT_FALSE(SafeExit(3, 0, 5, std::numeric_limits<float>::quiet_NaN(), 0));
}

TEST(HoRWavePolicyTest, BossPressureTracksCurrentDebuffsAndPendingDirectHeals)
{
    EXPECT_EQ(0u, BossHealRank(70, false, false, false, false, false, 1, false));
    EXPECT_EQ(2u, BossHealRank(70, false, false, false, false, false, 2, false));
    EXPECT_EQ(4u, BossHealRank(60, false, false, false, false, true, 1, false));
    EXPECT_EQ(4u, BossHealRank(75, true, false, true, false, false, 0, false));
    EXPECT_EQ(4u, BossHealRank(85, false, true, true, false, false, 0, false));
    EXPECT_EQ(3u, BossHealRank(70, true, false, false, true, false, 0, false));
    EXPECT_EQ(0u, BossHealRank(75, false, true, true, false, false, 0, true));
    EXPECT_EQ(5u, BossHealRank(25, true, false, true, false, false, 0, true));
    EXPECT_EQ(0u, BossHealRank(0, true, true, true, true, true, 3, false));
}

TEST(HoRWavePolicyTest, ActiveEscapeNeedsLivingTeamEscortAndNeverStartsGossip)
{
    EXPECT_TRUE(EscapeWindow(true, true, 0, true, false));
    EXPECT_FALSE(EscapeWindow(false, true, 0, true, false));
    EXPECT_FALSE(EscapeWindow(true, false, 0, true, false));
    EXPECT_FALSE(EscapeWindow(true, true, 10, true, false));
    EXPECT_FALSE(EscapeWindow(true, true, 0, false, false));
    EXPECT_FALSE(EscapeWindow(true, true, 0, true, true));
    EXPECT_TRUE(OriginalEscort(36955, 1972026, true));
    EXPECT_TRUE(OriginalEscort(37554, 1972026, false));
    EXPECT_FALSE(OriginalEscort(37554, 1972026, true));
    EXPECT_FALSE(OriginalEscort(36955, 1972025, true));
    EXPECT_FALSE(OriginalEscort(37221, 1972026, true));
}

TEST(HoRWavePolicyTest, WildSummonsAreNotGuardiansAndUseOriginalWallHomes)
{
    EXPECT_EQ("npc_hor_raging_ghoul", EscapeSummon(36940, 0, 7, 7));
    EXPECT_EQ("npc_hor_risen_witch_doctor", EscapeSummon(36941, 0, 7, 7));
    EXPECT_EQ("npc_hor_lumbering_abomination", EscapeSummon(37069, 0, 7, 7));
    EXPECT_TRUE(EscapeSummon(36941, 69836, 7, 7).empty());
    EXPECT_TRUE(EscapeSummon(36941, 0, 6, 7).empty());
    EXPECT_TRUE(EscapeSummon(36941, 0, 0, 0).empty());
    EXPECT_TRUE(EscapeSummon(36954, 0, 7, 7).empty());
    EXPECT_TRUE(WallHome(5558.18f, 2103.95f, 731.26f));
    EXPECT_TRUE(WallHome(5513.57f, 1996.61f, 735.12f));
    EXPECT_TRUE(WallHome(5456.63f, 1902.8f, 747.22f));
    EXPECT_TRUE(WallHome(5340.56f, 1772.79f, 766.48f));
    EXPECT_FALSE(WallHome(5262.77f, 1669.98f, 784.3f));
    EXPECT_FALSE(WallHome(5340.56f, 1772.79f, 763.48f));
}

TEST(HoRWavePolicyTest, CaptureZapAndPulseAreDistinct)
{
    EXPECT_TRUE(CaptureRisk(true, 5500, 12.5f));
    EXPECT_FALSE(CaptureRisk(true, 5575, 10));
    EXPECT_FALSE(CaptureRisk(false, 5500, 10));
    EXPECT_FALSE(CaptureRisk(true, 5500, 12.6f));
    EXPECT_FALSE(ZapRisk(50, -30));
    EXPECT_TRUE(ZapRisk(51, -30));
    EXPECT_FALSE(ZapRisk(-100, -100));
    EXPECT_FALSE(SafeSummonPosition(true, 12, -12, 0));
    EXPECT_FALSE(SafeSummonPosition(true, 34, 30, 16));
    EXPECT_TRUE(SafeSummonPosition(true, 30, -30, 0));
    EXPECT_TRUE(SafeSummonPosition(false, 6, 6, 0));
}

TEST(HoRWavePolicyTest, EscortRespectsStayHumanAndWinterCorridor)
{
    EXPECT_FALSE(EscortMove(20, true, true, true, true));
    EXPECT_FALSE(EscortMove(20, true, true, false, false));
    EXPECT_TRUE(EscortMove(20, false, true, true, false));
    EXPECT_TRUE(EscortMove(20, false, false, false, false));
    EXPECT_TRUE(EscortMove(5, true, false, false, false));
    EXPECT_FALSE(EscortMove(5, false, false, false, false));
    EXPECT_FALSE(EscapeSegment(-14, 0, 14, 0));
    EXPECT_FALSE(EscapeSegment(-8, 0, -6, 0));
    EXPECT_TRUE(EscapeSegment(-8, 0, -14, 0));
    EXPECT_TRUE(EscapeSegment(-14, 0, -18, 0));
    EXPECT_FALSE(EscapeSegment(14, 0, 17, 0));
    EXPECT_FALSE(EscapeSegment(std::numeric_limits<float>::quiet_NaN(), 1, 2, 3));
}

TEST(HoRWavePolicyTest, EscapePickupOnlyForUncoveredMeleeSummons)
{
    auto healer = EscapePickupRank(Ghoul, 42, true, true, false, false, false, 0);
    auto damage = EscapePickupRank(Abomination, 43, false, true, false, false, false, 0);
    EXPECT_GT(healer, damage);
    EXPECT_GT(damage, 0u);
    EXPECT_EQ(0u, EscapePickupRank(Witch, 42, true, true, false, false, false, 0));
    EXPECT_EQ(0u, EscapePickupRank(36954, 42, true, true, false, false, false, 0));
    EXPECT_EQ(0u, EscapePickupRank(Ghoul, 42, true, false, false, false, false, 0));
    EXPECT_EQ(0u, EscapePickupRank(Abomination, 42, true, true, true, false, false, 0));
}

TEST(HoRWavePolicyTest, EscapePickupRequiresMatchingHumanOrderAndPreservesCrowdControl)
{
    EXPECT_EQ(0u, EscapePickupRank(Ghoul, 42, true, true, false, false, true, 0));
    EXPECT_EQ(0u, EscapePickupRank(Ghoul, 42, true, true, false, false, true, 43));
    EXPECT_EQ(0u, EscapePickupRank(Ghoul, 42, true, true, false, true, true, 42));
    EXPECT_EQ(0u, EscapePickupRank(Ghoul, 42, true, true, false, false, false, 43));
    EXPECT_GT(EscapePickupRank(Ghoul, 42, true, true, false, false, true, 42), 0u);
}

TEST(HoRWavePolicyTest, WitchDoctorVolleyBeforeBoltAndTankPeelsHealerFirst)
{
    for (bool heroic : {false, true})
    {
        auto volley = InterruptRank(36941, heroic ? 70184 : 70145, heroic);
        auto bolt = InterruptRank(36941, heroic ? 70182 : 70080, heroic);
        EXPECT_GT(volley, bolt);
        EXPECT_GT(bolt, 0u);
        EXPECT_EQ(0u, InterruptRank(36941, heroic ? 70183 : 70144, heroic));
        EXPECT_EQ(0u, InterruptRank(36941, heroic ? 70145 : 70184, heroic));
        EXPECT_EQ(0u, InterruptRank(37069, heroic ? 70181 : 70176, heroic));
    }
    EXPECT_GT(EscapePriority(36940, true, true, true, false), EscapePriority(36941, false, true, false, true));
    EXPECT_GT(EscapePriority(36941, false, false, false, true), EscapePriority(37069, true, false, false, false));
    EXPECT_EQ(0u, EscapePriority(36954, true, true, true, true));
}
}  // namespace
