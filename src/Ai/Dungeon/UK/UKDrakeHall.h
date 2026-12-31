/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_UK_DRAKE_HALL_H
#define PLAYERBOTS_UK_DRAKE_HALL_H

#include <algorithm>
#include <array>
#include <cmath>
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

// The forecast's first defeat time is not a death event. Prefer only the live
// opening target of a confirmed mixed pair. Never promote the helper on a timer.
struct FocusWindow
{
    std::uint64_t Guid = 0;
    std::uint32_t Entry = 0;
    std::uint32_t Spawn = 0;
    std::uint64_t Started = 0;
    std::uint32_t HorizonMs = 0;

    bool Current(std::uint64_t now, std::uint64_t guid, std::uint32_t entry, std::uint32_t spawn) const
    {
        return Guid && guid == Guid && entry == Entry && spawn == Spawn && OriginalSource(entry, spawn) && Started &&
               now >= Started && HorizonMs && HorizonMs <= 120000 && now - Started < HorizonMs;
    }
};

inline bool FocusThreat(bool tankVictim, bool tankReference, float tankThreat, float ownThreat)
{
    return tankVictim && tankReference && std::isfinite(tankThreat) && std::isfinite(ownThreat) && ownThreat >= 0 &&
           tankThreat > ownThreat;
}

// Only a confirmed drake focus and a loose handler threatening the healer
// warrant redirecting a damage mage. No projected defeat or CC duration credit.
struct RescueCaster
{
    std::uint64_t Guid = 0;
    bool Available = false;
};

inline std::uint64_t ChooseRescueCaster(std::array<RescueCaster, 3> const& casters)
{
    std::uint64_t chosen = 0;
    for (auto const& caster : casters)
    {
        if (!caster.Guid || std::count_if(casters.begin(), casters.end(),
                                          [&](auto const& other) { return caster.Guid == other.Guid; }) != 1)
            return 0;
        if (caster.Available && (!chosen || caster.Guid < chosen))
            chosen = caster.Guid;
    }
    return chosen;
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
