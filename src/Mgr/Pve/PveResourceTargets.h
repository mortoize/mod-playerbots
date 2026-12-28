/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */
#ifndef PLAYERBOTS_PVE_RESOURCE_TARGETS_H
#define PLAYERBOTS_PVE_RESOURCE_TARGETS_H

#include <cstdint>

namespace PlayerbotPve
{
// Existing dungeon preparation floors; neither resource level establishes pull readiness.
inline constexpr std::uint8_t DefaultTankHealerHealthPercent = 90;
inline constexpr std::uint8_t DefaultDamageHealthPercent = 80;
inline constexpr std::uint8_t DefaultHealerManaPercent = 70;
inline constexpr std::uint8_t DefaultManaDamagePercent = 40;
}  // namespace PlayerbotPve
#endif
