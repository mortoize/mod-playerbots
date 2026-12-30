/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ICC_SINDRAGOSA_POLICY_H
#define PLAYERBOTS_ICC_SINDRAGOSA_POLICY_H

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <vector>

namespace IccSindragosaPolicy
{
struct Point
{
    float X;
    float Y;
};

// Spell.dbc 70157 effects 1/2 use SpellRadius.dbc 13 (10 yards). Leave room for movement tolerance.
inline bool Clear(Point spot, std::vector<Point> const& occupied)
{
    return std::none_of(occupied.begin(), occupied.end(),
                        [spot](Point other) { return std::hypot(spot.X - other.X, spot.Y - other.Y) < 12.0f; });
}

inline std::vector<Point> BeaconSlots(std::array<Point, 3> const& anchors, bool largeRaid, std::vector<Point> occupied)
{
    std::vector<Point> available;
    auto offer = [&](Point spot)
    {
        if (Clear(spot, occupied))
        {
            occupied.push_back(spot);
            available.push_back(spot);
        }
    };
    // Two rows per air-phase zone in 25-player raids. Outer zones first in ten-player raids.
    if (!largeRaid)
    {
        offer(anchors[0]);
        offer(anchors[2]);
    }
    for (float offset : {7.0f, -7.0f, -21.0f})
        for (auto anchor : anchors)
            offer({anchor.X + offset, anchor.Y});

    return available;
}

inline std::optional<Point> Shelter(Point boss, Point block)
{
    float dx = block.X - boss.X;
    float dy = block.Y - boss.Y;
    float length = std::hypot(dx, dy);
    if (!std::isfinite(length) || length < 1.0f)
        return std::nullopt;

    return Point{block.X + dx * 6.5f / length, block.Y + dy * 6.5f / length};
}

inline bool Swap(unsigned victimStacks, unsigned nextStacks, bool ready, bool controlledPair)
{
    return ready && controlledPair && victimStacks >= 4 && nextStacks == 0;
}

inline bool ReleaseTomb(unsigned eligible, unsigned clear, bool emergency)
{
    return emergency || !eligible || clear * 5 >= eligible * 3;
}
}  // namespace IccSindragosaPolicy

#endif
