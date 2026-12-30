/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ICC_LICH_KING_NATIVE_POLICY_H
#define PLAYERBOTS_ICC_LICH_KING_NATIVE_POLICY_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <vector>

class Player;
class Unit;

namespace IccLichKingNativePolicy
{
struct Point
{
    float X;
    float Y;
};

inline float Distance(Point a, Point b) { return std::hypot(a.X - b.X, a.Y - b.Y); }

// SpellInfoCorrections.cpp and boss_the_lich_king.cpp define a five second warning,
// a three yard contact check and a ten yard knockback. Leave two yards for movement.
inline bool SafeEscape(Point from, Point to, Point center, std::vector<Point> const& traps)
{
    float dx = to.X - from.X;
    float dy = to.Y - from.Y;
    float length2 = dx * dx + dy * dy;
    if (length2 < 0.01f || Distance(to, center) > 45.0f)
        return false;

    for (Point trap : traps)
    {
        if (Distance(to, trap) < 12.0f)
            return false;

        float projection = (trap.X - from.X) * dx + (trap.Y - from.Y) * dy;
        if (projection <= 0.0f)
            continue;

        float t = std::min(projection / length2, 1.0f);
        if (Distance({from.X + dx * t, from.Y + dy * t}, trap) < 12.0f)
            return false;
    }
    return true;
}

// npc_valkyr_shadowguardAI ejects on damage strictly below half health on heroic.
// The Strangulate Vehicle shares 68985. An aura alone never establishes a rescue.
inline bool Carrying(bool shadowguard, bool linkedPassenger, bool vehicleAura, bool heroic, bool belowHalf)
{
    return shadowguard && linkedPassenger && vehicleAura && (!heroic || !belowHalf);
}

// Count human attacks first. Resolve ties by the closest carrier to the edge.
inline std::optional<std::size_t> Assignment(std::vector<unsigned> load, std::size_t index)
{
    if (load.empty())
        return std::nullopt;

    for (std::size_t i = 0; i < index; ++i)
        ++*std::min_element(load.begin(), load.end());

    return std::min_element(load.begin(), load.end()) - load.begin();
}

bool TrapDanger(Player& bot, Unit* boss);
bool LiveCarrier(Player& bot, Unit* unit);
}  // namespace IccLichKingNativePolicy

#endif
