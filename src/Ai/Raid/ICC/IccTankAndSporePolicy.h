/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ICC_TANK_AND_SPORE_POLICY_H
#define PLAYERBOTS_ICC_TANK_AND_SPORE_POLICY_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <tuple>
#include <vector>

namespace IccTankAndSporePolicy
{
// boss_deathbringer_saurfang.cpp casts 72410 on its victim. boss_festergut.cpp explodes
// 72219 at ten stacks. Retain the module's six-stack swap threshold.
inline bool NeedHandoff(std::uint32_t entry, unsigned currentStacks, unsigned candidateStacks)
{
    if (candidateStacks)
        return false;

    return (entry == 37813 && currentStacks > 0) || (entry == 36626 && currentStacks >= 6 && currentStacks < 10);
}

struct Point
{
    float X;
    float Y;

    float Distance(Point other) const { return std::hypot(X - other.X, Y - other.Y); }
};

struct Carrier
{
    std::uint64_t Guid;
    Point Location;
    bool Movable;
    float Travel;
};

struct Station
{
    std::uint64_t Guid;
    Point Location;
};

// 69279 triggers 69290 after twelve seconds. Radius 14 in SpellRadius.dbc is eight yards.
// A human carrier is a live location, never a request to move to a fixed raid spot.
inline std::vector<Station> Stations(std::vector<Carrier> carriers, Point melee, std::vector<Point> ranged,
                                     bool meleeSafe = true)
{
    std::vector<Station> result;
    std::sort(carriers.begin(), carriers.end(),
              [melee](Carrier const& a, Carrier const& b)
              {
                  return std::tuple(a.Movable, a.Location.Distance(melee), a.Guid) <
                         std::tuple(b.Movable, b.Location.Distance(melee), b.Guid);
              });

    constexpr float radius = 8.0f;
    bool tankCovered = false;
    for (auto const& carrier : carriers)
    {
        Point spot = carrier.Location;
        if (carrier.Movable)
        {
            if (meleeSafe && !tankCovered && carrier.Travel >= spot.Distance(melee))
                spot = melee;
            else
                for (auto anchor : ranged)
                {
                    if (anchor.Distance(melee) <= 2 * radius || anchor.Distance(spot) > carrier.Travel ||
                        std::any_of(result.begin(), result.end(), [anchor](Station const& assigned)
                                    { return assigned.Location.Distance(anchor) <= 2 * radius; }))
                        continue;

                    spot = anchor;
                    break;
                }
        }
        // Observed coverage uses the spell radius. Followers still aim two yards inside it.
        tankCovered |= spot.Distance(melee) <= radius;
        result.push_back({carrier.Guid, spot});
    }
    return result;
}

inline Point Destination(std::vector<Station> const& stations, std::uint64_t guid, Point origin, Point preferred,
                         float travel)
{
    for (auto const& station : stations)
        if (station.Guid == guid)
            return station.Location;

    auto priority = [&](Station const& station)
    {
        auto distance = station.Location.Distance(origin);
        return std::tuple(distance > travel + 6.0f, station.Location.Distance(preferred), distance, station.Guid);
    };
    auto best = std::min_element(stations.begin(), stations.end(),
                                 [&](auto const& a, auto const& b) { return priority(a) < priority(b); });
    return best == stations.end() ? origin : best->Location;
}
}  // namespace IccTankAndSporePolicy

#endif
