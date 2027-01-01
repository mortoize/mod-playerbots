/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveGroundPath.h"

#include <algorithm>
#include <cmath>
#include <set>

#include "Creature.h"
#include "DBCEnums.h"
#include "DBCStores.h"
#include "DBCStructure.h"
#include "DisableMgr.h"
#include "Group.h"
#include "Map.h"
#include "ObjectMgr.h"
#include "PathGenerator.h"
#include "Player.h"
#include "PveContent.h"
#include "PveRaidEntrance.h"
#include "PveRaidMotion.h"
#include "PveUkDrakeDamage.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
// A follower can be two steps behind on the third forge descent.
// Only retry this downhill crossing. Keep all per-yard floor and climb checks.
bool ForgeExitDescent(Player& player, std::array<float, 3> const& destination)
{
    return player.GetMapId() == 574 && player.GetPositionX() >= 385 && player.GetPositionX() <= 394 &&
           player.GetPositionY() >= -12 && player.GetPositionY() <= 0 && player.GetPositionZ() >= 22 &&
           player.GetPositionZ() <= 27 && destination[0] >= 390 && destination[0] <= 396 && destination[1] >= -7 &&
           destination[1] <= 0 && destination[2] >= 22 && destination[2] < player.GetPositionZ() &&
           player.IsStopped() && !player.IsInCombat() && !player.IsFalling() && !player.Unit::IsFalling();
}

std::optional<PveGroundPathObservation> ObserveGroundPathVariant(Player& player,
                                                                 std::array<float, 3> const& destination,
                                                                 bool corpseReturn,
                                                                 PveGroundPathDiagnostic* diagnostic = nullptr,
                                                                 bool raidApproach = false, bool useCorners = false,
                                                                 std::array<float, 3> const* projection = nullptr,
                                                                 Creature* incoming = nullptr)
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
    auto const collisionHeight = incoming ? incoming->GetCollisionHeight() : player.GetCollisionHeight();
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
    else if (raidApproach)
    {
        if (!map->IsWorldMap() || map->GetInstanceId() || !player.IsAlive() || player.IsInCombat() ||
            player.HasPlayerFlag(PLAYER_FLAGS_GHOST) || (player.GetGroup() && !player.GetGroup()->isRaidGroup()))
            return fail("ground-raid-approach-domain");
    }
    else if (!map->GetInstanceId() || !player.IsAlive())
        return fail("ground-living-domain");
    constexpr float maximumLength = 80.0f;
    if (player.GetExactDist(destination[0], destination[1], destination[2]) > maximumLength)
        return fail("ground-direct-distance");
    // Load native terrain/collision data only. Diagnostic output adds no native query.
    auto start =
        projection ? *projection : std::array{player.GetPositionX(), player.GetPositionY(), player.GetPositionZ()};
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
    PathGenerator path(incoming ? static_cast<Unit*>(incoming) : static_cast<Unit*>(&player));
    // Detour smoothing can overshoot a nearby corner and double back on the Onyxia descent.
    // Use native portal corners for short interior legs. Check every yard against the floor and
    // climb predicate as well as each complete segment against collision before spline dispatch.
    bool const corners = !corpseReturn && !raidApproach && (map->GetId() == 249 || useCorners) &&
                         player.GetExactDist(destination[0], destination[1], destination[2]) <=
                             (useCorners && ForgeExitDescent(player, destination) ? 14.0f : 12.0f);
    if (corners)
        path.SetUseStraightPath(true);
    // Keep the original complete-path, ground, climb and LOS rules.
    path.SetPathLengthLimit(maximumLength);
    bool calculated = projection ? path.CalculatePath(start[0], start[1], start[2], destination[0], destination[1],
                                                      destination[2], false)
                                 : path.CalculatePath(destination[0], destination[1], destination[2], false);
    if (!calculated)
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
            // On UK forge stairs a stationary caster may stand just outside the
            // walk polygon after combat. Keep the actual spline source. For a
            // larger offset require a short, unobstructed, walkable connection
            // in addition to the complete native path and real first segment.
            if (diagnostic)
                diagnostic->NativeStart = current;
            auto offset = std::hypot(current[0] - start[0], current[1] - start[1]);
            auto rise = std::abs(current[2] - start[2]);
            // The post-combat tank can finish above the sloping forge floor.
            // Accept only a downward projection onto that exact floor, without
            // moving the real spline origin or relaxing horizontal clearance.
            if (rise > 0.5f && corners && !corpseReturn && !raidApproach && map->GetId() == 574 && start[0] >= 385 &&
                start[0] <= 394 && start[1] >= -12 && start[1] <= 0 && start[2] >= 22 && start[2] <= 27 &&
                offset <= 0.01f && start[2] > current[2] && rise <= 1.0f && player.IsStopped() &&
                !player.IsInCombat() && !player.IsFalling() && !player.Unit::IsFalling() &&
                player.GetExactDist(destination[0], destination[1], destination[2]) <= 6.1f)
            {
                auto floor = map->GetHeight(result.Phase, start[0], start[1], start[2] + 1.0f, true, 3.0f);
                if (!std::isfinite(floor) || std::abs(floor - current[2]) > 0.05f ||
                    !map->isInLineOfSight(start[0], start[1], start[2] + collisionHeight, current[0],
                                          current[1], current[2] + 0.1f, result.Phase, LINEOFSIGHT_ALL_CHECKS,
                                          VMAP::ModelIgnoreFlags::Nothing))
                    return fail("ground-start-floor");
            }
            else if (incoming)
            {
                // MoveSplineInit replaces the projected point. Prove the real start is on the
                // same floor and validate the resulting first segment at one-yard intervals.
                auto floor = map->GetHeight(result.Phase, start[0], start[1], start[2] + 1.0f, true, 3.0f);
                if (offset > 0.01f || rise > 1.5f || !std::isfinite(floor) || std::abs(floor - start[2]) > 0.25f)
                    return fail("drake-start-floor");
            }
            else if (rise > 0.5f || offset > 0.5f)
                return fail("ground-start-projection");
            if (offset > 0.01f)
            {
                if (corpseReturn || raidApproach || map->GetId() != 574 || player.IsInCombat() || !player.IsStopped() ||
                    player.IsFalling() ||
                    !path.IsWalkableClimb(start[0], start[1], start[2], current[0], current[1], current[2]))
                    return fail("ground-start-projection");
                std::array middle{(start[0] + current[0]) * 0.5f, (start[1] + current[1]) * 0.5f,
                                  (start[2] + current[2]) * 0.5f};
                if (!ground(middle, "ground-start-midpoint"))
                    return std::nullopt;
                for (auto height : {0.25f, collisionHeight})
                    if (!map->isInLineOfSight(start[0], start[1], start[2] + height, current[0], current[1],
                                              current[2] + height, result.Phase, LINEOFSIGHT_ALL_CHECKS,
                                              VMAP::ModelIgnoreFlags::Nothing))
                        return fail("ground-start-los");
            }
            if (diagnostic)
                diagnostic->StartRebased = current != start;
            current = start;
        }
        auto segmentLength = std::hypot(current[0] - previous[0], current[1] - previous[1], current[2] - previous[2]);
        if (!std::isfinite(segmentLength) || result.Length + segmentLength > maximumLength)
            return fail("ground-length");
        if (current != previous &&
            (((corners || incoming) && segmentLength > 1.0f) ||
             !path.IsWalkableClimb(previous[0], previous[1], previous[2], current[0], current[1], current[2])))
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
        if (!map->isInLineOfSight(previous[0], previous[1], previous[2] + collisionHeight, current[0],
                                  current[1], current[2] + collisionHeight, result.Phase,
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

bool ForgeTurn(Player& player)
{
    if (player.GetMapId() != 574 || player.GetPositionZ() < 22 || player.GetPositionZ() > 27)
        return false;
    float x = player.GetPositionX(), y = player.GetPositionY();
    return (x >= 245 && x <= 280 && y >= -65 && y <= -25) || (x >= 368 && x <= 385 && y >= -44 && y <= -28) ||
           (x >= 355 && x <= 385 && y >= -10 && y <= 16) || (x >= 385 && x <= 394 && y >= -12 && y <= 0);
}

std::optional<PveGroundPathObservation> ObserveGroundPath(Player& player, std::array<float, 3> const& destination,
                                                          bool corpseReturn,
                                                          PveGroundPathDiagnostic* diagnostic = nullptr,
                                                          bool raidApproach = false)
{
    auto path = ObserveGroundPathVariant(player, destination, corpseReturn, diagnostic, raidApproach);
    if (!path && !corpseReturn && !raidApproach && ForgeExitDescent(player, destination) &&
        player.GetExactDist(destination[0], destination[1], destination[2]) > 6.1f &&
        player.GetExactDist(destination[0], destination[1], destination[2]) <= 14.0f)
        return ObserveGroundPathVariant(player, destination, false, diagnostic, false, true);
    if (corpseReturn || raidApproach || !ForgeTurn(player) || !player.IsStopped() || player.IsInCombat() ||
        player.GetExactDist(destination[0], destination[1], destination[2]) > 6.1f || (path && path->Length <= 6.0f))
        return path;
    // At all three forge turns the smoothed path can double back over a portal.
    // Retry short legs with native corners and the existing per-yard checks.
    auto corners = ObserveGroundPathVariant(player, destination, false, diagnostic, false, true);
    return corners ? corners : path;
}
}  // namespace

std::optional<PveGroundPathObservation> ObservePveGroundPath(Player& player, std::array<float, 3> const& destination,
                                                             PveGroundPathDiagnostic* diagnostic)
{
    return ObserveGroundPath(player, destination, false, diagnostic);
}

std::optional<PveGroundPathObservation> ObserveUkDrakeLane(Player& tank, Creature& drake,
                                                          PveGroundPathDiagnostic& diagnostic)
{
    if (!tank.IsInWorld() || !drake.IsInWorld() || !tank.IsInMap(&drake) || !tank.InSamePhase(&drake) ||
        tank.GetMapId() != 574 || tank.GetMap()->GetDifficulty() != DUNGEON_DIFFICULTY_NORMAL ||
        drake.GetSpawnId() != 125949 || !IsPveUnriddenUkDrake(drake) || !drake.IsAlive() || !drake.IsStopped() ||
        drake.IsInCombat() || !tank.IsStopped() || tank.IsInCombat() || tank.GetExactDist(&drake) > 40.0f)
    {
        diagnostic.Reason = "drake-lane-source";
        return std::nullopt;
    }
    std::array source{drake.GetPositionX(), drake.GetPositionY(), drake.GetPositionZ()};
    // World120: both tank paths end 1.347 yd above this spawn. Check the
    // incoming creature's own chase path, including the link from its real spawn to
    // the first polygon. This observation is never issued to a player as a spline.
    std::array here{tank.GetPositionX(), tank.GetPositionY(), tank.GetPositionZ()};
    auto lane = ObserveGroundPathVariant(tank, here, false, &diagnostic, false, false, &source, &drake);
    if (!lane)
        return std::nullopt;
    // The consumer checks the approach in tank-to-source order.
    std::reverse(lane->Points.begin(), lane->Points.end());
    lane->Start = here;
    lane->Destination = source;
    return lane;
}

// World144: test a lateral launch without relocating the warrior. The caller
// separately checks all real player paths, the native assistance scan and LOS.
std::optional<PveGroundPathObservation> ObserveUkKeeperProjection(Player& tank, Creature& keeper,
                                                                 std::array<float, 3> const& launch)
{
    if (!tank.IsInWorld() || !keeper.IsInWorld() || !tank.IsInMap(&keeper) || !tank.InSamePhase(&keeper) ||
        tank.GetMapId() != 574 || tank.GetMap()->GetDifficulty() != DUNGEON_DIFFICULTY_NORMAL ||
        keeper.GetSpawnId() != 1971385 || keeper.GetEntry() != 24082 || !keeper.IsAlive() || !keeper.IsStopped() ||
        keeper.IsInCombat() || tank.IsInCombat() || !Acore::IsValidMapCoord(launch[0], launch[1], launch[2]) ||
        tank.GetExactDist(launch[0], launch[1], launch[2]) > 16)
        return {};
    return ObserveGroundPathVariant(tank, {keeper.GetPositionX(), keeper.GetPositionY(), keeper.GetPositionZ()},
                                    false, nullptr, false, false, &launch);
}

std::optional<PveGroundPathObservation> ObserveUkReturnProjection(Player& player, std::array<float, 3> const& landing,
                                                                  std::array<float, 3> const& launch)
{
    if (!player.IsInWorld() || player.GetMapId() != 574 || player.IsInCombat() || !player.IsStopped() ||
        !Acore::IsValidMapCoord(landing[0], landing[1], landing[2]) ||
        player.GetExactDist(landing[0], landing[1], landing[2]) > 17 ||
        player.GetExactDist(launch[0], launch[1], launch[2]) > 2.5f)
        return {};
    return ObserveGroundPathVariant(player, launch, false, nullptr, false, false, &landing);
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
                                                         PveGroundPathDiagnostic* diagnostic = nullptr,
                                                         bool raidApproach = false, float* remainingYards = nullptr)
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
            : (raidApproach ? !map->IsWorldMap() || map->GetInstanceId() : !map->GetInstanceId()) ||
                  !player.IsAlive() || player.HasPlayerFlag(PLAYER_FLAGS_GHOST) || player.IsInCombat())
        return fail("route-domain");
    auto const maximumStep = std::min(stepLimit, player.GetSpeed(MOVE_RUN) * 5.0f);
    if (!std::isfinite(maximumStep) || maximumStep < 1.0f)
        return fail("route-speed");
    if (auto direct = ObserveGroundPath(player, destination, corpseReturn, diagnostic, raidApproach);
        direct && direct->Length <= maximumStep)
    {
        if (remainingYards)
            *remainingYards = direct->Length;
        return direct;
    }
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
    // For a six-yard step the first three probes used to request the same expensive native path.
    bool const forgeTurn = !corpseReturn && !raidApproach && ForgeTurn(player);
    float previousProbe = 0;
    for (float distance : {30.0f, 20.0f, 10.0f, 5.0f, 4.0f, 3.0f, 2.0f, 1.5f, 1.25f, 1.0f})
    {
        // The narrow Onyxia descent can reject five yards for slope and round one below the minimum.
        if (distance == 1.25f && !forgeTurn)
            continue;
        if (!forgeTurn && (distance == 4.0f || distance == 3.0f || distance == 1.5f) &&
            (map->GetId() != 249 || corpseReturn || raidApproach))
            continue;
        float remaining = std::min({distance, total, maximumStep});
        if (remaining == previousProbe)
            continue;
        previousProbe = remaining;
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
                if (auto step = ObserveGroundPath(player, candidate, corpseReturn, diagnostic, raidApproach);
                    step && step->Length >= 1.0f && step->Length <= maximumStep)
                {
                    if (forgeTurn && (step->Points.empty() ||
                                      player.GetExactDist(candidate[0], candidate[1], candidate[2]) <= 1.0f ||
                                      player.GetExactDist(step->Points.back()[0], step->Points.back()[1],
                                                          step->Points.back()[2]) <= 1.0f))
                    {
                        if (diagnostic)
                            diagnostic->Reason = "route-inside-arrival";
                        break;
                    }
                    if (remainingYards)
                        *remainingYards = total;
                    return step;
                }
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

std::optional<PveGroundPathObservation> ObservePveRaidGroundPath(Player& player,
                                                                 std::array<float, 3> const& destination)
{
    // A solo survey can plan a step, but the live movement recheck requires a formed raid.
    if (!player.GetGroup() || !player.GetGroup()->isRaidGroup())
        return std::nullopt;
    auto path = ObserveGroundPath(player, destination, false, nullptr, true);
    if (!path || path->Length < 1.0f || path->Length > 6.0f)
        return std::nullopt;
    return path;
}

std::optional<PveGroundPathObservation> ObservePveRaidPortalStep(Player& player, PveRaidEntrance const& entrance,
                                                                 float& remainingYards,
                                                                 PveGroundPathDiagnostic* diagnostic)
{
    remainingYards = 0;
    auto* map = player.FindMap();
    auto const* area = sObjectMgr->GetAreaTrigger(entrance.Trigger);
    auto const* row = sObjectMgr->GetAreaTriggerTeleport(entrance.Trigger);
    if (!map || !map->IsWorldMap() || map->GetInstanceId() || !area || !row || !player.GetPhaseMask() ||
        area->map != entrance.Map || row->target_mapId != entrance.Destination ||
        !IsPveRaidSurveyRange(map->GetId(), area->map, player.GetExactDist(area->x, area->y, area->z)) ||
        player.IsInAreaTriggerRadius(area) || !Acore::IsValidMapCoord(area->x, area->y, area->z))
        return std::nullopt;
    auto phase = player.GetPhaseMask();
    // Try the center first. A large sphere can include a cliff, wall or a partly missing navmesh.
    // Probe a bounded inner ring, leaving room for the independent one-yard native endpoint tolerance.
    auto count = area->radius >= 6.0f ? 9u : 1u;
    auto radius = area->radius * 0.6f;
    std::array<std::array<float, 2>, 9> offsets{{{0, 0},
                                                 {radius, 0},
                                                 {-radius, 0},
                                                 {0, radius},
                                                 {0, -radius},
                                                 {radius * 1.25f, 0},
                                                 {-radius * 1.25f, 0},
                                                 {0, radius * 1.25f},
                                                 {0, -radius * 1.25f}}};
    for (unsigned index = 0; index < count; ++index)
    {
        float x = area->x + offsets[index][0];
        float y = area->y + offsets[index][1];
        if (!Acore::IsValidMapCoord(x, y, area->z))
            continue;
        // A cave roof and a walkable floor may both be inside a spherical trigger.
        // Query below the center too. Accept only connected endpoints inside its volume.
        float previous = INVALID_HEIGHT;
        std::array heights{area->z + 10.0f, area->z, area->z - 0.25f * area->radius};
        for (auto height : heights)
        {
            float floor = map->GetHeight(phase, x, y, height, true, 30.0f);
            if (!std::isfinite(floor) || floor <= INVALID_HEIGHT || std::abs(previous - floor) < 0.05f)
                continue;
            previous = floor;
            auto dz = floor - area->z;
            if (area->radius > 0 ? std::hypot(x - area->x, y - area->y, dz) > area->radius - 1.0f
                                 : std::abs(dz) > area->height * 0.5f)
                continue;
            float total = 0;
            auto step = ObserveRouteStep(player, {x, y, floor}, false, 6.0f, diagnostic, true, &total);
            if (step && step->Length >= 1.0f && total > 0 && total <= PveRaidCorridorLimit)
            {
                remainingYards = total;
                return step;
            }
        }
    }
    return std::nullopt;
}

std::optional<PveRaidApproach> ObservePveRaidApproach(Player& player, PveReadinessSnapshot const& snapshot)
{
    auto const& ticket = snapshot.Ticket;
    auto* group = player.GetGroup();
    auto* map = player.FindMap();
    auto* session = player.GetSession();
    if (!snapshot.GroupGuid)
    {
        if (group || snapshot.FormationAvailability != Readiness::Ready || !HasPveRaidReturnItem(snapshot))
            return std::nullopt;
    }
    else if (!group || !group->isRaidGroup() || group->GetGUID().GetRawValue() != snapshot.GroupGuid ||
             group->isLFGGroup() || group->isBGGroup() || group->isBFGroup())
        return std::nullopt;
    if (!snapshot.Authority || !snapshot.ControlAuthority || ticket.Actor.Human || !map || !map->IsWorldMap() ||
        map->GetInstanceId() || !session || session->GetSessionOrigin() != SessionOrigin::Headless ||
        session->GetSessionEpoch() != ticket.Actor.SessionEpoch ||
        ticket.Actor.Guid != player.GetGUID().GetRawValue() || !player.IsAlive() || !player.IsInWorld() ||
        player.IsBeingTeleported() || player.IsDuringRemoveFromWorld() || player.IsInCombat() ||
        player.GetTransport() || player.GetVehicle() || player.GetCharmerGUID() || player.IsInFlight() ||
        player.IsFlying() || player.isSwimming() || player.IsGameMaster() || !player.IsStopped() ||
        player.HasPlayerFlag(PLAYER_FLAGS_GHOST) || !snapshot.PhaseMask)
        return std::nullopt;
    auto difficulty = static_cast<std::uint8_t>(group ? group->GetRaidDifficulty() : player.GetRaidDifficulty());
    auto target = ticket.Query.ProfileId;
    if (difficulty != player.GetRaidDifficulty() ||
        !IsPveProfileReady(target, ticket.Query.ProfileVersion, true, difficulty))
        return std::nullopt;
    // See WorldSession::HandleAreaTriggerOpcode and Player::IsInAreaTriggerRadius. Use real
    // areatrigger_teleport rows and the exterior DBC volume, never interior spawn coordinates.
    auto const& rows = sObjectMgr->GetAllAreaTriggerTeleports();
    if (rows.size() > 4096)
        return std::nullopt;
    std::vector<std::uint32_t> nearby;
    for (auto const& [id, row] : rows)
    {
        if (!id || row.target_mapId != target)
            continue;
        auto const* area = sObjectMgr->GetAreaTrigger(id);
        if (!area || area->map != map->GetId() || !Acore::IsValidMapCoord(area->x, area->y, area->z))
            continue;
        float distance = player.GetExactDist(area->x, area->y, area->z);
        if (IsPveRaidSurveyRange(map->GetId(), area->map, distance))
            nearby.push_back(id);
        if (nearby.size() > 16)
            return std::nullopt;
    }
    // Naxxramas has four entrances on 571. Give actors arriving from different directions
    // the same trigger preference, but only if their own complete native corridors reach it.
    std::sort(nearby.begin(), nearby.end());
    for (auto id : nearby)
    {
        auto const* area = sObjectMgr->GetAreaTrigger(id);
        auto const* row = sObjectMgr->GetAreaTriggerTeleport(id);
        if (!area || !row || row->target_mapId != target || area->map != map->GetId() ||
            sObjectMgr->IsTavernAreaTrigger(
                id, player.GetTeamId(true) == TEAM_ALLIANCE ? FACTION_MASK_ALLIANCE : FACTION_MASK_HORDE))
            continue;
        PveRaidApproach report;
        auto& entrance = report.Entrance;
        entrance.Trigger = id;
        entrance.Map = area->map;
        entrance.Destination = target;
        entrance.Difficulty = difficulty;
        entrance.Volume = {area->x,      area->y,     area->z,      area->radius,
                           area->length, area->width, area->height, area->orientation};
        entrance.Exit = {row->target_X, row->target_Y, row->target_Z, row->target_Orientation};
        auto finite = [](float value) { return std::isfinite(value); };
        if (!std::all_of(entrance.Volume.begin(), entrance.Volume.end(), finite) ||
            !std::all_of(entrance.Exit.begin(), entrance.Exit.end(), finite) ||
            !Acore::IsValidMapCoord(row->target_X, row->target_Y, row->target_Z) ||
            (area->radius <= 0.0f && (area->length <= 0.0f || area->width <= 0.0f || area->height <= 0.0f)))
            continue;
        report.Ticket = ticket;
        report.Authority = snapshot.Authority;
        report.Control = snapshot.ControlAuthority;
        report.Group = snapshot.GroupGuid;
        report.Phase = snapshot.PhaseMask;
        report.AtTrigger = player.IsInAreaTriggerRadius(area);
        if (report.AtTrigger)
            return report;
        report.Step = ObservePveRaidPortalStep(player, entrance, report.RemainingYards);
        if (report.Step)
            return report;
    }
    return std::nullopt;
}

PveRaidApproachStore& PveRaidApproachStore::Instance()
{
    static PveRaidApproachStore store;
    return store;
}

void PveRaidApproachStore::Publish(PveRaidApproach observation, Milliseconds now)
{
    auto const& ticket = observation.Ticket;
    if (!ticket.Actor.IsValid() || ticket.Actor.Human || !ticket.Query.IsValid() || !ticket.Sequence ||
        !ticket.Generation || !ticket.SampledAt || now < ticket.SampledAt ||
        now - ticket.SampledAt > PveReadinessStore::MaximumAge || !observation.Phase || !observation.Entrance.Trigger ||
        observation.Entrance.Destination != ticket.Query.ProfileId ||
        observation.Entrance.Map == observation.Entrance.Destination || !observation.Authority ||
        !observation.Control || observation.AtTrigger == observation.Step.has_value() ||
        !std::isfinite(observation.RemainingYards) || observation.RemainingYards > PveRaidCorridorLimit ||
        (observation.AtTrigger ? observation.RemainingYards != 0 : observation.RemainingYards <= 0))
        return;
    if (observation.Step)
    {
        auto const& step = *observation.Step;
        if (step.Actor != ticket.Actor.Guid || step.Map != observation.Entrance.Map || step.Instance ||
            step.Phase != observation.Phase || step.SampledAt < ticket.SampledAt || step.SampledAt > now ||
            !std::isfinite(step.Length) || step.Length < 1.0f || step.Length > 6.0f || step.Points.size() < 2 ||
            step.Points.size() > 32)
            return;
    }
    std::lock_guard lock(_mutex);
    auto& cache = observation.Group ? _observations : _solo;
    std::erase_if(cache,
                  [&](auto const& pair)
                  {
                      auto sampled = pair.second.Ticket.SampledAt;
                      return now >= sampled && now - sampled > PveReadinessStore::MaximumAge;
                  });
    auto found = cache.find(ticket.Actor.Guid);
    if (found != cache.end() && found->second.Ticket.SampledAt >= ticket.SampledAt)
        return;
    if (found == cache.end() && cache.size() >= 128)
        return;
    cache.insert_or_assign(ticket.Actor.Guid, std::move(observation));
}

std::optional<PveRaidEntrance> PveRaidApproachStore::ReadSolo(PveReadinessSnapshot const& actor, std::uint8_t mode,
                                                              Milliseconds now) const
{
    auto const& ticket = actor.Ticket;
    if (actor.GroupGuid || actor.InstanceId || !actor.PhaseMask || actor.FormationAvailability != Readiness::Ready ||
        !HasPveRaidReturnItem(actor) || mode > 3 || !ticket.SampledAt || now < ticket.SampledAt ||
        now - ticket.SampledAt > PveReadinessStore::MaximumAge || !actor.Authority || !actor.Authority->load() ||
        !actor.ControlAuthority || !actor.ControlAuthority->load())
        return std::nullopt;
    std::lock_guard lock(_mutex);
    auto found = _solo.find(ticket.Actor.Guid);
    if (found == _solo.end())
        return std::nullopt;
    auto const& report = found->second;
    auto const& source = report.Ticket;
    if (report.Group || source.Actor != ticket.Actor || source.Query != ticket.Query ||
        source.Generation != ticket.Generation || source.Sequence != ticket.Sequence ||
        source.SampledAt != ticket.SampledAt || actor.PhaseMask != report.Phase ||
        actor.Authority != report.Authority || actor.ControlAuthority != report.Control ||
        actor.MapId != report.Entrance.Map || report.Entrance.Difficulty != mode)
        return std::nullopt;
    return report.Entrance;
}

std::optional<std::vector<PveRaidApproach>> PveRaidApproachStore::Read(std::span<PveReadinessSnapshot const> actors,
                                                                       std::uint64_t group, std::uint32_t map,
                                                                       std::uint32_t version, std::uint8_t difficulty,
                                                                       Milliseconds now) const
{
    if (!group || !map || !version || difficulty > 3 || actors.size() != (difficulty % 2 ? 25u : 10u))
        return std::nullopt;
    std::vector<PveRaidApproach> result;
    std::set<std::uint64_t> seen;
    std::uint32_t phase = ~0u;
    std::lock_guard lock(_mutex);
    for (auto const& actor : actors)
    {
        auto const& ticket = actor.Ticket;
        auto found = _observations.find(ticket.Actor.Guid);
        if (found == _observations.end() || !seen.insert(ticket.Actor.Guid).second)
            return std::nullopt;
        auto const& report = found->second;
        auto const& source = report.Ticket;
        phase &= report.Phase;
        if (source.Actor != ticket.Actor || source.Query != ticket.Query || source.Generation != ticket.Generation ||
            source.Sequence != ticket.Sequence || source.SampledAt != ticket.SampledAt || now < source.SampledAt ||
            now - source.SampledAt > PveReadinessStore::MaximumAge || source.Query.ProfileId != map ||
            source.Query.ProfileVersion != version || actor.GroupGuid != group || report.Group != group ||
            actor.InstanceId || actor.MapId != report.Entrance.Map || report.Entrance.Difficulty != difficulty ||
            !phase || report.Phase != actor.PhaseMask || actor.Authority != report.Authority ||
            actor.ControlAuthority != report.Control || !report.Authority->load() || !report.Control->load() ||
            (!result.empty() && report.Entrance != result.front().Entrance))
            return std::nullopt;
        result.push_back(report);
    }
    return result;
}
}  // namespace PlayerbotPve
