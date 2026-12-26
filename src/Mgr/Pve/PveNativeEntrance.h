/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_NATIVE_ENTRANCE_H
#define PLAYERBOTS_PVE_NATIVE_ENTRANCE_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace PlayerbotPve
{
// Current native LFG teleport metadata only, not a safe muster, route, movement or pull permission.
struct PveNativeEntrance
{
    std::uint32_t Dungeon = 0;
    std::uint32_t Map = 0;
    std::uint8_t Difficulty = 0;
    std::array<float, 4> Position{};
    bool operator==(PveNativeEntrance const&) const = default;

    bool IsValidFor(std::uint32_t map, std::uint8_t difficulty) const
    {
        return Dungeon && Map && Map == map && Difficulty <= 1 && Difficulty == difficulty &&
               std::all_of(Position.begin(), Position.end(), [](auto value) { return std::isfinite(value); }) &&
               (Position[0] != 0.0f || Position[1] != 0.0f || Position[2] != 0.0f);
    }
};
}  // namespace PlayerbotPve

#endif
