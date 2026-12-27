/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveOrderedPackGoals.h"

#include <cmath>
#include <set>

namespace PlayerbotPve
{
namespace
{
// Original pinned UK forge-master AI derives each identity from the native home position.
// Exact spawn IDs/home positions come from core data/sql/base/db_world/creature.sql.
constexpr std::array<PveOrderedPackGoal, 3> UkForges{{
    {4, "DATA_FORGE_1", 1, {24079, 125904}, {349.556f, -39.3328f, 24.7641f}},
    {5, "DATA_FORGE_2", 2, {24079, 125905}, {385.775f, -16.2345f, 24.7641f}},
    {6, "DATA_FORGE_3", 4, {24079, 125903}, {347.623f, 4.63357f, 24.7349f}},
}};
}  // namespace

std::span<PveOrderedPackGoal const> FindPveOrderedPackGoals(std::uint32_t profile, std::uint32_t version)
{
    return profile == 574 && version == 1 ? std::span<PveOrderedPackGoal const>(UkForges)
                                          : std::span<PveOrderedPackGoal const>{};
}

bool IsPveNativeRespawnPending(PveNativeRespawnObservation const& observed, Milliseconds now)
{
    return observed.Source.Entry && observed.Source.Spawn && observed.Phase && observed.SampledAt &&
           now >= observed.SampledAt && now - observed.SampledAt <= PveOrderedPackSnapshot::MaximumAge &&
           observed.NativeNowSeconds && observed.RespawnAtSeconds > observed.NativeNowSeconds &&
           observed.RespawnAtSeconds - observed.NativeNowSeconds > 2 + (now - observed.SampledAt) / 1000;
}

PveDungeonGoalDecision SelectPveOrderedPackGoal(PveOrderedPackSnapshot const& snapshot, Milliseconds now)
{
    auto const& content = snapshot.Content;
    auto* profile = FindPveContentProfile(content.ProfileId);
    auto goals = FindPveOrderedPackGoals(content.ProfileId, content.ProfileVersion);
    if (!profile || profile->Version != content.ProfileVersion || goals.empty() || !snapshot.Instance ||
        !snapshot.Phase || snapshot.Difficulty > 1 || !(profile->DifficultyMask & (1u << snapshot.Difficulty)) ||
        content.Values.size() != profile->Selectors.size() ||
        goals.size() != snapshot.Anchors.size() + snapshot.Respawns.size() || !snapshot.SampledAt ||
        now < snapshot.SampledAt || now - snapshot.SampledAt > PveOrderedPackSnapshot::MaximumAge)
        return {};
    std::set<std::uint64_t> guids;
    PveDungeonGoalDecision result{PveObjectiveState::Satisfied, 0, false};
    for (auto const& goal : goals)
    {
        auto selector = std::find_if(profile->Selectors.begin(), profile->Selectors.end(),
                                     [&](auto const& value) { return value.Symbol == goal.Selector; });
        if (selector == profile->Selectors.end())
            return {};
        auto value = content.Values[std::distance(profile->Selectors.begin(), selector)];
        if (!value || (*value != 0 && *value != goal.ActiveMask))
            return {};
        auto native = std::find_if(
            snapshot.Anchors.begin(), snapshot.Anchors.end(), [&](auto const& observed)
            { return observed.Source.Entry == goal.Anchor.Entry && observed.Source.Spawn == goal.Anchor.Spawn; });
        auto respawn = std::find_if(
            snapshot.Respawns.begin(), snapshot.Respawns.end(), [&](auto const& observed)
            { return observed.Source.Entry == goal.Anchor.Entry && observed.Source.Spawn == goal.Anchor.Spawn; });
        if (respawn != snapshot.Respawns.end())
        {
            if (native != snapshot.Anchors.end() || *value != goal.ActiveMask || !(respawn->Phase & snapshot.Phase) ||
                respawn->SampledAt > snapshot.SampledAt || !IsPveNativeRespawnPending(*respawn, now))
                return {};
            continue;  // Core will load this exact absent spawn dead until its recorded respawn.
        }
        if (native == snapshot.Anchors.end() || !native->Guid || !guids.insert(native->Guid).second ||
            !(native->Phase & snapshot.Phase) || !native->SampledAt || native->SampledAt > snapshot.SampledAt ||
            now < native->SampledAt || now - native->SampledAt > PveOrderedPackSnapshot::MaximumAge ||
            !std::all_of(native->Position.begin(), native->Position.end(),
                         [](auto value) { return std::isfinite(value); }))
            return {};
        // A mask is set on native engagement too. A missing mask on a corpse is also ambiguous:
        // do not reconstruct a killed pack after reset/restart or infer it from absent actors.
        if (!native->Alive && *value == 0)
            return {};
        if (native->Alive && result.State == PveObjectiveState::Satisfied)
            result = {PveObjectiveState::Pending, goal.Id, *value != 0};
    }
    return result;
}
}  // namespace PlayerbotPve
