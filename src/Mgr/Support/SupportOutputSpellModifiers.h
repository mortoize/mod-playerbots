/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_SUPPORT_OUTPUT_SPELL_MODIFIERS_H
#define PLAYERBOTS_SUPPORT_OUTPUT_SPELL_MODIFIERS_H

#include <cstdint>
#include <optional>

class Player;
class SpellInfo;

namespace PlayerbotPve
{
// Native output spell-mod transforms only. This is not
// the complete caster/target/class-script output calculation or a performance claim.
struct SupportOutputModifier
{
    float Multiplier = 1.0f;
    std::int32_t Flat = 0;

    // Native float multiply, then flat; no clamp, coefficient-unit conversion or class gate.
    std::optional<float> Preview(float base) const;
};

struct SupportOutputSpellModifiers
{
    std::uint32_t Spell = 0;
    SupportOutputModifier BonusCoefficient;
    SupportOutputModifier Direct;
    SupportOutputModifier Periodic;
};

// Owner-map read only, <=256 modifiers per operation. A matching charged modifier is
// Unknown: this observer does not borrow a taking-Spell reservation or consume charges.
std::optional<SupportOutputSpellModifiers> ObserveSupportOutputSpellModifiers(Player const& player,
                                                                              SpellInfo const& info);
// Independent critical-bonus transform; does not make done/taken observations depend on crit modifiers.
std::optional<SupportOutputModifier> ObserveSupportCriticalHealingModifier(Player const& player, SpellInfo const& info);
}  // namespace PlayerbotPve

#endif
