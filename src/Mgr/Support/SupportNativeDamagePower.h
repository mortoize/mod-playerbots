/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_SUPPORT_NATIVE_DAMAGE_POWER_H
#define PLAYERBOTS_SUPPORT_NATIVE_DAMAGE_POWER_H

#include <cstdint>
#include <optional>

class Player;
class SpellInfo;

namespace PlayerbotPve
{
// Checked current native advertised damage power for this spell's school mask.
// No coefficient, target/class/output modifier, final damage, timing or throughput claim.
// Owner-map read only; validates bounded native signed/float/stat-index inputs before the getter.
std::optional<std::int32_t> ObserveSupportNativeDamagePower(Player& caster, SpellInfo const& info);
std::optional<std::int32_t> ObserveSupportNativeDamagePower(Player& caster, std::uint32_t schoolMask);
}  // namespace PlayerbotPve

#endif
