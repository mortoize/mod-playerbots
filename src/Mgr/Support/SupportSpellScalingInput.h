/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_SUPPORT_SPELL_SCALING_INPUT_H
#define PLAYERBOTS_SUPPORT_SPELL_SCALING_INPUT_H

#include <array>
#include <cstdint>
#include <optional>

#include "SupportOutputSpellModifiers.h"

class Player;
class SpellInfo;

namespace PlayerbotPve
{
struct SupportSpellBonusInput
{
    float DirectSpellPower = 0;
    float PeriodicSpellPower = 0;
    float DirectAttackPower = 0;
    float PeriodicAttackPower = 0;
};

// Raw native metadata for the actual learned rank and current caster level. These coefficients
// precede bonus modifiers/class scripts/target effects; they are not final output or DPS/HPS.
struct SupportSpellScalingInput
{
    std::uint32_t Spell = 0;
    std::uint32_t CasterLevel = 0;
    std::uint32_t SchoolMask = 0;
    std::uint32_t DamageClass = 0;
    std::array<float, 3> EffectBonusMultipliers{};
    float LevelPenalty = 0;
    // Absent means the native lookup found no DB override, not an explicit zero override.
    std::optional<SupportSpellBonusInput> DatabaseOverride;
    // Independent optional forecast; raw metadata survives an unsupported charged context.
    std::optional<SupportOutputSpellModifiers> OutputSpellModifiers;
    // Native classification remains separate from optional base-amount/output previews.
    std::uint32_t SpellFamily = 0;
    std::array<std::uint32_t, 3> EffectTypes{};
};

// Owner-map read only: native exact-rank/first-rank lookup and pure level penalty, copied by value.
// Does not apply spell modifiers, roll RNG, cast, spend power or establish performance/readiness.
std::optional<SupportSpellScalingInput> ObserveSupportSpellScalingInput(Player const& player, SpellInfo const& info);
}  // namespace PlayerbotPve

#endif
