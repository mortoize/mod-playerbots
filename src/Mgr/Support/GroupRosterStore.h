/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_GROUP_ROSTER_STORE_H
#define PLAYERBOTS_GROUP_ROSTER_STORE_H

#include <limits>
#include <map>
#include <mutex>
#include <optional>

#include "GroupSupportModel.h"
#include "PveAuthority.h"

namespace PlayerbotPve
{
enum class RosterMemberKind : std::uint8_t
{
    Unknown,
    Bot,
    Human
};

struct GroupRosterMember
{
    std::uint64_t Guid = 0;
    std::uint64_t SessionEpoch = 0;
    std::uint8_t Subgroup = 0;
    std::uint8_t Flags = 0;
    RosterMemberKind Kind = RosterMemberKind::Unknown;
    std::uint8_t Roles = 0;
    bool operator==(GroupRosterMember const&) const = default;
};

struct GroupRosterSnapshot
{
    std::uint64_t GroupGuid = 0;
    std::uint64_t Revision = 0;
    std::uint64_t LeaderGuid = 0;
    std::uint64_t LeaderSessionEpoch = 0;
    std::uint64_t LeaderAccessGeneration = 0;
    bool LeaderInternal = false;
    bool Raid = false;
    Milliseconds PublishedAt = 0;
    std::vector<GroupRosterMember> Members;
    PveAuthorityWitness Authority;
    std::uint8_t DungeonDifficulty = 0;
    std::uint8_t RaidDifficulty = 0;

    bool SameRoster(GroupRosterSnapshot const& other) const
    {
        return GroupGuid == other.GroupGuid && LeaderGuid == other.LeaderGuid &&
               LeaderSessionEpoch == other.LeaderSessionEpoch &&
               LeaderAccessGeneration == other.LeaderAccessGeneration && LeaderInternal == other.LeaderInternal &&
               Raid == other.Raid && Members == other.Members && DungeonDifficulty == other.DungeonDifficulty &&
               RaidDifficulty == other.RaidDifficulty;
    }
};

// World publishes values. Native group callbacks invalidate a fence immediately,
// even when the next world publication has not happened yet. Map code never reads
// another map's players or iterates the native group's world-owned member slots.
class GroupRosterStore
{
public:
    static constexpr Milliseconds MaximumAge = 1500;
    static constexpr std::size_t MaximumGroups = 4096;
    static GroupRosterStore& Instance()
    {
        static GroupRosterStore instance;
        return instance;
    }

    std::uint64_t Ensure(std::uint64_t guid)
    {
        std::lock_guard lock(_mutex);
        if (!guid || _exhausted)
            return 0;
        auto found = _groups.find(guid);
        if (found != _groups.end())
            return found->second.Revision;
        if (_groups.size() >= MaximumGroups)
            return 0;
        auto revision = NextRevision();
        if (revision)
            _groups.emplace(guid, Entry{revision, {}});
        return revision;
    }

    void MarkDirty(std::uint64_t guid)
    {
        std::lock_guard lock(_mutex);
        auto found = _groups.find(guid);
        if (found != _groups.end())
        {
            if (found->second.Authority)
                found->second.Authority->Revoke();
            found->second.Revision = NextRevision();
        }
    }

    bool Publish(GroupRosterSnapshot snapshot, std::uint64_t expectedRevision, Milliseconds now)
    {
        if (!snapshot.GroupGuid || !snapshot.LeaderGuid || snapshot.Members.empty() || snapshot.Members.size() > 40 ||
            !now || !expectedRevision)
            return false;
        std::sort(snapshot.Members.begin(), snapshot.Members.end(),
                  [](auto const& left, auto const& right) { return left.Guid < right.Guid; });
        std::uint64_t previous = 0;
        for (auto const& member : snapshot.Members)
        {
            if (!member.Guid || member.Guid == previous || member.Subgroup > 7)
                return false;
            previous = member.Guid;
        }
        std::lock_guard lock(_mutex);
        auto found = _groups.find(snapshot.GroupGuid);
        if (_exhausted || found == _groups.end() || found->second.Revision != expectedRevision)
            return false;
        auto& current = found->second;
        if (current.Snapshot && current.Snapshot->PublishedAt > now)
            return false;
        if (current.Snapshot && !current.Snapshot->SameRoster(snapshot))
        {
            if (current.Authority)
                current.Authority->Revoke();
            current.Revision = NextRevision();
        }
        if (!current.Revision)
            return false;
        snapshot.Revision = current.Revision;
        snapshot.PublishedAt = now;
        if (!current.Authority)
            current.Authority = std::make_unique<PveAuthoritySource>();
        snapshot.Authority = current.Authority->Capture();
        current.Snapshot = std::move(snapshot);
        return true;
    }

    std::optional<GroupRosterSnapshot> Snapshot(std::uint64_t guid, Milliseconds now) const
    {
        std::lock_guard lock(_mutex);
        auto found = _groups.find(guid);
        if (found == _groups.end() || !Fresh(found->second, now))
            return std::nullopt;
        return found->second.Snapshot;
    }

    bool IsCurrent(std::uint64_t guid, std::uint64_t revision, Milliseconds now) const
    {
        std::lock_guard lock(_mutex);
        auto found = _groups.find(guid);
        return revision && found != _groups.end() && found->second.Revision == revision && Fresh(found->second, now);
    }

    bool IsCurrent(std::uint64_t guid, std::uint64_t revision, Milliseconds now,
                   PveAuthorityWitness const& authority) const
    {
        std::lock_guard lock(_mutex);
        auto found = _groups.find(guid);
        return revision && authority && authority->load(std::memory_order_acquire) && found != _groups.end() &&
               found->second.Revision == revision && Fresh(found->second, now) &&
               found->second.Snapshot->Authority == authority;
    }

    void Retain(std::vector<std::uint64_t> const& groups)
    {
        auto ordered = groups;
        std::sort(ordered.begin(), ordered.end());
        std::lock_guard lock(_mutex);
        std::erase_if(_groups, [&](auto const& entry)
                      { return !std::binary_search(ordered.begin(), ordered.end(), entry.first); });
    }

    void Clear()
    {
        std::lock_guard lock(_mutex);
        _groups.clear();
    }

private:
    struct Entry
    {
        std::uint64_t Revision = 0;
        std::optional<GroupRosterSnapshot> Snapshot;
        std::unique_ptr<PveAuthoritySource> Authority = nullptr;
    };

    bool Fresh(Entry const& entry, Milliseconds now) const
    {
        return !_exhausted && entry.Revision && entry.Snapshot && entry.Snapshot->Revision == entry.Revision &&
               now >= entry.Snapshot->PublishedAt && now - entry.Snapshot->PublishedAt <= MaximumAge;
    }

    std::uint64_t NextRevision()
    {
        if (_nextRevision == std::numeric_limits<std::uint64_t>::max())
        {
            for (auto const& [guid, entry] : _groups)
                if (entry.Authority)
                    entry.Authority->Revoke();
            _exhausted = true;
            return 0;
        }
        return _nextRevision++;
    }

    mutable std::mutex _mutex;
    std::map<std::uint64_t, Entry> _groups;
    std::uint64_t _nextRevision = 1;
    bool _exhausted = false;
};
}  // namespace PlayerbotPve

#endif
