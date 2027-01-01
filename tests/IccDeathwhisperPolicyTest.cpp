/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "IccDeathwhisperPolicy.h"

namespace
{
using namespace IccDeathwhisperPolicy;

TEST(IccDeathwhisperPolicyTest, HeroicAndBarrierNeverScheduleTaunt)
{
    EXPECT_TRUE(Swap(false, false, 3, 0));
    EXPECT_FALSE(Swap(true, false, 5, 0));
    EXPECT_FALSE(Swap(false, true, 3, 0));
    EXPECT_FALSE(Swap(false, false, 2, 0));
    EXPECT_FALSE(Swap(false, false, 4, 1));
}

TEST(IccDeathwhisperPolicyTest, RealThreatAfterBarrierBreak)
{
    EXPECT_FALSE(PauseDamage(true, false, 950, 1000));
    EXPECT_FALSE(PauseDamage(false, true, 950, 1000));
    EXPECT_FALSE(PauseDamage(false, false, 0, 0));
    EXPECT_TRUE(PauseDamage(false, false, 150, 0));
    EXPECT_TRUE(PauseDamage(false, false, 900, 1000));
    EXPECT_FALSE(PauseDamage(false, false, 899, 1000));
}

TEST(IccDeathwhisperPolicyTest, ThreeSimultaneousCharmsHaveDifferentCasters)
{
    auto owners = Match(std::array{3u, 1u, 6u});
    EXPECT_EQ(owners[0], 1);
    EXPECT_EQ(owners[1], 0);
    EXPECT_EQ(owners[2], 2);
    owners = Match(std::array{0u, 1u, 1u});
    EXPECT_EQ(owners[0], -1);
    EXPECT_EQ(owners[1], 0);
    EXPECT_EQ(owners[2], -1);
    EXPECT_EQ(Match(std::array{1u, 2u, 4u, 8u})[0], -1);
}

TEST(IccDeathwhisperPolicyTest, SkipActiveHumanControlOrExpiringCharm)
{
    EXPECT_FALSE(WorthCasting(12000, 1500, true));
    EXPECT_FALSE(WorthCasting(2000, 1500, false));
    EXPECT_FALSE(WorthCasting(-1, 0, false));
    EXPECT_TRUE(WorthCasting(2001, 1500, false));
    EXPECT_TRUE(WorthCasting(501, 0, false));
}

TEST(IccDeathwhisperPolicyTest, ShadeDutyUsesTheSameVictimAndDistanceInEveryRaidMode)
{
    for (bool heroic : {false, true})
        for (bool large : {false, true})
        {
            auto const limit = ShadeRange(heroic, large);
            EXPECT_FALSE(EvadeShade(false, limit - 1.0f, heroic, large));
            EXPECT_TRUE(EvadeShade(true, limit - 0.1f, heroic, large));
            EXPECT_FALSE(EvadeShade(true, limit, heroic, large));
        }
}

TEST(IccDeathwhisperPolicyTest, ControlPassesToTheNextBotWhenThePreferredCasterMustEvade)
{
    auto const fleeing = EvadeShade(true, 20.0f, true, true);
    auto first = ControlBit(0, false, false, fleeing);
    auto second = ControlBit(1, false, false, false);
    auto third = ControlBit(2, false, false, false);
    auto fourth = ControlBit(3, false, false, false);
    auto owners = Match(std::array{first | second, first | third, first | fourth});
    EXPECT_EQ(owners[0], 1);
    EXPECT_EQ(owners[1], 2);
    EXPECT_EQ(owners[2], 3);
    first = ControlBit(0, false, false, EvadeShade(false, 20.0f, true, true));
    EXPECT_EQ(Match(std::array{first | second})[0], 0);
}

TEST(IccDeathwhisperPolicyTest, NoControlAssignmentForTankVictimOrPreventedSpell)
{
    EXPECT_EQ(ControlBit(0, true, false, false), 0u);
    EXPECT_EQ(ControlBit(0, false, true, false), 0u);
    EXPECT_EQ(ControlBit(24, false, false, false), 1u << 24);
    EXPECT_EQ(ControlBit(25, false, false, false), 0u);
    auto const available = ControlBit(1, false, false, false);
    auto const reserved = WorthCasting(9000, 1000, true) ? available : 0u;
    auto owners = Match(std::array{reserved, available});
    EXPECT_EQ(owners[0], -1);
    EXPECT_EQ(owners[1], 1);
}

TEST(IccDeathwhisperPolicyTest, HeroicShadesLeaveBlastMargin)
{
    EXPECT_EQ(ShadeRange(false, true), 12.0f);
    EXPECT_EQ(ShadeRange(true, false), 17.0f);
    EXPECT_EQ(ShadeRange(true, true), 22.0f);
}

TEST(IccDeathwhisperPolicyTest, GiantPrefersAlreadyProtectedHealthyBot)
{
    EXPECT_EQ(PlagueRank(false, true, true, true), 0);
    EXPECT_EQ(PlagueRank(false, false, true, true), 1);
    EXPECT_EQ(PlagueRank(true, true, true, true), 2);
    EXPECT_EQ(PlagueRank(false, true, false, true), 2);
    EXPECT_EQ(PlagueRank(false, true, true, false), 2);
}
}  // namespace
