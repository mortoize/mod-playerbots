/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_SUPPORT_NATIVE_HEALING_POWER_H
#define PLAYERBOTS_SUPPORT_NATIVE_HEALING_POWER_H

#include <cstdint>
#include <optional>

class Player;
class SpellInfo;

namespace PlayerbotPve
{
// Current owner-map native base advertised healing benefit for this school mask only.
// A conservative absolute budget checks the native int32 sums/conversions before its getter.
// No class override advertised benefit, actual healing, future state or HPS/capacity claim.
std::optional<std::int32_t> ObserveSupportNativeHealingPower(Player& caster, SpellInfo const& info);
std::optional<std::int32_t> ObserveSupportNativeHealingPower(Player& caster, std::uint32_t schoolMask);
}  // namespace PlayerbotPve

#endif
