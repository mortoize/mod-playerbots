/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_RS_NATIVE_POLICY_H
#define PLAYERBOTS_RS_NATIVE_POLICY_H

#include <cmath>

namespace RsNativePolicy
{
// Source: boss_halion.cpp, spell_dbc 74804/74805 and gameobject_template. 193988 belongs to another encounter.
constexpr bool Portal(bool twilight, unsigned entry, unsigned spell)
{
    return twilight ? entry == 202796 && spell == 74812 : (entry == 202794 || entry == 202795) && spell == 74807;
}

inline bool ClearBeam(float start, float end, float clearance)
{
    return std::isfinite(start) && std::isfinite(end) && std::abs(start) > clearance && std::abs(end) > clearance &&
           std::signbit(start) == std::signbit(end);
}

// Source: boss_baltharus_the_warborn.cpp, boss_halion.cpp and SpellDifficulty.dbc records 2304 and 2327.
constexpr bool Threatening(bool baltharus, bool tempest, bool twilight, unsigned cast)
{
    if (baltharus)
        return tempest || cast == 75125;

    return twilight ? cast == 74806 || (cast >= 75954 && cast <= 75956) : cast >= 74525 && cast <= 74528;
}

constexpr bool Mitigate(bool threatened, bool tankTarget, float health, bool protectedAlready)
{
    return threatened && tankTarget && health > 0 && health <= 70 && !protectedAlready;
}

constexpr bool Swap(unsigned boss, unsigned currentStacks, unsigned incomingStacks, bool autonomousPair)
{
    return boss == 39746 && currentStacks >= 5 && incomingStacks == 0 && autonomousPair;
}

constexpr bool Dispel(bool sameRealm, bool mark, bool edge, bool isolated, bool active)
{
    return sameRealm && mark && edge && isolated && active;
}
}  // namespace RsNativePolicy

#endif
