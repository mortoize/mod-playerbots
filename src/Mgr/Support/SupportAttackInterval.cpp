/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "SupportAttackInterval.h"

#include <cmath>
#include <limits>

#include "Unit.h"

namespace PlayerbotPve
{
std::optional<SupportAttackInterval> ObserveSupportAttackInterval(Unit const& actor, std::uint8_t weapon)
{
    static_assert(BASE_ATTACK == 0 && OFF_ATTACK == 1 && RANGED_ATTACK == 2 && MAX_ATTACK == 3);
    if (weapon >= MAX_ATTACK)
        return std::nullopt;
    float field = actor.GetFloatValue(static_cast<uint16>(UNIT_FIELD_BASEATTACKTIME) + weapon);
    float speed = actor.m_modAttackSpeedPct[weapon];
    if (!std::isfinite(field) || field <= 0 || !std::isfinite(speed) || speed <= 0)
        return std::nullopt;
    float quotient = field / speed;
    if (!std::isfinite(quotient) || quotient < 1 ||
        static_cast<double>(quotient) > std::numeric_limits<std::uint32_t>::max())
        return std::nullopt;
    // GetAttackTime first truncates the reconstructed base; resetAttackTimer multiplies that
    // integer by the current speed multiplier and then truncates to a signed native timer.
    auto base = actor.GetAttackTime(static_cast<WeaponAttackType>(weapon));
    float reset = base * speed;
    if (!std::isfinite(reset) || reset < 1 || static_cast<double>(reset) > std::numeric_limits<std::int32_t>::max())
        return std::nullopt;
    return SupportAttackInterval{field, speed, base, static_cast<std::uint32_t>(reset)};
}
}  // namespace PlayerbotPve
