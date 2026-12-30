/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveUkMetalworkerWindow.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "Creature.h"
#include "DBCStructure.h"
#include "Player.h"
#include "PveUkMetalworkerPotential.h"
#include "PveUkSunderArmorPotential.h"
#include "SpellAuraEffects.h"
#include "SpellInfo.h"
#include "SpellMgr.h"

namespace PlayerbotPve
{
namespace
{
std::optional<PveUkMetalworkerWindow> ObserveMetalworkerWindow(Creature& caster, Player& target, std::uint32_t phase,
                                                               std::uint32_t horizonMs,
                                                               std::span<Creature* const> armorSources)
{
    if (horizonMs > 120000 || caster.GetCurrentSpell(CURRENT_MELEE_SPELL) ||
        caster.GetCurrentSpell(CURRENT_GENERIC_SPELL) || caster.GetCurrentSpell(CURRENT_CHANNELED_SPELL) ||
        caster.GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL))
        return std::nullopt;
    auto weapon = ObservePveUkMetalworkerEnragePotential(caster, phase);
    auto sharedArmor = armorSources.empty()
                           ? std::optional<PveUkSunderArmorCohortPotential>{}
                           : ObservePveUkSunderArmorCohortPotential(armorSources, target, phase, horizonMs);
    auto armor = armorSources.empty() ? ObservePveUkSunderArmorPotential(caster, target, phase)
                 : sharedArmor        ? std::optional{sharedArmor->Armor}
                                      : std::nullopt;
    auto events = ObservePveUkMetalworkerCombatEvents(caster, phase);
    auto proc = ObservePveNpcSimpleProcAuraInput(caster, 43929);
    auto const* fire = sSpellMgr->GetSpellInfo(43928);
    auto const* nativeTemplate = caster.GetCreatureTemplate();
    if (!weapon || !armor || !events || !proc || !fire || !nativeTemplate || proc->ConfiguredTriggerSpell != fire->Id ||
        proc->ProcFlags != (PROC_FLAG_DONE_MELEE_AUTO_ATTACK | PROC_FLAG_DONE_SPELL_MELEE_DMG_CLASS) ||
        proc->SchoolMask || proc->SpellFamilyName || proc->SpellFamilyMask != std::array<std::uint32_t, 3>{} ||
        proc->SpellTypeMask != PROC_SPELL_TYPE_MASK_ALL || proc->SpellPhaseMask != PROC_SPELL_PHASE_HIT ||
        proc->HitMask || proc->AttributesMask || proc->DisableEffectsMask || proc->Chance != 100.0f ||
        proc->ProcsPerMinute != 0.0f || proc->ConfiguredCooldownMs || fire->SchoolMask != SPELL_SCHOOL_MASK_FIRE ||
        (fire->DmgClass != SPELL_DAMAGE_CLASS_NONE && fire->DmgClass != SPELL_DAMAGE_CLASS_MAGIC) ||
        fire->IsChanneled() || fire->Effects[0].Effect != SPELL_EFFECT_SCHOOL_DAMAGE || fire->Effects[1].IsEffect() ||
        fire->Effects[2].IsEffect() || fire->Effects[0].ChainTarget ||
        fire->Effects[0].TargetA.GetTarget() != TARGET_UNIT_TARGET_ENEMY || fire->Effects[0].TargetB.GetTarget())
        return std::nullopt;
    auto const* sunder = sSpellMgr->GetSpellInfo(armor->Spell);
    if (!sunder || sunder->IsChanneled() || (sunder->CastTimeEntry && sunder->CastTimeEntry->CastTime != 0) ||
        sunder->Effects[0].TargetA.GetTarget() != TARGET_UNIT_TARGET_ENEMY || sunder->Effects[0].TargetB.GetTarget() ||
        sunder->Effects[0].ChainTarget)
        return std::nullopt;
    // The original aura hit produces one single-target HIT proc event; extra effect paths are unsupported.
    for (std::uint8_t index = 1; index < MAX_SPELL_EFFECTS; ++index)
        if (sunder->Effects[index].IsEffect())
            return std::nullopt;
    auto sunderCasts = CountPveNpcScheduledCastOpportunities(events->Sunder, horizonMs);
    auto fireStage = ObservePveNpcFireSpellDamageStage(caster, target, *fire, EFFECT_0);
    if (!sunderCasts || !fireStage)
        return std::nullopt;
    if (fire->SpellFamilyName != SPELLFAMILY_GENERIC || caster.GetSpellModOwner() ||
        !caster.GetAuraEffectsByType(SPELL_AURA_OVERRIDE_CLASS_SCRIPTS).empty() ||
        !caster.GetAuraEffectsByType(SPELL_AURA_MOD_CRIT_DAMAGE_BONUS).empty() ||
        !caster.GetAuraEffectsByType(SPELL_AURA_MOD_CRIT_PERCENT_VERSUS).empty())
        return std::nullopt;
    std::int64_t criticalBudget = 0;
    for (auto type : {SPELL_AURA_MOD_ATTACKER_SPELL_CRIT_CHANCE, SPELL_AURA_MOD_CRIT_CHANCE_FOR_CASTER,
                      SPELL_AURA_MOD_ATTACKER_SPELL_AND_WEAPON_CRIT_CHANCE})
    {
        auto const& effects = target.GetAuraEffectsByType(type);
        if (effects.size() > 256)
            return std::nullopt;
        for (auto const* effect : effects)
        {
            if (!effect || !effect->GetBase() || !effect->GetSpellInfo() ||
                effect->GetEffIndex() >= MAX_SPELL_EFFECTS || effect->GetAuraType() != type ||
                effect->GetAmount() == std::numeric_limits<std::int32_t>::min())
                return std::nullopt;
            criticalBudget += std::abs(static_cast<std::int64_t>(effect->GetAmount()));
            if (criticalBudget > std::numeric_limits<std::int32_t>::max())
                return std::nullopt;
        }
    }
    float reduction = target.GetSpellCritChanceReduction();
    if (!std::isfinite(reduction) || reduction < 0.0f)
        return std::nullopt;
    // Unowned NPC Done exits before player spellmods; Generic Taken has no class-specific override.
    float doneCrit = caster.SpellDoneCritChance(&target, fire, fire->GetSchoolMask(), BASE_ATTACK, false);
    float takenCrit = target.SpellTakenCritChance(&caster, fire, fire->GetSchoolMask(), doneCrit, BASE_ATTACK, false);
    if (!std::isfinite(doneCrit) || doneCrit != -100.0f || !std::isfinite(takenCrit))
        return std::nullopt;
    auto fireMaximum = std::max(fireStage->Bonus.Taken[0], fireStage->Bonus.Taken[1]);
    std::uint64_t expectedCritical = std::uint64_t{fireMaximum} + fireMaximum / 2u;
    if (expectedCritical > std::numeric_limits<std::int32_t>::max())
        return std::nullopt;
    auto fireCritical = Unit::SpellCriticalDamageBonus(&caster, fire, fireMaximum, &target);
    if (fireCritical != expectedCritical)
        return std::nullopt;
    auto interval = std::min(weapon->CurrentWeapon.Interval.ResetIntervalMs, weapon->EnragedResetIntervalMs);
    auto nominalInterval = interval;
    if (!nativeTemplate->HasFlagsExtra(CREATURE_FLAG_EXTRA_NO_PARRY_HASTEN))
    {
        float floor = static_cast<float>(weapon->CurrentWeapon.Interval.BaseIntervalMs) * 0.20f;
        if (!std::isfinite(floor) || floor < 1.0f ||
            static_cast<double>(floor) > std::numeric_limits<std::int32_t>::max())
            return std::nullopt;
        interval = std::min(interval, static_cast<std::uint32_t>(floor));
    }
    if (!interval)
        return std::nullopt;
    std::uint32_t armorCasts = *sunderCasts;
    if (!armorSources.empty())
    {
        std::uint64_t total = 0;
        for (auto* source : armorSources)
        {
            auto current = source ? ObservePveUkMetalworkerCombatEvents(*source, phase) : std::nullopt;
            if (!current || current->Sunder.Input.Spell != armor->Spell)
                return std::nullopt;
            auto count = CountPveNpcScheduledCastOpportunities(current->Sunder, horizonMs);
            if (!count)
                return std::nullopt;
            total += *count;
        }
        if (total > std::numeric_limits<std::uint32_t>::max())
            return std::nullopt;
        armorCasts = static_cast<std::uint32_t>(total);
    }
    PveUkMetalworkerWindow result;
    result.HorizonMs = horizonMs;
    result.MinimumMainhandIntervalMs = interval;
    result.MainhandOpportunities = 1u + horizonMs / interval;
    result.NominalMainhandOpportunities = 1u + horizonMs / nominalInterval;
    result.SunderCastOpportunities = *sunderCasts;
    result.SharedSunderCastOpportunities = armorCasts;
    result.ArmorSourceCasters = armorSources.empty() ? 1 : static_cast<std::uint8_t>(armorSources.size());
    // NONE/MAGIC/RANGED hits do not carry the original own aura's melee-class proc flag.
    result.SunderProcOpportunities = sunder->DmgClass == SPELL_DAMAGE_CLASS_MELEE ? *sunderCasts : 0u;
    result.MaximumFieryProcOpportunities = result.MainhandOpportunities + result.SunderProcOpportunities;
    result.NominalFieryProcOpportunities = result.NominalMainhandOpportunities + result.SunderProcOpportunities;
    result.MaximumSunderStacks =
        static_cast<std::uint8_t>(std::min(5u, static_cast<std::uint32_t>(armor->CurrentStacks) + armorCasts));
    result.MinimumConditionalArmor = armor->ArmorByStacks[0];
    for (std::size_t stack = 1; stack <= result.MaximumSunderStacks; ++stack)
        result.MinimumConditionalArmor = std::min(result.MinimumConditionalArmor, armor->ArmorByStacks[stack]);
    auto currentTaken = ObservePveNpcBasicMeleeDamageStage(caster, target);
    auto currentArmor =
        currentTaken ? ObservePveNpcArmorDamageStage(caster, target, {currentTaken->Minimum, currentTaken->Maximum})
                     : std::nullopt;
    auto currentCritical = currentArmor ? ObservePveNpcPhysicalCriticalStage(
                                              caster, target, {currentArmor->Minimum, currentArmor->Maximum})
                                        : std::nullopt;
    auto chance = ObservePveNpcPhysicalCriticalChance(caster, target);
    if (!currentTaken || !currentArmor || !currentArmor->ArmorApplied || currentArmor->Armor != armor->CurrentArmor ||
        !currentCritical || !chance)
        return std::nullopt;
    auto raw = PreviewPveNpcBasicMeleeWeaponRange(weapon->MaximumWeaponDamage, weapon->MaximumWeaponDamage);
    auto done = raw ? PreviewPveNpcMeleeDoneStage(*raw, currentTaken->Input.FlatBenefit, currentTaken->Input.Multiplier)
                    : std::nullopt;
    auto taken =
        done ? PreviewPveNpcMeleeTakenStage(*done, currentTaken->FlatBenefit, currentTaken->Multiplier) : std::nullopt;
    auto armored = taken ? PreviewPveNpcArmorDamageStage({taken->Minimum, taken->Maximum}, caster.GetLevel(),
                                                         result.MinimumConditionalArmor, true)
                         : std::nullopt;
    auto critical = armored ? PreviewPveNpcPhysicalCriticalStage(PveNpcPhysicalCriticalPath::BasicMelee,
                                                                 {armored->Minimum, armored->Maximum},
                                                                 currentCritical->ModifierPercent)
                            : std::nullopt;
    if (!armored || !critical)
        return std::nullopt;
    std::uint64_t perSwing = std::max(armored->Maximum, critical->Maximum);
    if (chance->CrushingPossible)
        perSwing = std::max(perSwing, std::uint64_t{2} * armored->Maximum);
    if (perSwing > std::numeric_limits<std::uint32_t>::max())
        return std::nullopt;
    result.PhysicalStagePerSwingUpper = static_cast<std::uint32_t>(perSwing);
    result.ConditionalPhysicalStageDamage = perSwing * result.MainhandOpportunities;
    if (!chance->CrushingPossible || chance->RecipientSittingOrSleeping)
    {
        double normal = armored->Maximum;
        double criticalAmount = std::max(armored->Maximum, critical->Maximum);
        result.NominalPhysicalStageDamage =
            (normal + (criticalAmount - normal) * chance->UpperPercent / 100.0) * result.NominalMainhandOpportunities;
    }
    result.CurrentFireStage = *fireStage;
    result.ConditionalFireStageDamage = static_cast<std::uint64_t>(result.MaximumFieryProcOpportunities) *
                                        std::max(fireStage->Bonus.Taken[0], fireStage->Bonus.Taken[1]);
    result.NominalFireStageDamage = static_cast<std::uint64_t>(result.NominalFieryProcOpportunities) *
                                    std::max(fireStage->Bonus.Taken[0], fireStage->Bonus.Taken[1]);
    result.NativeFireDoneCritPercent = doneCrit;
    result.NativeFireTakenCritPercent = takenCrit;
    result.FireCriticalChanceUpperPercent = std::clamp(takenCrit, 0.0f, 100.0f);
    result.FireCriticalStagePerProc = fireCritical;
    auto firePerProcUpper =
        result.FireCriticalChanceUpperPercent > 0.0f ? std::max(fireMaximum, fireCritical) : fireMaximum;
    result.ConditionalFireStageDamageWithCritical =
        static_cast<std::uint64_t>(result.MaximumFieryProcOpportunities) * firePerProcUpper;
    result.NominalFireStageDamageWithCritical =
        (static_cast<double>(fireMaximum) +
         (std::max(fireMaximum, fireCritical) - fireMaximum) * result.FireCriticalChanceUpperPercent / 100.0) *
        result.NominalFieryProcOpportunities;
    return result;
}
}  // namespace

std::optional<PveUkMetalworkerWindow> ObservePveUkMetalworkerWindow(Creature& caster, Player& target,
                                                                    std::uint32_t phase, std::uint32_t horizonMs)
{
    return ObserveMetalworkerWindow(caster, target, phase, horizonMs, {});
}

std::optional<PveUkMetalworkerWindow> ObservePveUkMetalworkerCohortWindow(Creature& caster, Player& target,
                                                                          std::span<Creature* const> armorSources,
                                                                          std::uint32_t phase, std::uint32_t horizonMs)
{
    if (armorSources.empty() || armorSources.size() > PveUkSunderArmorCohortPotential::MaximumCasters ||
        std::find(armorSources.begin(), armorSources.end(), &caster) == armorSources.end())
        return std::nullopt;
    // Every supplied source contributes to the same armor envelope. A pending spell on a
    // different source is outside the quiescent-input contract just as it is on this NPC.
    if (std::any_of(armorSources.begin(), armorSources.end(),
                    [](auto* source)
                    {
                        return !source || source->GetCurrentSpell(CURRENT_MELEE_SPELL) ||
                               source->GetCurrentSpell(CURRENT_GENERIC_SPELL) ||
                               source->GetCurrentSpell(CURRENT_CHANNELED_SPELL) ||
                               source->GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL);
                    }))
        return std::nullopt;
    return ObserveMetalworkerWindow(caster, target, phase, horizonMs, armorSources);
}

}  // namespace PlayerbotPve
