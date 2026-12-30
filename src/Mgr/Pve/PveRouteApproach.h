/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_ROUTE_APPROACH_H
#define PLAYERBOTS_PVE_ROUTE_APPROACH_H

#include <span>

#include "PveEntranceMuster.h"

class Player;

namespace PlayerbotPve
{
struct PveOpeningApproachObservation
{
    Readiness State = Readiness::Unknown;
    std::string_view Reason = "source";
    PveActorIdentity Tank;
    std::uint64_t Target = 0;
    Milliseconds SampledAt = 0;
    std::optional<PveGroundPathObservation> TankPath;
    PveGroundPathDiagnostic Ground;
    std::uint64_t DiagnosticActor = 0;
    std::uint64_t DiagnosticTarget = 0;
    float DiagnosticRange = 0;
    float DiagnosticDistance = 0;
};

// Owner-map value-only contact geometry for an already observed exact current entry cohort.
// The four supporters retain ordinary aggro clearance; only the tank path may approach its two
// exact intended guards. Geometry never issues an action or replaces other readiness owners.
PveOpeningApproachObservation ObservePveUkOpeningApproachGeometry(
    Map& map, PveStagedRunFrame const& frame, PveRunMapReadiness const& report, std::span<Player* const> players,
    std::optional<std::array<float, 3>> fixedDestination = std::nullopt);

struct PveRouteApproachDiagnostic
{
    std::string_view Reason = "unknown";
    std::uint64_t Actor = 0;
    std::uint64_t Blocker = 0;
    std::uint16_t Goal = 0;
    PveGroundPathDiagnostic Ground;
};

// Full current native pull assessment plus exact tank-only geometry. No movement is dispatched.
std::optional<PveEntranceMusterObservation> ObservePveOpeningContact(
    Map& map, PveStagedRunFrame const& frame, std::optional<std::array<float, 3>> fixedDestination = std::nullopt);

// Bounded noncombat UK first-floor approach only. This never grants a pull, event interaction,
// boss progression or full-route readiness. Existing active steps supply their fixed destination
// for fresh clearance checks; geometry itself never authorizes movement.
std::optional<PveEntranceMusterObservation> ObservePveRouteApproach(
    Map& map, PveStagedRunFrame const& frame, std::optional<std::array<float, 3>> fixedDestination = std::nullopt,
    PveRouteApproachDiagnostic* diagnostic = nullptr);
}  // namespace PlayerbotPve

#endif
