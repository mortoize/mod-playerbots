/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveDungeonGoals.h"

#include "InstanceScript.h"

namespace PlayerbotPve
{
namespace
{
// Pinned native UK header/instance script and core data/sql/base/db_world/creature.sql.
// Keleseth patrols; current native position is observed, not replaced by a fixed approach point.
constexpr std::array<PveNativeSpawnAnchor, 1> Keleseth{{{23953, 126025}}};
constexpr std::array<PveNativeSpawnAnchor, 2> SkarvaldDalronn{{{24200, 126023}, {24201, 126024}}};
constexpr std::array<PveNativeSpawnAnchor, 1> Ingvar{{{23954, 126026}}};
constexpr std::array<PveDungeonEncounterGoal, 3> UkGoals{
    {{1, "DATA_KELESETH", Keleseth}, {2, "DATA_DALRONN_AND_SKARVALD", SkarvaldDalronn}, {3, "DATA_INGVAR", Ingvar}}};
}  // namespace

std::span<PveDungeonEncounterGoal const> FindPveDungeonEncounterGoals(std::uint32_t profile, std::uint32_t version)
{
    return profile == 574 && version == 1 ? std::span<PveDungeonEncounterGoal const>(UkGoals)
                                          : std::span<PveDungeonEncounterGoal const>{};
}

PveDungeonGoalDecision SelectPveDungeonEncounterGoal(PveContentObservation const& observed, std::uint8_t difficulty)
{
    auto* profile = FindPveContentProfile(observed.ProfileId);
    auto goals = FindPveDungeonEncounterGoals(observed.ProfileId, observed.ProfileVersion);
    if (!profile || profile->Raid || profile->Version != observed.ProfileVersion || goals.empty() ||
        observed.Values.size() != profile->Selectors.size() || difficulty > 1 ||
        !(profile->DifficultyMask & (1u << difficulty)))
        return {};
    PveDungeonGoalDecision result{PveObjectiveState::Satisfied, 0, false};
    for (auto const& goal : goals)
    {
        auto selector = std::find_if(profile->Selectors.begin(), profile->Selectors.end(),
                                     [&](auto const& value) { return value.Symbol == goal.Selector; });
        if (selector == profile->Selectors.end())
            return {};
        auto value = observed.Values[std::distance(profile->Selectors.begin(), selector)];
        if (!value || *value > SPECIAL)
            return {};  // All required native states must be known, even after an earlier pending goal.
        if (*value != DONE && result.State == PveObjectiveState::Satisfied)
            result = {PveObjectiveState::Pending, goal.Id, *value == IN_PROGRESS};
    }
    return result;  // Satisfied encounters alone never establish native reward/outro/exit or run clear.
}

}  // namespace PlayerbotPve
