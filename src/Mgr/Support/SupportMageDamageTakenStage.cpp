/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "SupportMageDamageTakenStage.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "Creature.h"
#include "Player.h"
#include "SpellAuraEffects.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "SupportMageDamagePercent.h"
#include "Util.h"

namespace PlayerbotPve
{
namespace
{
bool BoundedEffects(Unit const& owner, AuraType type, std::uint64_t* fixedBudget = nullptr)
{
    auto const& effects = owner.GetAuraEffectsByType(type);
    if (effects.size() > 256)
        return false;
    for (auto const* effect : effects)
    {
        if (!effect || !effect->GetBase() || !effect->GetSpellInfo() || effect->GetEffIndex() >= MAX_SPELL_EFFECTS ||
            effect->GetBase()->GetEffect(effect->GetEffIndex()) != effect ||
            effect->GetSpellInfo()->Effects[effect->GetEffIndex()].ApplyAuraName != type ||
            effect->GetAmount() == std::numeric_limits<std::int32_t>::min())
            return false;
        if (type == SPELL_AURA_MOD_MECHANIC_DAMAGE_TAKEN_PERCENT &&
            (effect->GetMiscValue() < 0 || effect->GetMiscValue() >= 64))
            return false;
        if (fixedBudget)
        {
            auto amount = static_cast<std::int64_t>(effect->GetAmount());
            *fixedBudget += static_cast<std::uint64_t>(amount < 0 ? -amount : amount);
            if (*fixedBudget > std::numeric_limits<std::int32_t>::max())
                return false;
        }
    }
    return true;
}

bool DefaultCoefficientMetadataBounded(SpellInfo const& info)
{
    if (info.DurationEntry && info.DurationEntry->Duration[0] == std::numeric_limits<std::int32_t>::min())
        return false;
    if (info.CastTimeEntry && info.HasAttribute(SPELL_ATTR0_USES_RANGED_SLOT) && !info.IsAutoRepeatRangedSpell() &&
        info.CastTimeEntry->CastTime > std::numeric_limits<std::int32_t>::max() - 500)
        return false;
    // CalculateDefaultCoefficient visits all effect targets through native static lookup tables.
    for (auto const& effect : info.Effects)
        if (static_cast<std::uint32_t>(effect.TargetA.GetTarget()) >= TOTAL_SPELL_TARGETS ||
            static_cast<std::uint32_t>(effect.TargetB.GetTarget()) >= TOTAL_SPELL_TARGETS)
            return false;
    return true;
}
}  // namespace

std::optional<SupportMageDamageTakenStage> PreviewSupportMageDamageTakenStage(SupportMageDamageDoneStageRange input,
                                                                              std::int32_t flatBenefit,
                                                                              float multiplier)
{
    if (!input.IsConsistent() || !std::isfinite(multiplier))
        return std::nullopt;
    auto finish = [&](std::uint32_t amount) -> std::optional<std::uint32_t>
    {
        // Magic adds in float, without a zero-damage early return or signed-int input conversion.
        float value = (static_cast<float>(amount) + flatBenefit) * multiplier;
        if (!std::isfinite(value))
            return std::nullopt;
        value = std::max(value, 0.0f);
        if (static_cast<double>(value) > std::numeric_limits<std::uint32_t>::max())
            return std::nullopt;
        return static_cast<std::uint32_t>(value);
    };
    auto first = finish(input.Minimum);
    auto last = finish(input.Maximum);
    if (!first || !last)
        return std::nullopt;
    return SupportMageDamageTakenStage{input, flatBenefit, multiplier, std::min(*first, *last),
                                       std::max(*first, *last)};
}

bool SupportMageDamageTakenStage::IsConsistent() const
{
    auto expected = PreviewSupportMageDamageTakenStage(Input, FlatBenefit, Multiplier);
    return expected && *expected == *this;
}

std::optional<SupportMageDamageTakenStage> ObserveSupportMageDamageTakenStage(Player& caster, Creature& recipient,
                                                                              SpellInfo const& info,
                                                                              SupportMageDamageDoneStageRange input)
{
    if (!input.IsConsistent() || !recipient.GetLevel() || recipient.IsPet() || recipient.IsControlledByPlayer() ||
        !ObserveSupportMageDamagePercentDone(caster, recipient, info) || info.Mechanic >= 64)
        return std::nullopt;
    for (auto const& effect : info.Effects)
        if (effect.Mechanic >= 64)
            return std::nullopt;
    std::uint64_t fixedBudget = 0;
    if (!BoundedEffects(recipient, SPELL_AURA_MOD_DAMAGE_TAKEN, &fixedBudget) ||
        !BoundedEffects(recipient, SPELL_AURA_MOD_DAMAGE_PERCENT_TAKEN) ||
        !BoundedEffects(recipient, SPELL_AURA_DUMMY) || !BoundedEffects(recipient, SPELL_AURA_MOD_DAMAGE_FROM_CASTER) ||
        !BoundedEffects(recipient, SPELL_AURA_MOD_MECHANIC_DAMAGE_TAKEN_PERCENT) ||
        !BoundedEffects(caster, SPELL_AURA_MOD_IGNORE_TARGET_RESIST_MODIFIERS))
        return std::nullopt;

    float multiplier =
        recipient.GetTotalAuraMultiplierByMiscMask(SPELL_AURA_MOD_DAMAGE_PERCENT_TAKEN, info.GetSchoolMask());
    // Native processDummyAuras is private. An unowned, non-pet NPC has zero combat-rating reduction;
    // retain the original Cheat Death icon/school predicate and native AddPct order explicitly.
    for (auto const* effect : recipient.GetAuraEffectsByType(SPELL_AURA_DUMMY))
        if (effect->GetSpellInfo()->SpellIconID == 2109 && (effect->GetMiscValue() & SPELL_SCHOOL_MASK_NORMAL))
            AddPct(multiplier, std::max(-static_cast<float>(recipient.GetMeleeCritDamageReduction(400)),
                                        static_cast<float>(effect->GetAmount())));
    multiplier *= recipient.GetTotalAuraMultiplier(
        SPELL_AURA_MOD_DAMAGE_FROM_CASTER, [&](AuraEffect const* effect)
        { return effect->GetCasterGUID() == caster.GetGUID() && effect->IsAffectedOnSpell(&info); });

    if (auto mechanics = info.GetAllEffectsMechanicMask())
    {
        std::int32_t positive = 0, negative = 0;
        for (auto const* effect : recipient.GetAuraEffectsByType(SPELL_AURA_MOD_MECHANIC_DAMAGE_TAKEN_PERCENT))
        {
            if (!info.ValidateAttribute6SpellDamageMods(&caster, effect, false) ||
                (effect->GetSpellInfo()->SpellFamilyName == SPELLFAMILY_DEATHKNIGHT &&
                 effect->GetCasterGUID() != caster.GetGUID()) ||
                !(mechanics & (1ULL << effect->GetMiscValue())))
                continue;
            positive = std::max(positive, effect->GetAmount());
            negative = std::min(negative, effect->GetAmount());
        }
        // Spell damage selects the strongest positive and negative mechanic modifiers, unlike melee.
        AddPct(multiplier, positive);
        AddPct(multiplier, negative);
    }
    std::int32_t fixed = 0;
    auto advertised = recipient.SpellBaseDamageBonusTaken(info.GetSchoolMask(), false);
    if (advertised)
    {
        auto const* bonus = sSpellMgr->GetSpellBonusData(info.Id);
        float coefficient = bonus ? bonus->direct_damage : 0.0f;
        if (!std::isfinite(coefficient))
            return std::nullopt;
        if (coefficient <= 0.0f)
        {
            if (!DefaultCoefficientMetadataBounded(info))
                return std::nullopt;
            coefficient = caster.CalculateDefaultCoefficient(&info, SPELL_DIRECT_DAMAGE);
        }
        float contribution = advertised * coefficient * recipient.CalculateLevelPenalty(&info);
        if (!std::isfinite(contribution) ||
            static_cast<double>(contribution) < std::numeric_limits<std::int32_t>::min() ||
            static_cast<double>(contribution) > std::numeric_limits<std::int32_t>::max())
            return std::nullopt;
        fixed = static_cast<std::int32_t>(contribution);
    }
    if (info.HasAttribute(SPELL_ATTR0_CU_NO_POSITIVE_TAKEN_BONUS) && multiplier > 1.0f)
    {
        fixed = 0;
        multiplier = 1.0f;
    }
    if (multiplier < 1.0f && caster.HasIgnoreTargetResistModifiersAura())
    {
        float modifier = 1.0f - multiplier;
        for (auto const* effect : caster.GetAuraEffectsByType(SPELL_AURA_MOD_IGNORE_TARGET_RESIST_MODIFIERS))
            if (effect->GetMiscValue() & info.SchoolMask)
                AddPct(modifier, -effect->GetAmount());
        multiplier = 1.0f - modifier;
    }
    return PreviewSupportMageDamageTakenStage(input, fixed, multiplier);
}
}  // namespace PlayerbotPve
