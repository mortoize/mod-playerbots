/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOT_SPAWN_CATALOG_H
#define PLAYERBOT_SPAWN_CATALOG_H

#include <span>

#include "Define.h"
#include "SpawnData.h"

namespace PlayerbotSpawnCatalog
{
// Rebuild only before world initialization or in the world phase after MapMgr has joined map updates.
bool Refresh();
void Clear();
bool IsReady();
uint64 GetRevision();
bool HasCreatureEntry(uint32 entry);
bool Matches(SpawnObjectType type, uint32 spawnId, uint32 entry);
uint32 FirstCreatureSpawnId(uint32 entry);
// Borrowed ID views last only for this call/map phase; never retain them across a world-phase refresh.
std::span<uint32 const> CreatureSpawnIds(uint32 entry);
std::span<uint32 const> GameObjectSpawnIds(uint32 entry);
}  // namespace PlayerbotSpawnCatalog

#endif
