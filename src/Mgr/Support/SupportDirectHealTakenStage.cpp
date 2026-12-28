/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "SupportDirectHealTakenStage.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "Player.h"
#include "ScriptMgr.h"
#include "SpellAuraEffects.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "SupportHealingPercent.h"
#include "SupportOutputSpellModifiers.h"

namespace PlayerbotPve
{
namespace
{
bool FitsSignedFloat(float amount)
{
    return std::isfinite(amount) && static_cast<double>(amount) >= std::numeric_limits<std::int32_t>::min() &&
           static_cast<double>(amount) <= std::numeric_limits<std::int32_t>::max();
}

bool RecipientInputsBounded(Player const& recipient)
{
    std::int64_t absoluteFixedBudget = 0;
    for (auto type : {SPELL_AURA_MOD_HEALING_PCT, SPELL_AURA_MOD_HEALING, SPELL_AURA_PERIODIC_HEAL,
                      SPELL_AURA_MOD_HEALING_RECEIVED})
    {
        auto const& effects = recipient.GetAuraEffectsByType(type);
        if (effects.size() > 256)
            return false;
        for (auto const* effect : effects)
        {
            if (!effect || !effect->GetSpellInfo() || effect->GetAmount() == std::numeric_limits<std::int32_t>::min())
                return false;
            if (type == SPELL_AURA_MOD_HEALING)
            {
                absoluteFixedBudget += std::abs(static_cast<std::int64_t>(effect->GetAmount()));
                if (absoluteFixedBudget > std::numeric_limits<std::int32_t>::max())
                    return false;
            }
        }
    }
    return true;
}
}  // namespace

std::optional<SupportDirectHealStageRange> ObserveSupportDirectHealTakenStage(Player& caster, Player& recipient,
                                                                              SpellInfo const& info,
                                                                              SupportDirectHealStageRange done)
{
    if (done.Maximum < done.Minimum || done.Maximum > std::numeric_limits<std::int32_t>::max() ||
        (info.DmgClass != SPELL_DAMAGE_CLASS_MAGIC && info.DmgClass != SPELL_DAMAGE_CLASS_NONE) ||
        info.HasEffect(SPELL_EFFECT_HEALTH_LEECH) || info.HasAura(SPELL_AURA_PERIODIC_LEECH) ||
        info.HasAura(SPELL_AURA_PERIODIC_HEALTH_FUNNEL) || !ObserveSupportHealingPercentDone(caster, recipient, info) ||
        !RecipientInputsBounded(recipient))
        return std::nullopt;
    auto const& hooks = ScriptRegistry<GlobalScript>::EnabledHooks;
    // Never invoke an arbitrary GlobalScript hook as a supposedly read-only preview.
    for (auto type :
         {GLOBALHOOK_ON_SPELL_HEALING_BONUS_TAKEN_NEGATIVE_MODIFIERS, GLOBALHOOK_ON_IS_AFFECTED_BY_SPELL_MOD_CHECK})
    {
        auto hook = static_cast<std::size_t>(type);
        if ((hooks.size() <= hook && !ScriptRegistry<GlobalScript>::ScriptPointerList.empty()) ||
            (hooks.size() > hook && !hooks[hook].empty()))
            return std::nullopt;
    }
    auto const* bonus = sSpellMgr->GetSpellBonusData(info.Id);
    if (!bonus && info.DmgClass == SPELL_DAMAGE_CLASS_NONE)
        return std::nullopt;
    float multiplier = 1.0f;
    float negative = static_cast<float>(recipient.GetMaxNegativeAuraModifier(SPELL_AURA_MOD_HEALING_PCT));
    if (negative)
        AddPct(multiplier, negative);
    float positive = static_cast<float>(recipient.GetMaxPositiveAuraModifier(SPELL_AURA_MOD_HEALING_PCT));
    if (positive)
        AddPct(multiplier, positive);
    if (auto const* tenacity = recipient.GetAuraEffect(58549, 0))
        AddPct(multiplier, tenacity->GetAmount());
    if (info.SpellFamilyName == SPELLFAMILY_DRUID && (info.SpellFamilyFlags[1] & 0x2000000))
        for (auto const* effect : recipient.GetAuraEffectsByType(SPELL_AURA_PERIODIC_HEAL))
            if (effect->GetCasterGUID() == caster.GetGUID() &&
                effect->GetSpellInfo()->SpellFamilyFlags.HasFlag(0x50, 0x4000010, 0))
            {
                multiplier *= 1.2f;
                break;
            }
    std::int32_t fixed = 0;
    auto advertised = recipient.GetTotalAuraModifierByMiscMask(SPELL_AURA_MOD_HEALING, info.GetSchoolMask());
    if (advertised)
    {
        float coefficient = bonus ? bonus->direct_damage : 0.0f;
        if (!std::isfinite(coefficient))
            return std::nullopt;
        if (coefficient <= 0)
        {
            // Native default coefficient reads client cast/duration metadata without a caster.
            if ((info.DurationEntry && info.DurationEntry->Duration[0] == std::numeric_limits<std::int32_t>::min()) ||
                (info.CastTimeEntry && info.HasAttribute(SPELL_ATTR0_USES_RANGED_SLOT) &&
                 !info.IsAutoRepeatRangedSpell() &&
                 info.CastTimeEntry->CastTime > std::numeric_limits<std::int32_t>::max() - 500))
                return std::nullopt;
            coefficient = recipient.CalculateDefaultCoefficient(&info, HEAL) * 1.88f;
        }
        float level = recipient.CalculateLevelPenalty(&info);
        // The native taken stage uses the RECIPIENT's spell modifiers, even for an unknown spell.
        auto modifiers = ObserveSupportOutputSpellModifiers(recipient, info);
        if (!modifiers || !std::isfinite(level) || level < 0 || level > 1)
            return std::nullopt;
        auto modified = modifiers->BonusCoefficient.Preview(coefficient * 100.0f);
        if (!modified)
            return std::nullopt;
        coefficient = *modified / 100.0f;
        float contribution = advertised * (coefficient > 0 ? coefficient : 0.0f) * level;
        if (!FitsSignedFloat(contribution))
            return std::nullopt;
        fixed = static_cast<std::int32_t>(contribution);
    }
    multiplier *= recipient.GetTotalAuraMultiplier(
        SPELL_AURA_MOD_HEALING_RECEIVED, [&](AuraEffect const* effect)
        { return effect->GetCasterGUID() == caster.GetGUID() && effect->IsAffectedOnSpell(&info); });
    if (!std::isfinite(multiplier))
        return std::nullopt;
    if ((info.HasAttribute(SPELL_ATTR6_IGNORE_HEALTH_MODIFIERS) ||
         info.HasAttribute(SPELL_ATTR0_CU_NO_POSITIVE_TAKEN_BONUS)) &&
        multiplier > 1.0f)
    {
        fixed = 0;
        multiplier = 1.0f;
    }
    auto finish = [&](std::uint32_t amount) -> std::optional<std::uint32_t>
    {
        std::int64_t sum = static_cast<std::int32_t>(amount) + static_cast<std::int64_t>(fixed);
        if (sum < std::numeric_limits<std::int32_t>::min() || sum > std::numeric_limits<std::int32_t>::max())
            return std::nullopt;
        float result = static_cast<std::int32_t>(sum) * multiplier;
        if (!std::isfinite(result))
            return std::nullopt;
        result = std::max(result, 0.0f);
        if (static_cast<double>(result) > std::numeric_limits<std::uint32_t>::max())
            return std::nullopt;
        return static_cast<std::uint32_t>(result);
    };
    auto minimum = finish(done.Minimum);
    auto maximum = finish(done.Maximum);
    if (!minimum || !maximum)
        return std::nullopt;
    return SupportDirectHealStageRange{std::min(*minimum, *maximum), std::max(*minimum, *maximum)};
}
}  // namespace PlayerbotPve
