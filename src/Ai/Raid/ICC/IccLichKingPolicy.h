/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ICCLICHKINGPOLICY_H
#define PLAYERBOTS_ICCLICHKINGPOLICY_H

#include <algorithm>
#include <array>
#include <cmath>

namespace IccLichKingPolicy
{
// Match the read-only DATA_LK_PHASE contract in the paired core.
inline constexpr unsigned PhaseData = 301;
enum Phase : unsigned
{
    None = 0,
    Intro = 1,
    One = 2,
    Two = 3,
    Three = 4,
    Transition = 5,
    Frostmourne = 6,
    Outro = 7
};

inline bool NeedsInfestHeal(bool infested, float health) { return infested && health <= 90.0f; }
inline bool StagingAllowsCast(bool moving, bool instant, bool criticalHeal, bool urgentPlague)
{
    return (moving && instant) || criticalHeal || urgentPlague;
}

inline float DefileRadius(float scale) { return 10.0f * std::max(0.0f, scale); }

inline int VileSlot(int previous, std::array<bool, 3> const& safe)
{
    if (previous >= 0 && previous < 3 && safe[previous])
        return previous;
    for (int slot : {0, 2, 1})
        if (safe[slot])
            return slot;
    return -1;
}

inline bool MayDispelPlague(float addDistance, float nearestPlayer, int nextTickMs, bool hasAdd)
{
    // Prefer a delivered jump or isolation. The final short window is a last-chance life-saving cure.
    return (hasAdd && addDistance <= 3.0f && addDistance + 0.5f < nearestPlayer) ||
           (nextTickMs <= 1500 && nearestPlayer > 10.0f) || nextTickMs <= 400;
}
}  // namespace IccLichKingPolicy

#endif
