/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_COMBAT_STATISTICS_H
#define PLAYERBOTS_PVE_COMBAT_STATISTICS_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>

#include "PveReadiness.h"

namespace PlayerbotPve
{
struct PveWeaponStatistics
{
    float AttackPower = 0;
    float MinimumDamage = 0;
    float MaximumDamage = 0;
    float EffectiveIntervalMs = 0;
    float SpeedMultiplier = 1;
    std::uint32_t BaseIntervalMs = 0;
    float CriticalChance = 0;
    float HitChance = 0;
    float ExpertiseReduction = 0;
    // Exact current native signed reset duration, separate from base/hasted float intervals.
    std::optional<std::uint32_t> NativeResetIntervalMs;

    bool IsFinite() const
    {
        std::array values{AttackPower,     MinimumDamage,  MaximumDamage, EffectiveIntervalMs,
                          SpeedMultiplier, CriticalChance, HitChance,     ExpertiseReduction};
        return std::all_of(values.begin(), values.end(), [](auto value) { return std::isfinite(value); }) &&
               AttackPower >= 0 && MinimumDamage >= 0 && MaximumDamage >= MinimumDamage && EffectiveIntervalMs >= 0 &&
               SpeedMultiplier > 0;
    }
};

// Current native untargeted statistics, including current auras/modifiers. Data quality does not
// establish equipment suitability, role performance, predicted DPS/HPS, readiness or pull authority.
struct PveCombatStatistics
{
    // Native strength, agility, stamina, intellect, spirit ordering.
    std::array<float, 5> Attributes{};
    // Native mana/second before the world multiplier. Interrupted means recent mana use,
    // not combat status. Zero and signed native modifiers remain observations, not capacity.
    float ManaRegenPerSecond = 0;
    float ManaRegenInterruptedPerSecond = 0;
    float ManaRegenWorldMultiplier = 0;
    bool RecentManaUse = false;
    bool ManaRegenPrevented = false;
    std::array<PveWeaponStatistics, 3> Weapons{};  // Native main hand, off hand, ranged ordering.
    std::array<std::int32_t, 7> SpellDamageBonus{};
    std::array<std::int32_t, 7> SpellHealingBonus{};
    std::array<float, 7> SpellCriticalChance{};
    std::array<std::uint32_t, 7> Resistances{};
    float SpellHitChance = 0;
    float CastTimeMultiplier = 0;
    float DodgeChance = 0;
    float ParryChance = 0;
    float BlockChance = 0;
    std::uint32_t ShieldBlockValue = 0;
    Readiness Data = Readiness::Unknown;

    bool IsFinite() const
    {
        std::array values{SpellHitChance,
                          CastTimeMultiplier,
                          DodgeChance,
                          ParryChance,
                          BlockChance,
                          ManaRegenPerSecond,
                          ManaRegenInterruptedPerSecond,
                          ManaRegenWorldMultiplier};
        return std::all_of(values.begin(), values.end(), [](auto value) { return std::isfinite(value); }) &&
               CastTimeMultiplier > 0 && ManaRegenWorldMultiplier >= 0 &&
               std::all_of(Attributes.begin(), Attributes.end(),
                           [](auto value) { return std::isfinite(value) && value >= 0; }) &&
               std::all_of(Weapons.begin(), Weapons.end(), [](auto const& weapon) { return weapon.IsFinite(); }) &&
               std::all_of(SpellCriticalChance.begin(), SpellCriticalChance.end(),
                           [](auto value) { return std::isfinite(value); });
    }
};
}  // namespace PlayerbotPve

#endif
