/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_NATIVE_LEVEL_REQUIREMENTS_H
#define PLAYERBOTS_PVE_NATIVE_LEVEL_REQUIREMENTS_H

#include <cstdint>
#include <optional>

#include "PveReadiness.h"

class Map;
class Player;

namespace PlayerbotPve
{
struct PveLevelBounds
{
    std::uint32_t Minimum = 0;
    std::uint32_t Maximum = 0;
};

// Native map-entry level component: absent row/zero bound means no corresponding restriction.
// This does not establish full progression, RDF eligibility, gear, lockout or pull admission.
Readiness EvaluatePveLevelRequirements(std::uint32_t level, std::optional<PveLevelBounds> const& bounds,
                                       bool ignoreLevels = false);
// Owner-map read only: copies current native access bounds and ignore-level/GM behavior.
// Never invokes Player::Satisfy (which can inspect a group leader and send messages).
Readiness ObservePveNativeLevelRequirements(Player const& player, Map const& map);
}  // namespace PlayerbotPve

#endif
