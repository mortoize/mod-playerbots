/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_ONYXIA_ROUTE_H
#define PLAYERBOTS_PVE_ONYXIA_ROUTE_H

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace PlayerbotPve
{
// Three shared grants and two independently revocable witnesses per participant.
// Only living raid movement in the exact instance may use a larger vector.
inline bool PveGroundWitnessCountAllowed(std::size_t count, bool livingRaid, std::uint32_t map, std::uint32_t instance,
                                         std::size_t members, std::uint8_t mode)
{
    if (!livingRaid || map != 249 || !instance)
        return count <= 16;
    return mode <= 1 && members == (mode ? 25u : 10u) && count == 3 + members * 2;
}

inline constexpr std::uint16_t FirstOnyxiaRouteGoal = 101;
inline bool IsOnyxiaRouteGoal(std::uint16_t goal)
{
    return goal >= FirstOnyxiaRouteGoal && goal <= FirstOnyxiaRouteGoal + 4;
}

struct OnyxiaRoutePoint
{
    std::uint32_t Spawn;
    std::uint32_t Entry;
    std::array<float, 3> Home;
};

// Paired db_world creature.sql. The first pair patrols. Their homes guide
// unloaded corridors only. They are never substituted for live pull targets.
inline constexpr std::array<OnyxiaRoutePoint, 5> OnyxiaRoute{{
    {12550, 12129, {-49.9299f, -98.0713f, -38.5961f}},
    {12551, 12129, {-62.9759f, -98.3235f, -38.8515f}},
    {12552, 12129, {-165.481f, -205.456f, -66.3212f}},
    {12553, 12129, {-200.143f, -212.381f, -68.6295f}},
    {47572, 10184, {-10.6155f, -219.357f, -87.7344f}},
}};

inline bool WithinOnyxiaRoute(std::array<float, 3> const& p)
{
    return p[0] >= -245 && p[0] <= 65 && p[1] >= -300 && p[1] <= -40 && p[2] >= -110 && p[2] <= 10;
}
}  // namespace PlayerbotPve
#endif
