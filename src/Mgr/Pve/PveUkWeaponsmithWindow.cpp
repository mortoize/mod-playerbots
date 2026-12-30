/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveUkWeaponsmithWindow.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "Creature.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PveNpcCombatInput.h"
#include "SpellAuraEffects.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "SupportAttackInterval.h"

namespace PlayerbotPve
{
namespace
{
template <typename T>
T ReplacementWork(std::uint32_t slots, T white, std::array<std::pair<std::uint32_t, T>, 2> replacements)
{
    std::sort(replacements.begin(), replacements.end(),
              [](auto const& left, auto const& right) { return left.second > right.second; });
    T result = white * slots;
    for (auto const& [count, value] : replacements)
        if (value > white)
        {
            auto used = std::min(slots, count);
            result += (value - white) * used;
            slots -= used;
        }
    return result;
}

bool BoundedDurationAuras(Player const& target)
{
    std::int64_t budget = 0;
    for (auto type : {SPELL_AURA_MECHANIC_DURATION_MOD, SPELL_AURA_MECHANIC_DURATION_MOD_NOT_STACK,
                      SPELL_AURA_MOD_AURA_DURATION_BY_DISPEL, SPELL_AURA_MOD_AURA_DURATION_BY_DISPEL_NOT_STACK})
    {
        auto const& effects = target.GetAuraEffectsByType(type);
        if (effects.size() > 256)
            return false;
        for (auto const* effect : effects)
        {
            if (!effect || !effect->GetBase() || !effect->GetSpellInfo() ||
                effect->GetEffIndex() >= MAX_SPELL_EFFECTS || effect->GetAuraType() != type ||
                effect->GetSpellInfo()->Effects[effect->GetEffIndex()].ApplyAuraName != type ||
                effect->GetAmount() == std::numeric_limits<std::int32_t>::min())
                return false;
            budget += std::abs(static_cast<std::int64_t>(effect->GetAmount()));
            if (budget > std::numeric_limits<std::int32_t>::max())
                return false;
        }
    }
    return true;
}

struct PhysicalSlot
{
    std::uint32_t Upper = 0;
    std::optional<double> Weighted;
};

std::optional<PhysicalSlot> ObservePhysicalSlot(Creature& caster, Player& target, PveNpcWeaponStageRange postTaken,
                                                std::uint32_t minimumArmor, SpellInfo const* info)
{
    auto currentArmor = ObservePveNpcArmorDamageStage(caster, target, postTaken, info);
    auto chance = ObservePveNpcPhysicalCriticalChance(caster, target, info);
    if (!currentArmor || !chance)
        return std::nullopt;
    auto armored =
        PreviewPveNpcArmorDamageStage(postTaken, caster.GetLevel(), minimumArmor, currentArmor->ArmorApplied);
    auto critical = armored
                        ? ObservePveNpcPhysicalCriticalStage(caster, target, {armored->Minimum, armored->Maximum}, info)
                        : std::nullopt;
    if (!armored || !critical)
        return std::nullopt;
    std::uint64_t upper = std::max(armored->Maximum, critical->Maximum);
    if (chance->CrushingPossible)
        upper = std::max(upper, std::uint64_t{2} * armored->Maximum);
    if (upper > std::numeric_limits<std::uint32_t>::max())
        return std::nullopt;
    PhysicalSlot result;
    result.Upper = static_cast<std::uint32_t>(upper);
    if (!chance->CrushingPossible || chance->RecipientSittingOrSleeping)
    {
        double normal = armored->Maximum;
        double criticalAmount = std::max(armored->Maximum, critical->Maximum);
        result.Weighted = normal + (criticalAmount - normal) * chance->UpperPercent / 100.0;
    }
    return result;
}
}  // namespace

std::optional<std::array<PveNpcControlDurationInput, 2>> ObservePveUkWeaponsmithControlDurations(Creature& caster,
                                                                                                 Player const& target,
                                                                                                 std::uint32_t phase)
{
    auto events = ObservePveUkWeaponsmithCombatEvents(caster, phase);
    if (!events || !target.IsInWorld() || target.IsDuringRemoveFromWorld() || !target.IsAlive() ||
        !target.GetHealth() || !target.GetMaxHealth() || target.GetHealth() > target.GetMaxHealth() ||
        target.GetMap() != caster.GetMap() || !caster.InSamePhase(&target) || target.GetCharmerGUID() ||
        target.GetTransport() || target.GetVehicle() || target.GetVehicleKit() || caster.GetSpellModOwner() ||
        !caster.GetAuraEffectsByType(SPELL_AURA_PERIODIC_HASTE).empty() || !BoundedDurationAuras(target))
        return std::nullopt;
    std::array<PveNpcControlDurationInput, 2> result{};
    for (std::size_t index = 0; index < result.size(); ++index)
    {
        auto spell = index ? 6713u : 22427u;
        auto mechanic = index ? MECHANIC_DISARM : MECHANIC_STUN;
        std::uint32_t auraEffect = index ? 0u : 1u;
        auto const* info = sSpellMgr->GetSpellInfo(spell);
        if (!info || events->Casts[index + 1].Input.Spell != spell || info->GetDuration() != 5000 ||
            info->IsPositive() || info->Mechanic != mechanic || info->Dispel != DISPEL_NONE ||
            info->Effects[auraEffect].Effect != SPELL_EFFECT_APPLY_AURA ||
            info->Effects[auraEffect].ApplyAuraName != (index ? SPELL_AURA_MOD_DISARM : SPELL_AURA_MOD_STUN) ||
            info->Effects[auraEffect].TargetA.GetTarget() != TARGET_UNIT_TARGET_ENEMY ||
            info->Effects[auraEffect].TargetB.GetTarget() ||
            info->HasAttribute(SPELL_ATTR5_SPELL_HASTE_AFFECTS_PERIODIC))
            return std::nullopt;
        for (auto const& effect : info->Effects)
            if (effect.IsEffect() && static_cast<std::uint32_t>(effect.Mechanic) >= 64)
                return std::nullopt;
        auto mask = 1u << auraEffect;
        if (info->GetSpellMechanicMaskByEffectMask(mask) != (std::uint64_t{1} << mechanic))
            return std::nullopt;
        auto scripts = sObjectMgr->GetSpellScriptsBounds(spell);
        if (scripts.first != scripts.second)
            return std::nullopt;
        auto mechanicPercent = std::min(
            {0, target.GetTotalAuraModifierByMiscValue(SPELL_AURA_MECHANIC_DURATION_MOD, mechanic),
             target.GetMaxNegativeAuraModifierByMiscValue(SPELL_AURA_MECHANIC_DURATION_MOD_NOT_STACK, mechanic)});
        auto dispelPercent =
            std::min({0, target.GetTotalAuraModifierByMiscValue(SPELL_AURA_MOD_AURA_DURATION_BY_DISPEL, info->Dispel),
                      target.GetMaxNegativeAuraModifierByMiscValue(SPELL_AURA_MOD_AURA_DURATION_BY_DISPEL_NOT_STACK,
                                                                   info->Dispel)});
        if (mechanicPercent < -100 || dispelPercent < -100)
            return std::nullopt;
        auto duration = caster.ModSpellDuration(info, &target, 5000, false, mask);
        if (duration < 0 || duration > 5000)
            return std::nullopt;
        result[index] = {spell, static_cast<std::uint32_t>(mechanic), 5000u, static_cast<std::uint32_t>(duration)};
    }
    return result;
}

std::uint64_t PreviewPveWeaponReplacementWork(std::uint32_t slots, std::uint32_t whitePerSlot,
                                              std::array<std::uint32_t, 2> opportunities,
                                              std::array<std::uint32_t, 2> replacementPerSlot)
{
    return ReplacementWork<std::uint64_t>(
        slots, whitePerSlot, {{{opportunities[0], replacementPerSlot[0]}, {opportunities[1], replacementPerSlot[1]}}});
}

std::optional<PveUkWeaponsmithWindow> ObservePveUkWeaponsmithWindow(Creature& caster, Player& target,
                                                                    std::uint32_t phase, std::uint32_t horizonMs,
                                                                    std::uint32_t minimumConditionalArmor)
{
    if (horizonMs > 120000 || minimumConditionalArmor > target.GetArmor() || caster.HasOffhandWeaponForAttack() ||
        !caster.GetAppliedAuras().empty() || caster.GetCurrentSpell(CURRENT_MELEE_SPELL) ||
        caster.GetCurrentSpell(CURRENT_GENERIC_SPELL) || caster.GetCurrentSpell(CURRENT_CHANNELED_SPELL) ||
        caster.GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL))
        return std::nullopt;
    auto events = ObservePveUkWeaponsmithCombatEvents(caster, phase);
    auto control = ObservePveUkWeaponsmithControlDurations(caster, target, phase);
    auto interval = ObserveSupportAttackInterval(caster, BASE_ATTACK);
    auto whiteTaken = ObservePveNpcBasicMeleeDamageStage(caster, target);
    auto const* nativeTemplate = caster.GetCreatureTemplate();
    if (!events || !control || !interval || !whiteTaken || !nativeTemplate)
        return std::nullopt;
    auto white = ObservePhysicalSlot(caster, target, {whiteTaken->Minimum, whiteTaken->Maximum},
                                     minimumConditionalArmor, nullptr);
    if (!white)
        return std::nullopt;
    PveUkWeaponsmithWindow result;
    result.HorizonMs = horizonMs;
    result.MinimumConditionalArmor = minimumConditionalArmor;
    result.MinimumMainhandIntervalMs = interval->ResetIntervalMs;
    if (!nativeTemplate->HasFlagsExtra(CREATURE_FLAG_EXTRA_NO_PARRY_HASTEN))
    {
        float floor = static_cast<float>(interval->BaseIntervalMs) * 0.20f;
        if (!std::isfinite(floor) || floor < 1.0f ||
            static_cast<double>(floor) > std::numeric_limits<std::int32_t>::max())
            return std::nullopt;
        result.MinimumMainhandIntervalMs =
            std::min(result.MinimumMainhandIntervalMs, static_cast<std::uint32_t>(floor));
    }
    if (!result.MinimumMainhandIntervalMs || !interval->ResetIntervalMs)
        return std::nullopt;
    result.MainhandOpportunities = 1u + horizonMs / result.MinimumMainhandIntervalMs;
    result.NominalMainhandOpportunities = 1u + horizonMs / interval->ResetIntervalMs;
    result.PhysicalStagePerWhiteUpper = white->Upper;
    std::array<PhysicalSlot, 2> replacements{};
    for (std::size_t index = 0; index < events->Casts.size(); ++index)
    {
        auto count = CountPveNpcScheduledCastOpportunities(events->Casts[index], horizonMs);
        if (!count)
            return std::nullopt;
        result.CastOpportunities[index] = *count;
        if (index >= replacements.size())
            continue;
        auto const& input = events->Casts[index].Input;
        auto const* info = sSpellMgr->GetSpellInfo(input.Spell);
        auto raw = index ? input.ZeroBonusWeaponStage : input.WeaponPercentStage;
        if (!info || !raw ||
            (!info->HasAttribute(SPELL_ATTR0_ON_NEXT_SWING_NO_DAMAGE) &&
             !info->HasAttribute(SPELL_ATTR0_ON_NEXT_SWING)))
            return std::nullopt;
        auto done = ObservePveNpcMeleeDoneStage(caster, target, *info, *raw);
        auto taken = done ? ObservePveNpcMeleeTakenStage(caster, target, *info, *done) : std::nullopt;
        if (!taken)
            return std::nullopt;
        PveNpcWeaponStageRange launch{taken->Minimum, taken->Maximum};
        if (!index)
        {
            auto chain = ObservePveUkWeaponsmithCleaveStage(caster, target, *taken);
            if (!chain)
                return std::nullopt;
            launch = {chain->Minimum, chain->Maximum};
        }
        auto slot = ObservePhysicalSlot(caster, target, launch, minimumConditionalArmor, info);
        if (!slot)
            return std::nullopt;
        replacements[index] = *slot;
        result.PhysicalStagePerReplacementUpper[index] = slot->Upper;
    }
    std::array<std::uint32_t, 2> counts{result.CastOpportunities[0], result.CastOpportunities[1]};
    result.ConditionalPhysicalStageDamage = PreviewPveWeaponReplacementWork(
        result.MainhandOpportunities, white->Upper, counts, result.PhysicalStagePerReplacementUpper);
    if (white->Weighted && replacements[0].Weighted && replacements[1].Weighted)
        result.NominalPhysicalStageDamage =
            ReplacementWork<double>(result.NominalMainhandOpportunities, *white->Weighted,
                                    {{{counts[0], *replacements[0].Weighted}, {counts[1], *replacements[1].Weighted}}});
    result.MaximumSecondaryCleaveOpportunities = std::min(result.CastOpportunities[0], result.MainhandOpportunities);
    result.ControlDurations = *control;
    auto stun = std::uint64_t{std::min(result.CastOpportunities[1], result.MainhandOpportunities)} *
                (*control)[0].OriginalDurationMs;
    auto disarm = std::uint64_t{result.CastOpportunities[2]} * (*control)[1].OriginalDurationMs;
    result.MaximumActionLostMs = static_cast<std::uint32_t>(std::min<std::uint64_t>(horizonMs, stun));
    result.MaximumMainhandLostMs = static_cast<std::uint32_t>(std::min<std::uint64_t>(horizonMs, stun + disarm));
    return result;
}
}  // namespace PlayerbotPve
