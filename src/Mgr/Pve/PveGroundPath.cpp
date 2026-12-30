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
                                                          bool corpseReturn,
                                                          PveGroundPathDiagnostic* diagnostic = nullptr)
{
    if (diagnostic)
    {
        *diagnostic = {};
        diagnostic->Destination = destination;
    }
    auto fail = [&](std::string_view reason)
    {
        if (diagnostic)
            diagnostic->Reason = reason;
        return std::optional<PveGroundPathObservation>{};
    };
    auto* map = player.GetMap();
    if (!map || !player.IsInWorld() || player.IsDuringRemoveFromWorld() || player.IsBeingTeleported() ||
        player.GetTransport() || player.GetVehicle() || player.IsInFlight() || player.IsFlying() ||
        player.isSwimming() || !player.GetPhaseMask() || !DisableMgr::IsPathfindingEnabled(map) ||
        !Acore::IsValidMapCoord(destination[0], destination[1], destination[2]))
        return fail("ground-source");
    if (corpseReturn)
    {
        if (player.IsAlive() || !player.HasPlayerFlag(PLAYER_FLAGS_GHOST) || !player.HasCorpse() || !player.GetGroup())
            return fail("ground-corpse-state");
        auto const* corpseMap = sMapStore.LookupEntry(player.GetCorpseLocation().GetMapId());
        if (!corpseMap || (!corpseMap->IsDungeon() && !corpseMap->IsRaid()))
            return fail("ground-corpse-domain");
    }
    else if (!map->GetInstanceId() || !player.IsAlive())
        return fail("ground-living-domain");
    constexpr float maximumLength = 80.0f;
    if (player.GetExactDist(destination[0], destination[1], destination[2]) > maximumLength)
        return fail("ground-direct-distance");
    // Load native terrain/collision data only. Diagnostic output adds no native query.
    auto start = std::array{player.GetPositionX(), player.GetPositionY(), player.GetPositionZ()};
    auto ground = [&](std::array<float, 3> const& point, std::string_view reason)
    {
        auto height = map->GetHeight(player.GetPhaseMask(), point[0], point[1], point[2] + 1.0f, true, 3.0f);
        bool valid = std::isfinite(height) && height > INVALID_HEIGHT && std::abs(height - point[2]) <= 1.5f;
        if (!valid && diagnostic)
        {
            diagnostic->Reason = reason;
            diagnostic->Point = point;
            diagnostic->ObservedHeight = height;
        }
        return valid;
    };
    if (!ground(start, "ground-start-height") || !ground(destination, "ground-destination-height"))
        return std::nullopt;
    if (!map->GetMapCollisionData().GetStaticTreeSharedPtr() ||
        !map->GetMapCollisionData().GetMMapData().GetNavMesh() ||
        !map->GetMapCollisionData().GetMMapData().GetNavMeshQuery())
        return fail("ground-native-datasets");
    PathGenerator path(&player);
    // Keep the original complete-path, ground, climb and LOS rules.
    path.SetPathLengthLimit(maximumLength);
    if (!path.CalculatePath(destination[0], destination[1], destination[2], false))
        return fail("ground-calculate");
    auto type = path.GetPathType();
    auto count = path.GetPath().size();
    if (diagnostic)
    {
        diagnostic->PathType = type;
        diagnostic->PointCount = static_cast<std::uint32_t>(count);
    }
    if (type != PATHFIND_NORMAL)
        return fail("ground-path-type");
    if (count < 2 || count > 32)
        return fail("ground-point-count");
    auto const& end = path.GetActualEndPosition();
    if (diagnostic)
    {
        diagnostic->Previous = start;
        diagnostic->Point = {end.x, end.y, end.z};
    }
    if (std::hypot(end.x - destination[0], end.y - destination[1], end.z - destination[2]) > 1.0f)
        return fail("ground-endpoint");
    PveGroundPathObservation result;
    result.Actor = player.GetGUID().GetRawValue();
    result.Map = map->GetId();
    result.Instance = map->GetInstanceId();
    result.Phase = player.GetPhaseMask();
    result.Start = start;
    result.Destination = destination;
    auto previous = start;
    std::uint32_t climbSubdivisions = 0;
    for (auto const& point : path.GetPath())
    {
        auto current = std::array{point.x, point.y, point.z};
        if (diagnostic)
        {
            diagnostic->Previous = previous;
            diagnostic->Point = current;
        }
        if (!Acore::IsValidMapCoord(point.x, point.y, point.z))
            return fail("ground-point-coordinates");
        if (!ground(current, "ground-point-height"))
            return std::nullopt;
        if (result.Points.empty())
        {
            // FindSmoothPath may project its first point onto the navmesh polygon. Native
            // MoveSplineInit::Launch replaces that point with the real source position.
            // Validate that same first segment; accept only a tiny XY projection and the
            // native half-yard height offset, after both original ground checks above.
            if (diagnostic)
                diagnostic->NativeStart = current;
            if (std::hypot(current[0] - start[0], current[1] - start[1]) > 0.01f ||
                std::abs(current[2] - start[2]) > 0.5f)
                return fail("ground-start-projection");
            if (diagnostic)
                diagnostic->StartRebased = current != start;
            current = start;
        }
        auto segmentLength = std::hypot(current[0] - previous[0], current[1] - previous[1], current[2] - previous[2]);
        if (!std::isfinite(segmentLength) || result.Length + segmentLength > maximumLength)
            return fail("ground-length");
        if (current != previous &&
            !path.IsWalkableClimb(previous[0], previous[1], previous[2], current[0], current[1], current[2]))
        {
            // PathGenerator documents this predicate for short distances. A smoothed native
            // stair segment can span several yards and fail only its unit-height limit.
            // Retain the complete native path and full-segment LOS; independently check
            // at most one-yard pieces with the same native ground and climb predicates.
            if (segmentLength <= 1.0f)
                return fail("ground-climb");
            auto pieces = static_cast<std::uint32_t>(std::ceil(segmentLength));
            if (pieces > 128 - climbSubdivisions)
                return fail("ground-climb-limit");
            auto from = previous;
            for (std::uint32_t piece = 1; piece <= pieces; ++piece)
            {
                auto fraction = static_cast<float>(piece) / pieces;
                std::array<float, 3> to{};
                for (std::size_t axis = 0; axis < to.size(); ++axis)
                    to[axis] = previous[axis] + (current[axis] - previous[axis]) * fraction;
                ++climbSubdivisions;
                if (diagnostic)
                    diagnostic->ClimbSubdivisions = climbSubdivisions;
                if (!ground(to, "ground-climb-height"))
                    return std::nullopt;
                if (!path.IsWalkableClimb(from[0], from[1], from[2], to[0], to[1], to[2]))
                    return fail("ground-climb");
                from = to;
            }
        }
        if (!map->isInLineOfSight(previous[0], previous[1], previous[2] + player.GetCollisionHeight(), current[0],
                                  current[1], current[2] + player.GetCollisionHeight(), result.Phase,
                                  LINEOFSIGHT_ALL_CHECKS, VMAP::ModelIgnoreFlags::Nothing))
            return fail("ground-los");
        result.Length += segmentLength;
        if (diagnostic)
            diagnostic->Length = result.Length;
        if (!std::isfinite(result.Length) || result.Length > maximumLength)
            return fail("ground-length");
        result.Points.push_back(current);
        previous = current;
    }
    if (std::hypot(previous[0] - destination[0], previous[1] - destination[1], previous[2] - destination[2]) > 1.0f)
        return fail("ground-final-point");
    result.SampledAt = MonotonicNow();
    if (diagnostic)
        diagnostic->Reason = "ground-ready";
    return result;
}
}  // namespace

std::optional<PveGroundPathObservation> ObservePveGroundPath(Player& player, std::array<float, 3> const& destination,
                                                             PveGroundPathDiagnostic* diagnostic)
{
    return ObserveGroundPath(player, destination, false, diagnostic);
}

std::optional<PveGroundPathObservation> ObservePveCorpseGroundPath(Player& player,
                                                                   std::array<float, 3> const& destination)
{
    return ObserveGroundPath(player, destination, true);
}
namespace
{
std::optional<PveGroundPathObservation> ObserveRouteStep(Player& player, std::array<float, 3> const& destination,
                                                         bool corpseReturn, float stepLimit,
                                                         PveGroundPathDiagnostic* diagnostic = nullptr)
{
    if (diagnostic)
        *diagnostic = {};
    auto fail = [&](std::string_view reason)
    {
        if (diagnostic)
            diagnostic->Reason = reason;
        return std::optional<PveGroundPathObservation>{};
    };
    auto* map = player.FindMap();
    if (!map || !player.IsInWorld() || player.IsDuringRemoveFromWorld() || player.IsBeingTeleported() ||
        player.GetTransport() || player.GetVehicle() || player.IsInFlight() || player.IsFlying() ||
        player.isSwimming() || !player.GetPhaseMask() || !DisableMgr::IsPathfindingEnabled(map) ||
        !Acore::IsValidMapCoord(destination[0], destination[1], destination[2]) ||
        player.GetExactDist(destination[0], destination[1], destination[2]) > 1200.0f)
        return fail("route-source");
    if (corpseReturn
            ? player.IsAlive() || !player.HasPlayerFlag(PLAYER_FLAGS_GHOST) || !player.HasCorpse() || !player.GetGroup()
            : !map->GetInstanceId() || !player.IsAlive() || player.HasPlayerFlag(PLAYER_FLAGS_GHOST) ||
                  player.IsInCombat())
        return fail("route-domain");
    auto const maximumStep = std::min(stepLimit, player.GetSpeed(MOVE_RUN) * 5.0f);
    if (!std::isfinite(maximumStep) || maximumStep < 1.0f)
        return fail("route-speed");
    if (auto direct = ObserveGroundPath(player, destination, corpseReturn, diagnostic);
        direct && direct->Length <= maximumStep)
        return direct;
    if (corpseReturn)
    {
        auto const* corpseMap = sMapStore.LookupEntry(player.GetCorpseLocation().GetMapId());
        if (!corpseMap || (!corpseMap->IsDungeon() && !corpseMap->IsRaid()))
            return std::nullopt;
    }
    auto const floor =
        map->GetHeight(player.GetPhaseMask(), destination[0], destination[1], destination[2] + 1.0f, true, 3.0f);
    if (diagnostic)
        diagnostic->ObservedHeight = floor;
    if (!std::isfinite(floor) || floor <= INVALID_HEIGHT || std::abs(floor - destination[2]) > 1.5f)
        return fail("route-destination-height");
    PathGenerator corridor(&player);
    corridor.SetUseStraightPath(true);  // Planning only. Never launch these points as a movement spline.
    corridor.SetPathLengthLimit(1200.0f);
    if (!corridor.CalculatePath(destination[0], destination[1], destination[2], false) ||
        corridor.GetPathType() != PATHFIND_NORMAL || corridor.GetPath().size() < 2 || corridor.GetPath().size() > 128)
    {
        if (diagnostic)
        {
            diagnostic->PathType = corridor.GetPathType();
            diagnostic->PointCount = corridor.GetPath().size();
        }
        return fail("route-corridor");
    }
    auto const& end = corridor.GetActualEndPosition();
    if (std::hypot(end.x - destination[0], end.y - destination[1], end.z - destination[2]) > 1.0f)
        return fail("route-endpoint");
    float total = 0;
    auto previous = std::array{player.GetPositionX(), player.GetPositionY(), player.GetPositionZ()};
    for (auto const& point : corridor.GetPath())
    {
        if (!Acore::IsValidMapCoord(point.x, point.y, point.z))
            return fail("route-coordinates");
        total += std::hypot(point.x - previous[0], point.y - previous[1], point.z - previous[2]);
        if (!std::isfinite(total) || total > 1200.0f)
            return fail("route-length");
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
                if (auto step = ObserveGroundPath(player, candidate, corpseReturn, diagnostic);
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
                                                                  std::array<float, 3> const& destination,
                                                                  PveGroundPathDiagnostic* diagnostic)
{
    return ObserveRouteStep(player, destination, false, 6.0f, diagnostic);
}
}  // namespace PlayerbotPve
