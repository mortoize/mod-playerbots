/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveNativeBindings.h"

#include <algorithm>
#include <set>

#include "DBCStores.h"
#include "GameTime.h"
#include "InstanceSaveMgr.h"
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
bool CanPreservePveSavesOnFormation(std::uint64_t raw)
{
    ObjectGuid guid(raw);
    if (!raw || !guid.IsPlayer())
        return false;
    // Group::AddMember -> Player::ResetInstances(INSTANCE_RESET_GROUP_JOIN) clears temporary
    // save data across ALL difficulties, not only the target map. Group leave can unbind the
    // leader as well. Never start a new automated group by discarding existing progress.
    for (std::uint8_t mode = 0; mode < MAX_DIFFICULTY; ++mode)
    {
        auto const& bindings = sInstanceSaveMgr->PlayerGetBoundInstances(guid, static_cast<Difficulty>(mode));
        for (auto const& binding : bindings)
            if (!binding.second.perm || !binding.second.save)
                return false;
    }
    return true;
}

bool MatchesPveNativeBindings(PveNativeBindingSnapshot const& expected)
{
    auto ordered = expected;
    std::sort(ordered.Members.begin(), ordered.Members.end(),
              [](auto const& left, auto const& right) { return left.Guid < right.Guid; });
    std::vector<std::uint64_t> members;
    for (auto const& member : ordered.Members)
        members.push_back(member.Guid);

    auto current = CapturePveNativeBindings(expected.Map, expected.RequestedDifficulty, expected.Leader, members);
    return current && *current == ordered;
}

std::optional<PveNativeBindingSnapshot> CapturePveNativeBindings(std::uint32_t map, std::uint8_t difficulty,
                                                                 std::uint64_t leader,
                                                                 std::span<std::uint64_t const> members)
{
    auto const* entry = sMapStore.LookupEntry(map);
    if (!leader || members.empty() || members.size() > 25 || !entry || !entry->IsDungeon() ||
        !sObjectMgr->GetInstanceTemplate(map) ||
        difficulty >= (entry->IsRaid() ? MAX_RAID_DIFFICULTY : MAX_DUNGEON_DIFFICULTY) ||
        !GetMapDifficultyData(map, static_cast<Difficulty>(difficulty)) ||
        std::find(members.begin(), members.end(), leader) == members.end())
        return std::nullopt;
    auto bindDifficulty =
        IsSharedDifficultyMap(map) ? static_cast<Difficulty>(difficulty % 2) : static_cast<Difficulty>(difficulty);
    if (!GetMapDifficultyData(map, bindDifficulty))
        return std::nullopt;
    auto now = GameTime::GetGameTime().count();
    if (now <= 0)
        return std::nullopt;
    PveNativeBindingSnapshot snapshot;
    snapshot.Map = map;
    snapshot.RequestedDifficulty = difficulty;
    snapshot.BindDifficulty = static_cast<std::uint8_t>(bindDifficulty);
    snapshot.Leader = leader;
    std::set<std::uint64_t> unique;
    for (auto raw : members)
    {
        ObjectGuid guid(raw);
        auto* player = guid.IsPlayer() ? ObjectAccessor::FindConnectedPlayer(guid) : nullptr;
        if (!player || !player->GetSession() || player->GetSession()->IsLoggingOut() || !unique.insert(raw).second)
            return std::nullopt;
        PveNativeMemberBinding observed;
        observed.Guid = raw;
        observed.SessionEpoch = player->GetSession()->GetSessionEpoch();
        if (!observed.SessionEpoch)
            return std::nullopt;
        if (auto* bind = sInstanceSaveMgr->PlayerGetBoundInstance(guid, map, static_cast<Difficulty>(difficulty)))
        {
            auto* save = bind->save;
            if (!save || !save->GetInstanceId() || save->GetMapId() != map || save->GetDifficulty() != bindDifficulty)
                return std::nullopt;
            auto reset = bind->extended ? save->GetExtendedResetTime() : save->GetResetTime();
            if (reset < 0 || (reset && reset <= now) || ((entry->IsRaid() || difficulty) && !reset))
                return std::nullopt;
            observed.Instance = save->GetInstanceId();
            observed.ResetAt = static_cast<std::uint64_t>(reset);
            observed.Permanent = bind->perm;
            observed.Extended = bind->extended;
        }
        if (raw == leader)
            snapshot.DestinationInstance = observed.Instance;
        snapshot.Members.push_back(observed);
    }
    // Native grouped entry prefers the leader, except for a personal permanent bind.
    // Preserve temporary progress too; do not silently replace any participant's current save.
    if (std::any_of(snapshot.Members.begin(), snapshot.Members.end(), [&](auto const& member)
                    { return member.Instance && member.Instance != snapshot.DestinationInstance; }))
        return std::nullopt;
    std::sort(snapshot.Members.begin(), snapshot.Members.end(),
              [](auto const& left, auto const& right) { return left.Guid < right.Guid; });
    return snapshot;
}
}  // namespace PlayerbotPve
