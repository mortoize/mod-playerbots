/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "GatherNodeMgr.h"

#include <algorithm>

#include "DBCStores.h"
#include "DatabaseEnv.h"
#include "GameObject.h"
#include "Log.h"
#include "LootMgr.h"
#include "Map.h"
#include "MapMgr.h"
#include "Object.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "Playerbots.h"
#include "Random.h"
#include "SharedDefines.h"
#include "Timer.h"

namespace
{
bool GetGatherSkillFromTemplate(GameObjectTemplate const* goInfo, uint32& skillId, uint32& reqSkillValue)
{
    if (!goInfo || goInfo->type != GAMEOBJECT_TYPE_CHEST)
        return false;

    uint32 lockId = goInfo->GetLockId();
    if (!lockId)
        return false;

    LockEntry const* lockInfo = sLockStore.LookupEntry(lockId);
    if (!lockInfo)
        return false;

    for (uint8 j = 0; j < 8; ++j)
    {
        if (lockInfo->Type[j] != LOCK_KEY_SKILL)
            continue;

        uint32 skill = SkillByLockType(LockType(lockInfo->Index[j]));
        if (skill == SKILL_HERBALISM || skill == SKILL_MINING)
        {
            skillId = skill;
            reqSkillValue = std::max(1u, lockInfo->Skill[j]);
            return true;
        }
    }

    return false;
}
}

void GatherNodeMgr::LoadZoneHints()
{
    if (_zoneHintsLoaded)
        return;

    _zoneHintsLoaded = true;
    if (QueryResult rows = WorldDatabase.Query("SELECT guid, zoneId FROM gameobject WHERE zoneId <> 0"))
        do
        {
            uint32 const spawnId = rows->Fetch()[0].Get<uint32>();
            if (auto const* data = sObjectMgr->GetGameObjectData(spawnId))
                _zoneHints.emplace(
                    spawnId, ZoneHint{data->mapid, data->posX, data->posY, data->posZ, rows->Fetch()[1].Get<uint32>()});
        } while (rows->NextRow());
}

uint32 GatherNodeMgr::ResolveZone(uint32 spawnId, GameObjectData const& data) const
{
    auto hint = _zoneHints.find(spawnId);
    if (hint != _zoneHints.end() && hint->second.MapId == data.mapid && hint->second.X == data.posX &&
        hint->second.Y == data.posY && hint->second.Z == data.posZ)
        return hint->second.ZoneId;

    return sMapMgr->GetZoneId(PHASEMASK_NORMAL, data.mapid, data.posX, data.posY, data.posZ);
}

uint64 GatherNodeMgr::GetRevision() const { return _revision == sObjectMgr->GetSpawnDataRevision() ? _revision : 0; }

void GatherNodeMgr::Refresh()
{
    if (!GetRevision())
        Load();
}

void GatherNodeMgr::Clear()
{
    _nodes.clear();
    _revision = 0;
}

void GatherNodeMgr::Load()
{
    uint32 const started = getMSTime();
    uint64 const revision = sObjectMgr->GetSpawnDataRevision();
    decltype(_nodes) next;
    uint32 count = 0;
    LoadZoneHints();

    for (auto const& [spawnId, data] : sObjectMgr->GetAllGOData())
    {
        MapEntry const* map = sMapStore.LookupEntry(data.mapid);
        if (!map || !map->IsContinent())
            continue;

        uint32 zone = 0;
        for (uint32 entry : sObjectMgr->GetSpawnEntryCandidates(SPAWN_TYPE_GAMEOBJECT, spawnId))
        {
            auto const* object = sObjectMgr->GetGameObjectTemplate(entry);
            uint32 skill = 0;
            uint32 requirement = 0;
            if (!GetGatherSkillFromTemplate(object, skill, requirement))
                continue;

            // Preserve the quest-only chest exclusion, using the same rows already validated by the core loader.
            auto const* loot = LootTemplates_Gameobject.GetLootFor(object->GetLootId());
            bool openLoot = false;
            if (loot)
                loot->ForEachEntry([&openLoot](LootStoreItem const& item) { openLoot |= !item.needs_quest; });
            if (!openLoot)
                continue;

            if (!zone)
                zone = ResolveZone(spawnId, data);

            GatherNodeSpawn node;
            node.spawnId = spawnId;
            node.entry = entry;
            node.revision = revision;
            node.pos = WorldPosition(data.mapid, data.posX, data.posY, data.posZ);
            node.skillId = skill;
            node.reqSkillValue = requirement;
            next[data.mapid][zone].push_back(std::move(node));
            ++count;
        }
    }

    if (revision != sObjectMgr->GetSpawnDataRevision())
        return;

    _nodes.swap(next);
    _revision = revision;
    LOG_INFO("playerbots", ">> Loaded {} gather node variants in {} ms", count, GetMSTimeDiffToNow(started));
}

bool GatherNodeMgr::IsUsable(PlayerbotAI* botAI, Player* bot, GatherNodeSpawn const& node)
{
    if (!GetRevision() || node.revision != _revision || !botAI->HasSkill(SkillType(node.skillId)))
        return false;

    if (GameObject* live = FindLiveNode(bot->GetMap(), node.spawnId); live && live->GetEntry() != node.entry)
        return false;

    return bot->GetSkillValue(node.skillId) >= node.reqSkillValue;
}

std::vector<GatherNodeSpawn> const* GatherNodeMgr::GetZoneNodes(uint32 mapId, uint32 zoneId) const
{
    if (!GetRevision())
        return nullptr;

    auto mapItr = _nodes.find(mapId);
    if (mapItr == _nodes.end())
        return nullptr;

    auto zoneItr = mapItr->second.find(zoneId);
    return zoneItr != mapItr->second.end() ? &zoneItr->second : nullptr;
}

bool GatherNodeMgr::HasUsableNodes(Player* bot)
{
    std::vector<GatherNodeSpawn> const* nodes = GetZoneNodes(bot->GetMapId(), bot->GetZoneId());
    if (!nodes)
        return false;

    PlayerbotAI* botAI = GET_PLAYERBOT_AI(bot);
    if (!botAI)
        return false;

    for (GatherNodeSpawn const& node : *nodes)
        if (IsUsable(botAI, bot, node))
            return true;

    return false;
}

GatherNodeSpawn const* GatherNodeMgr::GetNextNode(Player* bot, std::unordered_set<ObjectGuid::LowType> const& visited)
{
    std::vector<GatherNodeSpawn> const* nodes = GetZoneNodes(bot->GetMapId(), bot->GetZoneId());
    if (!nodes)
        return nullptr;

    PlayerbotAI* botAI = GET_PLAYERBOT_AI(bot);
    if (!botAI)
        return nullptr;

    Map* map = bot->GetMap();
    WorldPosition botPos(bot);

    std::vector<std::pair<float, GatherNodeSpawn const*>> candidates;
    for (GatherNodeSpawn const& node : *nodes)
    {
        if (visited.contains(node.spawnId) || !IsUsable(botAI, bot, node))
            continue;

        // Don't route to spawn points we can already see to be empty.
        // Evaluated fresh on every selection so respawns come back into
        // the pool naturally.
        if (IsVerifiablyDown(map, node.pos, node.spawnId))
            continue;

        candidates.push_back({botPos.sqDistance(node.pos), &node});
    }

    if (candidates.empty())
        return nullptr;

    uint32 nearestCount = std::min<uint32>(4, candidates.size());
    std::partial_sort(candidates.begin(), candidates.begin() + nearestCount, candidates.end(),
                      [](auto const& a, auto const& b) { return a.first < b.first; });

    return candidates[urand(0, nearestCount - 1)].second;
}

GameObject* GatherNodeMgr::FindLiveNode(Map* map, ObjectGuid::LowType spawnId)
{
    auto bounds = map->GetGameObjectBySpawnIdStore().equal_range(spawnId);
    for (auto it = bounds.first; it != bounds.second; ++it)
        if (it->second->isSpawned() && it->second->GetGoState() == GO_STATE_READY)
            return it->second;

    return nullptr;
}

bool GatherNodeMgr::IsVerifiablyDown(Map* map, WorldPosition const& pos, ObjectGuid::LowType spawnId)
{
    // An unloaded grid means "unknown", not "not up".
    if (!map->IsGridLoaded(pos.GetPositionX(), pos.GetPositionY()))
        return false;

    return !FindLiveNode(map, spawnId);
}

GatherNodeSpawn const* GatherNodeMgr::GetNearestLiveNode(Player* bot,
                                                         std::unordered_set<ObjectGuid::LowType> const& visited,
                                                         float radius)
{
    if (!GetRevision())
        return nullptr;

    auto mapItr = _nodes.find(bot->GetMapId());
    if (mapItr == _nodes.end())
        return nullptr;

    PlayerbotAI* botAI = GET_PLAYERBOT_AI(bot);
    if (!botAI)
        return nullptr;

    Map* map = bot->GetMap();
    WorldPosition botPos(bot);
    GatherNodeSpawn const* nearest = nullptr;
    float nearestDistSq = radius * radius;
    // All zone buckets of the map: this query is deliberately not
    // zone-scoped, and a radius this small prunes nearly everything on the
    // cheap distance check.
    for (auto const& [zoneId, nodes] : mapItr->second)
    {
        for (GatherNodeSpawn const& node : nodes)
        {
            float distSq = botPos.sqDistance(node.pos);
            if (distSq > nearestDistSq)
                continue;

            if (visited.contains(node.spawnId) || !IsUsable(botAI, bot, node))
                continue;

            if (!map->IsGridLoaded(node.pos.GetPositionX(), node.pos.GetPositionY()))
                continue;

            if (!FindLiveNode(map, node.spawnId))
                continue;

            nearest = &node;
            nearestDistSq = distSq;
        }
    }

    return nearest;
}
