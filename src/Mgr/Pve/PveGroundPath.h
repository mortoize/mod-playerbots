/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_GROUND_PATH_H
#define PLAYERBOTS_PVE_GROUND_PATH_H

#include "GroupSupportModel.h"

class Player;

namespace PlayerbotPve
{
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
std::optional<PveGroundPathObservation> ObservePveGroundPath(Player& player, std::array<float, 3> const& destination);
// Separate ghost geometry predicate; does not relax living-run admission or issue recovery permission.
std::optional<PveGroundPathObservation> ObservePveCorpseGroundPath(Player& player,
                                                                   std::array<float, 3> const& destination);
}  // namespace PlayerbotPve

#endif
