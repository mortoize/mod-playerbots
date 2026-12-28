/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveDeathOrigin.h"

#include <limits>
#include <map>
#include <mutex>

#include "Corpse.h"
#include "DBCStores.h"
#include "DBCStructure.h"
#include "Group.h"
#include "InstanceSaveMgr.h"
#include "Map.h"
#include "NativeResurrectRequest.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PveReadinessRuntime.h"

namespace PlayerbotPve
{
namespace
{
struct Origins
{
    std::mutex Mutex;
    std::uint64_t NextDeathEpoch = 1;
    std::map<std::pair<std::uint64_t, std::uint64_t>, PveDeathOrigin> Actors;
};

Origins& Store()
{
    static Origins store;
    return store;
}

bool Matches(PlayerbotAI& ai, PveDeathOrigin const& origin)
{
    auto* player = ai.GetBot();
    auto* map = player ? player->FindMap() : nullptr;
    auto* group = player ? player->GetGroup() : nullptr;
    if (!player || !map || !group || !player->IsInWorld() || player->IsDuringRemoveFromWorld() || player->IsAlive() ||
        player->IsBeingTeleported() || CapturePveActor(player, &ai) != origin.Actor || !origin.NativeDeathEpoch ||
        group->GetGUID().GetRawValue() != origin.Group || player->GetPhaseMask() != origin.Phase)
        return false;
    auto const* entry = sMapStore.LookupEntry(origin.Map);
    if (!entry)
        return false;
    auto difficulty = player->GetDifficulty(entry->IsRaid());
    if (!GetDownscaledMapDifficultyData(origin.Map, difficulty) || difficulty != origin.Difficulty)
        return false;
    if (map->IsDungeon() || map->IsRaid())
    {
        if (map->GetId() != origin.Map || map->GetInstanceId() != origin.Instance ||
            map->GetDifficulty() != origin.Difficulty)
            return false;
        if (auto const* corpse = player->GetCorpse(); corpse && corpse->GetInstanceId() != origin.Instance)
            return false;
    }
    else if (map->GetInstanceId())
        return false;
    if (player->HasPlayerFlag(PLAYER_FLAGS_GHOST))
        return player->HasCorpse() && player->GetCorpseLocation().GetMapId() == origin.Map;
    return map->GetId() == origin.Map && map->GetInstanceId() == origin.Instance;
}
}  // namespace

void RemovePveDeathOrigin(std::uint64_t guid, std::uint64_t aiEpoch)
{
    auto& store = Store();
    {
        std::lock_guard lock(store.Mutex);
        store.Actors.erase({guid, aiEpoch});
    }
    RemoveNativePartyResurrectOffer(guid, aiEpoch);
}

void ObservePveNativeDeath(PlayerbotAI& ai)
{
    auto* player = ai.GetBot();
    if (!player)
        return;
    auto const actor = CapturePveActor(player, &ai);
    auto* map = player->FindMap();
    auto* group = player->GetGroup();
    auto& store = Store();
    std::lock_guard lock(store.Mutex);
    auto const key = std::pair{player->GetGUID().GetRawValue(), ai.GetInstanceEpoch()};
    if (!actor.IsValid() || actor.Human || !map || !map->GetInstanceId() || !group ||
        (!map->IsDungeon() && !map->IsRaid()) || !player->IsInWorld() || player->IsDuringRemoveFromWorld() ||
        player->IsBeingTeleported() || player->HasPlayerFlag(PLAYER_FLAGS_GHOST) || !player->GetPhaseMask())
    {
        store.Actors.erase(key);
        return;
    }
    if (store.NextDeathEpoch == std::numeric_limits<std::uint64_t>::max() ||
        (!store.Actors.contains(key) && store.Actors.size() >= 4096))
    {
        store.Actors.erase(key);
        return;
    }
    store.Actors.insert_or_assign(
        key, PveDeathOrigin{actor,
                            store.NextDeathEpoch++,
                            group->GetGUID().GetRawValue(),
                            map->GetId(),
                            map->GetInstanceId(),
                            player->GetPhaseMask(),
                            static_cast<std::uint8_t>(map->GetDifficulty()),
                            {player->GetPositionX(), player->GetPositionY(), player->GetPositionZ()}});
}

std::optional<PveDeathOrigin> ReadPveDeathOrigin(PlayerbotAI& ai)
{
    auto* player = ai.GetBot();
    if (!player)
        return std::nullopt;
    auto& store = Store();
    std::optional<PveDeathOrigin> origin;
    {
        std::lock_guard lock(store.Mutex);
        auto found = store.Actors.find({player->GetGUID().GetRawValue(), ai.GetInstanceEpoch()});
        if (found != store.Actors.end())
            origin = found->second;
    }
    return origin && Matches(ai, *origin) ? origin : std::nullopt;
}

bool IsPveDeathOriginCurrent(PlayerbotAI& ai, PveDeathOrigin const& origin)
{
    auto current = ReadPveDeathOrigin(ai);
    return current && *current == origin;
}

bool IsPveCorpseDestinationCurrent(PlayerbotAI& ai, PveDeathOrigin const& origin)
{
    return IsPveDeathOriginCurrent(ai, origin) &&
           sInstanceSaveMgr->PlayerGetDestinationInstanceId(
               ai.GetBot(), origin.Map, static_cast<Difficulty>(origin.Difficulty)) == origin.Instance;
}
bool IsPveCorpseTransitDestinationCurrent(PlayerbotAI& ai, PveDeathOrigin const& origin)
{
    auto* player = ai.GetBot();
    auto* group = player ? player->GetGroup() : nullptr;
    if (!player || !group || !player->IsBeingTeleportedFar() || player->IsAlive() ||
        !player->HasPlayerFlag(PLAYER_FLAGS_GHOST) || !player->HasCorpse() ||
        player->GetCorpseLocation().GetMapId() != origin.Map || CapturePveActor(player, &ai) != origin.Actor ||
        group->GetGUID().GetRawValue() != origin.Group || player->GetPhaseMask() != origin.Phase)
        return false;
    {
        auto& store = Store();
        std::lock_guard lock(store.Mutex);
        auto found = store.Actors.find({origin.Actor.Guid, origin.Actor.AiEpoch});
        if (found == store.Actors.end() || found->second != origin)
            return false;
    }
    auto const* entry = sMapStore.LookupEntry(origin.Map);
    if (!entry)
        return false;
    auto difficulty = player->GetDifficulty(entry->IsRaid());
    return GetDownscaledMapDifficultyData(origin.Map, difficulty) && difficulty == origin.Difficulty &&
           sInstanceSaveMgr->PlayerGetDestinationInstanceId(player, origin.Map, difficulty) == origin.Instance;
}
}  // namespace PlayerbotPve
