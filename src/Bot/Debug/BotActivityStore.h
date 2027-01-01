/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_BOT_ACTIVITY_STORE_H
#define PLAYERBOTS_BOT_ACTIVITY_STORE_H

#include <chrono>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <tuple>
#include <unordered_map>
#include <vector>

namespace PlayerbotPve
{
using Milliseconds = std::uint64_t;
constexpr Milliseconds ActivitySampleInterval = 2000;
constexpr Milliseconds ActivityMaximumAge = 6000;

inline Milliseconds MonotonicNow()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

struct BotIdentity
{
    std::uint64_t Guid = 0;
    std::uint64_t SessionEpoch = 0;
    std::uint64_t AiEpoch = 0;

    bool IsValid() const { return Guid && SessionEpoch && AiEpoch; }
    bool operator==(BotIdentity const&) const = default;
};

enum class Place : std::uint8_t
{
    Unknown,
    World,
    Dungeon,
    Raid,
    Other
};

enum class Activity : std::uint8_t
{
    Idle,
    Travel,
    Queue,
    Staging,
    Combat,
    Recovery,
    Paused
};

enum class BotKind : std::uint8_t
{
    Unknown,
    Random,
    Addclass,
    Controlled,
    Self
};

struct ActivityLocation
{
    Place Kind = Place::Unknown;
    std::uint32_t MapId = 0;
    std::uint32_t InstanceId = 0;
    std::uint32_t ZoneId = 0;
    std::uint32_t AreaId = 0;
    std::uint8_t Difficulty = 0;

    bool operator<(ActivityLocation const& other) const
    {
        return std::tie(Kind, MapId, InstanceId, ZoneId, AreaId, Difficulty) <
               std::tie(other.Kind, other.MapId, other.InstanceId, other.ZoneId, other.AreaId, other.Difficulty);
    }
};

struct BotActivityRecord
{
    BotIdentity Identity;
    Milliseconds SampledAt = 0;
    std::uint64_t Sequence = 0;
    ActivityLocation Location;
    Activity State = Activity::Idle;
    bool Alive = false;
    bool Ghost = false;
    bool InCombat = false;
};

enum class ActivityLfgRole : std::uint8_t
{
    None,
    Tank,
    Healer,
    Damage
};

struct BotWorldActivity
{
    BotIdentity Identity;
    Milliseconds SampledAt = 0;
    BotKind Kind = BotKind::Unknown;
    std::uint64_t GroupGuid = 0;
    std::uint32_t GroupBots = 0;
    std::uint32_t GroupHumans = 0;
    std::uint32_t GroupUnknown = 0;
    bool RaidGroup = false;
    bool Queued = false;
    ActivityLfgRole LfgRole = ActivityLfgRole::None;
    std::uint32_t LfgMap = 0;
    std::uint32_t LfgInstance = 0;
};

struct BotActivityEntry
{
    BotIdentity Identity;
    std::optional<BotActivityRecord> Local;
    std::optional<BotWorldActivity> World;
};

struct BotActivitySummary
{
    std::size_t Tracked = 0;
    std::size_t Fresh = 0;
    std::size_t Stale = 0;
    std::size_t Unknown = 0;
    std::size_t RosterUnknown = 0;
    std::size_t World = 0;
    std::size_t Dungeon = 0;
    std::size_t Raid = 0;
    std::size_t Other = 0;
    std::size_t Queued = 0;
    std::size_t Recovery = 0;
    std::size_t Combat = 0;
    std::size_t Paused = 0;
    std::size_t BotOnlyGroups = 0;
    std::size_t MixedGroups = 0;
    std::size_t UnknownGroups = 0;
    std::size_t DungeonGroups = 0;
    std::size_t RaidGroups = 0;
    std::map<ActivityLocation, std::size_t> Locations;
};

inline bool IsFresh(Milliseconds sampledAt, Milliseconds now, Milliseconds maximumAge)
{
    return sampledAt && now >= sampledAt && now - sampledAt <= maximumAge;
}

inline BotActivitySummary SummarizeActivity(std::vector<BotActivityEntry> const& entries, Milliseconds now,
                                            Milliseconds maximumAge = ActivityMaximumAge)
{
    BotActivitySummary result;
    result.Tracked = entries.size();
    struct GroupState
    {
        bool Humans = false;
        bool Unknown = false;
        bool Dungeon = false;
        bool Raid = false;
    };
    std::map<std::uint64_t, GroupState> groups;
    for (auto const& entry : entries)
    {
        if (!entry.Local || entry.Local->Identity != entry.Identity || !entry.Local->SampledAt ||
            entry.Local->SampledAt > now || entry.Local->Location.Kind == Place::Unknown)
        {
            ++result.Unknown;
            continue;
        }
        auto const& local = *entry.Local;
        if (!IsFresh(local.SampledAt, now, maximumAge))
        {
            ++result.Stale;
            continue;
        }
        ++result.Fresh;
        ++result.Locations[local.Location];
        switch (local.Location.Kind)
        {
            case Place::World:
                ++result.World;
                break;
            case Place::Dungeon:
                ++result.Dungeon;
                break;
            case Place::Raid:
                ++result.Raid;
                break;
            default:
                ++result.Other;
                break;
        }
        result.Recovery += !local.Alive || local.Ghost || local.State == Activity::Recovery;
        result.Combat += local.InCombat;
        result.Paused += local.State == Activity::Paused;
        if (!entry.World || entry.World->Identity != entry.Identity ||
            !IsFresh(entry.World->SampledAt, now, maximumAge))
        {
            ++result.RosterUnknown;
            continue;
        }
        auto const& world = *entry.World;
        result.Queued += world.Queued;
        if (!world.GroupGuid)
            continue;
        auto& group = groups[world.GroupGuid];
        group.Humans |= world.GroupHumans != 0;
        group.Unknown |= world.GroupUnknown != 0;
        group.Dungeon |= local.Location.Kind == Place::Dungeon;
        group.Raid |= local.Location.Kind == Place::Raid;
    }
    for (auto const& [guid, group] : groups)
    {
        if (group.Humans)
            ++result.MixedGroups;
        else if (group.Unknown)
            ++result.UnknownGroups;
        else
            ++result.BotOnlyGroups;
        result.DungeonGroups += group.Dungeon;
        result.RaidGroups += group.Raid;
    }
    return result;
}

class BotActivityStore
{
public:
    static BotActivityStore& Instance()
    {
        static BotActivityStore instance;
        return instance;
    }

    bool Register(BotIdentity const& identity)
    {
        if (!identity.IsValid())
            return false;
        std::lock_guard lock(_mutex);
        auto found = _entries.find(identity.Guid);
        if (found != _entries.end())
        {
            if (found->second.Identity == identity)
                return true;
            if (found->second.Identity.AiEpoch >= identity.AiEpoch)
                return false;
        }
        _entries[identity.Guid] = {identity, std::nullopt, std::nullopt};
        return true;
    }

    bool Remove(BotIdentity const& identity)
    {
        std::lock_guard lock(_mutex);
        auto found = _entries.find(identity.Guid);
        if (found == _entries.end() || found->second.Identity != identity)
            return false;
        _entries.erase(found);
        return true;
    }

    bool Publish(BotActivityRecord const& record)
    {
        std::lock_guard lock(_mutex);
        auto found = _entries.find(record.Identity.Guid);
        if (found == _entries.end() || found->second.Identity != record.Identity || !record.Sequence ||
            !record.SampledAt)
            return false;
        auto& local = found->second.Local;
        if (local && (record.Sequence <= local->Sequence || record.SampledAt < local->SampledAt))
            return false;
        local = record;
        return true;
    }

    bool PublishWorld(BotWorldActivity const& record)
    {
        std::lock_guard lock(_mutex);
        auto found = _entries.find(record.Identity.Guid);
        if (found == _entries.end() || found->second.Identity != record.Identity || !record.SampledAt)
            return false;
        auto& world = found->second.World;
        if (world && record.SampledAt < world->SampledAt)
            return false;
        world = record;
        return true;
    }

    std::vector<BotActivityEntry> Snapshot() const
    {
        std::lock_guard lock(_mutex);
        std::vector<BotActivityEntry> result;
        result.reserve(_entries.size());
        for (auto const& [guid, entry] : _entries)
            result.push_back(entry);
        return result;
    }

    void Clear()
    {
        std::lock_guard lock(_mutex);
        _entries.clear();
    }

private:
    mutable std::mutex _mutex;
    std::unordered_map<std::uint64_t, BotActivityEntry> _entries;
};
}  // namespace PlayerbotPve

#endif
