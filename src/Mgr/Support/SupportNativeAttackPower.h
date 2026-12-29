/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_SUPPORT_NATIVE_ATTACK_POWER_H
#define PLAYERBOTS_SUPPORT_NATIVE_ATTACK_POWER_H

#include <cstdint>
#include <optional>

class Player;

namespace PlayerbotPve
{
// Current untargeted native AP only. Checks signed base/modifier prefixes before native evaluation.
// BASE/OFF share melee fields; RANGED has its own fields. No victim bonus, damage or capacity claim.
std::optional<float> ObserveSupportNativeAttackPower(Player const& caster, std::uint8_t attack);
}  // namespace PlayerbotPve

#endif
