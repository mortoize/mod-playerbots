/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveOpeningPackGoals.h"

#include <algorithm>
#include <cmath>
#include <limits>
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

std::optional<PveDamageWorkloadPolicy> BuildPveOpeningPackBaselineDamage(PveOpeningPackSnapshot const& snapshot,
                                                                         Milliseconds now, std::uint32_t horizonMs)
{
    auto goal = SelectPveOpeningPackGoal(snapshot, now);
    if (horizonMs > 120000 || goal.Goal != PveUkEntryGuardGoal || goal.State != PveObjectiveState::Pending ||
        snapshot.Combat.size() > 2 || !snapshot.SampledAt || now < snapshot.SampledAt || now - snapshot.SampledAt > 500)
        return std::nullopt;
    PveDamageWorkloadPolicy result;
    std::set<std::uint64_t> used;
    for (auto const& anchor : snapshot.Anchors)
    {
        if (!anchor.Alive)
            continue;
        auto fact = std::find_if(snapshot.Combat.begin(), snapshot.Combat.end(),
                                 [&](auto const& value) { return value.Guid == anchor.Guid; });
        if (fact == snapshot.Combat.end() || !used.insert(fact->Guid).second || !fact->SampledAt ||
            fact->SampledAt != anchor.SampledAt || now < fact->SampledAt || now - fact->SampledAt > 500 ||
            !fact->Level || fact->Level > 255 || !fact->Health || !fact->MaximumHealth ||
            fact->Health > fact->MaximumHealth || !fact->SchoolMask || (fact->SchoolMask & ~127u))
            return std::nullopt;
        if (!std::all_of(fact->MaximumDamage.begin(), fact->MaximumDamage.end(),
                         [](float value) { return std::isfinite(value) && value >= 0.0f; }))
            return std::nullopt;
        for (std::size_t weapon = 0; weapon < (fact->Offhand ? 2u : 1u); ++weapon)
        {
            float damage = fact->MaximumDamage[weapon];
            if (!std::isfinite(damage) || damage <= 0 ||
                static_cast<double>(std::ceil(damage)) > std::numeric_limits<std::int32_t>::max())
                return std::nullopt;
            auto mitigation = fact->SchoolMask == 1 && fact->ArmorBaseline ? PveDamageMitigation::Armor
                                                                           : PveDamageMitigation::Unmitigated;
            std::uint32_t hits = 1;
            if (horizonMs)
            {
                auto reset = fact->NativeResetIntervalMs[weapon];
                if (!reset || !*reset || *reset > std::numeric_limits<std::int32_t>::max())
                    return std::nullopt;
                hits += horizonMs / *reset;
            }
            result.Hits.push_back({static_cast<std::uint32_t>(std::ceil(damage)), hits, fact->Level, mitigation});
        }
    }
    // Reject duplicate/unbound or corpse facts, rather than borrowing a different guard's data.
    if (result.Hits.empty() || used.size() != snapshot.Combat.size())
        return std::nullopt;
    return result;
}

}  // namespace PlayerbotPve
