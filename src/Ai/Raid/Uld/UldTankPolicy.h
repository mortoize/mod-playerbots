/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ULD_TANK_POLICY_H
#define PLAYERBOTS_ULD_TANK_POLICY_H
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace UldTank
{
// boss_kologarn_eyebeam::IsSummonedBy starts chasing before the damage aura.
inline bool BeamDanger(std::uint32_t entry, bool chased, float gap)
{
    return (entry == 33632 || entry == 33802) && gap >= 0 && gap < (chased ? 14.0f : 5.0f);
}

// boss_kologarn.cpp EVENT_SMASH every 14s. Paired spelldifficulty_dbc
// 63356/63573 -> 64003/64006. Their force-cast effects apply 63355
// (10: 6s, cap 1) or 64002 (25: 45s, cap 4). Thorim's 62130 is a
// single 15s defense penalty cast every 20s, not an armor stack.
inline bool NeedSwap(std::uint32_t boss, unsigned current, unsigned reserve, bool assigned, bool large)
{
    return assigned && !reserve &&
           ((boss == 32930 && large && current >= 2 && current <= 4) || (boss == 32865 && current == 1));
}

inline bool RotationSlot(std::uint32_t boss, bool large, int slot)
{
    return slot == 0 || slot == 1 || (slot == 2 && large && boss == 32930);
}

// boss_hodir.cpp spell_hodir_biting_cold_player_aura: two consecutive
// movement samples remove one stack. Read the actual periodic timer;
// include 200ms for a map update, never shorten a leg to fit the room.
inline float ColdDistance(float speed, int nextMs, int periodMs)
{
    if (!std::isfinite(speed) || speed <= 0 || periodMs <= 0 || periodMs > 5000 || nextMs < 0 || nextMs > periodMs)
        return 0;
    float distance = speed * (nextMs + periodMs + 200) / 1000.0f;
    return distance >= 1 && distance <= 24 ? distance : 0;
}

// 33174 has periodic aura 65705. Each second it grants 62464 in a
// 9-yard circle. FlashFreezeCheck tests the player aura at cast finish.
inline bool ReachShelter(float path, float speed, int castMs, int sourceMs, bool protectedNow)
{
    if (!std::isfinite(path) || path < 0 || !std::isfinite(speed) || speed <= 0 || castMs <= 0 ||
        (sourceMs != -1 && sourceMs < castMs))
        return false;
    return path * 1000 / speed + (protectedNow ? 0 : 1000) <= castMs;
}

inline bool SafeFromIce(float x, float y, float dx, float dy, float radius)
{
    float length = dx * dx + dy * dy;
    float t = length > 0 ? std::clamp(-(x * dx + y * dy) / length, 0.0f, 1.0f) : 0;
    if (std::hypot(x, y) < radius)
        return t == 0 && std::hypot(x + dx, y + dy) > std::hypot(x, y);
    return std::hypot(x + dx * t, y + dy * t) >= radius;
}

inline bool MoveForCold(unsigned stacks, bool trapped, bool fire, bool flashFreeze)
{
    return stacks >= 2 && !trapped && !fire && !flashFreeze;
}
}  // namespace UldTank
#endif
