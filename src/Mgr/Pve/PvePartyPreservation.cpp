/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PvePartyPreservation.h"

#include "DBCStores.h"
#include "DBCStructure.h"
#include "Map.h"
#include "Player.h"

namespace PlayerbotPve
{
bool IsPveInstancePartyParticipant(Player const* player)
{
    if (!player || !player->GetGroup())
        return false;
    auto const* map = player->FindMap();
    if (map && (map->IsDungeon() || map->IsRaid()))
        return true;
    if (player->IsAlive() || !player->HasCorpse())
        return false;
    // A released ghost can be outside while its native corpse remains in an instance.
    // GetCorpse() only resolves the current map; do not inspect another map's objects here.
    auto const* corpseMap = sMapStore.LookupEntry(player->GetCorpseLocation().GetMapId());
    return corpseMap && (corpseMap->IsDungeon() || corpseMap->IsRaid());
}
}  // namespace PlayerbotPve
