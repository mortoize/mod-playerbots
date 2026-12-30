/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "SupportCapability.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "DBCStores.h"
#include "GameTime.h"
#include "HeroismCoveragePolicy.h"
#include "Item.h"
#include "Player.h"
#include "Spell.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SpellHistory.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "SupportSpellModifierEligibility.h"

namespace PlayerbotPve
{
HeroismStatus ObserveHeroismStatus(Unit const& member)
{
    // spell_shaman.cpp spell_sha_bloodlust / spell_sha_heroism exclude both
    // debuffs. AfterHit makes the recipient cast its own lockout. Filtering by
    // shaman GUID would miss it, including after the beneficial aura is dispelled.
    if (member.HasAura(32182) || member.HasAura(2825))
        return HeroismStatus::Active;
    if (member.HasAura(57723) || member.HasAura(57724))
        return HeroismStatus::Locked;
    return HeroismStatus::Available;
}

std::optional<float> ObserveSupportSpellRadius(Player const& player, SpellInfo const& info, std::uint8_t effect)
{
    if (!player.GetLevel() || effect >= MAX_SPELL_EFFECTS)
        return std::nullopt;
    auto const* entry = info.Effects[effect].RadiusEntry;
    if (!entry || !std::isfinite(entry->RadiusMin) || !std::isfinite(entry->RadiusPerLevel) ||
        !std::isfinite(entry->RadiusMax) || entry->RadiusMin < 0.0f || entry->RadiusMax <= 0.0f)
        return std::nullopt;
    float base = entry->RadiusMin + entry->RadiusPerLevel * player.GetLevel();
    if (!std::isfinite(base))
        return std::nullopt;
    base = std::min(base, entry->RadiusMax);
    if (base <= 0.0f)
        return std::nullopt;
    float multiplier = 1.0f;
    std::int64_t flat = 0;
    std::size_t visited = 0;
    for (auto const* mod : player.GetSpellModList(SPELLMOD_RADIUS))
    {
        if (++visited > 256 || !mod || mod->op != SPELLMOD_RADIUS)
            return std::nullopt;
        auto affected = ObserveSupportSpellModifierEligibility(info, *mod);
        if (!affected)
            return std::nullopt;
        if (!*affected)
            continue;
        // Exact charged-mod ownership depends on the native executing Spell. Observing a radius
        // must never register applied modifiers or change a charge reservation.
        if (mod->ownerAura && mod->ownerAura->IsUsingCharges())
            return std::nullopt;
        if (mod->type == SPELLMOD_FLAT)
        {
            flat += mod->value;
            if (flat < std::numeric_limits<std::int32_t>::min() || flat > std::numeric_limits<std::int32_t>::max())
                return std::nullopt;
        }
        else if (mod->type == SPELLMOD_PCT)
        {
            if (multiplier != 0.0f)
                multiplier += static_cast<float>(mod->value) / 100.0f;
        }
        else
            return std::nullopt;
        if (!std::isfinite(multiplier))
            return std::nullopt;
    }
    // Native radius modifiers use base * multiplier + flat, unlike cast-time/cost ordering.
    float radius = base * multiplier + static_cast<float>(flat);
    return std::isfinite(radius) && radius > 0.0f ? std::optional<float>(radius) : std::nullopt;
}

std::optional<float> ObserveSupportSpellMaximumRange(Player const& player, Unit const& target, SpellInfo const& info)
{
    if (!player.GetLevel() || !info.RangeEntry || info.RangeEntry->ID == 1 ||
        info.RangeEntry->Flags == SPELL_RANGE_MELEE || info.RangeEntry->Flags == SPELL_RANGE_RANGED)
        return std::nullopt;
    for (unsigned index = 0; index < 2; ++index)
        if (!std::isfinite(info.RangeEntry->RangeMin[index]) || info.RangeEntry->RangeMin[index] != 0.0f ||
            !std::isfinite(info.RangeEntry->RangeMax[index]) || info.RangeEntry->RangeMax[index] <= 0.0f ||
            info.RangeEntry->RangeMax[index] > 100.0f)
            return std::nullopt;
    float base = player.GetSpellMaxRangeForTarget(&target, &info);
    if (!std::isfinite(base) || base <= 0.0f)
        return std::nullopt;
    float multiplier = 1.0f;
    std::int64_t flat = 0;
    auto const& modifiers = player.GetSpellModList(SPELLMOD_RANGE);
    if (modifiers.size() > 256)
        return std::nullopt;
    for (auto const* mod : modifiers)
    {
        if (!mod || mod->op != SPELLMOD_RANGE)
            return std::nullopt;
        auto affected = ObserveSupportSpellModifierEligibility(info, *mod);
        if (!affected)
            return std::nullopt;
        if (!*affected)
            continue;
        if (mod->ownerAura && mod->ownerAura->IsUsingCharges())
            return std::nullopt;
        if (mod->type == SPELLMOD_FLAT)
            flat += mod->value;
        else if (mod->type == SPELLMOD_PCT)
        {
            if (multiplier != 0.0f)
                multiplier += static_cast<float>(mod->value) / 100.0f;
        }
        else
            return std::nullopt;
        if (flat < std::numeric_limits<std::int32_t>::min() || flat > std::numeric_limits<std::int32_t>::max() ||
            !std::isfinite(multiplier))
            return std::nullopt;
    }
    // Same non-timing float operation as native ApplySpellMod(RANGE); no loose post-cast bonus.
    float maximum = base * multiplier + static_cast<float>(flat);
    return std::isfinite(maximum) && maximum > 0.0f && maximum <= 100.0f ? std::optional(maximum) : std::nullopt;
}

bool IsManaRecipientEligible(Spell const& spell, Unit& recipient, std::uint32_t effectMask)
{
    auto const* info = spell.GetSpellInfo();
    Unit const* caster = spell.GetUnitCasterForEffectHandlers();
    if (!caster && spell.GetCaster() && spell.GetCaster()->IsGameObject())
        caster = &recipient;
    if (!info || !caster || !recipient.IsAlive() || caster->GetMap() != recipient.GetMap() ||
        !caster->InSamePhase(&recipient) || !recipient.GetMaxPower(POWER_MANA))
        return false;
    for (std::uint8_t index = 0; index < MAX_SPELL_EFFECTS; ++index)
    {
        if (!(effectMask & (1u << index)))
            continue;
        auto const& effect = info->Effects[index];
        if (effect.MiscValue != POWER_MANA)
            continue;
        if (recipient.IsPlayer() && !recipient.ToPlayer()->HasActivePowerType(POWER_MANA) &&
            !info->HasAttribute(SPELL_ATTR7_ONLY_IN_SPELLBOOK_UNTIL_LEARNED) &&
            !(effect.Effect == SPELL_EFFECT_ENERGIZE && info->SpellFamilyName == SPELLFAMILY_POTION))
            continue;
        if (effect.Effect == SPELL_EFFECT_ENERGIZE && !recipient.IsImmunedToAuraPeriodicTick(caster, info))
            return true;
        if (effect.Effect == SPELL_EFFECT_ENERGIZE_PCT && !recipient.HasUnitState(UNIT_STATE_ISOLATED))
            return true;
    }
    return false;
}

namespace
{
std::optional<std::int32_t> TimingModifier(Player const& player, SpellInfo const& info, SpellModOp operation,
                                           std::int32_t base, bool current = false)
{
    float multiplier = 1.0f;
    std::int64_t flat = 0;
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
        // A charged reduction may be spent by another spell before the task. Its
        // presence cannot be promised by this read-only capacity forecast.
        if (mod->ownerAura && mod->ownerAura->IsUsingCharges() &&
            ((!current && mod->value < 0) || (current && !mod->ownerAura->GetCharges())))
            continue;
        // Native GCD percentage reductions can depend on the exact executing
        // Spell's applied cast-time modifier (Backdraft). Do not promise that
        // transient execution state while planning a future task.
        if (operation == SPELLMOD_GLOBAL_COOLDOWN && mod->type == SPELLMOD_PCT && mod->value < 0)
            continue;
        if (operation == SPELLMOD_CASTING_TIME && static_cast<float>(base + flat) * multiplier <= 0.0f)
            continue;
        if (mod->type == SPELLMOD_FLAT)
        {
            flat += mod->value;
            if (flat < std::numeric_limits<std::int32_t>::min() || flat > std::numeric_limits<std::int32_t>::max() ||
                base + flat < std::numeric_limits<std::int32_t>::min() ||
                base + flat > std::numeric_limits<std::int32_t>::max())
                return std::nullopt;
        }
        else if (mod->type == SPELLMOD_PCT)
        {
            if (!base || multiplier == 0.0f ||
                (operation == SPELLMOD_CASTING_TIME && base >= 10000 && mod->value <= -100))
                continue;
            multiplier += static_cast<float>(mod->value) / 100.0f;
        }
        else
            return std::nullopt;
    }
    float value = operation == SPELLMOD_GLOBAL_COOLDOWN
                      ? static_cast<float>(base) * multiplier + static_cast<float>(flat)
                      : static_cast<float>(std::max<std::int64_t>(0, base + flat)) * multiplier;
    if (!std::isfinite(value) || value > 3600000.0f)
        return std::nullopt;
    return static_cast<std::int32_t>(std::max(0.0f, value));
}
std::optional<std::int32_t> ScaleTiming(std::int32_t value, float scale)
{
    float scaled = static_cast<float>(value) * scale;
    if (!std::isfinite(scale) || scale <= 0 || !std::isfinite(scaled) || scaled > 3600000.0f)
        return std::nullopt;
    return static_cast<std::int32_t>(std::max(0.0f, scaled));
}
}  // namespace

SupportItemRequirements ObserveSupportItems(Player const& player, SpellInfo const& info)
{
    SupportItemRequirements result;
    if (!(info.GetExplicitTargetMask() & TARGET_FLAG_ITEM_MASK))
    {
        result.Equipment = player.HasItemFitToSpellRequirements(&info);
        // CheckItems separately enforces these hand flags. HasItemFit alone deliberately keeps
        // some active non-passive auras even without a weapon and is insufficient for this check.
        if (info.EquippedItemClass >= 0)
            for (auto const& [attribute, attack] : {std::pair{SPELL_ATTR3_REQUIRES_MAIN_HAND_WEAPON, BASE_ATTACK},
                                                    std::pair{SPELL_ATTR3_REQUIRES_OFF_HAND_WEAPON, OFF_ATTACK}})
                if (info.HasAttribute(attribute))
                {
                    auto const* item = player.GetWeaponForAttack(attack);
                    if (!item || item->IsBroken() || !item->IsFitToSpellRequirements(&info))
                        result.Equipment = false;
                }
    }
    result.Reagents = true;
    if (!player.CanNoReagentCast(&info))
        for (std::size_t index = 0; index < info.Reagent.size(); ++index)
            if (info.Reagent[index] > 0 && info.ReagentCount[index] &&
                !player.HasItemCount(info.Reagent[index], info.ReagentCount[index], false))
                result.Reagents = false;
    result.Totems = std::all_of(info.Totem.begin(), info.Totem.end(),
                                [&](auto item) { return !item || player.HasItemCount(item, 1, false); });
    // Native reagent exemptions do not waive direct totem items or totem categories.
    result.TotemCategories = std::all_of(info.TotemCategory.begin(), info.TotemCategory.end(), [&](auto category)
                                         { return !category || player.HasItemTotemCategory(category); });
    return result;
}

std::optional<bool> ObserveSupportForm(Player const& player, SpellInfo const& info)
{
    if (!info.Id || sSpellMgr->GetSpellInfo(info.Id) != &info)
        return std::nullopt;
    std::size_t visited = 0;
    // The pinned strict native CheckCast skips both shape and stealth checks for an affected aura.
    for (auto const* effect : player.GetAuraEffectsByType(SPELL_AURA_MOD_IGNORE_SHAPESHIFT))
    {
        if (++visited > 128 || !effect)
            return std::nullopt;
        if (effect->IsAffectedOnSpell(&info))
            return true;
    }
    auto form = static_cast<std::uint32_t>(player.GetShapeshiftForm());
    // Native CheckShapeshift shifts a 32-bit mask and accepts missing DBC forms after logging.
    // A planning observation must not mistake either malformed input for proven readiness.
    if (form > 32 || (form && !sSpellShapeshiftFormStore.LookupEntry(form)))
        return std::nullopt;
    return info.CheckShapeshift(form) == SPELL_CAST_OK &&
           (!info.HasAttribute(SPELL_ATTR0_ONLY_STEALTHED) || player.HasStealthAura());
}

std::optional<bool> ObserveSupportSchoolAvailability(Player const& player, SpellInfo const& info)
{
    if (!info.Id || sSpellMgr->GetSpellInfo(info.Id) != &info || !info.SchoolMask ||
        (info.SchoolMask & ~static_cast<std::uint32_t>(SPELL_SCHOOL_MASK_ALL)) ||
        info.PreventionType > SPELL_PREVENTION_TYPE_PACIFY)
        return std::nullopt;
    return info.PreventionType != SPELL_PREVENTION_TYPE_SILENCE ||
           !player.GetSpellHistory()->IsSchoolLocked(info.GetSchoolMask());
}

std::optional<SupportSpellBudget> ForecastAvailableSupportBudget(Player const& player, std::uint32_t spellId)
{
    auto const* info = sSpellMgr->GetSpellInfo(spellId);
    if (!info || !ObserveSupportItems(player, *info).IsReady() || !ObserveSupportForm(player, *info).value_or(false) ||
        !ObserveSupportSchoolAvailability(player, *info).value_or(false))
        return std::nullopt;
    auto power = ForecastSupportPower(player, *info);
    return power && power->IsAffordable() ? ForecastSupportBudget(player, *info) : std::nullopt;
}

std::uint32_t KnownSupportSpell(Player const& player, AbilityFamily family)
{
    auto const* definition = FindSupportAbility(family);
    if (!definition ||
        (definition->RequiredTalent && !player.HasTalent(definition->RequiredTalent, player.GetActiveSpec())))
        return 0;
    SpellInfo const* result = nullptr;
    for (auto id : definition->SpellIds)
    {
        SpellInfo const* info = sSpellMgr->GetSpellInfo(id);
        if (!info)
            continue;
        for (info = info->GetFirstRankSpell(); info; info = info->GetNextRankSpell())
            if (player.HasActiveSpell(info->Id) && SupportResourceForSpell(info->Id) == definition->CanonicalSpell &&
                (!result || info->GetRank() > result->GetRank()))
                result = info;
    }
    return result ? result->Id : 0;
}

std::optional<std::uint32_t> ForecastSupportCooldown(Player const& player, std::uint32_t spellId)
{
    SpellInfo const* info = sSpellMgr->GetSpellInfo(spellId);
    if (!info || info->RecoveryTime > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()) ||
        info->CategoryRecoveryTime > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()))
        return std::nullopt;
    int32 cooldown = 0;
    int32 categoryCooldown = 0;
    uint32 category = 0;
    SpellHistory::GetCooldownDurations(info, 0, &cooldown, &category, &categoryCooldown);
    // Read modifiers without ApplySpellMod: that API can attach/consume a charged
    // modifier belonging to a currently executing native spell.
    if (cooldown <= 0 && categoryCooldown <= 0 &&
        (category == 76 || (info->IsAutoRepeatRangedSpell() && info->Id != 75)))
        return std::nullopt;  // Native ranged-weapon fallback needs its own current weapon witness.
    float multiplier = 1.0f;
    std::int64_t flat = 0;
    std::size_t visited = 0;
    for (auto const* mod : player.GetSpellModList(SPELLMOD_COOLDOWN))
    {
        if (++visited > 256 || !mod || mod->op != SPELLMOD_COOLDOWN)
            return std::nullopt;
        auto affected = ObserveSupportSpellModifierEligibility(*info, *mod);
        if (!affected)
            return std::nullopt;
        if (!*affected)
            continue;
        if (mod->ownerAura && mod->ownerAura->IsUsingCharges())
            return std::nullopt;
        if (mod->type == SPELLMOD_FLAT)
            flat += mod->value;
        else if (mod->type == SPELLMOD_PCT)
        {
            if (multiplier != 0.0f)
                multiplier += static_cast<float>(mod->value) / 100.0f;
        }
        else
            return std::nullopt;
        if (flat < std::numeric_limits<std::int32_t>::min() || flat > std::numeric_limits<std::int32_t>::max() ||
            !std::isfinite(multiplier))
            return std::nullopt;
    }
    auto apply = [&](std::int32_t base) -> std::optional<std::int32_t>
    {
        if (base <= 0)
            return base;
        // Native non-timing ApplySpellMod adds flat in float before the single int32 conversion.
        float result = base * multiplier + static_cast<std::int32_t>(flat);
        if (!std::isfinite(result) || static_cast<double>(result) < std::numeric_limits<std::int32_t>::min() ||
            static_cast<double>(result) > std::numeric_limits<std::int32_t>::max())
            return std::nullopt;
        return static_cast<std::int32_t>(result);
    };
    auto modified = apply(cooldown);
    auto modifiedCategory = info->HasAttribute(SPELL_ATTR6_NO_CATEGORY_COOLDOWN_MODS)
                                ? std::optional<std::int32_t>(categoryCooldown)
                                : apply(categoryCooldown);
    if (!modified || !modifiedCategory)
        return std::nullopt;
    auto const& effects = player.GetAuraEffectsByType(SPELL_AURA_MOD_COOLDOWN);
    if (effects.size() > 256)
        return std::nullopt;
    std::int64_t absoluteBudget = 0;
    for (auto const* effect : effects)
    {
        if (!effect || effect->GetAmount() == std::numeric_limits<std::int32_t>::min())
            return std::nullopt;
        absoluteBudget += std::abs(static_cast<std::int64_t>(effect->GetAmount()));
        if (absoluteBudget > std::numeric_limits<std::int32_t>::max())
            return std::nullopt;
    }
    // Native cooldown auras apply to a player's own known spell, not an item/foreign spell.
    std::int64_t extra =
        player.HasSpell(spellId)
            ? static_cast<std::int64_t>(player.GetTotalAuraModifier(SPELL_AURA_MOD_COOLDOWN)) * IN_MILLISECONDS
            : 0;
    if (extra < std::numeric_limits<std::int32_t>::min() || extra > std::numeric_limits<std::int32_t>::max())
        return std::nullopt;
    std::int64_t result = *modified + extra;
    if (result < std::numeric_limits<std::int32_t>::min() || result > std::numeric_limits<std::int32_t>::max())
        return std::nullopt;
    return static_cast<std::uint32_t>(std::max({std::int64_t(0), result, std::int64_t(*modifiedCategory)}));
}

std::optional<SupportSpellBudget> ForecastSupportBudget(Player const& player, std::uint32_t spellId)
{
    auto const* info = sSpellMgr->GetSpellInfo(spellId);
    return info ? ForecastSupportBudget(player, *info) : std::nullopt;
}

std::optional<std::uint32_t> ObserveSupportCooldown(Player const& player, SpellInfo const& info)
{
    std::uint32_t category = 0;
    SpellHistory::GetCooldownDurations(&info, 0, nullptr, &category, nullptr);
    auto const nativeNow = GameTime::GetSystemTime();
    auto end = nativeNow;
    auto const canonical = SupportResourceForSpell(info.Id);
    for (auto const& [key, entry] : player.GetSpellHistory()->GetSpellCooldowns())
    {
        if (key.ItemId)
            continue;
        bool const sameSpell =
            key.SpellId == info.Id || (canonical && SupportResourceForSpell(key.SpellId) == canonical);
        auto const* other = category && category == entry.CategoryId ? sSpellMgr->GetSpellInfo(key.SpellId) : nullptr;
        bool const sameCategory = other && other->SpellFamilyName == info.SpellFamilyName;
        if (!sameSpell && !sameCategory)
            continue;
        if (entry.OnHold)
            return std::nullopt;
        if (sameSpell)
            end = std::max(end, entry.CooldownEnd);
        if (sameCategory)
            end = std::max(end, entry.CategoryEnd);
    }
    auto const remaining = std::chrono::duration_cast<std::chrono::milliseconds>(end - nativeNow).count();
    if (remaining > 3600000)
        return std::nullopt;
    return static_cast<std::uint32_t>(std::max<std::int64_t>(0, remaining));
}

std::optional<SupportSpellBudget> ForecastSupportBudget(Player const& player, SpellInfo const& spellInfo)
{
    auto const* info = &spellInfo;
    SupportSpellBudget result;
    auto haste = player.GetFloatValue(UNIT_MOD_CAST_SPEED);
    if (!std::isfinite(haste) || haste <= 0.0f)
        return std::nullopt;
    std::int32_t castTime = info->CastTimeEntry ? info->CastTimeEntry->CastTime : 0;
    if (info->DurationEntry && info->DurationEntry->Duration[0] == std::numeric_limits<std::int32_t>::min())
        return std::nullopt;
    if (castTime > 3600000 || info->StartRecoveryTime > 3600000 || info->GetDuration() > 3600000)
        return std::nullopt;
    if (info->CastTimeEntry && info->HasAttribute(SPELL_ATTR0_USES_RANGED_SLOT) && !info->IsAutoRepeatRangedSpell())
    {
        if (castTime > 3600000 - 500)
            return std::nullopt;
        castTime += 500;
    }
    bool const mountedChannel = info->IsChanneled() && info->HasAura(SPELL_AURA_MOUNTED);
    if (info->CastTimeEntry && castTime >= 0 && !mountedChannel)
    {
        auto modified = TimingModifier(player, *info, SPELLMOD_CASTING_TIME, castTime);
        if (!modified)
            return std::nullopt;
        castTime = *modified;
        std::optional<std::int32_t> scaled = castTime;
        switch (info->DmgClass)
        {
            case SPELL_DAMAGE_CLASS_NONE:
                if (info->HasAttribute(SPELL_ATTR5_SPELL_HASTE_AFFECTS_PERIODIC))
                    scaled = ScaleTiming(castTime, haste);
                else if (info->SpellVisual[0] == 3881 && player.HasAura(67556))
                    scaled = 500;
                break;
            case SPELL_DAMAGE_CLASS_MAGIC:
                // Instant-cast aura charges are not a future capacity guarantee.
                scaled = ScaleTiming(castTime, haste);
                break;
            case SPELL_DAMAGE_CLASS_RANGED:
                if (!std::isfinite(player.m_modAttackSpeedPct[RANGED_ATTACK]) ||
                    player.m_modAttackSpeedPct[RANGED_ATTACK] <= 0)
                    return std::nullopt;
                scaled = ScaleTiming(castTime, player.m_modAttackSpeedPct[RANGED_ATTACK]);
                break;
            default:
                break;
        }
        if (!scaled)
            return std::nullopt;
        castTime = *scaled;
    }
    std::int32_t duration = info->GetDuration();
    if (duration > 0)
    {
        auto modified = TimingModifier(player, *info, SPELLMOD_DURATION, duration);
        if (!modified)
            return std::nullopt;
        duration = *modified;
    }
    result.SummonDuration = static_cast<std::uint32_t>(std::max(0, duration));
    if (info->IsChanneled())
    {
        if (duration < 0)
            return std::nullopt;
        if (player.HasAuraTypeWithAffectMask(SPELL_AURA_PERIODIC_HASTE, info) ||
            info->HasAttribute(SPELL_ATTR5_SPELL_HASTE_AFFECTS_PERIODIC))
        {
            auto scaled = ScaleTiming(duration, haste);
            if (!scaled)
                return std::nullopt;
            duration = *scaled;
        }
        result.ChannelDuration = static_cast<std::uint32_t>(std::max(0, duration));
    }
    std::int32_t gcd = static_cast<std::int32_t>(info->StartRecoveryTime);
    if (gcd >= 1000 && gcd <= 1500)
    {
        auto modified = TimingModifier(player, *info, SPELLMOD_GLOBAL_COOLDOWN, gcd);
        if (!modified)
            return std::nullopt;
        gcd = *modified;
        if (info->StartRecoveryCategory == 133 && info->StartRecoveryTime == 1500 &&
            info->DmgClass != SPELL_DAMAGE_CLASS_MELEE && info->DmgClass != SPELL_DAMAGE_CLASS_RANGED &&
            !info->HasAttribute(SPELL_ATTR0_USES_RANGED_SLOT) && !info->HasAttribute(SPELL_ATTR0_IS_ABILITY))
        {
            auto scaled = ScaleTiming(gcd, haste);
            if (!scaled)
                return std::nullopt;
            gcd = *scaled;
        }
        gcd = std::clamp(gcd, 1000, 1500);
    }
    // Even an off-GCD spell occupies the normal cast slot unless native flags permit
    // it during another cast. Do not prohibit genuine native off-GCD defenses.
    result.GlobalCooldown = static_cast<std::uint32_t>(std::max(0, gcd));
    result.CastOccupancy = static_cast<std::uint32_t>(std::max(0, castTime)) + result.ChannelDuration;
    if (!result.CastOccupancy && !info->HasAttribute(SPELL_ATTR4_ALLOW_CAST_WHILE_CASTING))
        result.CastOccupancy = 1;
    result.ExclusivePet = info->HasEffect(SPELL_EFFECT_SUMMON_PET) || info->Id == 34433;
    if (info->HasEffect(SPELL_EFFECT_DESTROY_ALL_TOTEMS))
    {
        result.TotemSlots = {1, 2, 3, 4};
        result.TotemSlotCount = 4;
        return result;
    }
    for (auto const& effect : info->Effects)
    {
        if (effect.Effect != SPELL_EFFECT_SUMMON)
            continue;
        auto const* properties = sSummonPropertiesStore.LookupEntry(effect.MiscValueB);
        if (!properties || properties->Type != SUMMON_TYPE_TOTEM || properties->Slot < SUMMON_SLOT_TOTEM_FIRE ||
            properties->Slot >= MAX_TOTEM_SLOT ||
            std::find(result.TotemSlots.begin(), result.TotemSlots.end(), properties->Slot) != result.TotemSlots.end())
            continue;
        result.TotemSlots[result.TotemSlotCount++] = properties->Slot;
    }
    return result;
}
std::optional<std::uint32_t> PreviewSupportCastTime(Player const& player, SpellInfo const& info)
{
    if (!info.CastTimeEntry)
        return 0;
    std::int32_t castTime = info.CastTimeEntry->CastTime;
    if (castTime > 3600000)
        return std::nullopt;
    if (info.HasAttribute(SPELL_ATTR0_USES_RANGED_SLOT) && !info.IsAutoRepeatRangedSpell())
    {
        if (castTime > 3600000 - 500)
            return std::nullopt;
        castTime += 500;
    }
    if (castTime < 0 || (info.IsChanneled() && info.HasAura(SPELL_AURA_MOUNTED)))
        return static_cast<std::uint32_t>(std::max(0, castTime));
    auto modified = TimingModifier(player, info, SPELLMOD_CASTING_TIME, castTime, true);
    if (!modified)
        return std::nullopt;
    castTime = *modified;
    auto haste = player.GetFloatValue(UNIT_MOD_CAST_SPEED);
    auto rangedSpeed = player.m_modAttackSpeedPct[RANGED_ATTACK];
    bool const needsHaste =
        (info.DmgClass == SPELL_DAMAGE_CLASS_MAGIC && !player.CanInstantCast()) ||
        (info.DmgClass == SPELL_DAMAGE_CLASS_NONE && info.HasAttribute(SPELL_ATTR5_SPELL_HASTE_AFFECTS_PERIODIC));
    if ((needsHaste && (!std::isfinite(haste) || haste <= 0.0f)) ||
        (info.DmgClass == SPELL_DAMAGE_CLASS_RANGED && (!std::isfinite(rangedSpeed) || rangedSpeed <= 0.0f)))
        return std::nullopt;
    float scaled = static_cast<float>(castTime);
    switch (info.DmgClass)
    {
        case SPELL_DAMAGE_CLASS_NONE:
            if (info.HasAttribute(SPELL_ATTR5_SPELL_HASTE_AFFECTS_PERIODIC))
                scaled *= haste;
            else if (info.SpellVisual[0] == 3881 && player.HasAura(67556))
                scaled = 500.0f;
            break;
        case SPELL_DAMAGE_CLASS_MAGIC:
            scaled = player.CanInstantCast() ? 0.0f : scaled * haste;
            break;
        case SPELL_DAMAGE_CLASS_RANGED:
            scaled *= rangedSpeed;
            break;
        default:
            break;
    }
    if (!std::isfinite(scaled) || scaled > 3600000.0f)
        return std::nullopt;
    return static_cast<std::uint32_t>(std::max(0.0f, scaled));
}

std::optional<std::uint32_t> ObserveSupportCastStartDelay(Player const& player, SpellInfo const& info)
{
    if (!info.Id || info.HasAttribute(SPELL_ATTR4_ALLOW_CAST_WHILE_CASTING))
        return std::nullopt;
    std::uint32_t delay = info.StartRecoveryTime ? player.GetSpellHistory()->GetRemainingGlobalCooldown(&info) : 0;
    bool occupied = false;
    for (auto slot : {CURRENT_GENERIC_SPELL, CURRENT_CHANNELED_SPELL})
    {
        auto* active = player.GetCurrentSpell(slot);
        if (!active || active->getState() == SPELL_STATE_FINISHED ||
            (slot == CURRENT_GENERIC_SPELL && active->getState() == SPELL_STATE_DELAYED))
            continue;
        if (active->GetCaster() != &player ||
            (active->getState() != SPELL_STATE_PREPARING && active->getState() != SPELL_STATE_CASTING &&
             !(slot == CURRENT_CHANNELED_SPELL && active->getState() == SPELL_STATE_DELAYED)))
            return std::nullopt;
        auto remaining = active->GetCastTimeRemaining();
        if (remaining <= 0 || remaining > 120000)
            return std::nullopt;
        occupied = true;
        delay = std::max(delay, static_cast<std::uint32_t>(remaining));
    }
    if (delay > 120000 || (!occupied && player.HasUnitState(UNIT_STATE_CASTING)))
        return std::nullopt;
    return std::uint32_t{delay};
}

std::optional<std::uint32_t> ObserveSupportPendingCastMana(Player const& player)
{
    std::uint64_t total = 0;
    for (auto slot : {CURRENT_GENERIC_SPELL, CURRENT_MELEE_SPELL, CURRENT_CHANNELED_SPELL, CURRENT_AUTOREPEAT_SPELL})
    {
        auto* active = player.GetCurrentSpell(slot);
        if (!active || active->getState() == SPELL_STATE_FINISHED ||
            (slot == CURRENT_GENERIC_SPELL && active->getState() == SPELL_STATE_DELAYED))
            continue;
        auto const* info = active->GetSpellInfo();
        if (!info || active->GetCaster() != &player)
            return std::nullopt;
        if (slot == CURRENT_CHANNELED_SPELL)
        {
            auto rate = ObserveSupportAuraPowerRate(player, *info);
            if (!rate || (rate->Type == POWER_MANA && rate->PerSecond))
                return std::nullopt;
            if (active->getState() == SPELL_STATE_CASTING || active->getState() == SPELL_STATE_DELAYED)
                continue;  // Channel upfront cost was already paid when casting began.
        }
        if (active->getState() != SPELL_STATE_PREPARING)
            return std::nullopt;  // GetPowerCost is initialized only by native prepare.
        if (info->PowerType != POWER_MANA || active->HasTriggeredCastFlag(TRIGGERED_IGNORE_POWER_AND_REAGENT_COST))
            continue;
        auto cost = active->GetPowerCost();
        if (cost < 0)
            return std::nullopt;
        if (slot == CURRENT_AUTOREPEAT_SPELL && cost)
            return std::nullopt;  // Repeated future payments need an explicit workload.
        total += static_cast<std::uint32_t>(cost);
        if (total > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()))
            return std::nullopt;
    }
    return static_cast<std::uint32_t>(total);
}

SupportCastUsage ObserveSupportUsage(Player const& player, Spell& spell)
{
    SupportCastUsage result;
    auto const* info = spell.GetSpellInfo();
    if (player.GetCurrentSpell(spell.GetCurrentContainer()) == &spell &&
        !spell.HasTriggeredCastFlag(TRIGGERED_CAST_DIRECTLY) &&
        !spell.HasTriggeredCastFlag(TRIGGERED_IGNORE_CAST_IN_PROGRESS))
    {
        result.CastOccupancy = static_cast<std::uint32_t>(std::max(0, spell.GetCastTimeRemaining()));
        if (!result.CastOccupancy && !info->HasAttribute(SPELL_ATTR4_ALLOW_CAST_WHILE_CASTING))
            result.CastOccupancy = 1;
    }
    if (info->StartRecoveryTime && !spell.HasTriggeredCastFlag(TRIGGERED_IGNORE_GCD))
        result.GlobalCooldown = player.GetSpellHistory()->GetRemainingGlobalCooldown(info);
    return result;
}
}  // namespace PlayerbotPve
