/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveCorpseEntrance.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "DBCStores.h"
#include "DBCStructure.h"
#include "Map.h"
#include "ObjectMgr.h"
#include "PathGenerator.h"
#include "Player.h"

namespace PlayerbotPve
{
namespace
{
bool Eligible(Player const& player)
{
    if (player.IsAlive() || !player.IsInWorld() || player.IsBeingTeleported() ||
        !player.HasPlayerFlag(PLAYER_FLAGS_GHOST) || !player.HasCorpse() || !player.GetGroup() || !player.FindMap() ||
        player.GetCorpseLocation().GetMapId() == player.GetMapId())
        return false;
    auto const* corpseMap = sMapStore.LookupEntry(player.GetCorpseLocation().GetMapId());
    return corpseMap && (corpseMap->IsDungeon() || corpseMap->IsRaid());
}

std::optional<PveCorpseEntrance> Capture(Player const& player, std::uint32_t id)
{
    auto const* area = sObjectMgr->GetAreaTrigger(id);
    auto const* teleport = sObjectMgr->GetAreaTriggerTeleport(id);
    if (!area || !teleport || area->map != player.GetMapId() ||
        teleport->target_mapId != player.GetCorpseLocation().GetMapId())
        return std::nullopt;
    PveCorpseEntrance result;
    result.Trigger = id;
    result.Map = area->map;
    result.CorpseMap = teleport->target_mapId;
    result.Volume = {area->x,      area->y,     area->z,      area->radius,
                     area->length, area->width, area->height, area->orientation};
    result.Exit = {teleport->target_X, teleport->target_Y, teleport->target_Z, teleport->target_Orientation};
    if (!id || !std::all_of(result.Volume.begin(), result.Volume.end(), [](float v) { return std::isfinite(v); }) ||
        !std::all_of(result.Exit.begin(), result.Exit.end(), [](float v) { return std::isfinite(v); }) ||
        (area->radius <= 0.0f && (area->length <= 0.0f || area->width <= 0.0f || area->height <= 0.0f)))
        return std::nullopt;
    return result;
}

bool ProjectGround(Player const& player, PveCorpseEntrance& entrance)
{
    auto const& v = entrance.Volume;
    // Paired area 4983 is stacked below a platform. Project from the trigger's own
    // level so Detour selects the entrance polygon instead of the upper approach.
    bool const nexus = entrance.Map == 571 && entrance.CorpseMap == 576 && entrance.Trigger == 4983;
    auto const floor =
        player.GetMap()->GetHeight(player.GetPhaseMask(), v[0], v[1], v[2] + (nexus ? 1.0f : 10.0f), true, 30.0f);
    if (!std::isfinite(floor) || floor <= INVALID_HEIGHT)
        return false;
    Position const center(v[0], v[1], v[2], v[7]);
    Position const ground(v[0], v[1], floor, v[7]);
    if (v[3] > 0.0f ? std::abs(floor - v[2]) > v[3]
                    : !ground.IsWithinBox(center, v[4] / 2.0f, v[5] / 2.0f, v[6] / 2.0f))
        return false;
    entrance.Ground = {v[0], v[1], floor};
    return true;
}
}  // namespace

std::optional<PveCorpseEntrance> ObservePveCorpseEntrance(Player& player)
{
    if (!Eligible(player))
        return std::nullopt;
    auto const& teleports = sObjectMgr->GetAllAreaTriggerTeleports();
    if (teleports.size() > 4096)
        return std::nullopt;
    std::vector<std::pair<float, PveCorpseEntrance>> candidates;
    for (auto const& [id, teleport] : teleports)
        if (teleport.target_mapId == player.GetCorpseLocation().GetMapId())
            if (auto entrance = Capture(player, id))
            {
                if (candidates.size() >= 16)
                    return std::nullopt;
                auto const& v = entrance->Volume;
                candidates.emplace_back(player.GetExactDist(v[0], v[1], v[2]), *entrance);
            }
    std::sort(candidates.begin(), candidates.end(), [](auto const& a, auto const& b)
              { return a.first == b.first ? a.second.Trigger < b.second.Trigger : a.first < b.first; });
    for (auto& [distance, entrance] : candidates)
    {
        if (ProjectGround(player, entrance))
            return entrance;
    }
    return std::nullopt;
}

bool IsPveCorpseEntranceCurrent(Player const& player, PveCorpseEntrance const& entrance)
{
    if (!Eligible(player))
        return false;
    auto current = Capture(player, entrance.Trigger);
    return current && ProjectGround(player, *current) && *current == entrance;
}

bool IsAtPveCorpseEntrance(Player const& player, PveCorpseEntrance const& entrance)
{
    return IsPveCorpseEntranceCurrent(player, entrance) &&
           player.IsInAreaTriggerRadius(sObjectMgr->GetAreaTrigger(entrance.Trigger));
}

std::optional<PveGroundPathObservation> ObservePveCorpseEntranceRouteStep(Player& player,
                                                                          PveCorpseEntrance const& entrance)
{
    if (!IsPveCorpseEntranceCurrent(player, entrance))
        return std::nullopt;
    // Coldarra graveyard 1319 and Nexus entrance 4983 lie in diagonally adjacent grids.
    // Detour needs the connecting terrain tiles even when neither has a nearby living player.
    // Map::GetGridTerrainData ensures terrain only. Never accept a partial path across the seam.
    if (entrance.Map == 571 && entrance.CorpseMap == 576 && entrance.Trigger == 4983 &&
        player.GetExactDist(entrance.Ground[0], entrance.Ground[1], entrance.Ground[2]) < SIZE_OF_GRIDS)
    {
        auto* map = player.GetMap();
        map->GetGridTerrainData(player.GetPositionX(), entrance.Ground[1]);
        map->GetGridTerrainData(entrance.Ground[0], player.GetPositionY());
    }
    if (auto step = ObservePveCorpseRouteStep(player, entrance.Ground))
        return step;
    PathGenerator hint(&player);
    hint.SetUseStraightPath(true);
    hint.SetPathLengthLimit(1200.0f);
    if (!hint.CalculatePath(entrance.Ground[0], entrance.Ground[1], entrance.Ground[2], false) ||
        hint.GetPathType() != PATHFIND_INCOMPLETE || hint.GetPath().size() < 2 || hint.GetPath().size() > 128)
        return std::nullopt;
    auto const& end = hint.GetPath().back();
    if (!Acore::IsValidMapCoord(end.x, end.y, end.z))
        return std::nullopt;
    auto const floor = player.GetMap()->GetHeight(player.GetPhaseMask(), end.x, end.y, end.z + 1.0f, true, 3.0f);
    if (!std::isfinite(floor) || floor <= INVALID_HEIGHT || std::abs(floor - end.z) > 1.5f)
        return std::nullopt;
    auto const& v = entrance.Volume;
    Position const center(v[0], v[1], v[2], v[7]);
    Position const candidate(end.x, end.y, floor, v[7]);
    bool const inside = v[3] > 0.0f ? candidate.GetExactDist(&center) <= v[3]
                                    : candidate.IsWithinBox(center, v[4] / 2.0f, v[5] / 2.0f, v[6] / 2.0f);
    if (!inside)
        return std::nullopt;
    // Discard the incomplete hint entirely. The final goal is a valid point in the native
    // entry volume, and a fresh complete native corridor to that point is mandatory.
    return ObservePveCorpseRouteStep(player, {end.x, end.y, floor});
}
}  // namespace PlayerbotPve
