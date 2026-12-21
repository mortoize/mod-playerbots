/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PlayerbotSpawnCatalog.h"

#include <algorithm>
#include <array>
#include <unordered_map>
#include <utility>

#include "Log.h"
#include "ObjectMgr.h"
#include "Timer.h"

namespace PlayerbotSpawnCatalog
{
namespace
{
using SpawnEntries = std::unordered_map<uint32, std::vector<uint32>>;
struct Index
{
    std::array<SpawnEntries, SPAWN_TYPE_MAX> BySpawn;
    SpawnEntries CreaturesByEntry;
    SpawnEntries ObjectsByEntry;
    uint64 Revision = 0;
};

Index Catalog;
}  // namespace

bool IsReady() { return Catalog.Revision && Catalog.Revision == sObjectMgr->GetSpawnDataRevision(); }

uint64 GetRevision() { return IsReady() ? Catalog.Revision : 0; }

bool Refresh()
{
    uint64 const revision = sObjectMgr->GetSpawnDataRevision();
    if (Catalog.Revision == revision)
        return false;

    uint32 const started = getMSTime();
    Index next;
    for (auto const& [spawnId, data] : sObjectMgr->GetAllCreatureData())
    {
        auto entries = sObjectMgr->GetSpawnEntryCandidates(SPAWN_TYPE_CREATURE, spawnId);
        for (uint32 entry : entries)
            next.CreaturesByEntry[entry].push_back(spawnId);

        next.BySpawn[SPAWN_TYPE_CREATURE].emplace(spawnId, std::move(entries));
    }
    for (auto const& [spawnId, data] : sObjectMgr->GetAllGOData())
    {
        auto entries = sObjectMgr->GetSpawnEntryCandidates(SPAWN_TYPE_GAMEOBJECT, spawnId);
        for (uint32 entry : entries)
            next.ObjectsByEntry[entry].push_back(spawnId);

        next.BySpawn[SPAWN_TYPE_GAMEOBJECT].emplace(spawnId, std::move(entries));
    }

    for (auto& [entry, spawns] : next.CreaturesByEntry)
        std::sort(spawns.begin(), spawns.end());
    for (auto& [entry, spawns] : next.ObjectsByEntry)
        std::sort(spawns.begin(), spawns.end());

    if (revision != sObjectMgr->GetSpawnDataRevision())
        return false;

    next.Revision = revision;
    std::swap(Catalog, next);
    LOG_INFO("playerbots", ">> Spawn catalog revision {}: {} creature spawns, {} gameobject spawns in {} ms", revision,
             Catalog.BySpawn[SPAWN_TYPE_CREATURE].size(), Catalog.BySpawn[SPAWN_TYPE_GAMEOBJECT].size(),
             GetMSTimeDiffToNow(started));
    return true;
}

void Clear()
{
    if (Catalog.Revision)
        Catalog = {};
}

bool HasCreatureEntry(uint32 entry) { return IsReady() && Catalog.CreaturesByEntry.contains(entry); }

bool Matches(SpawnObjectType type, uint32 spawnId, uint32 entry)
{
    if (!IsReady() || type >= SPAWN_TYPE_MAX)
        return false;

    auto const found = Catalog.BySpawn[type].find(spawnId);
    return found != Catalog.BySpawn[type].end() &&
           std::binary_search(found->second.begin(), found->second.end(), entry);
}

uint32 FirstCreatureSpawnId(uint32 entry)
{
    if (!IsReady())
        return 0;

    auto const found = Catalog.CreaturesByEntry.find(entry);
    return found != Catalog.CreaturesByEntry.end() && !found->second.empty() ? found->second.front() : 0;
}

std::span<uint32 const> CreatureSpawnIds(uint32 entry)
{
    if (!IsReady())
        return {};

    auto const found = Catalog.CreaturesByEntry.find(entry);
    return found != Catalog.CreaturesByEntry.end() ? std::span<uint32 const>(found->second) : std::span<uint32 const>{};
}

std::span<uint32 const> GameObjectSpawnIds(uint32 entry)
{
    if (!IsReady())
        return {};

    auto const found = Catalog.ObjectsByEntry.find(entry);
    return found != Catalog.ObjectsByEntry.end() ? std::span<uint32 const>(found->second) : std::span<uint32 const>{};
}
}  // namespace PlayerbotSpawnCatalog
