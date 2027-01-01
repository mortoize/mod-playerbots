/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_BOT_ACTIVITY_LOCATION_H
#define PLAYERBOTS_BOT_ACTIVITY_LOCATION_H

#include <string_view>

#include "BotActivityStore.h"
#include "PveContentCatalog.h"
#include "PveRunMapStore.h"

namespace PlayerbotPve
{
// Catalogue availability is distinct from observed parties and live queue admission.
struct ActivityProfileCounts
{
    std::size_t Dungeons = 0;
    std::size_t Raids = 0;
    std::size_t Normal = 0;
    std::size_t Heroic = 0;
    std::size_t Ten = 0;
    std::size_t TwentyFive = 0;
    std::size_t TenHeroic = 0;
    std::size_t TwentyFiveHeroic = 0;
};

constexpr ActivityProfileCounts CountActivityProfiles(std::span<PveContentProfile const> profiles)
{
    ActivityProfileCounts counts;
    for (auto const& profile : profiles)
    {
        if (profile.Raid)
            ++counts.Raids;
        else
            ++counts.Dungeons;
        if (profile.Status != PveContentStatus::Ready)
            continue;
        auto supports = [&](unsigned bit) { return (profile.DifficultyMask & (1u << bit)) != 0; };
        if (profile.Raid)
        {
            counts.Ten += supports(0);
            counts.TwentyFive += supports(1);
            counts.TenHeroic += supports(2);
            counts.TwentyFiveHeroic += supports(3);
        }
        else
        {
            counts.Normal += supports(0);
            counts.Heroic += supports(1);
        }
    }
    return counts;
}

struct ActivityLocationDetails
{
    std::size_t Combat = 0;
    std::size_t Recovery = 0;
    std::size_t Mixed = 0;
    std::size_t BotOnly = 0;
    std::size_t Unclassified = 0;
    std::size_t LfgTanks = 0;
    std::size_t LfgHealers = 0;
    std::size_t LfgDamage = 0;
};

// Numbers here are bots, not unique groups. Use the same frozen samples
// and instant as the periodic totals, never live Player pointers on the logger.
inline std::map<ActivityLocation, ActivityLocationDetails> DescribeBotLocations(
    std::vector<BotActivityEntry> const& entries, Milliseconds now)
{
    std::map<ActivityLocation, ActivityLocationDetails> result;
    for (auto const& entry : entries)
    {
        if (!entry.Local || entry.Local->Identity != entry.Identity || entry.Local->Location.Kind == Place::Unknown ||
            !IsFresh(entry.Local->SampledAt, now, ActivityMaximumAge))
            continue;
        auto const& local = *entry.Local;
        auto& row = result[local.Location];
        row.Combat += local.InCombat;
        row.Recovery += !local.Alive || local.Ghost || local.State == Activity::Recovery;
        if (!entry.World || entry.World->Identity != entry.Identity ||
            !IsFresh(entry.World->SampledAt, now, ActivityMaximumAge) || !entry.World->GroupGuid)
        {
            ++row.Unclassified;
            continue;
        }
        auto const& world = *entry.World;
        if (local.Location.Kind == Place::Dungeon && world.LfgInstance && world.LfgInstance == local.Location.InstanceId &&
            world.LfgMap == local.Location.MapId && !world.RaidGroup && !world.Queued &&
            world.Kind != BotKind::Self && world.Kind != BotKind::Unknown)
        {
            row.LfgTanks += world.LfgRole == ActivityLfgRole::Tank;
            row.LfgHealers += world.LfgRole == ActivityLfgRole::Healer;
            row.LfgDamage += world.LfgRole == ActivityLfgRole::Damage;
        }
        if (entry.World->GroupHumans)
            ++row.Mixed;
        else if (!entry.World->GroupUnknown && entry.World->GroupBots)
            ++row.BotOnly;
        else
            ++row.Unclassified;
    }
    return result;
}

struct ActivityAssignments
{
    std::size_t Tanks = 0;
    std::size_t Healers = 0;
    std::size_t Damage = 0;
    std::size_t Other = 0;
    std::size_t Unknown = 0;
};

// Join the immutable map and world samples to the current ownership store.
// Class, combat strategy and native group flags alone do not prove an assignment.
// The reader validates the lease and authority witnesses at the sampling instant.
template <class ReadOwner>
std::map<ActivityLocation, ActivityAssignments> DescribeActivityAssignments(
    std::vector<BotActivityEntry> const& entries, Milliseconds now, ReadOwner readOwner)
{
    std::map<ActivityLocation, ActivityAssignments> result;
    for (auto const& entry : entries)
    {
        if (!entry.Local || entry.Local->Identity != entry.Identity ||
            !IsFresh(entry.Local->SampledAt, now, ActivityMaximumAge))
            continue;
        auto const& loc = entry.Local->Location;
        if (loc.Kind != Place::Dungeon && loc.Kind != Place::Raid)
            continue;
        auto& row = result[loc];
        ++row.Unknown;
        if (!entry.Identity.IsValid() || !loc.InstanceId || !entry.World || entry.World->Identity != entry.Identity ||
            !entry.World->GroupGuid || !IsFresh(entry.World->SampledAt, now, ActivityMaximumAge))
            continue;
        if (entry.World->Kind == BotKind::Self || entry.World->Kind == BotKind::Unknown)
            continue;
        PveActorIdentity actor{entry.Identity.Guid, entry.Identity.SessionEpoch, entry.Identity.AiEpoch, false};
        auto owner = readOwner(entry.World->GroupGuid, actor, now);
        if (!owner || owner->Group != entry.World->GroupGuid || owner->Instance != loc.InstanceId ||
            owner->ProfileId != loc.MapId || owner->Difficulty != loc.Difficulty ||
            (owner->State != PveRunState::Staging && owner->State != PveRunState::Running))
            continue;
        for (auto const& member : owner->Members)
            if (member.Actor == actor)
            {
                switch (member.AssignedRole)
                {
                    case Role::Tank:
                        ++row.Tanks;
                        break;
                    case Role::Healer:
                        ++row.Healers;
                        break;
                    case Role::Damage:
                        ++row.Damage;
                        break;
                    case Role::Controller:
                    case Role::Vehicle:
                        ++row.Other;
                        break;
                    default:
                        continue;
                }
                --row.Unknown;
                break;
            }
    }
    return result;
}

inline std::string_view ActivityMode(Place kind, std::uint8_t difficulty)
{
    if (kind == Place::Dungeon && difficulty < 2)
        return difficulty ? "heroic" : "normal";
    if (kind == Place::Raid && difficulty < 4)
        return difficulty >= 2 ? "heroic" : "normal";
    return "n/a";
}
}  // namespace PlayerbotPve

#endif
