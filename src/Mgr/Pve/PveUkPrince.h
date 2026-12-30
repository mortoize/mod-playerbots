/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_UK_PRINCE_H
#define PLAYERBOTS_PVE_UK_PRINCE_H

#include <algorithm>
#include <cmath>

#include "PveNpcCombatInput.h"
#include "PveUkFirstFloor.h"
#include "PveUkForgeDamage.h"

namespace PlayerbotPve
{
// Paired boss_keleseth.cpp, spell_frost_tomb_aura and normal Spell.dbc.
// Do not credit killing 23970: lethal damage starts a 12 + 3s resurrection cycle.
struct PveUkPrinceWindow
{
    std::uint32_t HorizonMs = 0;
    std::uint32_t Tombs = 0;
    std::uint32_t RescueMs = 0;
    std::uint32_t RescueCasts = 0;
};

inline std::optional<PveUkPrinceWindow> PlanPveUkPrinceWindow(std::uint32_t bossMs, std::uint32_t interval,
                                                              std::uint32_t minimum, std::uint32_t tombHealth)
{
    if (!bossMs || bossMs > 120000 || !interval || interval > 10000 || !minimum || !tombHealth)
        return std::nullopt;
    // Two available rescuers even with one mage frozen. Use 80% nominal landing
    // credit, 1s to summon, 1s to switch, 1.5s flight and one aborted cast.
    auto waves = (5ull * tombHealth + 8ull * minimum - 1) / (8ull * minimum);
    auto rescue = 3500 + waves * interval;
    if (rescue + interval >= 15000)
        return std::nullopt;
    PveUkPrinceWindow result{bossMs, 0, static_cast<std::uint32_t>(rescue), static_cast<std::uint32_t>(waves)};
    for (unsigned i = 0; i < 8; ++i)
    {
        auto count = result.HorizonMs < 28000 ? 0u : 1 + (result.HorizonMs - 28000) / 15000;
        if (count == result.Tombs)
            return result;
        result.Tombs = count;
        result.HorizonMs = bossMs + count * (result.RescueMs + interval);
        if (result.HorizonMs > 120000)
            return std::nullopt;
    }
    return std::nullopt;
}

struct PveUkPrincePressure
{
    std::uint32_t WhiteMs = 0;
    std::uint32_t WhiteHit = 0;
    std::uint32_t ShadowHit = 0;
    std::uint32_t SkeletonHit = 0;

    // Nominal maximum per attack, before the existing 1.25 incoming margin.
    // Charge Shadow Bolt at cast start and concurrent white hits. No interrupt,
    // avoidance, CC, skeleton armor mitigation or defensive cooldown credit.
    std::optional<double> Damage(std::uint32_t ms, bool midFight = false) const
    {
        if (!ms || ms > 120000 || !WhiteMs || !WhiteHit || !ShadowHit || !SkeletonHit)
            return std::nullopt;
        auto events = [ms, midFight](unsigned start, unsigned cadence)
        {
            if (midFight)
                start = 0;
            return ms < start ? 0u : 1 + (ms - start) / cadence;
        };
        return double(WhiteHit) * events(0, WhiteMs) + double(ShadowHit) * events(1000, 4000) +
               5.0 * SkeletonHit * events(4000, 2400);
    }
};

inline bool PveUkPrinceRoomClear(std::span<PveUkDrakePresence const> scene, std::uint32_t phase, Milliseconds now,
                                 std::uint32_t horizon)
{
    auto blockers = SelectPveUkDrakeBlockers(scene, phase, now);
    if (!blockers || !blockers->empty() || !horizon || horizon > 120000)
        return false;
    auto reserve = 2 + (horizon + PveUkOpeningPartyEstimate{}.ApproachAllowanceMs + 999) / 1000;
    for (std::size_t i = 0; i < scene.size(); ++i)
    {
        auto const& actor = scene[i];
        if (PveUkDrakeSources[i].RoomFormation && !actor.Respawn)
            return false;
        if (actor.Respawn && (actor.Respawn->RespawnAtSeconds <= actor.Respawn->NativeNowSeconds ||
                              actor.Respawn->RespawnAtSeconds - actor.Respawn->NativeNowSeconds <= reserve))
            return false;
    }
    return true;
}

bool IsPveUkPrinceSource(Creature& source, std::uint32_t phase);
std::optional<PveNpcDirectSpellDamageStage> ObservePveUkPrinceBolt(Creature& boss, Player& tank);
std::optional<PveUkForgeDamageEstimate> ObservePveUkPrinceDamage(Creature& boss, std::span<Player* const> party,
                                                                 std::span<PveReadinessSnapshot const> snapshots,
                                                                 std::uint32_t phase);
}  // namespace PlayerbotPve

#endif
