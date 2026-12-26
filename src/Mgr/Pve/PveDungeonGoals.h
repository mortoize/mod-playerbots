/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_DUNGEON_GOALS_H
#define PLAYERBOTS_PVE_DUNGEON_GOALS_H

#include "GroupSupportModel.h"
#include "PveObjectiveProgress.h"

class Map;

namespace PlayerbotPve
{
struct PveNativeSpawnAnchor
{
    std::uint32_t Entry = 0;
    std::uint32_t Spawn = 0;
};

struct PveDungeonEncounterGoal
{
    std::uint16_t Id = 0;
    std::string_view Selector;
    std::span<PveNativeSpawnAnchor const> Anchors;
};

struct PveDungeonGoalDecision
{
    PveObjectiveState State = PveObjectiveState::Unknown;
    std::uint16_t Goal = 0;
    bool InProgress = false;
};

struct PveNativeAnchorObservation
{
    PveNativeSpawnAnchor Source;
    std::uint64_t Guid = 0;
    std::uint32_t Phase = 0;
    std::array<float, 3> Position{};
    Milliseconds SampledAt = 0;
    bool Alive = false;
    bool Targetable = false;
};

// Encounter goals are one part of a route, not a complete trash/event/movement graph or permission
// to pull/advance/clear. Only UK has an adapter here; every production profile remains Declared.
std::span<PveDungeonEncounterGoal const> FindPveDungeonEncounterGoals(std::uint32_t profile, std::uint32_t version);
PveDungeonGoalDecision SelectPveDungeonEncounterGoal(PveContentObservation const& observed, std::uint8_t difficulty);
// Owner-map read only: exact registered native spawn identities, never a nearest-entry search.
std::optional<std::vector<PveNativeAnchorObservation>> ObservePveDungeonGoalAnchors(Map& map,
                                                                                    std::uint32_t profileVersion,
                                                                                    std::uint16_t goal,
                                                                                    std::uint32_t phase);
}  // namespace PlayerbotPve

#endif
