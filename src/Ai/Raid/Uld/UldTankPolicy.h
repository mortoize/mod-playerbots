/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ULD_TANK_POLICY_H
#define PLAYERBOTS_ULD_TANK_POLICY_H
#include <cstdint>
namespace UldTank
{
// boss_kologarn_eyebeam::IsSummonedBy starts chasing before the damage aura.
inline bool BeamDanger(std::uint32_t entry, bool chased, float gap)
{
    return (entry == 33632 || entry == 33802) && gap >= 0 && gap < (chased ? 14.0f : 5.0f);
}

inline bool NeedSwap(std::uint32_t boss, unsigned current, unsigned reserve, bool assignedPair)
{
    return assignedPair && !reserve && (boss == 32930 ? current >= 2 : boss == 32865 && current >= 1);
}
inline bool MoveForCold(unsigned stacks, bool trapped, bool fire, bool flashFreeze)
{
    return stacks >= 2 && !trapped && !fire && !flashFreeze;
}
}  // namespace UldTank
#endif
