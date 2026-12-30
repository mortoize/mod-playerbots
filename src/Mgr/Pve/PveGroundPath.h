/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_GROUND_PATH_H
#define PLAYERBOTS_PVE_GROUND_PATH_H

#include <string_view>

#include "GroupSupportModel.h"

class Player;

namespace PlayerbotPve
{
// Optional copied diagnostics; no native pointer, permission or relaxed geometry condition.
struct PveGroundPathDiagnostic
{
    std::string_view Reason = "not-observed";
    std::uint32_t PathType = 0;
    std::uint32_t PointCount = 0;
    float Length = 0;
    float ObservedHeight = 0;
    std::uint32_t ClimbSubdivisions = 0;
    bool StartRebased = false;
    std::array<float, 3> NativeStart{};
    std::array<float, 3> Destination{};
    std::array<float, 3> Previous{};
    std::array<float, 3> Point{};
};

struct PveGroundPathObservation
{
    std::uint64_t Actor = 0;
    std::uint32_t Map = 0;
    std::uint32_t Instance = 0;
    std::uint32_t Phase = 0;
    Milliseconds SampledAt = 0;
    std::array<float, 3> Start{};
    std::array<float, 3> Destination{};
    std::vector<std::array<float, 3>> Points;
    float Length = 0;
};

// Owner-map geometry observation only. A complete ground path is not a profile volume, hazard,
// hostile/CC clearance, route edge, safe muster, or movement/pull permission. Revalidate at execution.
std::optional<PveGroundPathObservation> ObservePveGroundPath(Player& player, std::array<float, 3> const& destination,
                                                             PveGroundPathDiagnostic* diagnostic = nullptr);
// Complete living corridor used only to select a short independently validated ground step.
// No route, hazard, hostile or movement permission is inferred from this geometry.
std::optional<PveGroundPathObservation> ObservePveLivingRouteStep(Player& player,
                                                                  std::array<float, 3> const& destination,
                                                                  PveGroundPathDiagnostic* diagnostic = nullptr);
// Separate ghost geometry predicate; does not relax living-run admission or issue recovery permission.
std::optional<PveGroundPathObservation> ObservePveCorpseGroundPath(Player& player,
                                                                   std::array<float, 3> const& destination);
// Select a short normal ground step from a complete native long-distance corridor. Straight
// corridor points are planning hints only; the returned movement path is freshly smoothed and
// passes the same terrain/vmap/mmap/LOS/climb checks. No partial corridor or movement grant.
std::optional<PveGroundPathObservation> ObservePveCorpseRouteStep(Player& player,
                                                                  std::array<float, 3> const& destination);
}  // namespace PlayerbotPve

#endif
