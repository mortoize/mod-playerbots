/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_UK_DRAKE_HALL_H
#define PLAYERBOTS_UK_DRAKE_HALL_H

#include <algorithm>
#include <array>
#include <cstdint>

namespace UkDrakeHall
{
// Paired db_world creature.sql. Deliberately exclude 1971380: the upper-level vehicle
// and rider 24849 use DATA_SPECIAL_DRAKE, takeoff/landing and a new home (utgarde_keep.cpp).
inline constexpr std::array<std::uint32_t, 5> HallDrakes{125948, 125949, 125950, 125951, 125953};
inline constexpr std::array<std::uint32_t, 5> HallHandlers{1971381, 1971382, 1971383, 1971384, 1971385};

inline bool OriginalSource(std::uint32_t entry, std::uint32_t spawn)
{
    return (entry == 24083 && std::find(HallDrakes.begin(), HallDrakes.end(), spawn) != HallDrakes.end()) ||
           (entry == 24082 && std::find(HallHandlers.begin(), HallHandlers.end(), spawn) != HallHandlers.end());
}

// Healer first. For equal roles the drake can turn its immediate 50653
// frontal onto the party. Use a stable tie break across threat list orders.
struct Pickup
{
    std::uint64_t Guid = 0;
    bool ThreatensHealer = false;
    bool Drake = false;

    bool PreferTo(Pickup const& other) const
    {
        if (!Guid)
            return false;
        if (!other.Guid)
            return true;
        if (ThreatensHealer != other.ThreatensHealer)
            return ThreatensHealer;
        if (Drake != other.Drake)
            return Drake;
        return Guid < other.Guid;
    }
};
}  // namespace UkDrakeHall

#endif
