/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_UK_FORGE_HEALING_H
#define PLAYERBOTS_PVE_UK_FORGE_HEALING_H

#include "PveHealingTarget.h"
#include "SharedDefines.h"

namespace PlayerbotPve
{
// Use a direct, cast-time heal with a native effect-0 health stage. No
// credit for HoTs, Earth Shield, Beacon transfers or instant cooldowns.
inline constexpr std::uint32_t PveUkDirectHealRoot(std::uint8_t cls)
{
    switch (cls)
    {
        case CLASS_PRIEST:
            return 2061;
        case CLASS_SHAMAN:
            return 8004;
        case CLASS_PALADIN:
            return 19750;
        case CLASS_DRUID:
            return 5185;
        default:
            return 0;
    }
}

struct PveUkForgeHealing
{
    PveActorIdentity Caster;
    PveActorIdentity Recipient;
    std::uint32_t Spell = 0;
    std::uint32_t FirstHealAtMs = 0;
    std::uint32_t CadenceMs = 0;
    std::uint32_t Casts = 0;
    std::uint32_t ManaPerCast = 0;
    std::uint32_t PendingMana = 0;
    std::uint32_t ManaRemaining = 0;
    std::uint32_t HealingPerCastMinimum = 0;
    std::uint64_t PotentialHealingMinimum = 0;
};

// Current class-specific direct heal cost, cadence and noncritical post-absorb potential for the assigned tank.
// Actual gains depend on missing health, geometry, control, other actions and future modifiers.
std::optional<PveUkForgeHealing> ForecastPveUkForgeHealing(PveRunMapReadiness const& report,
                                                           PveStagedRunFrame const& frame, Milliseconds now,
                                                           std::uint32_t horizonMs);
}  // namespace PlayerbotPve

#endif
