/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "SupportNativeAttackPower.h"

#include <cmath>
#include <limits>

#include "Player.h"

namespace PlayerbotPve
{
std::optional<float> ObserveSupportNativeAttackPower(Player const& caster, std::uint8_t attack)
{
    if (attack >= MAX_ATTACK || !caster.IsInWorld() || caster.IsDuringRemoveFromWorld() || caster.IsBeingTeleported())
        return std::nullopt;
    auto base = attack == RANGED_ATTACK ? UNIT_FIELD_RANGED_ATTACK_POWER : UNIT_FIELD_ATTACK_POWER;
    auto mods = attack == RANGED_ATTACK ? UNIT_FIELD_RANGED_ATTACK_POWER_MODS : UNIT_FIELD_ATTACK_POWER_MODS;
    std::int64_t sum = caster.GetInt32Value(base);
    for (std::uint8_t index = 0; index < 2; ++index)
    {
        sum += static_cast<std::int16_t>(caster.GetUInt16Value(mods, index));
        if (sum < std::numeric_limits<std::int32_t>::min() || sum > std::numeric_limits<std::int32_t>::max())
            return std::nullopt;
    }
    // A negative native sum returns0 before reading the multiplier; keep that early native behavior.
    float result = caster.GetTotalAttackPowerValue(static_cast<WeaponAttackType>(attack));
    return std::isfinite(result) && result >= 0 ? std::optional<float>(result) : std::nullopt;
}
}  // namespace PlayerbotPve
