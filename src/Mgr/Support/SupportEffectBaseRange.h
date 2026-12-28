/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_SUPPORT_EFFECT_BASE_RANGE_H
#define PLAYERBOTS_SUPPORT_EFFECT_BASE_RANGE_H

#include <cstdint>
#include <optional>

class Player;
class SpellInfo;

namespace PlayerbotPve
{
// Current native CalcValue input range, before spell-power/weapon bonuses, scripts, target
// mitigation, crits, hit resolution or effective healing. This is not a DPS/HPS guarantee.
struct SupportEffectBaseRange
{
    std::uint32_t Effect = 0;
    std::uint32_t Aura = 0;
    // Native metadata amplitude, before haste/scripts and actual aura scheduling.
    std::uint32_t BasePeriod = 0;
    std::uint32_t TriggerSpell = 0;
    std::int32_t MiscValue = 0;
    std::int32_t Minimum = 0;
    std::int32_t Maximum = 0;
    std::uint8_t ComboPoints = 0;

    bool operator==(SupportEffectBaseRange const&) const = default;
};

// Own fully initialized Player, on its map. No RNG, CalcValue, ApplyEffectModifiers or
// ApplySpellMod calls: charged/excessive/malformed modifier contexts remain unknown.
std::optional<SupportEffectBaseRange> ObserveSupportEffectBaseRange(Player const& player, SpellInfo const& info,
                                                                    std::uint8_t effect);
}  // namespace PlayerbotPve

#endif
