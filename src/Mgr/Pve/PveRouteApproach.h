/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_ROUTE_APPROACH_H
#define PLAYERBOTS_PVE_ROUTE_APPROACH_H

#include "PveEntranceMuster.h"

namespace PlayerbotPve
{
struct PveRouteApproachDiagnostic
{
    std::string_view Reason = "unknown";
    std::uint64_t Actor = 0;
    std::uint64_t Blocker = 0;
};

// Bounded noncombat UK first-floor approach only. This never grants a pull, event interaction,
// boss progression or full-route readiness. Existing active steps supply their fixed destination
// for fresh clearance checks; geometry itself never authorizes movement.
std::optional<PveEntranceMusterObservation> ObservePveRouteApproach(
    Map& map, PveStagedRunFrame const& frame, std::optional<std::array<float, 3>> fixedDestination = std::nullopt,
    PveRouteApproachDiagnostic* diagnostic = nullptr);
}  // namespace PlayerbotPve

#endif
