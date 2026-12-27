/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveGroundPath.h"

#include <algorithm>
#include <cmath>

#include "DBCStores.h"
#include "DBCStructure.h"
#include "DisableMgr.h"
#include "Map.h"
#include "PathGenerator.h"
#include "Player.h"

namespace PlayerbotPve
{
namespace
{
std::optional<PveGroundPathObservation> ObserveGroundPath(Player& player, std::array<float, 3> const& destination,
                                                          bool corpseReturn)
{
    auto* map = player.GetMap();
    if (!map || !player.IsInWorld() || player.IsDuringRemoveFromWorld() || player.IsBeingTeleported() ||
        player.GetTransport() || player.GetVehicle() || player.IsInFlight() || player.IsFlying() ||
        player.isSwimming() || !player.GetPhaseMask() || !DisableMgr::IsPathfindingEnabled(map) ||
        !Acore::IsValidMapCoord(destination[0], destination[1], destination[2]))
        return std::nullopt;
    if (corpseReturn)
    {
        if (player.IsAlive() || !player.HasPlayerFlag(PLAYER_FLAGS_GHOST) || !player.HasCorpse() || !player.GetGroup())
            return std::nullopt;
        auto const* corpseMap = sMapStore.LookupEntry(player.GetCorpseLocation().GetMapId());
        if (!corpseMap || (!corpseMap->IsDungeon() && !corpseMap->IsRaid()))
            return std::nullopt;
    }
    else if (!map->GetInstanceId() || !player.IsAlive())
        return std::nullopt;
    constexpr float maximumLength = 80.0f;
    if (player.GetExactDist(destination[0], destination[1], destination[2]) > maximumLength)
        return std::nullopt;
    // Load only native terrain/collision data, not object spawns, before creating the path query.
    auto start = std::array{player.GetPositionX(), player.GetPositionY(), player.GetPositionZ()};
    auto ground = [&](std::array<float, 3> const& point)
    {
        auto height = map->GetHeight(player.GetPhaseMask(), point[0], point[1], point[2] + 1.0f, true, 3.0f);
        return std::isfinite(height) && height > INVALID_HEIGHT && std::abs(height - point[2]) <= 1.5f;
    };
    if (!ground(start) || !ground(destination) || !map->GetMapCollisionData().GetStaticTreeSharedPtr() ||
        !map->GetMapCollisionData().GetMMapData().GetNavMesh() ||
        !map->GetMapCollisionData().GetMMapData().GetNavMeshQuery())
        return std::nullopt;
    PathGenerator path(&player);
    // The smoother checks a remaining steer leg after adding its mesh-height offset, which can
    // reject a short flat last step. Validate the actual normalized segments with native climb
    // checks below; never substitute a shortcut or disable collision/ground validation.
    path.SetPathLengthLimit(maximumLength);
    if (!path.CalculatePath(destination[0], destination[1], destination[2], false) ||
        path.GetPathType() != PATHFIND_NORMAL || path.GetPath().size() < 2 || path.GetPath().size() > 32)
        return std::nullopt;  // Incomplete/short/far-from-poly and no-mmap shortcuts are not ground routes.
    auto const& end = path.GetActualEndPosition();
    if (std::hypot(end.x - destination[0], end.y - destination[1], end.z - destination[2]) > 1.0f)
        return std::nullopt;
    PveGroundPathObservation result;
    result.Actor = player.GetGUID().GetRawValue();
    result.Map = map->GetId();
    result.Instance = map->GetInstanceId();
    result.Phase = player.GetPhaseMask();
    result.Start = start;
    result.Destination = destination;
    auto previous = start;
    for (auto const& point : path.GetPath())
    {
        auto current = std::array{point.x, point.y, point.z};
        // The native path starts at the mover. An exactly identical point has no segment/slope;
        // native slope math on that zero vector returns NaN. Every nonzero segment still passes
        // the native climb test, including arbitrarily short or vertical segments.
        if (!Acore::IsValidMapCoord(point.x, point.y, point.z) || !ground(current) ||
            (current != previous &&
             !path.IsWalkableClimb(previous[0], previous[1], previous[2], point.x, point.y, point.z)) ||
            !map->isInLineOfSight(previous[0], previous[1], previous[2] + player.GetCollisionHeight(), point.x, point.y,
                                  point.z + player.GetCollisionHeight(), result.Phase, LINEOFSIGHT_ALL_CHECKS,
                                  VMAP::ModelIgnoreFlags::Nothing))
            return std::nullopt;
        result.Length += std::hypot(point.x - previous[0], point.y - previous[1], point.z - previous[2]);
        if (!std::isfinite(result.Length) || result.Length > maximumLength)
            return std::nullopt;
        result.Points.push_back(current);
        previous = current;
    }
    if (std::hypot(previous[0] - destination[0], previous[1] - destination[1], previous[2] - destination[2]) > 1.0f)
        return std::nullopt;
    result.SampledAt = MonotonicNow();
    return result;
}
}  // namespace

std::optional<PveGroundPathObservation> ObservePveGroundPath(Player& player, std::array<float, 3> const& destination)
{
    return ObserveGroundPath(player, destination, false);
}

std::optional<PveGroundPathObservation> ObservePveCorpseGroundPath(Player& player,
                                                                   std::array<float, 3> const& destination)
{
    return ObserveGroundPath(player, destination, true);
}
namespace
{
std::optional<PveGroundPathObservation> ObserveRouteStep(Player& player, std::array<float, 3> const& destination,
                                                         bool corpseReturn, float stepLimit)
{
    auto* map = player.FindMap();
    if (!map || !player.IsInWorld() || player.IsDuringRemoveFromWorld() || player.IsBeingTeleported() ||
        player.GetTransport() || player.GetVehicle() || player.IsInFlight() || player.IsFlying() ||
        player.isSwimming() || !player.GetPhaseMask() || !DisableMgr::IsPathfindingEnabled(map) ||
        !Acore::IsValidMapCoord(destination[0], destination[1], destination[2]) ||
        player.GetExactDist(destination[0], destination[1], destination[2]) > 1200.0f)
        return std::nullopt;
    if (corpseReturn
            ? player.IsAlive() || !player.HasPlayerFlag(PLAYER_FLAGS_GHOST) || !player.HasCorpse() || !player.GetGroup()
            : !map->GetInstanceId() || !player.IsAlive() || player.HasPlayerFlag(PLAYER_FLAGS_GHOST) ||
                  player.IsInCombat())
        return std::nullopt;
    auto const maximumStep = std::min(stepLimit, player.GetSpeed(MOVE_RUN) * 5.0f);
    if (!std::isfinite(maximumStep) || maximumStep < 1.0f)
        return std::nullopt;
    if (auto direct = ObserveGroundPath(player, destination, corpseReturn); direct && direct->Length <= maximumStep)
        return direct;
    if (corpseReturn)
    {
        auto const* corpseMap = sMapStore.LookupEntry(player.GetCorpseLocation().GetMapId());
        if (!corpseMap || (!corpseMap->IsDungeon() && !corpseMap->IsRaid()))
            return std::nullopt;
    }
    auto const floor =
        map->GetHeight(player.GetPhaseMask(), destination[0], destination[1], destination[2] + 1.0f, true, 3.0f);
    if (!std::isfinite(floor) || floor <= INVALID_HEIGHT || std::abs(floor - destination[2]) > 1.5f)
        return std::nullopt;
    PathGenerator corridor(&player);
    corridor.SetUseStraightPath(true);  // Planning only. Never launch these points as a movement spline.
    corridor.SetPathLengthLimit(1200.0f);
    if (!corridor.CalculatePath(destination[0], destination[1], destination[2], false) ||
        corridor.GetPathType() != PATHFIND_NORMAL || corridor.GetPath().size() < 2 || corridor.GetPath().size() > 128)
        return std::nullopt;
    auto const& end = corridor.GetActualEndPosition();
    if (std::hypot(end.x - destination[0], end.y - destination[1], end.z - destination[2]) > 1.0f)
        return std::nullopt;
    float total = 0;
    auto previous = std::array{player.GetPositionX(), player.GetPositionY(), player.GetPositionZ()};
    for (auto const& point : corridor.GetPath())
    {
        if (!Acore::IsValidMapCoord(point.x, point.y, point.z))
            return std::nullopt;
        total += std::hypot(point.x - previous[0], point.y - previous[1], point.z - previous[2]);
        if (!std::isfinite(total) || total > 1200.0f)
            return std::nullopt;
        previous = {point.x, point.y, point.z};
    }
    for (float distance : {30.0f, 20.0f, 10.0f, 5.0f, 2.0f, 1.0f})
    {
        float remaining = std::min({distance, total, maximumStep});
        previous = {player.GetPositionX(), player.GetPositionY(), player.GetPositionZ()};
        for (auto const& point : corridor.GetPath())
        {
            auto const length = std::hypot(point.x - previous[0], point.y - previous[1], point.z - previous[2]);
            if (length >= remaining && length > 0.0f)
            {
                auto const ratio = remaining / length;
                std::array candidate{previous[0] + (point.x - previous[0]) * ratio,
                                     previous[1] + (point.y - previous[1]) * ratio,
                                     previous[2] + (point.z - previous[2]) * ratio};
                candidate[2] =
                    map->GetHeight(player.GetPhaseMask(), candidate[0], candidate[1], candidate[2] + 1.0f, true, 3.0f);
                if (auto step = ObserveGroundPath(player, candidate, corpseReturn);
                    step && step->Length >= 1.0f && step->Length <= maximumStep)
                    return step;
                break;
            }
            remaining -= length;
            previous = {point.x, point.y, point.z};
        }
    }
    return std::nullopt;
}
}  // namespace

std::optional<PveGroundPathObservation> ObservePveCorpseRouteStep(Player& player,
                                                                  std::array<float, 3> const& destination)
{
    return ObserveRouteStep(player, destination, true, 30.0f);
}

std::optional<PveGroundPathObservation> ObservePveLivingRouteStep(Player& player,
                                                                  std::array<float, 3> const& destination)
{
    return ObserveRouteStep(player, destination, false, 6.0f);
}
}  // namespace PlayerbotPve
