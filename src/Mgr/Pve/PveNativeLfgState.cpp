/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveNativeLfgState.h"

#include <algorithm>

#include "DBCStores.h"
#include "Group.h"
#include "GroupRosterStore.h"
#include "LFGMgr.h"
#include "Map.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotMgr.h"
#include "PveReadinessRuntime.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
bool Fresh(PveNativeLfgSnapshot const& value, PveActorIdentity const& actor, Milliseconds now)
{
    return actor.IsValid() && value.Actor == actor && value.ObservedAt && now >= value.ObservedAt &&
           now - value.ObservedAt <= PveReadinessStore::MaximumAge;
}

}  // namespace

std::optional<PveNativeEntrance> CapturePveNativeEntrance(PveNativeLfgDestination const& destination)
{
    auto const* native = destination.Id ? sLFGMgr->GetLFGDungeon(destination.Id) : nullptr;
    if (!native || native->id != destination.Id || native->map != destination.Map ||
        native->difficulty != destination.Difficulty || native->expansion != EXPANSION_WRATH_OF_THE_LICH_KING ||
        (native->type != lfg::LFG_TYPE_DUNGEON && native->type != lfg::LFG_TYPE_HEROIC))
        return std::nullopt;
    PveNativeEntrance result{native->id,
                             native->map,
                             static_cast<std::uint8_t>(native->difficulty),
                             {native->x, native->y, native->z, native->o}};
    if (!result.IsValidFor(destination.Map, destination.Difficulty) ||
        !Acore::IsValidMapCoord(native->x, native->y, native->z, native->o))
        return std::nullopt;
    return result;
}

std::optional<PveNativeLfgSnapshot> CapturePveNativeLfgState(PveActorIdentity const& actor)
{
    if (!actor.IsValid())
        return std::nullopt;
    auto* player = ObjectAccessor::FindConnectedPlayer(ObjectGuid(actor.Guid));
    auto* ai = player ? sPlayerbotsMgr.GetLifecycleAI(player) : nullptr;
    if (!player || !player->GetSession() || player->GetSession()->IsLoggingOut() ||
        CapturePveActor(player, ai) != actor)
        return std::nullopt;
    auto* group = player->GetGroup();
    if (group && (group->isBGGroup() || group->isBFGroup() || group->isRaidGroup() ||
                  group->GetMemberSlots().size() > MAXGROUPSIZE || !group->IsMember(player->GetGUID())))
        return std::nullopt;
    PveNativeLfgSnapshot result;
    result.Actor = actor;
    result.ObservedAt = MonotonicNow();
    result.ControlEpoch = ai ? ai->GetSupportState().ControlEpoch() : 0;
    result.SpatialEpoch = ai ? ai->GetSupportState().SpatialEpoch() : 0;
    result.DungeonFinderEnabled = sLFGMgr->isOptionEnabled(lfg::LFG_OPTION_ENABLE_DUNGEON_FINDER);
    result.PlayerState = sLFGMgr->GetState(player->GetGUID());
    result.Roles = sLFGMgr->GetRoles(player->GetGUID());
    auto const& selected = sLFGMgr->GetSelectedDungeons(player->GetGUID());
    if (selected.size() > 50)
        return std::nullopt;
    for (auto id : selected)
    {
        PveNativeLfgSelection slot;
        slot.Id = id;
        if (auto const* native = sLFGMgr->GetLFGDungeon(id))
        {
            slot.Type = native->type;
            slot.Expansion = native->expansion;
            slot.Difficulty = native->difficulty;
            slot.Group = native->group;
            slot.Seasonal = native->seasonal;
            slot.Known = true;
        }
        result.Selected.push_back(slot);
    }
    if (group)
    {
        auto guid = group->GetGUID();
        result.GroupGuid = guid.GetRawValue();
        result.RosterRevision = GroupRosterStore::Instance().Ensure(result.GroupGuid);
        result.LeaderGuid = group->GetLeaderGUID().GetRawValue();
        result.GroupState = sLFGMgr->GetState(guid);
        result.GroupDifficulty = group->GetDungeonDifficulty();
        result.NativeLfgGroup = group->isLFGGroup();
        result.BackendLfgGroup = sLFGMgr->IsLfgGroup(guid);
        for (auto const& member : group->GetMemberSlots())
        {
            result.Members.push_back(member.guid.GetRawValue());
            if (member.guid == player->GetGUID())
                result.GroupMemberRoles = member.roles;
        }
        std::sort(result.Members.begin(), result.Members.end());
        if (result.Members.empty() || !result.RosterRevision ||
            !std::binary_search(result.Members.begin(), result.Members.end(), result.LeaderGuid) ||
            std::adjacent_find(result.Members.begin(), result.Members.end()) != result.Members.end())
            return std::nullopt;
        if (auto const* native = sLFGMgr->GetLFGDungeon(sLFGMgr->GetDungeon(guid)))
            if ((native->type == lfg::LFG_TYPE_DUNGEON || native->type == lfg::LFG_TYPE_HEROIC) &&
                native->expansion == EXPANSION_WRATH_OF_THE_LICH_KING && native->map &&
                native->difficulty <= DUNGEON_DIFFICULTY_HEROIC)
                result.Destination =
                    PveNativeLfgDestination{native->id, native->map, static_cast<std::uint8_t>(native->difficulty)};
    }
    result.Map = player->GetMapId();
    result.Instance = player->GetInstanceId();
    result.InWorld = player->IsInWorld();
    result.Teleporting = player->IsBeingTeleported();
    result.Alive = player->IsAlive();
    result.InCombat = player->IsInCombat();
    if (auto* map = player->FindMap())
    {
        result.MapDifficulty = map->GetDifficulty();
        result.DungeonMap = map->IsDungeon() && !map->IsRaid();
    }
    return result;
}

bool MatchesPveNativeLfgOwnedGroup(PveNativeLfgSnapshot const& value, bool allowFinished)
{
    if (!value.NativeLfgGroup)
        return false;
    if (value.GroupState == lfg::LFG_STATE_DUNGEON)
        return value.BackendLfgGroup && value.PlayerState == lfg::LFG_STATE_DUNGEON;
    return allowFinished && value.GroupState == lfg::LFG_STATE_FINISHED_DUNGEON && !value.BackendLfgGroup &&
           (value.PlayerState == lfg::LFG_STATE_DUNGEON || value.PlayerState == lfg::LFG_STATE_FINISHED_DUNGEON);
}

bool MatchesPveNativeLfgOwnedRole(PveNativeLfgSnapshot const& value, std::uint8_t expected)
{
    if (expected != lfg::PLAYER_ROLE_TANK && expected != lfg::PLAYER_ROLE_HEALER && expected != lfg::PLAYER_ROLE_DAMAGE)
        return false;
    if (value.PlayerState == lfg::LFG_STATE_DUNGEON)
        return (value.Roles & ~lfg::PLAYER_ROLE_LEADER) == expected;
    return value.PlayerState == lfg::LFG_STATE_FINISHED_DUNGEON &&
           value.GroupState == lfg::LFG_STATE_FINISHED_DUNGEON && value.Roles == 0 && value.Selected.empty() &&
           (value.GroupMemberRoles & ~lfg::PLAYER_ROLE_LEADER) == expected;
}

bool MatchesPveNativeLfgQueue(PveNativeLfgSnapshot const& value, PveNativeLfgQueueExpectation const& expected,
                              Milliseconds now)
{
    if (!Fresh(value, expected.Actor, now) || !value.DungeonFinderEnabled || !expected.Category ||
        expected.Difficulty > DUNGEON_DIFFICULTY_HEROIC ||
        (expected.Role != lfg::PLAYER_ROLE_TANK && expected.Role != lfg::PLAYER_ROLE_HEALER &&
         expected.Role != lfg::PLAYER_ROLE_DAMAGE) ||
        value.GroupGuid != expected.GroupGuid || value.PlayerState != lfg::LFG_STATE_QUEUED ||
        (value.GroupGuid && (value.GroupState != lfg::LFG_STATE_QUEUED || !value.RosterRevision ||
                             !std::binary_search(value.Members.begin(), value.Members.end(), expected.Actor.Guid))) ||
        (value.Roles & ~lfg::PLAYER_ROLE_LEADER) != expected.Role || value.Selected.size() != 1)
        return false;
    auto const& selected = value.Selected.front();
    return selected.Known && selected.Id == expected.Category && selected.Type == lfg::LFG_TYPE_RANDOM &&
           selected.Expansion == EXPANSION_WRATH_OF_THE_LICH_KING && selected.Group &&
           selected.Difficulty == expected.Difficulty && !selected.Seasonal;
}

bool MatchesPveNativeLfgArrival(PveNativeLfgSnapshot const& value, PveNativeLfgArrivalExpectation const& expected,
                                Milliseconds now)
{
    if (!Fresh(value, expected.Actor, now) || !expected.GroupGuid || !expected.Instance || !expected.Destination.Id ||
        !expected.Destination.Map || expected.Destination.Difficulty > DUNGEON_DIFFICULTY_HEROIC ||
        value.GroupGuid != expected.GroupGuid || !MatchesPveNativeLfgOwnedGroup(value, true) || !value.Destination ||
        !value.InWorld || value.Teleporting || !value.DungeonMap || value.Instance != expected.Instance ||
        value.Map != expected.Destination.Map)
        return false;
    auto const& actual = *value.Destination;
    return actual.Id == expected.Destination.Id && actual.Map == expected.Destination.Map &&
           actual.Difficulty == expected.Destination.Difficulty && value.MapDifficulty == actual.Difficulty &&
           value.GroupDifficulty == actual.Difficulty;
}
}  // namespace PlayerbotPve
