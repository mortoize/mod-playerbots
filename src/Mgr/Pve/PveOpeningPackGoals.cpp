/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveOpeningPackGoals.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace PlayerbotPve
{
namespace
{
// Original pinned creature.sql map574 entry23961, not either forge/boss ordinal.
constexpr std::array<PveOpeningPackMember, 2> UkEntryGuards{{
    {{23961, 126047}, {211.413f, -63.4692f, 24.7641f}},
    {{23961, 126048}, {213.437f, -70.1856f, 24.7641f}},
}};
}  // namespace

std::span<PveOpeningPackMember const> FindPveOpeningPackMembers(std::uint32_t profile, std::uint32_t version)
{
    return profile == 574 && version == 1 ? std::span<PveOpeningPackMember const>(UkEntryGuards)
                                          : std::span<PveOpeningPackMember const>{};
}

PveDungeonGoalDecision SelectPveOpeningPackGoal(PveOpeningPackSnapshot const& snapshot, Milliseconds now)
{
    auto const& content = snapshot.Content;
    auto* profile = FindPveContentProfile(content.ProfileId);
    auto members = FindPveOpeningPackMembers(content.ProfileId, content.ProfileVersion);
    if (!profile || profile->Raid || profile->Version != content.ProfileVersion || members.empty() ||
        snapshot.Map != content.ProfileId || !snapshot.Instance || !snapshot.Phase || snapshot.Difficulty > 1 ||
        !(profile->DifficultyMask & (1u << snapshot.Difficulty)) ||
        content.Values.size() != profile->Selectors.size() ||
        snapshot.Anchors.size() + snapshot.Respawns.size() != members.size() ||
        snapshot.Engaged.size() > snapshot.Anchors.size() || !snapshot.SampledAt || now < snapshot.SampledAt ||
        now - snapshot.SampledAt > PveOpeningPackSnapshot::MaximumAge)
        return {};
    std::set<std::uint64_t> guids;
    std::set<std::uint64_t> living;
    bool pending = false;
    for (auto const& member : members)
    {
        auto matches = [&](auto const& value)
        { return value.Source.Entry == member.Source.Entry && value.Source.Spawn == member.Source.Spawn; };
        auto anchor = std::find_if(snapshot.Anchors.begin(), snapshot.Anchors.end(), matches);
        auto respawn = std::find_if(snapshot.Respawns.begin(), snapshot.Respawns.end(), matches);
        if (respawn != snapshot.Respawns.end())
        {
            if (anchor != snapshot.Anchors.end() || !(respawn->Phase & snapshot.Phase) ||
                respawn->SampledAt > snapshot.SampledAt || !IsPveNativeRespawnPending(*respawn, now))
                return {};
            continue;
        }
        if (anchor == snapshot.Anchors.end() || !anchor->Guid || !guids.insert(anchor->Guid).second ||
            !(anchor->Phase & snapshot.Phase) || !anchor->SampledAt || anchor->SampledAt > snapshot.SampledAt ||
            now < anchor->SampledAt || now - anchor->SampledAt > PveOpeningPackSnapshot::MaximumAge ||
            (!anchor->Alive && anchor->Targetable) ||
            !std::all_of(anchor->Position.begin(), anchor->Position.end(),
                         [](auto value) { return std::isfinite(value); }))
            return {};
        if (anchor->Alive)
        {
            living.insert(anchor->Guid);
            pending = true;
        }
    }
    std::set<std::uint64_t> engaged;
    for (auto guid : snapshot.Engaged)
        if (!living.contains(guid) || !engaged.insert(guid).second)
            return {};
    return pending ? PveDungeonGoalDecision{PveObjectiveState::Pending, PveUkEntryGuardGoal, !engaged.empty()}
                   : PveDungeonGoalDecision{PveObjectiveState::Satisfied, 0, false};
}
}  // namespace PlayerbotPve
