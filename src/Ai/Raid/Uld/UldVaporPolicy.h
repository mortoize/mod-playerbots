/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ULD_VAPOR_POLICY_H
#define PLAYERBOTS_ULD_VAPOR_POLICY_H

#include <cmath>
#include <cstdint>

namespace UldVapor
{
enum class Step
{
    Wait,
    Approach,
    Leave
};

// Paired Spell.dbc: 63323 pulses 63322 every 2s within 8 yards. The core deals
// 100 * 2^stacks and energizes for half the actual hit. Allow for one extra
// pulse during exit, retain 60% HP and never budget a future heal or mana gain.
inline Step Decide(std::uint32_t health, std::uint32_t maximum, std::uint32_t mana, std::uint32_t capacity,
                   unsigned stacks, float distance, bool tank)
{
    if (!std::isfinite(distance) || distance < 0 || !health || health > maximum)
        return Step::Wait;
    bool safe = stacks < 4 && health * 10ull > maximum * 6ull + (6000ull << stacks);
    if (distance <= 10.0f && (!safe || tank || !capacity || mana * 100ull >= capacity * 65ull))
        return Step::Leave;
    if (!tank && safe && !stacks && capacity && mana * 100ull < capacity * 35ull && distance > 6.0f &&
        distance <= 22.0f)
        return Step::Approach;
    return Step::Wait;
}
}  // namespace UldVapor

#endif
