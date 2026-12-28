/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "SupportDirectHealStage.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "Player.h"
#include "SpellAuraEffects.h"
#include "SpellInfo.h"
#include "SupportEffectBaseRange.h"
#include "SupportHealingPercent.h"
#include "SupportNativeHealingPower.h"
#include "SupportSpellScalingInput.h"

namespace PlayerbotPve
{
namespace
{
bool FitsSigned(std::int64_t amount)
{
    return amount >= std::numeric_limits<std::int32_t>::min() && amount <= std::numeric_limits<std::int32_t>::max();
}

bool FitsSignedFloat(float amount)
{
    return std::isfinite(amount) && static_cast<double>(amount) >= std::numeric_limits<std::int32_t>::min() &&
           static_cast<double>(amount) <= std::numeric_limits<std::int32_t>::max();
}
}  // namespace

std::optional<SupportDirectHealStageRange> ObserveSupportDirectHealStage(Player& caster, Player& recipient,
                                                                         SpellInfo const& info, std::uint8_t effect)
{
    if (effect >= MAX_SPELL_EFFECTS || !info.Effects[effect].IsEffect(SPELL_EFFECT_HEAL) ||
        (info.DmgClass != SPELL_DAMAGE_CLASS_MAGIC && info.DmgClass != SPELL_DAMAGE_CLASS_NONE) ||
        info.HasEffect(SPELL_EFFECT_HEALTH_LEECH) || info.HasAura(SPELL_AURA_PERIODIC_LEECH) ||
        info.HasAura(SPELL_AURA_PERIODIC_HEALTH_FUNNEL))
        return std::nullopt;
    auto percent = ObserveSupportHealingPercentDone(caster, recipient, info);
    if (!percent)
        return std::nullopt;
    auto scaling = ObserveSupportSpellScalingInput(caster, info);
    if (!scaling || !scaling->OutputSpellModifiers ||
        (info.DmgClass == SPELL_DAMAGE_CLASS_NONE && !scaling->DatabaseOverride))
        return std::nullopt;
    auto base = ObserveSupportEffectBaseRange(caster, info, effect);
    if (!base || base->Minimum < 0 || base->Maximum < base->Minimum)
        return std::nullopt;
    auto power = ObserveSupportNativeHealingPower(caster, info);
    if (!power)
        return std::nullopt;
    // The four-family percent observer excludes native owner/totem/potion and DK Impurity paths.
    // Preserve native advertised-benefit addition before the single coefficient/truncation step.
    std::int64_t advertised = 0;
    for (auto const* aura : caster.GetAuraEffectsByType(SPELL_AURA_OVERRIDE_CLASS_SCRIPTS))
    {
        if (!aura || !aura->IsAffectedOnSpell(&info))
            continue;
        switch (aura->GetMiscValue())
        {
            case 4415:
            case 4953:
            case 3736:
                advertised += aura->GetAmount();
                if (!FitsSigned(advertised))
                    return std::nullopt;
                break;
            default:
                break;
        }
    }
    advertised += *power;
    if (!FitsSigned(advertised))
        return std::nullopt;
    std::int64_t done = 0;
    auto const& bonus = scaling->DatabaseOverride;
    if (bonus && bonus->DirectAttackPower > 0)
    {
        auto attack =
            info.IsRangedWeaponSpell() && info.DmgClass != SPELL_DAMAGE_CLASS_MELEE ? RANGED_ATTACK : BASE_ATTACK;
        float attackPower = caster.GetTotalAttackPowerValue(attack);
        float contribution = bonus->DirectAttackPower * attackPower;  // Native direct stack1, AP modifier1.
        if (!std::isfinite(attackPower) || attackPower < 0 || !FitsSignedFloat(contribution))
            return std::nullopt;
        done = static_cast<std::int32_t>(contribution);
    }
    if (advertised)
    {
        float coefficient = bonus ? bonus->DirectSpellPower : scaling->EffectBonusMultipliers[effect];
        float scaled = coefficient * 100.0f;
        auto modified = scaling->OutputSpellModifiers->BonusCoefficient.Preview(scaled);
        if (!modified)
            return std::nullopt;
        coefficient = *modified / 100.0f;
        // Exact native float order: advertised * coefficient * (current level penalty * stack1).
        float contribution = static_cast<std::int32_t>(advertised) * coefficient * scaling->LevelPenalty;
        if (!FitsSignedFloat(contribution))
            return std::nullopt;
        done += static_cast<std::int32_t>(contribution);
        if (!FitsSigned(done))
            return std::nullopt;
    }
    auto finish = [&](std::int32_t amount) -> std::optional<std::uint32_t>
    {
        std::int64_t sum = static_cast<std::int64_t>(amount) + done;
        if (!FitsSigned(sum))
            return std::nullopt;
        float nativeStage = static_cast<std::int32_t>(sum) * *percent;
        auto modified = scaling->OutputSpellModifiers->Direct.Preview(nativeStage);
        if (!modified)
            return std::nullopt;
        float nonnegative = std::max(*modified, 0.0f);
        if (static_cast<double>(nonnegative) > std::numeric_limits<std::uint32_t>::max())
            return std::nullopt;
        return static_cast<std::uint32_t>(nonnegative);
    };
    auto minimum = finish(base->Minimum);
    auto maximum = finish(base->Maximum);
    if (!minimum || !maximum)
        return std::nullopt;
    return SupportDirectHealStageRange{std::min(*minimum, *maximum), std::max(*minimum, *maximum)};
}
}  // namespace PlayerbotPve
