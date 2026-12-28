/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "SupportEffectBaseRange.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#include "Player.h"
#include "SpellAuras.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "SupportSpellModifierEligibility.h"

namespace PlayerbotPve
{
namespace
{
bool FitsEffectAmount(double value)
{
    return std::isfinite(value) && value >= std::numeric_limits<std::int32_t>::min() &&
           value <= std::numeric_limits<std::int32_t>::max();
}

std::optional<float> PreviewEffectModifiers(Player const& player, SpellInfo const& info, SpellModOp operation,
                                            float base)
{
    std::int64_t flat = 0;
    float multiplier = 1.0f;
    std::size_t visited = 0;
    for (auto const* mod : player.GetSpellModList(operation))
    {
        if (++visited > 256 || !mod || mod->op != operation)
            return std::nullopt;
        auto affected = ObserveSupportSpellModifierEligibility(info, *mod);
        if (!affected)
            return std::nullopt;
        if (!*affected)
            continue;
        // The executing Spell owns charged-mod reservations. Observation cannot borrow that context.
        if (mod->ownerAura && mod->ownerAura->IsUsingCharges())
            return std::nullopt;
        if (mod->type == SPELLMOD_FLAT)
        {
            flat += mod->value;
            if (!FitsEffectAmount(static_cast<double>(flat)))
                return std::nullopt;
        }
        else if (mod->type == SPELLMOD_PCT)
        {
            if (base != 0.0f && multiplier != 0.0f)
                multiplier += static_cast<float>(mod->value) / 100.0f;
        }
        else
            return std::nullopt;
        if (!std::isfinite(multiplier))
            return std::nullopt;
    }
    // ALL_EFFECTS and EFFECT1/2/3 are sequential native float operations, with flat applied last.
    float result = base * multiplier + static_cast<float>(flat);
    return FitsEffectAmount(result) ? std::optional{result} : std::nullopt;
}
}  // namespace

std::optional<SupportEffectBaseRange> ObserveSupportEffectBaseRange(Player const& player, SpellInfo const& info,
                                                                    std::uint8_t effectIndex)
{
    static_assert(MAX_SPELL_EFFECTS == 3);
    static_assert(std::numeric_limits<decltype(player.GetLevel())>::digits <=
                  std::numeric_limits<std::int32_t>::digits);
    if (!info.Id || sSpellMgr->GetSpellInfo(info.Id) != &info || effectIndex >= MAX_SPELL_EFFECTS ||
        !player.GetLevel() || info.MaxLevel > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()) ||
        info.BaseLevel > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()) ||
        info.SpellLevel > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()) ||
        player.GetSpellModOwner() != &player ||
        (!player.IsControlledByPlayer() && info.HasAttribute(SPELL_ATTR0_SCALES_WITH_CREATURE_LEVEL)))
        return std::nullopt;
    auto const& effect = info.Effects[effectIndex];
    if (!effect.IsEffect() || !std::isfinite(effect.RealPointsPerLevel) || !std::isfinite(effect.PointsPerComboPoint))
        return std::nullopt;
    std::int64_t base = effect.BasePoints;
    if (effect.RealPointsPerLevel != 0.0f)
    {
        auto level = static_cast<std::int32_t>(player.GetLevel());
        if (info.MaxLevel && level > static_cast<std::int32_t>(info.MaxLevel))
            level = static_cast<std::int32_t>(info.MaxLevel);
        else if (level < static_cast<std::int32_t>(info.BaseLevel))
            level = static_cast<std::int32_t>(info.BaseLevel);
        level -= static_cast<std::int32_t>(std::max(info.BaseLevel, info.SpellLevel));
        float addition = level * effect.RealPointsPerLevel;
        if (!FitsEffectAmount(addition))
            return std::nullopt;
        base += static_cast<std::int32_t>(addition);
        if (!FitsEffectAmount(static_cast<double>(base)))
            return std::nullopt;
    }
    std::int32_t minimumRoll = effect.DieSides == 0 ? 0 : std::min(1, effect.DieSides);
    std::int32_t maximumRoll = effect.DieSides == 0 ? 0 : std::max(1, effect.DieSides);
    auto minimum = base + minimumRoll;
    auto maximum = base + maximumRoll;
    if (!FitsEffectAmount(static_cast<double>(minimum)) || !FitsEffectAmount(static_cast<double>(maximum)))
        return std::nullopt;
    auto combo = player.GetComboPoints();
    if (combo > 5)
        return std::nullopt;
    float comboAmount = combo ? effect.PointsPerComboPoint * combo : 0.0f;
    std::array<float, 2> amounts{static_cast<float>(minimum) + comboAmount, static_cast<float>(maximum) + comboAmount};
    constexpr std::array operations{SPELLMOD_EFFECT1, SPELLMOD_EFFECT2, SPELLMOD_EFFECT3};
    for (auto& amount : amounts)
    {
        if (!FitsEffectAmount(amount))
            return std::nullopt;
        for (auto operation : {SPELLMOD_ALL_EFFECTS, operations[effectIndex]})
        {
            auto modified = PreviewEffectModifiers(player, info, operation, amount);
            if (!modified)
                return std::nullopt;
            amount = *modified;
        }
    }
    auto first = static_cast<std::int32_t>(amounts[0]);
    auto last = static_cast<std::int32_t>(amounts[1]);
    return SupportEffectBaseRange{effect.Effect,    effect.ApplyAuraName,  effect.Amplitude,      effect.TriggerSpell,
                                  effect.MiscValue, std::min(first, last), std::max(first, last), combo};
}
}  // namespace PlayerbotPve
