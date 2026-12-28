/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_OPENING_PACK_GOALS_H
#define PLAYERBOTS_PVE_OPENING_PACK_GOALS_H

#include "PveDamageWorkload.h"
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
// One current noncritical base swing per living guard/active weapon. No swing-count/crit/ability,
// target-damage-modifier or future-stat promise; the independent full performance gate remains required.
std::optional<PveDamageWorkloadPolicy> BuildPveOpeningPackBaselineDamage(PveOpeningPackSnapshot const& snapshot,
                                                                         Milliseconds now);
std::optional<PveOpeningPackSnapshot> ObservePveOpeningPackGoals(Map& map, std::uint32_t version, std::uint32_t phase);
}  // namespace PlayerbotPve

#endif
