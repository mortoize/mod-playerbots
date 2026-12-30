/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveNpcCombatInput.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

#include "Creature.h"
#include "DBCStores.h"
#include "Map.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PveDamageWorkload.h"
#include "PveOpeningPackGoals.h"
#include "PveUkDrakeDamage.h"
#include "PveUkPrince.h"
#include "SmartAI.h"
#include "SmartScript.h"
#include "SpellAuraEffects.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "SupportAttackInterval.h"
#include "Util.h"

namespace PlayerbotPve
{
namespace
{
constexpr std::array<std::uint32_t, 2> TargetDiseaseWeaponSpells{67725, 67883};
constexpr std::uint32_t WarriorDevastateFamilyMask = 0x40;

bool FitsEffectAmount(double value)
{
    return std::isfinite(value) && value >= std::numeric_limits<std::int32_t>::min() &&
           value <= std::numeric_limits<std::int32_t>::max();
}

bool BoundedDamageStageAuras(Unit const& owner, AuraType type, std::int64_t* budget = nullptr,
                             std::int32_t minimumMisc = 0, std::int32_t maximumMisc = -1)
{
    auto const& effects = owner.GetAuraEffectsByType(type);
    if (effects.size() > 256)
        return false;
    for (auto const* effect : effects)
    {
        if (!effect || !effect->GetSpellInfo() || !effect->GetBase() || effect->GetEffIndex() >= MAX_SPELL_EFFECTS ||
            effect->GetAmount() == std::numeric_limits<std::int32_t>::min())
            return false;
        if (effect->GetSpellInfo()->Effects[effect->GetEffIndex()].ApplyAuraName != type ||
            (maximumMisc >= minimumMisc &&
             (effect->GetMiscValue() < minimumMisc || effect->GetMiscValue() > maximumMisc)))
            return false;
        if (budget)
        {
            *budget += std::abs(static_cast<std::int64_t>(effect->GetAmount()));
            if (*budget > std::numeric_limits<std::int32_t>::max())
                return false;
        }
    }
    return true;
}

bool CurrentNativeCreature(Creature const& caster)
{
    return caster.GetEntry() && caster.IsInWorld() && caster.GetMap() && !caster.IsDuringRemoveFromWorld() &&
           caster.IsAlive() && caster.GetHealth() && caster.GetMaxHealth() &&
           caster.GetHealth() <= caster.GetMaxHealth() && caster.GetLevel() && !caster.IsControlledByPlayer() &&
           !caster.GetOwnerGUID() && !caster.GetCharmerGUID() && !caster.GetSpellModOwner() &&
           !caster.GetComboPoints() && !caster.GetTransport() && !caster.GetVehicle() &&
           (!caster.GetVehicleKit() || IsPveUnriddenUkDrake(caster));
}
}  // namespace

std::optional<PveNpcSecondWindStage> PreviewPveUkSecondWindStage(std::uint32_t maximumHealth, bool present)
{
    if (!maximumHealth)
        return std::nullopt;
    PveNpcSecondWindStage result;
    result.Present = present;
    if (present)
    {
        result.MinimumPeriodMs = 1000;
        // The native1% max-health tick truncates. Round upward for the planning budget.
        result.MaximumHealPerTick = static_cast<std::uint32_t>((std::uint64_t{maximumHealth} + 99) / 100);
    }
    return result;
}

bool PveNpcSecondWindStage::IsConsistent(std::uint32_t maximumHealth) const
{
    auto expected = PreviewPveUkSecondWindStage(maximumHealth, Present);
    return expected && *expected == *this;
}

std::optional<PveNpcSecondWindStage> ObservePveUkGuardSecondWindStage(Creature const& guard)
{
    if (!CurrentNativeCreature(guard) || guard.GetMapId() != 574)
        return std::nullopt;
    auto sources = FindPveOpeningPackMembers(574, 1);
    if (std::none_of(sources.begin(), sources.end(), [&](auto const& source)
                     { return source.Source.Entry == guard.GetEntry() && source.Source.Spawn == guard.GetSpawnId(); }))
        return std::nullopt;
    auto const& applied = guard.GetAppliedAuras();
    if (applied.empty())
        return PreviewPveUkSecondWindStage(guard.GetMaxHealth(), false);
    if (applied.size() > 2)
        return std::nullopt;
    auto const* passive = sSpellMgr->GetSpellInfo(42770);
    auto const* healing = sSpellMgr->GetSpellInfo(42771);
    if (!passive || !healing || !passive->IsPassive() || passive->ProcCharges ||
        passive->Effects[0].Effect != SPELL_EFFECT_APPLY_AURA ||
        passive->Effects[0].ApplyAuraName != SPELL_AURA_DUMMY || passive->Effects[1].Effect ||
        passive->Effects[2].Effect || healing->IsCritCapable() || healing->GetDuration() != 5000 ||
        healing->GetMaxDuration() != 5000 || healing->StackAmount || healing->AttributesEx5 ||
        healing->Effects[0].Effect != SPELL_EFFECT_APPLY_AURA ||
        healing->Effects[0].ApplyAuraName != SPELL_AURA_OBS_MOD_HEALTH || healing->Effects[0].BasePoints != 0 ||
        healing->Effects[0].DieSides != 1 || healing->Effects[0].RealPointsPerLevel != 0 ||
        healing->Effects[0].PointsPerComboPoint != 0 || healing->Effects[0].Amplitude != 1000 ||
        healing->Effects[0].TargetA.GetTarget() != TARGET_UNIT_CASTER || healing->Effects[0].TargetB.GetTarget() != 0 ||
        healing->Effects[0].TriggerSpell || healing->Effects[1].Effect || healing->Effects[2].Effect)
        return std::nullopt;
    auto [first, last] = sObjectMgr->GetSpellScriptsBounds(passive->Id);
    if (first == last || sObjectMgr->GetScriptName(first->second) != "spell_uk_second_wind")
        return std::nullopt;
    if (++first != last)
        return std::nullopt;
    auto healingScripts = sObjectMgr->GetSpellScriptsBounds(healing->Id);
    if (healingScripts.first != healingScripts.second)
        return std::nullopt;
    bool foundPassive = false;
    for (auto const& [spellId, application] : applied)
    {
        auto const* aura = application ? application->GetBase() : nullptr;
        if (!aura || aura->GetCasterGUID() != guard.GetGUID() || aura->GetStackAmount() != 1 || aura->GetCharges())
            return std::nullopt;
        auto const* effect = aura->GetEffect(EFFECT_0);
        if (!effect)
            return std::nullopt;
        if (spellId == passive->Id)
        {
            if (foundPassive || aura->GetSpellInfo() != passive || !aura->IsPermanent() ||
                effect->GetAuraType() != SPELL_AURA_DUMMY || effect->GetAmount() != 0)
                return std::nullopt;
            foundPassive = true;
        }
        else if (spellId == healing->Id)
        {
            if (aura->GetSpellInfo() != healing || aura->GetMaxDuration() != 5000 || aura->GetDuration() <= 0 ||
                aura->GetDuration() > 5000 || !effect->IsPeriodic() ||
                effect->GetAuraType() != SPELL_AURA_OBS_MOD_HEALTH || effect->GetAmount() != 1 ||
                effect->GetAmplitude() < 1000 || effect->GetPeriodicTimer() < 0 ||
                effect->GetPeriodicTimer() > effect->GetAmplitude() || effect->GetCritChance() != 0)
                return std::nullopt;
        }
        else
            return std::nullopt;
    }
    // This unowned NPC has no player spellmod owner and only the original own dummy/HoT:
    // native periodic crit0, no healing amplification and no activation-time modifier.
    return foundPassive ? PreviewPveUkSecondWindStage(guard.GetMaxHealth(), true) : std::nullopt;
}

std::optional<PveNpcMainhandWeaponObservation> ObservePveNpcMainhandWeaponObservation(Creature& caster)
{
    auto const* nativeTemplate = caster.GetCreatureTemplate();
    if (!CurrentNativeCreature(caster) || !nativeTemplate)
        return std::nullopt;
    auto interval = ObserveSupportAttackInterval(caster, BASE_ATTACK);
    if (!interval)
        return std::nullopt;
    // The native AP getter adds signed fields before converting to float.
    std::int64_t rawPower = caster.GetInt32Value(UNIT_FIELD_ATTACK_POWER);
    rawPower += static_cast<std::int16_t>(caster.GetUInt16Value(UNIT_FIELD_ATTACK_POWER_MODS, 0));
    rawPower += static_cast<std::int16_t>(caster.GetUInt16Value(UNIT_FIELD_ATTACK_POWER_MODS, 1));
    if (rawPower < std::numeric_limits<std::int32_t>::min() || rawPower > std::numeric_limits<std::int32_t>::max())
        return std::nullopt;
    std::array values{caster.GetWeaponDamageRange(BASE_ATTACK, MINDAMAGE),
                      caster.GetWeaponDamageRange(BASE_ATTACK, MAXDAMAGE),
                      caster.GetFloatValue(UNIT_FIELD_ATTACK_POWER_MULTIPLIER),
                      caster.GetFlatModifierValue(UNIT_MOD_DAMAGE_MAINHAND, BASE_VALUE),
                      caster.GetPctModifierValue(UNIT_MOD_DAMAGE_MAINHAND, BASE_PCT),
                      caster.GetFlatModifierValue(UNIT_MOD_DAMAGE_MAINHAND, TOTAL_VALUE),
                      caster.GetPctModifierValue(UNIT_MOD_DAMAGE_MAINHAND, TOTAL_PCT),
                      nativeTemplate->BaseVariance,
                      nativeTemplate->DamageModifier};
    if (std::any_of(values.begin(), values.end(), [](float value) { return !std::isfinite(value); }))
        return std::nullopt;
    PveNpcMainhandWeaponInput result;
    result.Interval = *interval;
    result.TotalPercentMultiplier = values[6];
    result.Disarmed = caster.HasWeapon(BASE_ATTACK) && !caster.HasWeaponForAttack(BASE_ATTACK);
    // Pinned Creature::CalculateMinMaxDamage reads stats and writes these output references only.
    // Qualify the base implementation explicitly; no Guardian override or spell script is entered.
    caster.Creature::CalculateMinMaxDamage(BASE_ATTACK, false, false, result.BeforeTotalPercent[0],
                                           result.BeforeTotalPercent[1], 0);
    caster.Creature::CalculateMinMaxDamage(BASE_ATTACK, false, true, result.Current[0], result.Current[1], 0);
    for (auto const& range : {result.BeforeTotalPercent, result.Current})
        if (!std::isfinite(range[0]) || !std::isfinite(range[1]) || range[0] < 0.0f || range[1] < range[0] ||
            range[1] > 1000000000.0f)
            return std::nullopt;
    std::array stored{caster.GetFloatValue(UNIT_FIELD_MINDAMAGE), caster.GetFloatValue(UNIT_FIELD_MAXDAMAGE)};
    if (result.TotalPercentMultiplier < 0.0f || !std::isfinite(stored[0]) || !std::isfinite(stored[1]) ||
        stored[0] < 0.0f || stored[1] < stored[0] || stored[1] > 1000000000.0f)
        return std::nullopt;
    return PveNpcMainhandWeaponObservation{result, stored};
}

std::optional<PveNpcMainhandWeaponInput> ObservePveNpcMainhandWeaponInput(Creature& caster)
{
    auto observed = ObservePveNpcMainhandWeaponObservation(caster);
    return observed && observed->Stored == observed->Calculated.Current ? std::optional{observed->Calculated}
                                                                        : std::nullopt;
}

std::optional<PveNpcWeaponPercentStage> PreviewPveNpcWeaponPercentStage(float minimum, float maximum,
                                                                        SupportEffectBaseRange const& percent)
{
    if (!std::isfinite(minimum) || !std::isfinite(maximum) || percent.Effect != SPELL_EFFECT_WEAPON_PERCENT_DAMAGE ||
        percent.Aura || percent.BasePeriod || percent.TriggerSpell || percent.ComboPoints || percent.Minimum < 0 ||
        percent.Maximum < percent.Minimum)
        return std::nullopt;
    minimum = std::max(0.0f, minimum);
    maximum = std::max(0.0f, maximum);
    if (minimum > maximum)
        std::swap(minimum, maximum);
    // Native stores the uint32 weapon roll in int32 before the later float conversions.
    if (!FitsEffectAmount(maximum))
        return std::nullopt;
    auto endpoint = [](std::uint32_t weapon, std::int32_t amount) -> std::optional<std::uint32_t>
    {
        float modifier = 100.0f * static_cast<float>(amount) / 100.0f;
        float value = static_cast<float>(weapon) * 1.0f;
        if (!FitsEffectAmount(value))
            return std::nullopt;
        auto native = static_cast<std::int32_t>(value);
        value = static_cast<float>(native) * modifier / 100.0f;
        if (!FitsEffectAmount(value))
            return std::nullopt;
        native = static_cast<std::int32_t>(value);
        value = static_cast<float>(native) * 100.0f / 100.0f;
        if (!FitsEffectAmount(value))
            return std::nullopt;
        return static_cast<std::uint32_t>(static_cast<std::int32_t>(value));
    };
    auto first = endpoint(static_cast<std::uint32_t>(minimum), percent.Minimum);
    auto last = endpoint(static_cast<std::uint32_t>(maximum), percent.Maximum);
    return first && last ? std::optional{PveNpcWeaponPercentStage{*first, *last}} : std::nullopt;
}

std::optional<PveNpcWeaponStageRange> PreviewPveNpcZeroBonusWeaponStage(float minimum, float maximum)
{
    if (!std::isfinite(minimum) || !std::isfinite(maximum))
        return std::nullopt;
    minimum = std::max(0.0f, minimum);
    maximum = std::max(0.0f, maximum);
    if (minimum > maximum)
        std::swap(minimum, maximum);
    if (!FitsEffectAmount(maximum))
        return std::nullopt;
    auto endpoint = [](std::uint32_t weapon) -> std::optional<std::uint32_t>
    {
        // EffectWeaponDmg: nonphysical-offhand factor1, zero fixed/spell bonus, final100percent.
        float value = static_cast<float>(static_cast<std::int32_t>(weapon)) * 1.0f;
        if (!FitsEffectAmount(value))
            return std::nullopt;
        auto native = static_cast<std::int32_t>(value);
        value = static_cast<float>(native) * 100.0f / 100.0f;
        if (!FitsEffectAmount(value))
            return std::nullopt;
        return static_cast<std::uint32_t>(static_cast<std::int32_t>(value));
    };
    auto first = endpoint(static_cast<std::uint32_t>(minimum));
    auto last = endpoint(static_cast<std::uint32_t>(maximum));
    return first && last ? std::optional{PveNpcWeaponStageRange{*first, *last}} : std::nullopt;
}

std::optional<PveNpcMeleeDoneStage> PreviewPveNpcMeleeDoneStage(PveNpcWeaponPercentStage input,
                                                                std::int32_t flatBenefit, float multiplier)
{
    if (input.Maximum < input.Minimum ||
        input.Maximum > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()) ||
        !std::isfinite(multiplier))
        return std::nullopt;
    auto finish = [&](std::uint32_t amount) -> std::optional<std::uint32_t>
    {
        if (!amount)
            return 0;
        auto sum = static_cast<std::int64_t>(amount) + flatBenefit;
        if (sum < std::numeric_limits<std::int32_t>::min() || sum > std::numeric_limits<std::int32_t>::max())
            return std::nullopt;
        float value = static_cast<float>(static_cast<std::int32_t>(sum)) * multiplier;
        if (!std::isfinite(value))
            return std::nullopt;
        value = std::max(value, 0.0f);
        if (!FitsEffectAmount(value))
            return std::nullopt;
        return static_cast<std::uint32_t>(value);
    };
    auto first = finish(input.Minimum);
    auto last = finish(input.Maximum);
    if (!first || !last)
        return std::nullopt;
    PveNpcMeleeDoneStage result{input, flatBenefit, multiplier, std::min(*first, *last), std::max(*first, *last)};
    // Native zero damage returns before flat bonuses; a negative multiplier can peak at the first positive input.
    if (!input.Minimum && input.Maximum)
    {
        auto positive = finish(1);
        if (!positive)
            return std::nullopt;
        result.Minimum = std::min(result.Minimum, *positive);
        result.Maximum = std::max(result.Maximum, *positive);
    }
    return result;
}

bool PveNpcMeleeDoneStage::IsConsistent() const
{
    auto expected = PreviewPveNpcMeleeDoneStage(Input, FlatBenefit, Multiplier);
    return expected && *expected == *this;
}

namespace
{
std::optional<PveNpcMeleeDoneStage> ObserveNpcMeleeDoneStage(Creature const& caster, Player const& recipient,
                                                             SpellInfo const* info, PveNpcWeaponPercentStage input)
{
    if (!CurrentNativeCreature(caster) || !recipient.IsInWorld() || recipient.IsDuringRemoveFromWorld() ||
        recipient.GetMap() != caster.GetMap() || !caster.InSamePhase(&recipient) || !recipient.IsAlive() ||
        !recipient.GetHealth() || !recipient.GetMaxHealth() || recipient.GetHealth() > recipient.GetMaxHealth() ||
        recipient.GetCharmerGUID() || recipient.GetTransport() || recipient.GetVehicle() || recipient.GetVehicleKit() ||
        !caster.GetAuraEffectsByType(SPELL_AURA_OVERRIDE_CLASS_SCRIPTS).empty())
        return std::nullopt;
    auto creatureType = static_cast<std::uint32_t>(recipient.GetCreatureType());
    if (!creatureType || creatureType > 31)
        return std::nullopt;
    auto creatureMask = 1u << (creatureType - 1);
    std::int64_t flatBudget = 0;
    std::int64_t apBudget = 0;
    if (!BoundedDamageStageAuras(caster, SPELL_AURA_MOD_DAMAGE_DONE_CREATURE, &flatBudget) ||
        !BoundedDamageStageAuras(caster, SPELL_AURA_MOD_MELEE_ATTACK_POWER_VERSUS, &apBudget) ||
        !BoundedDamageStageAuras(recipient, SPELL_AURA_MELEE_ATTACK_POWER_ATTACKER_BONUS, &apBudget) ||
        !BoundedDamageStageAuras(caster, SPELL_AURA_MOD_DAMAGE_DONE_VERSUS) ||
        !BoundedDamageStageAuras(caster, SPELL_AURA_MOD_DAMAGE_DONE_VERSUS_AURASTATE, nullptr, 1,
                                 AURA_STATE_HEALTH_ABOVE_75_PERCENT))
        return std::nullopt;
    std::int64_t flat = caster.GetTotalAuraModifierByMiscMask(SPELL_AURA_MOD_DAMAGE_DONE_CREATURE, creatureMask);
    auto ap = static_cast<std::int64_t>(recipient.GetTotalAuraModifier(SPELL_AURA_MELEE_ATTACK_POWER_ATTACKER_BONUS)) +
              caster.GetTotalAuraModifierByMiscMask(SPELL_AURA_MOD_MELEE_ATTACK_POWER_VERSUS, creatureMask);
    if (ap < std::numeric_limits<std::int32_t>::min() || ap > std::numeric_limits<std::int32_t>::max())
        return std::nullopt;
    if (ap)
    {
        auto interval = ObserveSupportAttackInterval(caster, BASE_ATTACK);
        if (!interval)
            return std::nullopt;
        float contribution = static_cast<float>(static_cast<std::int32_t>(ap)) / 14.0f *
                             (static_cast<float>(interval->BaseIntervalMs) / 1000.0f);
        if (!FitsEffectAmount(contribution))
            return std::nullopt;
        flat += static_cast<std::int32_t>(contribution);
        if (flat < std::numeric_limits<std::int32_t>::min() || flat > std::numeric_limits<std::int32_t>::max())
            return std::nullopt;
    }
    float multiplier = caster.GetTotalAuraMultiplier(
        SPELL_AURA_MOD_DAMAGE_DONE_VERSUS,
        [&](AuraEffect const* effect)
        {
            return (creatureMask & effect->GetMiscValue()) &&
                   (!info || info->ValidateAttribute6SpellDamageMods(&caster, effect, false));
        });
    multiplier *= caster.GetTotalAuraMultiplier(
        SPELL_AURA_MOD_DAMAGE_DONE_VERSUS_AURASTATE,
        [&](AuraEffect const* effect)
        {
            return recipient.HasAuraState(static_cast<AuraStateType>(effect->GetMiscValue())) &&
                   (!info || info->ValidateAttribute6SpellDamageMods(&caster, effect, false));
        });
    if (!std::isfinite(multiplier))
        return std::nullopt;
    if (info && info->HasAttribute(SPELL_ATTR3_IGNORE_CASTER_MODIFIERS))
    {
        flat = 0;
        multiplier = 1.0f;
    }
    return PreviewPveNpcMeleeDoneStage(input, static_cast<std::int32_t>(flat), multiplier);
}
}  // namespace

std::optional<PveNpcMeleeDoneStage> ObservePveNpcMeleeDoneStage(Creature const& caster, Player const& recipient,
                                                                SpellInfo const& info, PveNpcWeaponPercentStage input)
{
    auto current = ObservePveNpcSpellInput(caster, info);
    if (!current || ((!current->WeaponPercentStage || *current->WeaponPercentStage != input) &&
                     (!current->ZeroBonusWeaponStage || *current->ZeroBonusWeaponStage != input)))
        return std::nullopt;
    return ObserveNpcMeleeDoneStage(caster, recipient, &info, input);
}

std::optional<PveNpcMeleeTakenStage> PreviewPveNpcMeleeTakenStage(PveNpcMeleeDoneStage input, std::int32_t flatBenefit,
                                                                  float multiplier)
{
    if (!input.IsConsistent() || !std::isfinite(multiplier))
        return std::nullopt;
    auto finish = [&](std::uint32_t amount) -> std::optional<std::uint32_t>
    {
        if (!amount)
            return 0;
        // The native Taken stage converts before addition; Done adds signed integers first.
        float value = (static_cast<float>(amount) + flatBenefit) * multiplier;
        if (!std::isfinite(value))
            return std::nullopt;
        value = std::max(value, 0.0f);
        if (!FitsEffectAmount(value))
            return std::nullopt;
        return static_cast<std::uint32_t>(value);
    };
    auto first = finish(input.Minimum);
    auto last = finish(input.Maximum);
    if (!first || !last)
        return std::nullopt;
    PveNpcMeleeTakenStage result{input, flatBenefit, multiplier, std::min(*first, *last), std::max(*first, *last)};
    if (!input.Minimum && input.Maximum)
    {
        auto positive = finish(1);
        if (!positive)
            return std::nullopt;
        result.Minimum = std::min(result.Minimum, *positive);
        result.Maximum = std::max(result.Maximum, *positive);
    }
    return result;
}

bool PveNpcMeleeTakenStage::IsConsistent() const
{
    auto expected = PreviewPveNpcMeleeTakenStage(Input, FlatBenefit, Multiplier);
    return expected && *expected == *this;
}

namespace
{
std::optional<PveNpcMeleeTakenStage> ObserveNpcMeleeTakenStage(Creature const& caster, Player const& recipient,
                                                               SpellInfo const* info, PveNpcMeleeDoneStage input)
{
    // Both entry points have just recaptured Done on this map thread; do not traverse the same
    // native aura sets twice. Public spell input still requires exact source/Done recapture.
    if (!input.IsConsistent() || (info && info->Mechanic >= 64))
        return std::nullopt;
    if (info)
        for (auto const& effect : info->Effects)
            if (effect.IsEffect() && static_cast<std::uint32_t>(effect.Mechanic) >= 64)
                return std::nullopt;
    std::int64_t flatBudget = 0;
    if (!BoundedDamageStageAuras(recipient, SPELL_AURA_MOD_DAMAGE_TAKEN, &flatBudget) ||
        !BoundedDamageStageAuras(recipient, SPELL_AURA_MOD_MELEE_DAMAGE_TAKEN, &flatBudget) ||
        !BoundedDamageStageAuras(recipient, SPELL_AURA_MOD_DAMAGE_PERCENT_TAKEN) ||
        (info && (!BoundedDamageStageAuras(recipient, SPELL_AURA_MOD_DAMAGE_FROM_CASTER) ||
                  !BoundedDamageStageAuras(recipient, SPELL_AURA_MOD_MECHANIC_DAMAGE_TAKEN_PERCENT, nullptr, 0, 63))) ||
        !BoundedDamageStageAuras(recipient, SPELL_AURA_MOD_MELEE_DAMAGE_TAKEN_PCT) ||
        !BoundedDamageStageAuras(recipient, SPELL_AURA_DUMMY) ||
        !BoundedDamageStageAuras(caster, SPELL_AURA_MOD_IGNORE_TARGET_RESIST_MODIFIERS))
        return std::nullopt;
    std::int64_t flat = static_cast<std::int64_t>(recipient.GetTotalAuraModifierByMiscMask(SPELL_AURA_MOD_DAMAGE_TAKEN,
                                                                                           SPELL_SCHOOL_MASK_NORMAL)) +
                        recipient.GetTotalAuraModifier(SPELL_AURA_MOD_MELEE_DAMAGE_TAKEN);
    if (flat < std::numeric_limits<std::int32_t>::min() || flat > std::numeric_limits<std::int32_t>::max())
        return std::nullopt;
    float multiplier =
        recipient.GetTotalAuraMultiplierByMiscMask(SPELL_AURA_MOD_DAMAGE_PERCENT_TAKEN, SPELL_SCHOOL_MASK_NORMAL);
    if (info)
    {
        multiplier *= recipient.GetTotalAuraMultiplier(
            SPELL_AURA_MOD_DAMAGE_FROM_CASTER, [&](AuraEffect const* effect)
            { return effect->GetCasterGUID() == caster.GetGUID() && effect->IsAffectedOnSpell(info); });
        auto mechanics = info->GetAllEffectsMechanicMask();
        if (mechanics)
            multiplier *= recipient.GetTotalAuraMultiplier(
                SPELL_AURA_MOD_MECHANIC_DAMAGE_TAKEN_PERCENT,
                [&](AuraEffect const* effect) { return (mechanics & (1ULL << effect->GetMiscValue())) != 0; });
    }
    for (auto const* effect : recipient.GetAuraEffectsByType(SPELL_AURA_DUMMY))
        if (effect->GetSpellInfo()->SpellIconID == 2109 && (effect->GetMiscValue() & SPELL_SCHOOL_MASK_NORMAL))
        {
            auto level = std::min<std::uint32_t>(recipient.GetLevel(), GT_MAX_LEVEL);
            auto playerClass = recipient.getClass();
            if (!level || !playerClass || playerClass >= MAX_CLASSES)
                return std::nullopt;
            auto const* rating = sGtCombatRatingsStore.LookupEntry(CR_CRIT_TAKEN_MELEE * GT_MAX_LEVEL + level - 1);
            auto const* scalar = sGtOCTClassCombatRatingScalarStore.LookupEntry((playerClass - 1) * GT_MAX_RATING +
                                                                                CR_CRIT_TAKEN_MELEE + 1);
            if (!rating || !scalar || !std::isfinite(rating->ratio) || rating->ratio <= 0 ||
                !std::isfinite(scalar->ratio) || scalar->ratio < 0)
                return std::nullopt;
            float bonus = recipient.GetRatingBonusValue(CR_CRIT_TAKEN_MELEE);
            if (!std::isfinite(bonus) || bonus < 0)
                return std::nullopt;
            float percent = std::min(bonus * 2.2f, 33.0f);
            auto reduction = CalculatePct(std::uint32_t{400}, percent);
            AddPct(multiplier, std::max(-static_cast<float>(reduction), static_cast<float>(effect->GetAmount())));
        }
    multiplier *= recipient.GetTotalAuraMultiplier(SPELL_AURA_MOD_MELEE_DAMAGE_TAKEN_PCT);
    if (info && info->HasAttribute(SPELL_ATTR0_CU_NO_POSITIVE_TAKEN_BONUS) && multiplier > 1.0f)
    {
        flat = 0;
        multiplier = 1.0f;
    }
    if (multiplier < 1.0f && caster.HasIgnoreTargetResistModifiersAura())
    {
        float modifier = 1.0f - multiplier;
        for (auto const* effect : caster.GetAuraEffectsByType(SPELL_AURA_MOD_IGNORE_TARGET_RESIST_MODIFIERS))
            if (effect->GetMiscValue() & SPELL_SCHOOL_MASK_NORMAL)
                AddPct(modifier, -effect->GetAmount());
        multiplier = 1.0f - modifier;
    }
    if (!std::isfinite(multiplier))
        return std::nullopt;
    return PreviewPveNpcMeleeTakenStage(input, static_cast<std::int32_t>(flat), multiplier);
}
}  // namespace

std::optional<PveNpcMeleeTakenStage> ObservePveNpcMeleeTakenStage(Creature const& caster, Player const& recipient,
                                                                  SpellInfo const& info, PveNpcMeleeDoneStage input)
{
    auto current = ObservePveNpcMeleeDoneStage(caster, recipient, info, input.Input);
    if (!current || *current != input)
        return std::nullopt;
    return ObserveNpcMeleeTakenStage(caster, recipient, &info, input);
}

std::optional<PveNpcMeleeChainStage> PreviewPveNpcMeleeChainStage(PveNpcWeaponStageRange input, float allAoeMultiplier,
                                                                  float npcAoeMultiplier)
{
    if (input.Minimum > input.Maximum || input.Maximum > std::numeric_limits<std::int32_t>::max() ||
        !std::isfinite(allAoeMultiplier) || allAoeMultiplier < 0 || !std::isfinite(npcAoeMultiplier) ||
        npcAoeMultiplier < 0)
        return std::nullopt;
    auto endpoint = [&](std::uint32_t amount) -> std::optional<std::uint32_t>
    {
        auto native = static_cast<std::int32_t>(amount);
        // Keep both native int32 truncations and the subsequent chain factor1 conversion.
        for (auto multiplier : {allAoeMultiplier, npcAoeMultiplier, 1.0f})
        {
            float value = static_cast<float>(native) * multiplier;
            if (!FitsEffectAmount(value))
                return std::nullopt;
            native = static_cast<std::int32_t>(value);
        }
        return static_cast<std::uint32_t>(native);
    };
    auto first = endpoint(input.Minimum);
    auto last = endpoint(input.Maximum);
    return first && last
               ? std::optional{PveNpcMeleeChainStage{input, allAoeMultiplier, npcAoeMultiplier, *first, *last}}
               : std::nullopt;
}

bool PveNpcMeleeChainStage::IsConsistent() const
{
    auto expected = PreviewPveNpcMeleeChainStage(Input, AllAoeMultiplier, NpcAoeMultiplier);
    return expected && *expected == *this;
}

std::optional<PveNpcMeleeChainStage> ObservePveUkWeaponsmithCleaveStage(Creature const& caster, Player const& recipient,
                                                                        PveNpcMeleeTakenStage input)
{
    auto const* info = sSpellMgr->GetSpellInfo(42724);
    if (!CurrentNativeCreature(caster) || caster.GetMapId() != 574 || caster.GetMap()->GetDifficulty() > 1 ||
        caster.GetEntry() != 24080 || !caster.GetSpawnId() || !info || info->SpellFamilyName != SPELLFAMILY_GENERIC ||
        info->DmgClass != SPELL_DAMAGE_CLASS_MELEE || info->SchoolMask != SPELL_SCHOOL_MASK_NORMAL ||
        info->Effects[0].Effect != SPELL_EFFECT_WEAPON_PERCENT_DAMAGE ||
        info->Effects[0].TargetA.GetTarget() != TARGET_UNIT_TARGET_ENEMY || info->Effects[0].TargetB.GetTarget() ||
        info->Effects[0].ChainTarget != 2 || info->Effects[0].DamageMultiplier != 1.0f || info->Effects[1].IsEffect() ||
        info->Effects[2].IsEffect() || info->HasAttribute(SPELL_ATTR0_CU_SHARE_DAMAGE))
        return std::nullopt;
    auto current = ObservePveNpcMeleeTakenStage(caster, recipient, *info, input.Input);
    if (!current || *current != input || !BoundedDamageStageAuras(recipient, SPELL_AURA_MOD_AOE_DAMAGE_AVOIDANCE) ||
        !BoundedDamageStageAuras(recipient, SPELL_AURA_MOD_CREATURE_AOE_DAMAGE_AVOIDANCE))
        return std::nullopt;
    auto all =
        recipient.GetTotalAuraMultiplierByMiscMask(SPELL_AURA_MOD_AOE_DAMAGE_AVOIDANCE, SPELL_SCHOOL_MASK_NORMAL);
    auto npc = recipient.GetTotalAuraMultiplierByMiscMask(SPELL_AURA_MOD_CREATURE_AOE_DAMAGE_AVOIDANCE,
                                                          SPELL_SCHOOL_MASK_NORMAL);
    return PreviewPveNpcMeleeChainStage({input.Minimum, input.Maximum}, all, npc);
}

std::optional<PveNpcWeaponPercentStage> PreviewPveNpcBasicMeleeWeaponRange(float minimum, float maximum)
{
    if (!std::isfinite(minimum) || !std::isfinite(maximum))
        return std::nullopt;
    minimum = std::max(0.0f, minimum);
    maximum = std::max(0.0f, maximum);
    if (minimum > maximum)
        std::swap(minimum, maximum);
    if (!FitsEffectAmount(maximum))
        return std::nullopt;
    return PveNpcWeaponPercentStage{static_cast<std::uint32_t>(minimum), static_cast<std::uint32_t>(maximum)};
}

std::optional<PveNpcMeleeTakenStage> ObservePveNpcBasicMeleeDamageStage(Creature const& caster, Player const& recipient)
{
    if (!CurrentNativeCreature(caster) || !caster.GetCreatureTemplate() ||
        caster.GetMeleeDamageSchoolMask(BASE_ATTACK) != SPELL_SCHOOL_MASK_NORMAL)
        return std::nullopt;
    auto raw = PreviewPveNpcBasicMeleeWeaponRange(caster.GetFloatValue(UNIT_FIELD_MINDAMAGE),
                                                  caster.GetFloatValue(UNIT_FIELD_MAXDAMAGE));
    if (!raw)
        return std::nullopt;
    auto done = ObserveNpcMeleeDoneStage(caster, recipient, nullptr, *raw);
    return done ? ObserveNpcMeleeTakenStage(caster, recipient, nullptr, *done) : std::nullopt;
}

std::optional<PveNpcArmorDamageStage> PreviewPveNpcArmorDamageStage(PveNpcWeaponPercentStage input,
                                                                    std::uint32_t attackerLevel, std::uint32_t armor,
                                                                    bool armorApplied)
{
    if (!attackerLevel || attackerLevel > 255 || input.Maximum < input.Minimum ||
        input.Maximum > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()))
        return std::nullopt;
    PveNpcArmorDamageStage result{input, attackerLevel, armor, armorApplied, input.Minimum, input.Maximum};
    if (armorApplied)
    {
        auto first = PreviewPveArmorReducedDamage(input.Minimum, attackerLevel, armor);
        auto last = PreviewPveArmorReducedDamage(input.Maximum, attackerLevel, armor);
        if (!first || !last || *last > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()))
            return std::nullopt;
        result.Minimum = *first;
        result.Maximum = *last;
    }
    return result;
}

bool PveNpcArmorDamageStage::IsConsistent() const
{
    auto expected = PreviewPveNpcArmorDamageStage(Input, AttackerLevel, Armor, ArmorApplied);
    return expected && *expected == *this;
}

std::optional<PveNpcArmorDamageStage> ObservePveNpcArmorDamageStage(Creature const& caster, Player const& recipient,
                                                                    PveNpcWeaponPercentStage input,
                                                                    SpellInfo const* info)
{
    if (!CurrentNativeCreature(caster) || !caster.GetCreatureTemplate() || !recipient.IsInWorld() ||
        recipient.IsDuringRemoveFromWorld() || recipient.GetMap() != caster.GetMap() ||
        !caster.InSamePhase(&recipient) || !recipient.IsAlive() || !recipient.GetHealth() ||
        !recipient.GetMaxHealth() || recipient.GetHealth() > recipient.GetMaxHealth() || recipient.GetCharmerGUID() ||
        recipient.GetTransport() || recipient.GetVehicle() || recipient.GetVehicleKit())
        return std::nullopt;
    if (info ? (!info->Id || sSpellMgr->GetSpellInfo(info->Id) != info ||
                info->SchoolMask != SPELL_SCHOOL_MASK_NORMAL || info->DmgClass != SPELL_DAMAGE_CLASS_MELEE)
             : caster.GetMeleeDamageSchoolMask(BASE_ATTACK) != SPELL_SCHOOL_MASK_NORMAL)
        return std::nullopt;
    bool applied = !info || (!info->HasAttribute(SPELL_ATTR4_IGNORE_DAMAGE_TAKEN_MODIFIERS) &&
                             Unit::IsDamageReducedByArmor(SPELL_SCHOOL_MASK_NORMAL, info));
    if (applied && (!caster.GetAuraEffectsByType(SPELL_AURA_MOD_TARGET_RESISTANCE).empty() ||
                    !caster.GetAuraEffectsByType(SPELL_AURA_MOD_ABILITY_IGNORE_TARGET_RESIST).empty()))
        return std::nullopt;
    return PreviewPveNpcArmorDamageStage(input, caster.GetLevel(), recipient.GetArmor(), applied);
}

std::optional<PveNpcPhysicalCriticalStage> PreviewPveNpcPhysicalCriticalStage(PveNpcPhysicalCriticalPath path,
                                                                              PveNpcWeaponPercentStage postArmor,
                                                                              float modifierPercent)
{
    if ((path != PveNpcPhysicalCriticalPath::BasicMelee && path != PveNpcPhysicalCriticalPath::MeleeSpell) ||
        postArmor.Maximum < postArmor.Minimum ||
        postArmor.Maximum > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max() / 2) ||
        !std::isfinite(modifierPercent) || (path == PveNpcPhysicalCriticalPath::BasicMelee && modifierPercent < 0) ||
        (modifierPercent < 0 &&
         postArmor.Maximum - postArmor.Minimum >= PveNpcPhysicalCriticalStage::MaximumNegativeRangeSamples))
        return std::nullopt;
    auto finish = [&](std::uint32_t amount) -> std::optional<std::uint32_t>
    {
        auto doubled = amount * 2u;
        // Native AddPct adds a separately truncated CalculatePct result, not a single final float product.
        float percent = static_cast<float>(doubled) * modifierPercent / 100.0f;
        if (!FitsEffectAmount(percent))
            return std::nullopt;
        auto increment = static_cast<std::int32_t>(percent);
        auto result = static_cast<std::int64_t>(doubled) + increment;
        if (result < 0 || result > std::numeric_limits<std::int32_t>::max())
            return std::nullopt;
        return static_cast<std::uint32_t>(result);
    };
    auto first = finish(postArmor.Minimum);
    auto last = finish(postArmor.Maximum);
    if (!first || !last)
        return std::nullopt;
    PveNpcPhysicalCriticalStage result{path, postArmor, modifierPercent, std::min(*first, *last),
                                       std::max(*first, *last)};
    // Signed cancellation with a separately truncated negative float increment is not generally
    // monotone. Check the entire bounded interval rather than trusting its endpoints.
    if (modifierPercent < 0)
        for (auto amount = postArmor.Minimum + 1; amount < postArmor.Maximum; ++amount)
        {
            auto value = finish(amount);
            if (!value)
                return std::nullopt;
            result.Minimum = std::min(result.Minimum, *value);
            result.Maximum = std::max(result.Maximum, *value);
        }
    return result;
}

bool PveNpcPhysicalCriticalStage::IsConsistent() const
{
    auto expected = PreviewPveNpcPhysicalCriticalStage(Path, Input, ModifierPercent);
    return expected && *expected == *this;
}

std::optional<PveNpcPhysicalCriticalStage> ObservePveNpcPhysicalCriticalStage(Creature const& caster,
                                                                              Player const& recipient,
                                                                              PveNpcWeaponPercentStage postArmor,
                                                                              SpellInfo const* info)
{
    if (!CurrentNativeCreature(caster) || !caster.GetCreatureTemplate() || !recipient.IsInWorld() ||
        recipient.IsDuringRemoveFromWorld() || recipient.GetMap() != caster.GetMap() ||
        !caster.InSamePhase(&recipient) || !recipient.IsAlive() || !recipient.GetHealth() ||
        !recipient.GetMaxHealth() || recipient.GetHealth() > recipient.GetMaxHealth() || recipient.GetCharmerGUID() ||
        recipient.GetTransport() || recipient.GetVehicle() || recipient.GetVehicleKit())
        return std::nullopt;
    if (info ? (!info->Id || sSpellMgr->GetSpellInfo(info->Id) != info ||
                (info->SpellFamilyName == SPELLFAMILY_HUNTER && (info->SpellFamilyFlags[2] & 0x00004000)) ||
                info->SchoolMask != SPELL_SCHOOL_MASK_NORMAL || info->DmgClass != SPELL_DAMAGE_CLASS_MELEE)
             : caster.GetMeleeDamageSchoolMask(BASE_ATTACK) != SPELL_SCHOOL_MASK_NORMAL)
        return std::nullopt;
    auto creatureType = static_cast<std::uint32_t>(recipient.GetCreatureType());
    if (!creatureType || creatureType > 31)
        return std::nullopt;
    auto mask = 1u << (creatureType - 1);
    std::int64_t budget = 0;
    if (!BoundedDamageStageAuras(recipient, SPELL_AURA_MOD_ATTACKER_MELEE_CRIT_DAMAGE, &budget) ||
        !BoundedDamageStageAuras(caster, SPELL_AURA_MOD_CRIT_PERCENT_VERSUS, &budget) ||
        !BoundedDamageStageAuras(caster, SPELL_AURA_MOD_CRIT_DAMAGE_BONUS, info ? &budget : nullptr))
        return std::nullopt;
    float modifier = recipient.GetTotalAuraModifier(SPELL_AURA_MOD_ATTACKER_MELEE_CRIT_DAMAGE);
    if (info)
        modifier += caster.GetTotalAuraModifierByMiscMask(SPELL_AURA_MOD_CRIT_DAMAGE_BONUS, SPELL_SCHOOL_MASK_NORMAL);
    else
        modifier +=
            (caster.GetTotalAuraMultiplierByMiscMask(SPELL_AURA_MOD_CRIT_DAMAGE_BONUS, SPELL_SCHOOL_MASK_NORMAL) -
             1.0f) *
            100.0f;
    modifier += caster.GetTotalAuraModifierByMiscMask(SPELL_AURA_MOD_CRIT_PERCENT_VERSUS, mask);
    return PreviewPveNpcPhysicalCriticalStage(
        info ? PveNpcPhysicalCriticalPath::MeleeSpell : PveNpcPhysicalCriticalPath::BasicMelee, postArmor, modifier);
}

std::optional<PveNpcPhysicalCriticalChance> PreviewPveNpcPhysicalCriticalChance(PveNpcPhysicalCriticalPath path,
                                                                                float nativeRawPercent, bool sitting,
                                                                                bool noWhiteCrit, bool crushing)
{
    if (!std::isfinite(nativeRawPercent) ||
        std::abs(static_cast<double>(nativeRawPercent)) >
            static_cast<double>(std::numeric_limits<std::int32_t>::max()) / 100.0 ||
        (path != PveNpcPhysicalCriticalPath::BasicMelee && path != PveNpcPhysicalCriticalPath::MeleeSpell) ||
        (path == PveNpcPhysicalCriticalPath::BasicMelee && nativeRawPercent < 0) ||
        (path == PveNpcPhysicalCriticalPath::MeleeSpell && (noWhiteCrit || crushing)))
        return std::nullopt;
    float nativeRoll = nativeRawPercent * 100.0f;
    if (!std::isfinite(nativeRoll) || static_cast<double>(nativeRoll) > std::numeric_limits<std::int32_t>::max() ||
        static_cast<double>(nativeRoll) < std::numeric_limits<std::int32_t>::min())
        return std::nullopt;
    float upper = std::clamp(nativeRawPercent, 0.0f, 100.0f);
    if (path == PveNpcPhysicalCriticalPath::BasicMelee)
        upper = sitting ? 100.0f : noWhiteCrit ? 0.0f : upper;
    return PveNpcPhysicalCriticalChance{path, nativeRawPercent, upper, sitting, noWhiteCrit, crushing};
}

bool PveNpcPhysicalCriticalChance::IsConsistent() const
{
    auto expected = PreviewPveNpcPhysicalCriticalChance(Path, NativeRawPercent, RecipientSittingOrSleeping,
                                                        WhiteCriticalDisabled, CrushingPossible);
    return expected && *expected == *this;
}

std::optional<PveNpcPhysicalCriticalChance> ObservePveNpcPhysicalCriticalChance(Creature const& caster,
                                                                                Player const& recipient,
                                                                                SpellInfo const* info)
{
    auto clazz = recipient.getClass();
    if (!CurrentNativeCreature(caster) || !caster.GetCreatureTemplate() || !recipient.IsInWorld() ||
        recipient.IsDuringRemoveFromWorld() || recipient.GetMap() != caster.GetMap() ||
        !caster.InSamePhase(&recipient) || !recipient.IsAlive() || !recipient.GetHealth() ||
        !recipient.GetMaxHealth() || recipient.GetHealth() > recipient.GetMaxHealth() || !recipient.GetLevel() ||
        !clazz || clazz >= MAX_CLASSES || !(CLASSMASK_ALL_PLAYABLE & (1u << (clazz - 1))) ||
        recipient.GetCharmerGUID() || recipient.GetTransport() || recipient.GetVehicle() || recipient.GetVehicleKit())
        return std::nullopt;
    if (info ? (!info->Id || sSpellMgr->GetSpellInfo(info->Id) != info ||
                info->SchoolMask != SPELL_SCHOOL_MASK_NORMAL || info->DmgClass != SPELL_DAMAGE_CLASS_MELEE ||
                (info->SpellFamilyName != SPELLFAMILY_GENERIC && info->SpellFamilyName != SPELLFAMILY_WARRIOR) ||
                (info->SpellFamilyName == SPELLFAMILY_WARRIOR && (info->SpellFamilyFlags[1] & 0x100)))
             : caster.GetMeleeDamageSchoolMask(BASE_ATTACK) != SPELL_SCHOOL_MASK_NORMAL)
        return std::nullopt;
    auto rating = [&](CombatRating type) -> std::optional<float>
    {
        auto level = std::min<std::uint32_t>(recipient.GetLevel(), GT_MAX_LEVEL);
        auto ratingIndex = static_cast<std::uint32_t>(type);
        auto const* divisor =
            sGtCombatRatingsStore.LookupEntry(ratingIndex * static_cast<std::uint32_t>(GT_MAX_LEVEL) + level - 1);
        auto const* scalar = sGtOCTClassCombatRatingScalarStore.LookupEntry(
            (clazz - 1) * static_cast<std::uint32_t>(GT_MAX_RATING) + ratingIndex + 1);
        float multiplier = 1.0f;
        if (divisor && scalar)
        {
            if (!std::isfinite(divisor->ratio) || divisor->ratio <= 0 || !std::isfinite(scalar->ratio) ||
                scalar->ratio < 0)
                return std::nullopt;
            multiplier = scalar->ratio / divisor->ratio;
        }
        float value =
            static_cast<float>(recipient.GetUInt32Value(static_cast<uint16>(PLAYER_FIELD_COMBAT_RATING_1) + type)) *
            multiplier;
        if (!std::isfinite(multiplier) || multiplier < 0 || !std::isfinite(value) || value < 0)
            return std::nullopt;
        return value;
    };
    auto defenseBonus = rating(CR_DEFENSE_SKILL);
    auto resilience = rating(CR_CRIT_TAKEN_MELEE);
    if (!defenseBonus || !resilience || static_cast<double>(*defenseBonus) > std::numeric_limits<std::uint32_t>::max())
        return std::nullopt;
    std::uint64_t defense = static_cast<std::uint32_t>(*defenseBonus);
    defense += recipient.GetSkillValue(SKILL_DEFENSE);
    if (defense > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()))
        return std::nullopt;
    std::int64_t budget = 0;
    for (auto type : {SPELL_AURA_MOD_WEAPON_CRIT_PERCENT, SPELL_AURA_MOD_CRIT_PCT})
        if (!BoundedDamageStageAuras(caster, type, &budget))
            return std::nullopt;
    for (auto type : {SPELL_AURA_MOD_ATTACKER_MELEE_CRIT_CHANCE, SPELL_AURA_MOD_CRIT_CHANCE_FOR_CASTER,
                      SPELL_AURA_MOD_ATTACKER_SPELL_AND_WEAPON_CRIT_CHANCE})
        if (!BoundedDamageStageAuras(recipient, type, &budget))
            return std::nullopt;

    bool sitting = recipient.IsSitState() || recipient.getStandState() == UNIT_STAND_STATE_SLEEP;
    if (info)
    {
        float done = caster.SpellDoneCritChance(&recipient, info, info->GetSchoolMask(), BASE_ATTACK, false);
        float raw = recipient.SpellTakenCritChance(&caster, info, info->GetSchoolMask(), done, BASE_ATTACK, false);
        return PreviewPveNpcPhysicalCriticalChance(PveNpcPhysicalCriticalPath::MeleeSpell, raw, sitting, false, false);
    }
    std::uint32_t attackerSkill = caster.GetMaxSkillValueForLevel(&recipient);
    std::uint32_t victimMaxSkill = static_cast<Unit const&>(recipient).GetMaxSkillValueForLevel(&caster);
    if (attackerSkill > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()) ||
        victimMaxSkill > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()))
        return std::nullopt;
    bool crushing =
        static_cast<std::uint32_t>(caster.getLevelForTarget(&recipient)) >=
            static_cast<std::uint32_t>(recipient.getLevelForTarget(&caster)) + 4u &&
        !caster.GetCreatureTemplate()->HasFlagsExtra(CREATURE_FLAG_EXTRA_NO_CRUSHING_BLOWS) &&
        static_cast<std::int64_t>(attackerSkill) - std::min(static_cast<std::uint32_t>(defense), victimMaxSkill) >= 15;
    float raw = caster.GetUnitCriticalChance(BASE_ATTACK, &recipient);
    return PreviewPveNpcPhysicalCriticalChance(PveNpcPhysicalCriticalPath::BasicMelee, raw, sitting,
                                               caster.GetCreatureTemplate()->HasFlagsExtra(CREATURE_FLAG_EXTRA_NO_CRIT),
                                               crushing);
}

std::optional<PveNpcSpellInput> ObservePveNpcSpellInput(Creature const& caster, SpellInfo const& info)
{
    static_assert(MAX_SPELL_EFFECTS == 3);
    if (!CurrentNativeCreature(caster) || !info.Id || sSpellMgr->GetSpellInfo(info.Id) != &info || !info.SchoolMask ||
        (info.SchoolMask & ~127u) || info.DmgClass > SPELL_DAMAGE_CLASS_RANGED ||
        info.MaxLevel > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()) ||
        info.BaseLevel > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()) ||
        info.SpellLevel > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()))
        return std::nullopt;
    PveNpcSpellInput result;
    result.Spell = info.Id;
    result.SchoolMask = info.SchoolMask;
    result.DamageClass = info.DmgClass;
    if (info.SchoolMask == SPELL_SCHOOL_MASK_NORMAL && info.DmgClass == SPELL_DAMAGE_CLASS_MELEE)
        result.ArmorApplies = !info.HasAttribute(SPELL_ATTR4_IGNORE_DAMAGE_TAKEN_MODIFIERS) &&
                              Unit::IsDamageReducedByArmor(SPELL_SCHOOL_MASK_NORMAL, &info);
    bool any = false;
    for (std::uint8_t index = 0; index < MAX_SPELL_EFFECTS; ++index)
    {
        auto const& effect = info.Effects[index];
        if (!effect.IsEffect())
            continue;
        any = true;
        if (!std::isfinite(effect.RealPointsPerLevel) || !std::isfinite(effect.PointsPerComboPoint))
            return std::nullopt;
        if (info.SpellLevel && info.SpellLevel != caster.GetLevel() && effect.RealPointsPerLevel == 0.0f &&
            info.HasAttribute(SPELL_ATTR0_SCALES_WITH_CREATURE_LEVEL))
        {
            bool scaled = false;
            switch (effect.Effect)
            {
                case SPELL_EFFECT_SCHOOL_DAMAGE:
                case SPELL_EFFECT_DUMMY:
                case SPELL_EFFECT_POWER_DRAIN:
                case SPELL_EFFECT_HEALTH_LEECH:
                case SPELL_EFFECT_HEAL:
                case SPELL_EFFECT_WEAPON_DAMAGE:
                case SPELL_EFFECT_POWER_BURN:
                case SPELL_EFFECT_SCRIPT_EFFECT:
                case SPELL_EFFECT_NORMALIZED_WEAPON_DMG:
                case SPELL_EFFECT_FORCE_CAST_WITH_VALUE:
                case SPELL_EFFECT_TRIGGER_SPELL_WITH_VALUE:
                case SPELL_EFFECT_TRIGGER_MISSILE_SPELL_WITH_VALUE:
                    scaled = true;
                    break;
                default:
                    break;
            }
            switch (effect.ApplyAuraName)
            {
                case SPELL_AURA_PERIODIC_DAMAGE:
                case SPELL_AURA_DUMMY:
                case SPELL_AURA_PERIODIC_HEAL:
                case SPELL_AURA_DAMAGE_SHIELD:
                case SPELL_AURA_PROC_TRIGGER_DAMAGE:
                case SPELL_AURA_PERIODIC_LEECH:
                case SPELL_AURA_PERIODIC_MANA_LEECH:
                case SPELL_AURA_SCHOOL_ABSORB:
                case SPELL_AURA_PERIODIC_TRIGGER_SPELL_WITH_VALUE:
                    scaled = true;
                    break;
                default:
                    break;
            }
            if (auto const* trigger = sSpellMgr->GetSpellInfo(effect.TriggerSpell))
                if (trigger->HasAttribute(SPELL_ATTR0_SCALES_WITH_CREATURE_LEVEL))
                    scaled = false;
            // Native weapon-percent effects do not use this ratio. Required class/expansion ratios remain unknown.
            if (scaled)
                return std::nullopt;
        }
        std::int64_t base = effect.BasePoints;
        if (effect.RealPointsPerLevel != 0.0f)
        {
            auto level = static_cast<std::int32_t>(caster.GetLevel());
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
        auto first = base + (effect.DieSides ? std::min(1, effect.DieSides) : 0);
        auto last = base + (effect.DieSides ? std::max(1, effect.DieSides) : 0);
        if (!FitsEffectAmount(static_cast<double>(first)) || !FitsEffectAmount(static_cast<double>(last)) ||
            !FitsEffectAmount(static_cast<float>(first)) || !FitsEffectAmount(static_cast<float>(last)))
            return std::nullopt;
        result.Effects[index] = SupportEffectBaseRange{effect.Effect,
                                                       effect.ApplyAuraName,
                                                       effect.Amplitude,
                                                       effect.TriggerSpell,
                                                       effect.MiscValue,
                                                       static_cast<std::int32_t>(static_cast<float>(first)),
                                                       static_cast<std::int32_t>(static_cast<float>(last)),
                                                       0};
    }
    bool ordinaryFamily =
        (info.SpellFamilyName == SPELLFAMILY_GENERIC &&
         std::find(TargetDiseaseWeaponSpells.begin(), TargetDiseaseWeaponSpells.end(), info.Id) ==
             TargetDiseaseWeaponSpells.end()) ||
        (info.SpellFamilyName == SPELLFAMILY_WARRIOR && !(info.SpellFamilyFlags[1] & WarriorDevastateFamilyMask));
    if (any && ordinaryFamily && info.DmgClass == SPELL_DAMAGE_CLASS_MELEE &&
        info.SchoolMask == SPELL_SCHOOL_MASK_NORMAL && !info.HasAttribute(SPELL_ATTR3_REQUIRES_OFF_HAND_WEAPON))
        for (std::uint8_t index = 0; index < MAX_SPELL_EFFECTS; ++index)
            if (result.Effects[index] && result.Effects[index]->Effect == SPELL_EFFECT_WEAPON_PERCENT_DAMAGE &&
                std::all_of(result.Effects.begin(), result.Effects.end(),
                            [&](auto const& effect) { return !effect || &effect == &result.Effects[index]; }))
                result.WeaponPercentStage =
                    PreviewPveNpcWeaponPercentStage(caster.GetFloatValue(UNIT_FIELD_MINDAMAGE),
                                                    caster.GetFloatValue(UNIT_FIELD_MAXDAMAGE), *result.Effects[index]);
    if (ordinaryFamily && info.Id == 22427 && info.DmgClass == SPELL_DAMAGE_CLASS_MELEE &&
        info.SchoolMask == SPELL_SCHOOL_MASK_NORMAL && !info.HasAttribute(SPELL_ATTR3_REQUIRES_OFF_HAND_WEAPON) &&
        result.Effects[0] && result.Effects[0]->Effect == SPELL_EFFECT_WEAPON_DAMAGE && !result.Effects[0]->Aura &&
        !result.Effects[0]->BasePeriod && !result.Effects[0]->TriggerSpell && !result.Effects[0]->ComboPoints &&
        !result.Effects[0]->Minimum && !result.Effects[0]->Maximum && result.Effects[1] &&
        result.Effects[1]->Effect == SPELL_EFFECT_APPLY_AURA && result.Effects[1]->Aura == SPELL_AURA_MOD_STUN &&
        !result.Effects[1]->BasePeriod && !result.Effects[1]->TriggerSpell && !result.Effects[2])
        result.ZeroBonusWeaponStage = PreviewPveNpcZeroBonusWeaponStage(caster.GetFloatValue(UNIT_FIELD_MINDAMAGE),
                                                                        caster.GetFloatValue(UNIT_FIELD_MAXDAMAGE));
    return any ? std::optional{result} : std::nullopt;
}

namespace
{
std::optional<PveNpcDirectSpellDamageStage> ObserveNpcDirectSpellBonusStage(Creature& caster, Player& recipient,
                                                                            SpellInfo const& info, std::uint8_t effect,
                                                                            std::uint32_t expectedSchool)
{
    auto input = ObservePveNpcSpellInput(caster, info);
    if (!input || !caster.GetCreatureTemplate() || effect >= MAX_SPELL_EFFECTS || !input->Effects[effect] ||
        input->Effects[effect]->Effect != SPELL_EFFECT_SCHOOL_DAMAGE || info.SpellFamilyName != SPELLFAMILY_GENERIC ||
        info.SchoolMask != expectedSchool || !recipient.IsInWorld() || recipient.IsDuringRemoveFromWorld() ||
        recipient.GetMap() != caster.GetMap() || !caster.InSamePhase(&recipient) || !recipient.IsAlive() ||
        !recipient.GetHealth() || !recipient.GetMaxHealth() || recipient.GetHealth() > recipient.GetMaxHealth() ||
        recipient.GetCharmerGUID() || recipient.GetTransport() || recipient.GetVehicle() || recipient.GetVehicleKit() ||
        !recipient.GetAuraEffectsByType(SPELL_AURA_MOD_DAMAGE_TAKEN).empty() || info.Mechanic >= 64)
        return std::nullopt;
    for (auto const& spellEffect : info.Effects)
        if (spellEffect.IsEffect() && static_cast<std::uint32_t>(spellEffect.Mechanic) >= 64)
            return std::nullopt;
    auto creatureType = static_cast<std::uint32_t>(recipient.GetCreatureType());
    if (!creatureType || creatureType >= 32)
        return std::nullopt;
    auto const& base = *input->Effects[effect];
    if (base.Minimum < 0 || base.Maximum < base.Minimum)
        return std::nullopt;
    // Absolute products bound every native intermediate; no cancellation or future aura state is credited.
    auto multiplyAuras = [&](Unit const& owner, AuraType type, double& bound, std::int32_t minimumMisc = 0,
                             std::int32_t maximumMisc = -1)
    {
        if (!BoundedDamageStageAuras(owner, type, nullptr, minimumMisc, maximumMisc))
            return false;
        for (auto const* aura : owner.GetAuraEffectsByType(type))
        {
            bound *= 1.0 + std::abs(static_cast<double>(aura->GetAmount())) / 100.0;
            if (!std::isfinite(bound) || bound > std::numeric_limits<std::int32_t>::max())
                return false;
        }
        return true;
    };
    double doneBound = 1.0;
    if (!info.HasAttribute(SPELL_ATTR3_IGNORE_CASTER_MODIFIERS))
    {
        if (!caster.GetAuraEffectsByType(SPELL_AURA_MOD_DAMAGE_DONE).empty() ||
            !caster.GetAuraEffectsByType(SPELL_AURA_MOD_FLAT_SPELL_DAMAGE_VERSUS).empty() ||
            !caster.GetAuraEffectsByType(SPELL_AURA_OVERRIDE_CLASS_SCRIPTS).empty() ||
            !multiplyAuras(caster, SPELL_AURA_MOD_DAMAGE_PERCENT_DONE, doneBound) ||
            !multiplyAuras(caster, SPELL_AURA_MOD_DAMAGE_DONE_VERSUS, doneBound) ||
            !multiplyAuras(caster, SPELL_AURA_MOD_DAMAGE_DONE_VERSUS_AURASTATE, doneBound, 1,
                           AURA_STATE_HEALTH_ABOVE_75_PERCENT))
            return std::nullopt;
        if (auto const* bonus = sSpellMgr->GetSpellBonusData(info.Id);
            bonus && (!std::isfinite(bonus->ap_bonus) || bonus->ap_bonus > 0))
            return std::nullopt;
        auto rank = caster.GetSpellDamageMod(caster.GetCreatureTemplate()->rank);
        if (!std::isfinite(rank))
            return std::nullopt;
        doneBound *= std::abs(static_cast<double>(rank));
    }
    double takenBound = 1.0, bypassBound = 1.0;
    if (!multiplyAuras(recipient, SPELL_AURA_MOD_DAMAGE_PERCENT_TAKEN, takenBound) ||
        !multiplyAuras(recipient, SPELL_AURA_MOD_DAMAGE_FROM_CASTER, takenBound) ||
        !multiplyAuras(recipient, SPELL_AURA_MOD_MECHANIC_DAMAGE_TAKEN_PERCENT, takenBound, 0, 63) ||
        !BoundedDamageStageAuras(recipient, SPELL_AURA_DUMMY) ||
        !multiplyAuras(caster, SPELL_AURA_MOD_IGNORE_TARGET_RESIST_MODIFIERS, bypassBound))
        return std::nullopt;
    // Native Cheat Death reads player resilience. That independent rating stage is not supplied here.
    for (auto const* aura : recipient.GetAuraEffectsByType(SPELL_AURA_DUMMY))
        if (aura->GetSpellInfo()->SpellIconID == 2109)
            return std::nullopt;
    if (!caster.GetAuraEffectsByType(SPELL_AURA_MOD_IGNORE_TARGET_RESIST_MODIFIERS).empty())
        takenBound = 1.0 + (1.0 + takenBound) * bypassBound;
    // Twofold headroom covers float rounding over the bounded native aura loops before either uint cast.
    double maximum = static_cast<double>(base.Maximum) * 2.0 * doneBound * std::max(takenBound, 1.0);
    if (!std::isfinite(doneBound) || !std::isfinite(maximum) || maximum > std::numeric_limits<std::int32_t>::max())
        return std::nullopt;
    PveNpcDirectSpellDamageStage result;
    result.Spell = info.Id;
    result.Effect = effect;
    result.Base = base;
    for (auto amount : {static_cast<std::uint32_t>(base.Minimum), static_cast<std::uint32_t>(base.Maximum)})
    {
        auto done = caster.SpellDamageBonusDone(&recipient, &info, amount, SPELL_DIRECT_DAMAGE, effect);
        auto taken = recipient.SpellDamageBonusTaken(&caster, &info, done, SPELL_DIRECT_DAMAGE);
        std::size_t index = amount == static_cast<std::uint32_t>(base.Minimum) ? 0 : 1;
        result.Done[index] = done;
        result.Taken[index] = taken;
    }
    if (base.Minimum == base.Maximum)
    {
        result.Done[1] = result.Done[0];
        result.Taken[1] = result.Taken[0];
    }
    std::sort(result.Done.begin(), result.Done.end());
    std::sort(result.Taken.begin(), result.Taken.end());
    return result;
}

}  // namespace

std::optional<PveNpcDirectSpellDamageStage> ObservePveNpcDirectSpellDamageStage(Creature& caster, Player& recipient,
                                                                                SpellInfo const& info,
                                                                                std::uint8_t effect)
{
    return ObserveNpcDirectSpellBonusStage(caster, recipient, info, effect, SPELL_SCHOOL_MASK_NORMAL);
}

std::optional<PveNpcDirectSpellDamageStage> ObservePveUkPrinceBolt(Creature& boss, Player& tank)
{
    if (!IsPveUkPrinceSource(boss, tank.GetPhaseMask()))
        return std::nullopt;
    bool const heroic = boss.GetMap()->IsHeroic();
    auto const spell = sSpellMgr->GetSpellIdForDifficulty(43667, &boss);
    auto const* info = sSpellMgr->GetSpellInfo(spell);
    if (!info || spell != (heroic ? 59389u : 43667u) || info->DmgClass != SPELL_DAMAGE_CLASS_MAGIC ||
        info->Effects[0].TargetA.GetTarget() != TARGET_UNIT_TARGET_ENEMY ||
        info->Effects[0].BasePoints != (heroic ? 5949 : 2974) || info->Effects[0].DieSides != (heroic ? 2101 : 1051))
        return std::nullopt;
    return ObserveNpcDirectSpellBonusStage(boss, tank, *info, EFFECT_0, SPELL_SCHOOL_MASK_SHADOW);
}

std::optional<PveNpcFireSpellDamageStage> ObservePveNpcFireSpellDamageStage(Creature& caster, Player& recipient,
                                                                            SpellInfo const& info, std::uint8_t effect)
{
    if (info.DmgClass != SPELL_DAMAGE_CLASS_NONE && info.DmgClass != SPELL_DAMAGE_CLASS_MAGIC)
        return std::nullopt;
    auto bonus = ObserveNpcDirectSpellBonusStage(caster, recipient, info, effect, SPELL_SCHOOL_MASK_FIRE);
    return bonus ? std::optional{PveNpcFireSpellDamageStage{*bonus}} : std::nullopt;
}

std::optional<PveNpcSimpleProcAuraInput> ObservePveNpcSimpleProcAuraInput(Creature const& caster,
                                                                          std::uint32_t auraSpell)
{
    if (!CurrentNativeCreature(caster) || !caster.GetCreatureTemplate() || !auraSpell ||
        caster.GetAppliedAuras().size() > 256)
        return std::nullopt;
    auto const* aura = caster.GetAura(auraSpell, caster.GetGUID());
    auto const* info = sSpellMgr->GetSpellInfo(auraSpell);
    auto const* rule = sSpellMgr->GetSpellProcEntry(auraSpell);
    if (!aura || aura->IsRemoved() || aura->GetOwner() != &caster || aura->GetCasterGUID() != caster.GetGUID() ||
        !info || aura->GetSpellInfo() != info || !rule || !rule->ProcFlags || rule->Charges || aura->IsUsingCharges() ||
        aura->GetCharges() || aura->GetStackAmount() != 1 || info->StackAmount > 1 || !aura->IsPermanent() ||
        aura->GetDuration() != -1 || aura->GetEffectMask() != 1 || info->Effects[0].Effect != SPELL_EFFECT_APPLY_AURA ||
        info->Effects[0].ApplyAuraName != SPELL_AURA_PROC_TRIGGER_SPELL || !info->Effects[0].TriggerSpell ||
        info->Effects[0].Amplitude || info->Effects[1].IsEffect() || info->Effects[2].IsEffect())
        return std::nullopt;
    auto const* trigger = sSpellMgr->GetSpellInfo(info->Effects[0].TriggerSpell);
    auto const* application = aura->GetApplicationOfTarget(caster.GetGUID());
    auto const* effect = aura->GetEffect(EFFECT_0);
    if (!trigger || !application || application->GetBase() != aura || application->GetTarget() != &caster ||
        application->GetEffectMask() != 1 || !effect || effect->GetBase() != aura || effect->IsPeriodic() ||
        effect->GetAuraType() != SPELL_AURA_PROC_TRIGGER_SPELL || !std::isfinite(rule->Chance) || rule->Chance < 0.0f ||
        rule->Chance > 100.0f || !std::isfinite(rule->ProcsPerMinute) || rule->ProcsPerMinute < 0.0f ||
        rule->ProcsPerMinute > 65535.0f || rule->Cooldown.count() < 0 ||
        static_cast<std::uint64_t>(rule->Cooldown.count()) > std::numeric_limits<std::uint32_t>::max())
        return std::nullopt;
    for (auto spell : {info->Id, trigger->Id})
    {
        auto scripts = sObjectMgr->GetSpellScriptsBounds(spell);
        if (scripts.first != scripts.second)
            return std::nullopt;
    }
    PveNpcSimpleProcAuraInput result;
    result.Caster = caster.GetGUID().GetRawValue();
    result.AuraSpell = info->Id;
    result.ConfiguredTriggerSpell = trigger->Id;
    result.SchoolMask = rule->SchoolMask;
    result.SpellFamilyName = rule->SpellFamilyName;
    for (std::size_t index = 0; index < result.SpellFamilyMask.size(); ++index)
        result.SpellFamilyMask[index] = rule->SpellFamilyMask[index];
    result.ProcFlags = rule->ProcFlags;
    result.SpellTypeMask = rule->SpellTypeMask;
    result.SpellPhaseMask = rule->SpellPhaseMask;
    result.HitMask = rule->HitMask;
    result.AttributesMask = rule->AttributesMask;
    result.DisableEffectsMask = rule->DisableEffectsMask;
    result.Chance = rule->Chance;
    result.ProcsPerMinute = rule->ProcsPerMinute;
    result.ConfiguredCooldownMs = static_cast<std::uint32_t>(rule->Cooldown.count());
    result.CanProcFromTriggered = info->HasAttribute(SPELL_ATTR3_CAN_PROC_FROM_PROCS);
    return result;
}

namespace
{
std::optional<PveNpcScheduledCast> ObserveNpcScheduledVictimCast(Creature& caster, SmartScriptHolder const& event)
{
    constexpr auto allowedFlags = SMART_EVENT_FLAG_NOT_REPEATABLE | SMART_EVENT_FLAG_DIFFICULTY_ALL;
    bool source = (event.entryOrGuid > 0 && static_cast<std::uint32_t>(event.entryOrGuid) == caster.GetEntry()) ||
                  (event.entryOrGuid < 0 && -static_cast<std::int64_t>(event.entryOrGuid) == caster.GetSpawnId());
    if (!source || event.source_type != SMART_SCRIPT_TYPE_CREATURE || event.link ||
        event.event.type != SMART_EVENT_UPDATE_IC || event.event.event_phase_mask || !event.event.event_chance ||
        event.event.event_chance > 100 || (event.event.event_flags & ~allowedFlags) ||
        event.action.type != SMART_ACTION_CAST || event.target.type != SMART_TARGET_VICTIM ||
        event.action.cast.triggerFlags || event.action.cast.targetsLimit || event.action.raw.param5 ||
        event.action.raw.param6 || (event.action.cast.castFlags & ~SMARTCAST_INTERRUPT_PREVIOUS) ||
        event.target.raw.param1 || event.target.raw.param2 || event.target.raw.param3 || event.target.raw.param4 ||
        event.target.x || event.target.y || event.target.z || event.target.o)
        return std::nullopt;
    auto difficultyFlags = event.event.event_flags & SMART_EVENT_FLAG_DIFFICULTY_ALL;
    if (difficultyFlags && (!caster.GetMap()->IsDungeon() || caster.GetMap()->GetSpawnMode() > 3 ||
                            !(difficultyFlags & (1u << (caster.GetMap()->GetSpawnMode() + 1)))))
        return std::nullopt;
    auto const* info = sSpellMgr->GetSpellInfo(event.action.cast.spell);
    auto input = info ? ObservePveNpcSpellInput(caster, *info) : std::nullopt;
    if (!input)
        return std::nullopt;
    PveNpcScheduledCast fact;
    fact.Event = event.event_id;
    fact.Input = std::move(*input);
    fact.InitialMinimumMs = event.event.minMaxRepeat.min;
    fact.InitialMaximumMs = event.event.minMaxRepeat.max;
    fact.RepeatMinimumMs = event.event.minMaxRepeat.repeatMin;
    fact.RepeatMaximumMs = event.event.minMaxRepeat.repeatMax;
    fact.RemainingMs = event.timer;
    fact.ChancePercent = event.event.event_chance;
    fact.CastFlags = event.action.cast.castFlags;
    fact.OneShot = event.event.event_flags & SMART_EVENT_FLAG_NOT_REPEATABLE;
    fact.AlreadyProcessed = event.runOnce;
    if (!CountPveNpcScheduledCastOpportunities(fact, 0))
        return std::nullopt;
    return fact;
}
}  // namespace

std::optional<std::vector<PveNpcScheduledCast>> ObservePveNpcScheduledCasts(Creature& caster, std::uint32_t phase)
{
    if (!CurrentNativeCreature(caster) || !phase || !(caster.GetPhaseMask() & phase) || !caster.IsAIEnabled)
        return std::nullopt;
    auto* ai = dynamic_cast<SmartAI*>(caster.AI());
    auto const* script = ai ? ai->GetScript() : nullptr;
    if (!script || script->GetEvents().size() > 128)
        return std::nullopt;
    std::vector<PveNpcScheduledCast> result;
    std::set<std::uint32_t> ids;
    for (auto const& event : script->GetEvents())
    {
        if (!ids.insert(event.event_id).second)
            return std::nullopt;
        auto fact = ObserveNpcScheduledVictimCast(caster, event);
        if (!fact)
            return std::nullopt;
        result.push_back(std::move(*fact));
    }
    return result;
}

std::optional<PveUkMetalworkerCombatEvents> ObservePveUkMetalworkerCombatEvents(Creature& caster, std::uint32_t phase)
{
    if (!CurrentNativeCreature(caster) || caster.GetMapId() != 574 || caster.GetEntry() != 24078 ||
        !caster.GetSpawnId() || !caster.GetCreatureTemplate() || caster.GetAIName() != "SmartAI" ||
        !caster.IsAIEnabled || !phase || !(caster.GetPhaseMask() & phase) || !caster.GetMap()->IsDungeon() ||
        caster.GetMap()->GetSpawnMode() > 1)
        return std::nullopt;
    auto* ai = dynamic_cast<SmartAI*>(caster.AI());
    auto const* script = ai ? ai->GetScript() : nullptr;
    if (!script || script->GetEvents().size() != 3)
        return std::nullopt;
    PveUkMetalworkerCombatEvents result;
    bool sunder = false, enrage = false, talk = false;
    std::set<std::uint32_t> ids;
    constexpr auto allowedFlags = SMART_EVENT_FLAG_NOT_REPEATABLE | SMART_EVENT_FLAG_DIFFICULTY_ALL;
    for (auto const& event : script->GetEvents())
    {
        bool source = (event.entryOrGuid > 0 && static_cast<std::uint32_t>(event.entryOrGuid) == caster.GetEntry()) ||
                      (event.entryOrGuid < 0 && -static_cast<std::int64_t>(event.entryOrGuid) == caster.GetSpawnId());
        auto difficultyFlags = event.event.event_flags & SMART_EVENT_FLAG_DIFFICULTY_ALL;
        if (!source || event.source_type != SMART_SCRIPT_TYPE_CREATURE || !ids.insert(event.event_id).second ||
            event.event.event_phase_mask || !event.event.event_chance || event.event.event_chance > 100 ||
            (event.event.event_flags & ~allowedFlags) ||
            (difficultyFlags && !(difficultyFlags & (1u << (caster.GetMap()->GetSpawnMode() + 1)))) ||
            event.event.minMaxRepeat.rangeMin || event.event.minMaxRepeat.rangeMax || event.target.raw.param1 ||
            event.target.raw.param2 || event.target.raw.param3 || event.target.raw.param4 || event.target.x ||
            event.target.y || event.target.z || event.target.o)
            return std::nullopt;
        if (event.event.type == SMART_EVENT_UPDATE_IC)
        {
            auto current = ObserveNpcScheduledVictimCast(caster, event);
            auto spell = caster.GetMap()->GetSpawnMode() ? 59608u : 15572u;
            if (sunder || !current || current->Input.Spell != spell || current->OneShot)
                return std::nullopt;
            result.Sunder = std::move(*current);
            sunder = true;
        }
        else if (event.event.type == SMART_EVENT_HEALTH_PCT)
        {
            if (enrage || !event.link || event.action.type != SMART_ACTION_CAST || event.action.cast.spell != 8599 ||
                event.target.type != SMART_TARGET_SELF ||
                !(event.event.event_flags & SMART_EVENT_FLAG_NOT_REPEATABLE) ||
                event.event.minMaxRepeat.min > event.event.minMaxRepeat.max || event.event.minMaxRepeat.max > 100 ||
                event.event.minMaxRepeat.repeatMin || event.event.minMaxRepeat.repeatMax ||
                event.action.cast.triggerFlags || event.action.cast.targetsLimit || event.action.raw.param5 ||
                event.action.raw.param6 || (event.action.cast.castFlags & ~SMARTCAST_INTERRUPT_PREVIOUS))
                return std::nullopt;
            auto const* info = sSpellMgr->GetSpellInfo(8599);
            auto input = info ? ObservePveNpcSpellInput(caster, *info) : std::nullopt;
            if (!input)
                return std::nullopt;
            result.Enrage = {event.event_id,
                             std::move(*input),
                             event.event.minMaxRepeat.min,
                             event.event.minMaxRepeat.max,
                             event.event.event_chance,
                             event.action.cast.castFlags,
                             event.link,
                             event.runOnce};
            enrage = true;
        }
        else if (event.event.type == SMART_EVENT_LINK)
        {
            if (talk || !event.event_id || event.link || event.event.event_flags || event.event.event_chance != 100 ||
                event.event.minMaxRepeat.min || event.event.minMaxRepeat.max || event.event.minMaxRepeat.repeatMin ||
                event.event.minMaxRepeat.repeatMax || event.action.type != SMART_ACTION_TALK ||
                event.target.type != SMART_TARGET_SELF || event.action.raw.param1 || event.action.raw.param2 ||
                event.action.raw.param3 || event.action.raw.param4 || event.action.raw.param5 ||
                event.action.raw.param6)
                return std::nullopt;
            result.EnrageTalkEvent = event.event_id;
            talk = true;
        }
        else
            return std::nullopt;
    }
    if (!sunder || !enrage || !talk || result.Enrage.LinkEvent != result.EnrageTalkEvent)
        return std::nullopt;
    return result;
}

std::optional<PveUkWeaponsmithCombatEvents> ObservePveUkWeaponsmithCombatEvents(Creature& caster, std::uint32_t phase)
{
    if (!CurrentNativeCreature(caster) || caster.GetMapId() != 574 || caster.GetEntry() != 24080 ||
        !caster.GetSpawnId() || !caster.GetCreatureTemplate() || caster.GetAIName() != "SmartAI" ||
        caster.GetScriptId() || !caster.IsAIEnabled || !phase || !(caster.GetPhaseMask() & phase) ||
        !caster.GetMap()->IsDungeon() || caster.GetMap()->GetSpawnMode() > 1)
        return std::nullopt;
    auto* ai = dynamic_cast<SmartAI*>(caster.AI());
    auto const* script = ai ? ai->GetScript() : nullptr;
    if (!script || script->GetEvents().size() != 4)
        return std::nullopt;
    constexpr std::array<std::uint32_t, 3> spells{42724, 22427, 6713};
    PveUkWeaponsmithCombatEvents result;
    std::array<bool, 3> seen{};
    bool talk = false;
    std::set<std::uint32_t> ids;
    for (auto const& event : script->GetEvents())
    {
        if (!ids.insert(event.event_id).second)
            return std::nullopt;
        if (event.event.type == SMART_EVENT_UPDATE_IC)
        {
            auto current = ObserveNpcScheduledVictimCast(caster, event);
            if (!current || current->OneShot || current->ChancePercent != 100)
                return std::nullopt;
            auto found = std::find(spells.begin(), spells.end(), current->Input.Spell);
            if (found == spells.end())
                return std::nullopt;
            auto index = static_cast<std::size_t>(found - spells.begin());
            if (seen[index])
                return std::nullopt;
            seen[index] = true;
            result.Casts[index] = std::move(*current);
        }
        else
        {
            bool source =
                (event.entryOrGuid > 0 && static_cast<std::uint32_t>(event.entryOrGuid) == caster.GetEntry()) ||
                (event.entryOrGuid < 0 && -static_cast<std::int64_t>(event.entryOrGuid) == caster.GetSpawnId());
            if (talk || !source || event.source_type != SMART_SCRIPT_TYPE_CREATURE || event.link ||
                event.event.type != SMART_EVENT_AGGRO || event.event.event_phase_mask || event.event.event_flags ||
                event.event.event_chance != 50 || event.event.minMaxRepeat.min || event.event.minMaxRepeat.max ||
                event.event.minMaxRepeat.repeatMin || event.event.minMaxRepeat.repeatMax ||
                event.event.minMaxRepeat.rangeMin || event.event.minMaxRepeat.rangeMax ||
                event.action.type != SMART_ACTION_TALK || event.action.raw.param1 || event.action.raw.param2 ||
                event.action.raw.param3 || event.action.raw.param4 || event.action.raw.param5 ||
                event.action.raw.param6 || event.target.type != SMART_TARGET_SELF || event.target.raw.param1 ||
                event.target.raw.param2 || event.target.raw.param3 || event.target.raw.param4 || event.target.x ||
                event.target.y || event.target.z || event.target.o)
                return std::nullopt;
            talk = true;
            result.AggroTalkEvent = event.event_id;
            result.AggroTalkChancePercent = event.event.event_chance;
        }
    }
    return talk && std::all_of(seen.begin(), seen.end(), [](bool value) { return value; })
               ? std::optional{std::move(result)}
               : std::nullopt;
}

std::optional<std::uint32_t> CountPveNpcScheduledCastOpportunities(PveNpcScheduledCast const& cast,
                                                                   std::uint32_t horizonMs)
{
    constexpr auto maximum = static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max());
    if (horizonMs > 120000 || !cast.Input.Spell || !cast.ChancePercent || cast.ChancePercent > 100 ||
        cast.InitialMinimumMs > cast.InitialMaximumMs || cast.InitialMaximumMs > maximum ||
        cast.RepeatMinimumMs > cast.RepeatMaximumMs || cast.RepeatMaximumMs > maximum || cast.RemainingMs > maximum ||
        (!cast.OneShot && !cast.RepeatMinimumMs))
        return std::nullopt;
    if ((cast.OneShot && cast.AlreadyProcessed) || cast.RemainingMs > horizonMs)
        return 0;
    return cast.OneShot ? 1u : 1u + (horizonMs - cast.RemainingMs) / cast.RepeatMinimumMs;
}
}  // namespace PlayerbotPve
