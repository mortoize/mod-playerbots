/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_ORDERED_PACK_GOALS_H
#define PLAYERBOTS_PVE_ORDERED_PACK_GOALS_H

#include "PveDungeonGoals.h"

namespace PlayerbotPve
{
struct PveOrderedPackGoal
{
    std::uint16_t Id = 0;
    std::string_view Selector;
    std::uint32_t ActiveMask = 0;
    PveNativeSpawnAnchor Anchor;
    std::array<float, 3> Home{};
};

struct PveNativeRespawnObservation
{
    PveNativeSpawnAnchor Source;
    std::uint32_t Phase = 0;
    Milliseconds SampledAt = 0;
    std::uint64_t NativeNowSeconds = 0;
    std::uint64_t RespawnAtSeconds = 0;
};

struct PveOrderedPackSnapshot
{
    static constexpr Milliseconds MaximumAge = 1500;
    PveContentObservation Content;
    std::uint32_t Instance = 0;
    std::uint32_t Phase = 0;
    std::uint8_t Difficulty = 0;
    Milliseconds SampledAt = 0;
    std::vector<PveNativeAnchorObservation> Anchors;
    std::vector<PveNativeRespawnObservation> Respawns;
};

// Optional route packs, separate from mandatory boss/reward/completion objectives.
// UK forge masks mean engaged-or-dead, not EncounterState DONE; death needs its exact native spawn.
std::span<PveOrderedPackGoal const> FindPveOrderedPackGoals(std::uint32_t profile, std::uint32_t version);
PveDungeonGoalDecision SelectPveOrderedPackGoal(PveOrderedPackSnapshot const& snapshot, Milliseconds now);
bool IsPveNativeRespawnPending(PveNativeRespawnObservation const& observed, Milliseconds now);
// Map-owner read only. An absent actor needs an explicit unexpired native respawn record;
// absence alone, ambiguous actors and changed spawn homes never establish a killed pack.
std::optional<PveOrderedPackSnapshot> ObservePveOrderedPackGoals(Map& map, std::uint32_t version, std::uint32_t phase);
}  // namespace PlayerbotPve

#endif
