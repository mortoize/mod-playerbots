/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_NEX_COMMANDER_H
#define PLAYERBOTS_NEX_COMMANDER_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

class PlayerbotAI;
class Unit;

namespace NexCommander
{
// instance_nexus.cpp swaps the entry according to the instance team, not the bot's own
// faction. The heroic boss uses DATA_COMMANDER_EVENT, normal SmartAI has no boss state.
constexpr bool Source(unsigned mode, std::uint32_t spawn, std::uint32_t original, std::uint32_t current, bool smart,
                      bool scripted, bool inProgress)
{
    if (mode == 0)
        return spawn == 247105 && original == 27949 && (current == 27949 || current == 27947) && smart;
    return mode == 1 && spawn == 4764 && original == 26796 && (current == 26796 || current == 26798) && scripted &&
           inProgress;
}

// Spell.dbc: the 2s self cast triggers a single 8-yard source-area weapon strike.
// Spell.cpp WorldObjectSpellAreaTargetCheck uses exact 3D distance for an NPC hitting a player.
constexpr bool Windup(std::uint32_t spell, std::uint32_t impact, float radius, bool preparing, int remaining)
{
    return preparing && spell == 38618 && impact == 38619 && radius == 8.0f && remaining > 0;
}

constexpr bool Retreat(float distance, bool controlled, bool casting)
{
    return !controlled && !casting && distance >= 0.0f && distance <= 8.0f;
}

inline bool Timely(float length, float speed, int remaining, float safeDistance)
{
    return std::isfinite(length) && std::isfinite(speed) && std::isfinite(safeDistance) && length > 0.0f &&
           length <= 12.0f && speed > 0.0f && safeDistance >= 9.0f && remaining > 100 &&
           length * 1000.0f <= (remaining - 100) * speed;
}

using Point = std::array<float, 3>;
inline bool Clears(Point const& from, Point const& to, Point const& enemy, float margin)
{
    float dx = to[0] - from[0], dy = to[1] - from[1], dz = to[2] - from[2];
    float x = enemy[0] - from[0], y = enemy[1] - from[1], z = enemy[2] - from[2];
    float length = dx * dx + dy * dy + dz * dz;
    float t = length > 0 ? std::clamp((x * dx + y * dy + z * dz) / length, 0.0f, 1.0f) : 0.0f;
    return std::isfinite(margin) && margin > 0 && std::hypot(x - t * dx, y - t * dy, z - t * dz) > margin;
}

bool Threatened(PlayerbotAI& ai);
bool HoldMelee(PlayerbotAI& ai, Unit* target);
}  // namespace NexCommander

#endif
