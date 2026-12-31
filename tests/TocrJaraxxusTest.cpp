/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include <limits>

#include "TocrStrategy.h"

TEST(TocrJaraxxusTest, NativeDifficultyAndAbsorbIds)
{
    EXPECT_EQ(Tocr::Demon[0].Fireball, 66532u);
    EXPECT_EQ(Tocr::Demon[1].Power, 67106u);
    EXPECT_EQ(Tocr::Demon[2].Trail, 68127u);
    EXPECT_EQ(Tocr::Demon[3].Kiss, 67907u);
    EXPECT_EQ(Tocr::Demon[3].Warning, 68125u);
    for (unsigned i = 0; i < 4; ++i)
        EXPECT_EQ(Tocr::Demon[i].Incinerate, (std::array{66237u, 67049u, 67050u, 67051u})[i]);
}

TEST(TocrJaraxxusTest, HealThroughAbsorbUntilActualOrPendingCoverage)
{
    Tocr::Cure offer{42, 2061, 1250, 3500};
    EXPECT_TRUE(Tocr::NeedsCure(85000, 12000, 0, offer));
    EXPECT_TRUE(Tocr::NeedsCure(30000, 15000, 29999, offer));
    EXPECT_FALSE(Tocr::NeedsCure(30000, 15000, 30000, offer));
    EXPECT_FALSE(Tocr::NeedsCure(0, 12000, 0, offer));
    EXPECT_FALSE(Tocr::NeedsCure(10, 1250, 0, offer));
    EXPECT_FALSE(Tocr::NeedsCure(10, -1, 0, offer));
    EXPECT_FALSE(Tocr::NeedsCure(10, 12000, 0, {}));
}

TEST(TocrJaraxxusTest, PreferEarlierFinishingHealWhenEnoughOtherwiseThroughput)
{
    Tocr::Cure large{52, 635, 2100, 11000};
    Tocr::Cure quick{99, 2061, 1250, 3500};
    EXPECT_TRUE(Tocr::FasterCure(quick, large, 3300));
    EXPECT_FALSE(Tocr::FasterCure(quick, large, 6000));
    EXPECT_TRUE(Tocr::FasterCure(large, quick, 60000));
    EXPECT_TRUE(Tocr::FasterCure({42, 2061, 1250, 3500}, quick, 60000));
    EXPECT_FALSE(Tocr::FasterCure(quick, quick, 60000));
}

TEST(TocrJaraxxusTest, PreferAvailableSpellstealAndProtectHealers)
{
    Tocr::Purger mage{77, 30449, false};
    Tocr::Purger dps{20, 8012, false};
    Tocr::Purger healer{11, 988, true};
    EXPECT_TRUE(Tocr::PreferredPurger(mage, dps));
    EXPECT_TRUE(Tocr::PreferredPurger(dps, healer));
    EXPECT_FALSE(Tocr::PreferredPurger(healer, dps));
    EXPECT_FALSE(Tocr::PreferredPurger({}, mage));
    EXPECT_TRUE(Tocr::PreferredPurger({5, 30449, false}, mage));
}

TEST(TocrJaraxxusTest, SpawnersOnlyForHeroicDamage)
{
    for (auto entry : {34825u, 34813u})
    {
        EXPECT_EQ(Tocr::AddPriority(entry, false, false, false), 0u);
        EXPECT_EQ(Tocr::AddPriority(entry, true, true, false), 0u);
        EXPECT_GT(Tocr::AddPriority(entry, true, false, false), 0u);
        EXPECT_LT(Tocr::AddPriority(entry, true, false, false), Tocr::AddPriority(34826, true, false, true));
    }
}

TEST(TocrJaraxxusTest, TankPicksLooseAddsDamageWaitsForControl)
{
    for (auto entry : {34815u, 34826u})
    {
        EXPECT_GT(Tocr::AddPriority(entry, false, true, false), 0u);
        EXPECT_EQ(Tocr::AddPriority(entry, true, true, true), 0u);
        EXPECT_EQ(Tocr::AddPriority(entry, true, false, false), 0u);
        EXPECT_GT(Tocr::AddPriority(entry, false, false, true), 0u);
    }
    EXPECT_EQ(Tocr::AddPriority(34780, true, true, false), 0u);
    EXPECT_EQ(Tocr::AddPriority(34784, true, false, true), 0u);
}

TEST(TocrJaraxxusTest, FelStreakFallbackNeedsAReadyTauntOnThatInfernal)
{
    EXPECT_EQ(Tocr::DemonPickupSlot(34815, {true, true}, false), 1);
    EXPECT_EQ(Tocr::DemonPickupSlot(34815, {true, false}, false), 0);
    EXPECT_EQ(Tocr::DemonPickupSlot(34815, {false, true}, false), 1);
    EXPECT_EQ(Tocr::DemonPickupSlot(34815, {false, false}, false), -1);
}

TEST(TocrJaraxxusTest, MistressPrefersFirstAssistantAndSpawnersCannotConsumeTaunts)
{
    EXPECT_EQ(Tocr::DemonPickupSlot(34826, {true, true}, false), 0);
    EXPECT_EQ(Tocr::DemonPickupSlot(34826, {false, true}, false), 1);
    for (auto entry : {34813u, 34825u, 34780u, 34784u})
        EXPECT_EQ(Tocr::DemonPickupSlot(entry, {true, true}, false), -1);
}

TEST(TocrJaraxxusTest, RespectPendingDirectTauntAndRighteousDefenseOnTheActualVictim)
{
    EXPECT_TRUE(Tocr::DemonIntervention(true, true, true, false, false));
    EXPECT_TRUE(Tocr::DemonIntervention(true, false, false, true, true));
    EXPECT_FALSE(Tocr::DemonIntervention(false, true, true, false, false));
    EXPECT_FALSE(Tocr::DemonIntervention(true, true, false, false, true));
    EXPECT_FALSE(Tocr::DemonIntervention(true, false, true, true, false));
    for (auto entry : {34815u, 34826u})
        EXPECT_EQ(Tocr::DemonPickupSlot(entry, {true, true}, true), -1);
}

TEST(TocrJaraxxusTest, BuildThreatOnlyOnOwnAddsAndPrioritizeLooseAdds)
{
    for (bool heroic : {false, true})
        for (auto entry : {34815u, 34826u})
        {
            auto held = Tocr::AddPriority(entry, heroic, true, true, true);
            EXPECT_GT(held, Tocr::AddPriority(34815, heroic, true, false));
            EXPECT_GT(held, Tocr::AddPriority(34826, heroic, true, false));
            EXPECT_EQ(Tocr::AddPriority(entry, heroic, true, true, false), 0u);
            EXPECT_EQ(Tocr::AddPriority(34825, heroic, true, true, true), 0u);
        }
}

TEST(TocrJaraxxusTest, TauntSelectionAloneDoesNotCountAsAnActiveTankAttack)
{
    EXPECT_TRUE(Tocr::DemonEngage(false, true, false, false));
    EXPECT_FALSE(Tocr::DemonEngage(false, true, true, false));
    EXPECT_TRUE(Tocr::DemonEngage(false, true, true, true));
    EXPECT_FALSE(Tocr::DemonEngage(false, false, false, false));
    EXPECT_TRUE(Tocr::DemonEngage(true, false, false, false));
}

TEST(TocrJaraxxusTest, OrdinaryTauntsYieldToAReservedAddButNotAnUnassignedEmergency)
{
    EXPECT_TRUE(Tocr::ReserveDemonTaunt(34815, true, true, false, false));
    EXPECT_TRUE(Tocr::ReserveDemonTaunt(34826, true, false, true, false));
    EXPECT_TRUE(Tocr::ReserveDemonTaunt(34826, true, false, false, true));
    EXPECT_FALSE(Tocr::ReserveDemonTaunt(34815, true, false, false, false));
    EXPECT_FALSE(Tocr::ReserveDemonTaunt(34815, false, true, true, true));
    EXPECT_FALSE(Tocr::ReserveDemonTaunt(34780, true, true, true, true));
}

TEST(TocrJaraxxusTest, DoNotCrossFlameBetweenSafePathNodes)
{
    EXPECT_FALSE(Tocr::ClearFire(-6, 0, 8, 0, 4));
    EXPECT_TRUE(Tocr::ClearFire(-6, 5, 8, 5, 4));
    EXPECT_FALSE(Tocr::ClearFire(-6, 3, 8, 3, 4));
    EXPECT_FALSE(Tocr::ClearFire(std::numeric_limits<float>::quiet_NaN(), 0, 0, 7, 4));
}

TEST(TocrJaraxxusTest, EscapeOutwardFromCurrentPatch)
{
    EXPECT_TRUE(Tocr::ClearFire(0, 0, 7, 0, 4));
    EXPECT_TRUE(Tocr::ClearFire(2, 0, 7, 0, 4));
    EXPECT_FALSE(Tocr::ClearFire(2, 0, -6, 0, 4));
    EXPECT_FALSE(Tocr::ClearFire(2, 0, 1, 0, 4));
}
