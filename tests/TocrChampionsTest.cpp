/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "TocrStrategy.h"

TEST(TocrChampionsTest, BothFactionsUseOnlyMatchingNativeScripts)
{
    unsigned healers = 0, melee = 0, ranged = 0;
    for (auto const& role : Tocr::ChampionSpecs)
    {
        EXPECT_EQ(Tocr::ChampionType(role.Alliance, role.Script), role.Role);
        EXPECT_EQ(Tocr::ChampionType(role.Horde, role.Script), role.Role);
        healers += role.Role == Tocr::ChampionRole::Heal;
        melee += role.Role == Tocr::ChampionRole::Melee;
        ranged += role.Role == Tocr::ChampionRole::Ranged;
    }
    EXPECT_EQ(healers, 4u);
    EXPECT_EQ(melee, 5u);
    EXPECT_EQ(ranged, 5u);
    EXPECT_EQ(Tocr::ChampionType(34466, "npc_toc_shadow_priest"), Tocr::ChampionRole::Unknown);
    EXPECT_EQ(Tocr::ChampionType(35465, "npc_toc_pet_warlock"), Tocr::ChampionRole::Unknown);
    EXPECT_EQ(Tocr::ChampionType(35610, "npc_toc_pet_hunter"), Tocr::ChampionRole::Unknown);
}

TEST(TocrChampionsTest, RespectHumanAttacksUnlessControlled)
{
    Tocr::EnemyChampion healer{5, Tocr::ChampionRole::Heal, 20};
    Tocr::EnemyChampion humanFocus{7, Tocr::ChampionRole::Ranged, 85, 1};
    EXPECT_TRUE(Tocr::PreferFocus(humanFocus, healer));
    EXPECT_FALSE(Tocr::PreferFocus(healer, humanFocus));
    humanFocus.Protected = true;
    EXPECT_FALSE(Tocr::PreferFocus(humanFocus, healer));
    EXPECT_FALSE(Tocr::PreferFocus(humanFocus, {}));
}

TEST(TocrChampionsTest, HealerPriorityAndLowHealthFinish)
{
    Tocr::EnemyChampion healer{5, Tocr::ChampionRole::Heal, 80};
    Tocr::EnemyChampion melee{7, Tocr::ChampionRole::Melee, 16};
    EXPECT_TRUE(Tocr::PreferFocus(healer, melee));
    melee.Health = 15;
    EXPECT_TRUE(Tocr::PreferFocus(melee, healer));
    EXPECT_TRUE(Tocr::PreferFocus({4, Tocr::ChampionRole::Heal, 80}, healer));
    EXPECT_FALSE(Tocr::PreferFocus(healer, healer));
}

TEST(TocrChampionsTest, ProtectHealerBeforeParkingOffTargetHeals)
{
    Tocr::EnemyChampion add{6, Tocr::ChampionRole::Melee, 70, 0, 95};
    Tocr::EnemyChampion healer{7, Tocr::ChampionRole::Heal, 83};
    EXPECT_LT(Tocr::PeelPriority(add, 1), Tocr::PeelPriority(healer, 1));
    add.HealerHealth = 101;
    EXPECT_EQ(Tocr::PeelPriority(add, 1), 0u);
    add.Role = Tocr::ChampionRole::Ranged;
    add.HealerHealth = 32;
    EXPECT_EQ(Tocr::PeelPriority(add, 1), 1u);
}

TEST(TocrChampionsTest, DoNotCompeteWithExistingControlOrFocus)
{
    Tocr::EnemyChampion enemy{7, Tocr::ChampionRole::Heal, 90};
    EXPECT_EQ(Tocr::PeelPriority(enemy, 7), 0u);
    EXPECT_EQ(Tocr::PeelPriority(enemy, 0), 0u);
    enemy.Players = 1;
    EXPECT_EQ(Tocr::PeelPriority(enemy, 1), 0u);
    enemy.Players = 0;
    enemy.Busy = true;
    EXPECT_EQ(Tocr::PeelPriority(enemy, 1), 0u);
    enemy.Busy = false;
    enemy.Protected = true;
    EXPECT_EQ(Tocr::PeelPriority(enemy, 1), 0u);
    // Heroic trinket consumed the control. Re-evaluate without assuming
    // a cast acknowledgement proved a lasting CC.
    enemy.Protected = false;
    EXPECT_EQ(Tocr::PeelPriority(enemy, 1), 3u);
}

TEST(TocrChampionsTest, AvoidPolymorphOnActiveDamage)
{
    Tocr::EnemyChampion enemy{5, Tocr::ChampionRole::Melee, 60, 0, 40};
    Tocr::Controller stun{7, 853, 1, true};
    Tocr::Controller sheep{6, 118, 1500, false};
    EXPECT_TRUE(Tocr::PreferControl(enemy, stun, sheep));
    enemy.Damaged = true;
    EXPECT_FALSE(Tocr::PreferControl(enemy, sheep, {}));
    EXPECT_TRUE(Tocr::PreferControl(enemy, stun, {}));
}

TEST(TocrChampionsTest, DeterministicControllerAndPreserveStuns)
{
    Tocr::EnemyChampion enemy{5, Tocr::ChampionRole::Heal, 60};
    Tocr::Controller sheep{6, 118, 1500, false};
    EXPECT_TRUE(Tocr::PreferControl(enemy, sheep, {7, 853, 1, true}));
    EXPECT_TRUE(Tocr::PreferControl(enemy, {5, 118, 1500, false}, sheep));
    EXPECT_FALSE(Tocr::PreferControl(enemy, {9, 118, 1500, false}, sheep));
    EXPECT_FALSE(Tocr::PreferControl(enemy, {}, sheep));
}

TEST(TocrChampionsTest, OnlyInterruptNativeHealForCurrentDifficulty)
{
    for (auto const& row : Tocr::ChampionHeals)
        for (unsigned i = 0; i < 4; ++i)
        {
            EXPECT_TRUE(Tocr::ChampionHeal(row[i], i));
            EXPECT_FALSE(Tocr::ChampionHeal(row[i], (i + 1) % 4));
        }
    EXPECT_FALSE(Tocr::ChampionHeal(66100, 0));
    EXPECT_FALSE(Tocr::ChampionHeal(66177, 0));
    EXPECT_FALSE(Tocr::ChampionHeal(66055, 4));
}

TEST(TocrChampionsTest, ProtectMagicDispellerWithoutBlockingOtherCures)
{
    EXPECT_TRUE(Tocr::Backlash(true, true, 68156, 3));
    EXPECT_TRUE(Tocr::Backlash(true, true, 65812, 0));
    EXPECT_FALSE(Tocr::Backlash(true, false, 68156, 3));
    EXPECT_FALSE(Tocr::Backlash(false, true, 68156, 3));
    EXPECT_FALSE(Tocr::Backlash(true, true, 68156, 1));
    EXPECT_FALSE(Tocr::Backlash(true, true, 65813, 0));
    EXPECT_FALSE(Tocr::Backlash(true, true, 68156, 4));
}
