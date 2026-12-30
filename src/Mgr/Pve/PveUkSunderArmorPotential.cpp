/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveUkSunderArmorPotential.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

#include "Creature.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PveNpcCombatInput.h"
#include "SpellAuraEffects.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "Util.h"

namespace PlayerbotPve
{
std::optional<PveUkSunderArmorPotential> ObservePveUkSunderArmorPotential(Creature& caster, Player const& target,
                                                                          std::uint32_t phase)
{
    auto events = ObservePveUkMetalworkerCombatEvents(caster, phase);
    if (!events || !target.IsInWorld() || target.IsDuringRemoveFromWorld() || target.GetMap() != caster.GetMap() ||
        !caster.InSamePhase(&target) || !target.IsAlive() || target.GetCharmerGUID() || target.GetTransport() ||
        target.GetVehicle() || target.GetVehicleKit() || target.GetAppliedAuras().size() > 256)
        return std::nullopt;
    auto const& input = events->Sunder.Input;
    auto const* info = sSpellMgr->GetSpellInfo(input.Spell);
    if (!info || info->StackAmount != 5 || !input.Effects[0] || info->Effects[1].ApplyAuraName ||
        info->Effects[2].ApplyAuraName || info->ProcCharges)
        return std::nullopt;
    auto const& effectInput = *input.Effects[0];
    auto expected = input.Spell == 15572 ? -12 * (static_cast<std::int32_t>(caster.GetLevel()) - 1) : -1500;
    if (effectInput.Effect != SPELL_EFFECT_APPLY_AURA || effectInput.Aura != SPELL_AURA_MOD_RESISTANCE ||
        effectInput.MiscValue != SPELL_SCHOOL_MASK_NORMAL || effectInput.Minimum != expected ||
        effectInput.Maximum != expected || effectInput.BasePeriod || effectInput.TriggerSpell ||
        effectInput.ComboPoints)
        return std::nullopt;
    auto scripts = sObjectMgr->GetSpellScriptsBounds(info->Id);
    if (scripts.first != scripts.second)
        return std::nullopt;
    PveUkSunderArmorPotential result;
    result.Spell = info->Id;
    result.PerStack = expected;
    result.CurrentArmor = target.GetArmor();
    auto const* own = target.GetAura(info->Id, caster.GetGUID());
    std::int32_t ownAmount = 0;
    if (own)
    {
        auto const* application = own->GetApplicationOfTarget(target.GetGUID());
        auto const* effect = own->GetEffect(EFFECT_0);
        if (own->IsRemoved() || own->GetOwner() != &target || own->GetSpellInfo() != info ||
            own->GetCasterGUID() != caster.GetGUID() || !own->GetStackAmount() || own->GetStackAmount() > 5 ||
            own->IsUsingCharges() || own->GetCharges() || !application || application->GetTarget() != &target ||
            !application->HasEffect(EFFECT_0) || !effect || effect->GetBase() != own || effect->IsPeriodic() ||
            effect->GetAuraType() != SPELL_AURA_MOD_RESISTANCE ||
            effect->GetAmount() != expected * static_cast<std::int32_t>(own->GetStackAmount()))
            return std::nullopt;
        result.CurrentStacks = own->GetStackAmount();
        ownAmount = effect->GetAmount();
    }
    auto const& armorEffects = target.GetAuraEffectsByType(SPELL_AURA_MOD_RESISTANCE);
    auto const& dynamic = target.GetAuraEffectsByType(SPELL_AURA_MOD_RESISTANCE_OF_STAT_PERCENT);
    if (armorEffects.size() > 256 || dynamic.size() > 256)
        return std::nullopt;
    for (auto const* effect : armorEffects)
        if (!effect || !effect->GetBase() || !effect->GetSpellInfo() ||
            (effect->GetSpellInfo()->Id == info->Id && effect->GetBase() != own))
            return std::nullopt;
    float base = target.GetFlatModifierValue(UNIT_MOD_ARMOR, BASE_VALUE);
    float basePercent = target.GetPctModifierValue(UNIT_MOD_ARMOR, BASE_PCT);
    float agility = target.GetStat(STAT_AGILITY);
    float total = target.GetFlatModifierValue(UNIT_MOD_ARMOR, TOTAL_VALUE);
    float totalPercent = target.GetPctModifierValue(UNIT_MOD_ARMOR, TOTAL_PCT);
    for (float value : {base, basePercent, agility, total, totalPercent})
        if (!std::isfinite(value))
            return std::nullopt;
    if (basePercent < 0.0f || totalPercent < 0.0f || agility < 0.0f)
        return std::nullopt;
    std::vector<float> dynamicTerms;
    for (auto const* effect : dynamic)
    {
        if (!effect || !effect->GetBase() || !effect->GetSpellInfo() || effect->GetEffIndex() >= MAX_SPELL_EFFECTS ||
            effect->GetAuraType() != SPELL_AURA_MOD_RESISTANCE_OF_STAT_PERCENT ||
            effect->GetAmount() == std::numeric_limits<std::int32_t>::min())
            return std::nullopt;
        if (!(effect->GetMiscValue() & SPELL_SCHOOL_MASK_NORMAL))
            continue;
        auto stat = effect->GetMiscValueB();
        if (stat < 0 || stat >= MAX_STATS)
            return std::nullopt;
        float value = target.GetStat(static_cast<Stats>(stat));
        if (!std::isfinite(value))
            return std::nullopt;
        float contribution = CalculatePct(value, effect->GetAmount());
        if (!std::isfinite(contribution))
            return std::nullopt;
        dynamicTerms.push_back(contribution);
    }
    auto calculate = [&](float flat) -> std::optional<std::uint32_t>
    {
        // Preserve Player.UpdateArmor float order and Object.SetStatInt32Value's negative clamp.
        float value = base * basePercent;
        value += agility * 2.0f;
        value += flat;
        for (auto term : dynamicTerms)
            value += term;
        value *= totalPercent;
        if (!std::isfinite(value) || static_cast<double>(value) < std::numeric_limits<std::int32_t>::min() ||
            static_cast<double>(value) > std::numeric_limits<std::int32_t>::max())
            return std::nullopt;
        return static_cast<std::uint32_t>(std::max(0, static_cast<std::int32_t>(value)));
    };
    auto current = calculate(total);
    if (!current || *current != result.CurrentArmor)
        return std::nullopt;
    for (std::size_t stacks = 0; stacks < result.ArmorByStacks.size(); ++stacks)
    {
        // Native amount changes remove the old effect before adding the new one.
        float flat = total - static_cast<float>(ownAmount);
        flat += static_cast<float>(expected * static_cast<std::int32_t>(stacks));
        auto armor = calculate(flat);
        if (!armor)
            return std::nullopt;
        result.ArmorByStacks[stacks] = *armor;
    }
    return result;
}
}  // namespace PlayerbotPve
