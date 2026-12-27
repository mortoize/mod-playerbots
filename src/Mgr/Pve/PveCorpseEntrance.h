/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_CORPSE_ENTRANCE_H
#define PLAYERBOTS_PVE_CORPSE_ENTRANCE_H

#include <array>
#include <cstdint>
#include <optional>

#include "PveGroundPath.h"

class Player;

namespace PlayerbotPve
{
struct PveCorpseEntrance
{
    std::uint32_t Trigger = 0;
    std::uint32_t Map = 0;
    std::uint32_t CorpseMap = 0;
    std::array<float, 3> Ground{};
    // Native x/y/z/radius/length/width/height/orientation and target x/y/z/orientation.
    std::array<float, 8> Volume{};
    std::array<float, 4> Exit{};
    bool operator==(PveCorpseEntrance const&) const = default;
};

// Current owner-map observation only. No movement, portal dispatch or admission permission is issued.
std::optional<PveCorpseEntrance> ObservePveCorpseEntrance(Player& player);
bool IsPveCorpseEntranceCurrent(Player const& player, PveCorpseEntrance const& entrance);
bool IsAtPveCorpseEntrance(Player const& player, PveCorpseEntrance const& entrance);
// The native entry goal is its whole trigger volume, not necessarily its geometric center.
// A mesh boundary may suggest a candidate inside that volume; only a new complete NORMAL
// corridor and the ordinary checked local ground path can establish a movement observation.
std::optional<PveGroundPathObservation> ObservePveCorpseEntranceRouteStep(Player& player,
                                                                          PveCorpseEntrance const& entrance);
}  // namespace PlayerbotPve

#endif
