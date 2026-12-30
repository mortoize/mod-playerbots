/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_BOT_ACTIVITY_LOCATION_H
#define PLAYERBOTS_BOT_ACTIVITY_LOCATION_H

#include <string_view>

#include "BotActivityStore.h"

namespace PlayerbotPve
{
struct ActivityLocationDetails
{
    std::size_t Combat = 0;
    std::size_t Recovery = 0;
    std::size_t Mixed = 0;
    std::size_t BotOnly = 0;
    std::size_t Unclassified = 0;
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
            ++row.Unclassified;
        else if (entry.World->GroupHumans)
            ++row.Mixed;
        else if (!entry.World->GroupUnknown && entry.World->GroupBots)
            ++row.BotOnly;
        else
            ++row.Unclassified;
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
