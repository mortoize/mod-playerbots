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
// db_world creature 126025, creature_addon 1260250, waypoint_data 1-5.
// Include initial travel from spawn and the closing leg of the repeating walk.
// Room pulls can outlast the two pauses. Never assume a favourable patrol phase.
inline constexpr std::array<float, 3> PveUkPrinceSpawn{193.121f, 197.492f, 40.815f};
inline constexpr std::array<std::array<float, 3>, 5> PveUkPrinceWalk{{{188.578f, 217.181f, 40.8161f},
                                                                      {189.280f, 217.307f, 40.8161f},
                                                                      {189.676f, 207.039f, 40.8161f},
                                                                      {196.131f, 196.306f, 40.8161f},
                                                                      {196.648f, 196.778f, 40.8161f}}};

inline std::optional<float> PveUkPrincePatrolDistance(std::array<float, 3> const& point)
{
    if (!std::all_of(point.begin(), point.end(), [](float v) { return std::isfinite(v); }))
        return std::nullopt;
    auto distance = [&](auto const& start, auto const& end)
    {
        auto dx = end[0] - start[0], dy = end[1] - start[1], dz = end[2] - start[2];
        auto x = point[0] - start[0], y = point[1] - start[1], z = point[2] - start[2];
        auto t = std::clamp((dx * x + dy * y + dz * z) / (dx * dx + dy * dy + dz * dz), 0.0f, 1.0f);
        return std::hypot(x - t * dx, y - t * dy, z - t * dz);
    };
    auto best = distance(PveUkPrinceSpawn, PveUkPrinceWalk.front());
    for (std::size_t i = 0; i < PveUkPrinceWalk.size(); ++i)
        best = std::min(best, distance(PveUkPrinceWalk[i], PveUkPrinceWalk[(i + 1) % PveUkPrinceWalk.size()]));
    return std::isfinite(best) ? std::optional{best} : std::nullopt;
}

// Follow the existing rescue switch only. A changed target, a competing
// support job or either native Ice Barrier trigger returns to normal rotation.
inline bool PveUkTombBoltContinuation(std::uint64_t tomb, std::uint64_t current, std::uint64_t victim,
                                       std::uint64_t selected, bool busy, bool attacked, float health, float medium)
{
    return tomb && current == tomb && victim == tomb && selected == tomb && !busy && !attacked &&
           std::isfinite(health) && health <= 100 && medium >= 0 && health > medium;
}

// Paired boss_keleseth.cpp, spell_frost_tomb_aura and normal Spell.dbc.
// Do not credit killing 23970: lethal damage starts a 12 + 3s resurrection cycle.
struct PveUkPrinceWindow
{
    std::uint32_t HorizonMs = 0;
    std::uint32_t Tombs = 0;
    std::uint32_t RescueMs = 0;
    std::uint32_t RescueCasts = 0;

    static constexpr std::uint32_t TombCount(std::uint32_t ms) { return ms < 28000 ? 0u : 1 + (ms - 28000) / 15000; }

    // boss_keleseth.cpp allows the tank and excludes only a current 48400.
    // Once rescued, the same player may be selected again. Charge a complete
    // rescue at each possible cast start, retaining the existing extra tick.
    // Spell.dbc normal 48400 effect 1 is 399 + 1 each second. Heroic overrides it.
    std::uint64_t NormalPrisonDamage(std::uint32_t throughMs) const
    {
        auto count = std::min(Tombs, TombCount(std::min(HorizonMs, throughMs)));
        return std::uint64_t{count} * (1 + RescueMs / 1000) * 400;
    }

    bool SurvivesNormalPrisons(std::uint32_t health) const
    {
        return health > PveUkOpeningPartyEstimate{}.IncomingFactor * NormalPrisonDamage(HorizonMs);
    }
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
        auto count = PveUkPrinceWindow::TombCount(result.HorizonMs);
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
