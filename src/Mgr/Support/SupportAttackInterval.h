/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_SUPPORT_ATTACK_INTERVAL_H
#define PLAYERBOTS_SUPPORT_ATTACK_INTERVAL_H

#include <cstdint>
#include <optional>

class Unit;

namespace PlayerbotPve
{
// Current native reset duration only: no future haste/extra-attack/ability or throughput guarantee.
struct SupportAttackInterval
{
    float NativeIntervalFieldMs = 0;
    float SpeedMultiplier = 0;
    std::uint32_t BaseIntervalMs = 0;
    std::uint32_t ResetIntervalMs = 0;
};

// Owner-map read only; validates both native float-to-integer conversions before use.
// Weapon order is native main hand/off hand/ranged. Does not reset or advance an attack timer.
std::optional<SupportAttackInterval> ObserveSupportAttackInterval(Unit const& actor, std::uint8_t weapon);
}  // namespace PlayerbotPve

#endif
