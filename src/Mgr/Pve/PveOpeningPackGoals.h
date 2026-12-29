/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_OPENING_PACK_GOALS_H
#define PLAYERBOTS_PVE_OPENING_PACK_GOALS_H

#include "PveDamageWorkload.h"
#include "PveNpcCombatInput.h"
#include "PveOrderedPackGoals.h"

namespace PlayerbotPve
{
inline constexpr std::uint16_t PveUkEntryGuardGoal = 7;

struct PveOpeningPackMember
{
    PveNativeSpawnAnchor Source;
    std::array<float, 3> Home{};
};

// Native current base melee inputs, before target-dependent damage bonuses, crits, extra attacks
// or encounter abilities. A baseline is not a complete incoming-damage/performance model.
struct PveOpeningNpcCombatFact
{
    std::uint64_t Guid = 0;
    Milliseconds SampledAt = 0;
    std::uint32_t Level = 0;
    std::uint32_t Health = 0;
    std::uint32_t MaximumHealth = 0;
    std::uint32_t SchoolMask = 0;
    std::array<float, 2> MaximumDamage{};
    bool Offhand = false;
    bool ArmorBaseline = false;
    std::array<std::optional<std::uint32_t>, 2> NativeResetIntervalMs{};
    std::optional<std::vector<PveNpcScheduledCast>> ScheduledCasts;
    std::array<float, 2> MinimumDamage{};
    std::array<std::optional<std::uint32_t>, 2> NativeBaseIntervalMs{};
    std::optional<bool> ParryHasteEnabled;
    std::optional<PveNpcSecondWindStage> SecondWind;
};

struct PveOpeningPackSnapshot
{
    static constexpr Milliseconds MaximumAge = 1500;
    PveContentObservation Content;
    std::uint32_t Map = 0;
    std::uint32_t Instance = 0;
    std::uint32_t Phase = 0;
    std::uint8_t Difficulty = 0;
    Milliseconds SampledAt = 0;
    std::vector<PveNativeAnchorObservation> Anchors;
    std::vector<PveNativeRespawnObservation> Respawns;
    std::vector<std::uint64_t> Engaged;
    std::vector<PveOpeningNpcCombatFact> Combat;
};

// Exact native UK entry guards, before the forge approach. This observes current pack state only:
// no target choice, pull/movement grant, encounter DONE, kill credit or run-clear authority.
std::span<PveOpeningPackMember const> FindPveOpeningPackMembers(std::uint32_t profile, std::uint32_t version);
PveDungeonGoalDecision SelectPveOpeningPackGoal(PveOpeningPackSnapshot const& snapshot, Milliseconds now);
// Current noncritical base swings. Horizon0 preserves one immediate swing per living active weapon.
// An explicit inclusive horizon <=120000ms counts one immediate swing plus horizon/native-reset.
// No special/crit/extra-attacks/future haste/heal or complete performance promise; positive horizons
// require known native reset inputs. The caller must establish the actual encounter time budget.
std::optional<PveDamageWorkloadPolicy> BuildPveOpeningPackBaselineDamage(PveOpeningPackSnapshot const& snapshot,
                                                                         Milliseconds now, std::uint32_t horizonMs = 0);
std::optional<PveOpeningPackSnapshot> ObservePveOpeningPackGoals(Map& map, std::uint32_t version, std::uint32_t phase);
}  // namespace PlayerbotPve

#endif
