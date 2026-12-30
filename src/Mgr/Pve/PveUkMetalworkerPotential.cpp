/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveUkMetalworkerPotential.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "Creature.h"
#include "ObjectMgr.h"
#include "SpellAuraEffects.h"
#include "SpellInfo.h"
#include "SpellMgr.h"

namespace PlayerbotPve
{
std::optional<PveUkMetalworkerEnragePotential> ObservePveUkMetalworkerEnragePotential(Creature& caster,
                                                                                      std::uint32_t phase)
{
    auto events = ObservePveUkMetalworkerCombatEvents(caster, phase);
    auto observed = ObservePveNpcMainhandWeaponObservation(caster);
    auto weapon = observed ? std::optional{observed->Calculated} : std::nullopt;
    auto proc = ObservePveNpcSimpleProcAuraInput(caster, 43929);
    auto const* info = sSpellMgr->GetSpellInfo(8599);
    auto const* nativeTemplate = caster.GetCreatureTemplate();
    if (!events || !weapon || !proc || proc->ConfiguredTriggerSpell != 43928 || !info || !nativeTemplate ||
        caster.GetScriptId() || caster.GetMeleeDamageSchoolMask() != SPELL_SCHOOL_MASK_NORMAL ||
        caster.haveOffhandWeapon() || weapon->Disarmed || weapon->BeforeTotalPercent[0] <= 0.0f ||
        nativeTemplate->BaseVariance < 0.0f || nativeTemplate->DamageModifier < 0.0f ||
        caster.GetPctModifierValue(UNIT_MOD_DAMAGE_MAINHAND, BASE_PCT) < 0.0f ||
        caster.GetWeaponDamageRange(BASE_ATTACK, MINDAMAGE) > caster.GetWeaponDamageRange(BASE_ATTACK, MAXDAMAGE) ||
        caster.GetAppliedAuras().size() > 2 || !events->Enrage.Input.Effects[0] || !events->Enrage.Input.Effects[1] ||
        events->Enrage.Input.Effects[2] || info->StackAmount > 1 || info->ProcCharges ||
        info->Effects[0].TargetA.GetTarget() != TARGET_UNIT_CASTER ||
        info->Effects[1].TargetA.GetTarget() != TARGET_UNIT_CASTER || info->Effects[0].TargetB.GetTarget() ||
        info->Effects[1].TargetB.GetTarget())
        return std::nullopt;
    auto scripts = sObjectMgr->GetSpellScriptsBounds(info->Id);
    if (scripts.first != scripts.second)
        return std::nullopt;
    auto const& damage = *events->Enrage.Input.Effects[0];
    auto const& haste = *events->Enrage.Input.Effects[1];
    if (damage.Effect != SPELL_EFFECT_APPLY_AURA || damage.Aura != SPELL_AURA_MOD_DAMAGE_PERCENT_DONE ||
        damage.MiscValue != SPELL_SCHOOL_MASK_NORMAL || damage.Minimum != damage.Maximum ||
        damage.Minimum != static_cast<std::int32_t>(caster.GetLevel()) + 9 || damage.BasePeriod ||
        damage.TriggerSpell || damage.ComboPoints || haste.Effect != SPELL_EFFECT_APPLY_AURA ||
        haste.Aura != SPELL_AURA_MOD_MELEE_HASTE || haste.Minimum != 30 || haste.Maximum != 30 || haste.MiscValue ||
        haste.BasePeriod || haste.TriggerSpell || haste.ComboPoints)
        return std::nullopt;
    bool active = false;
    bool foundProc = false;
    for (auto const& [spell, application] : caster.GetAppliedAuras())
    {
        auto const* aura = application ? application->GetBase() : nullptr;
        if (!aura || aura->IsRemoved() || aura->GetId() != spell || aura->GetOwner() != &caster ||
            aura->GetCasterGUID() != caster.GetGUID() || application->GetTarget() != &caster ||
            aura->GetApplicationOfTarget(caster.GetGUID()) != application)
            return std::nullopt;
        if (spell == 43929)
        {
            if (foundProc)
                return std::nullopt;
            foundProc = true;  // The permanent own proc source was independently qualified above.
            continue;
        }
        if (spell != info->Id || active || aura->GetSpellInfo() != info || aura->GetStackAmount() != 1 ||
            aura->IsUsingCharges() || aura->GetCharges() || aura->GetEffectMask() != 3 ||
            application->GetTarget() != &caster || application->GetEffectMask() != 3)
            return std::nullopt;
        for (std::uint8_t index = 0; index < 2; ++index)
        {
            auto const* effect = aura->GetEffect(index);
            auto const& input = index ? haste : damage;
            if (!effect || effect->GetBase() != aura || effect->IsPeriodic() || effect->GetAuraType() != input.Aura ||
                effect->GetAmount() != input.Minimum)
                return std::nullopt;
        }
        active = true;
    }
    if (!foundProc)
        return std::nullopt;
    float physicalMultiplier = 1.0f + static_cast<float>(damage.Minimum) / 100.0f;
    float hasteMultiplier = 100.0f / (100.0f + static_cast<float>(haste.Minimum));
    if (weapon->TotalPercentMultiplier != (active ? physicalMultiplier : 1.0f) ||
        weapon->Interval.SpeedMultiplier != (active ? hasteMultiplier : 1.0f))
        return std::nullopt;
    // Simulate only native positive-haste float fields. A changed reconstructed base/AP path is unsupported.
    float field =
        active ? weapon->Interval.NativeIntervalFieldMs : weapon->Interval.NativeIntervalFieldMs * hasteMultiplier;
    float base = field / hasteMultiplier;
    float reset = static_cast<float>(weapon->Interval.BaseIntervalMs) * hasteMultiplier;
    if (!std::isfinite(base) || base < 1.0f || static_cast<double>(base) > std::numeric_limits<std::uint32_t>::max() ||
        static_cast<std::uint32_t>(base) != weapon->Interval.BaseIntervalMs || !std::isfinite(reset) || reset < 1.0f ||
        static_cast<double>(reset) > std::numeric_limits<std::int32_t>::max())
        return std::nullopt;
    PveUkMetalworkerEnragePotential result;
    result.CurrentWeapon = *weapon;
    result.StoredWeapon = observed->Stored;
    result.EnrageActive = active;
    result.EnragedResetIntervalMs = static_cast<std::uint32_t>(reset);
    for (std::size_t edge = 0; edge < 2; ++edge)
    {
        float amount = weapon->BeforeTotalPercent[edge] * physicalMultiplier;
        if (!std::isfinite(amount) || amount <= 0.0f || amount > 1000000000.0f)
            return std::nullopt;  // Reject the native clamp domain instead of treating it as an invertible baseline.
        result.EnragedWeapon[edge] = amount;
    }
    // Ordinary white swings may still use the cache preceding the last haste removal.
    result.MaximumWeaponDamage = std::max(result.StoredWeapon[1], result.EnragedWeapon[1]);
    return result;
}
}  // namespace PlayerbotPve
