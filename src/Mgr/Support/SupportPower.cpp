/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <cmath>
#include <limits>

#include "DBCStores.h"
#include "Player.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "SupportSpellModifierEligibility.h"

namespace PlayerbotPve
{
namespace
{
bool FitsNativeCost(double value)
{
    return std::isfinite(value) && value >= std::numeric_limits<std::int32_t>::min() &&
           value <= std::numeric_limits<std::int32_t>::max();
}

std::optional<std::int32_t> ForecastCostModifiers(Player const& player, SpellInfo const& info, std::int32_t base,
                                                  bool allowDiscounts)
{
    // Native ApplySpellMod can redirect tracking into m_spellModTakingSpell. Never invoke it here.
    std::int64_t flat = 0;
    float multiplier = 1.0f;
    std::size_t visited = 0;
    for (auto const* mod : player.GetSpellModList(SPELLMOD_COST))
    {
        if (++visited > 256 || !mod)
            return std::nullopt;
        auto affected = ObserveSupportSpellModifierEligibility(info, *mod);
        if (!affected)
            return std::nullopt;
        if (!*affected)
            continue;
        if (mod->op != SPELLMOD_COST)
            return std::nullopt;
        if (!allowDiscounts && mod->value < 0)
            continue;
        if (mod->ownerAura && mod->ownerAura->IsUsingCharges() && mod->value < 0)
            continue;  // A consumable discount is not promised to this future spell.
        if ((static_cast<float>(base) + static_cast<float>(flat)) * multiplier <= 0.0f)
            continue;
        if (mod->type == SPELLMOD_FLAT)
        {
            flat += mod->value;
            if (!FitsNativeCost(static_cast<double>(flat)) || !FitsNativeCost(static_cast<double>(base) + flat))
                return std::nullopt;
        }
        else if (mod->type == SPELLMOD_PCT)
        {
            if (!base || multiplier == 0.0f)
                continue;
            multiplier += static_cast<float>(mod->value) / 100.0f;
            if (!std::isfinite(multiplier))
                return std::nullopt;
        }
        else
            return std::nullopt;
    }
    auto subtotal = static_cast<std::int64_t>(base) + flat;
    float modified = subtotal > 0 ? static_cast<float>(subtotal) * multiplier : 0.0f;
    if (!FitsNativeCost(modified))
        return std::nullopt;
    return static_cast<std::int32_t>(modified);
}

// Native school fields are sums: a positive surcharge can hide a simultaneous discount.
// Remove each observed negative aura contribution before clamping any unexplained negative remainder.
std::optional<double> SchoolCostWithoutDiscounts(Player const& player, SpellSchools school, AuraType type,
                                                 double observed, double scale)
{
    if (!std::isfinite(observed))
        return std::nullopt;
    std::size_t visited = 0;
    for (auto const* effect : player.GetAuraEffectsByType(type))
    {
        if (++visited > 256 || !effect)
            return std::nullopt;
        if ((effect->GetMiscValue() & (1 << school)) && effect->GetAmount() < 0)
            observed -= static_cast<double>(effect->GetAmount()) * scale;
    }
    return std::isfinite(observed) ? std::optional{std::max(0.0, observed)} : std::nullopt;
}

std::optional<std::uint32_t> NativeBaseAttackTime(Player const& player, WeaponAttackType type)
{
    float speed = player.m_modAttackSpeedPct[type];
    float effective = player.GetFloatValue(static_cast<uint16>(UNIT_FIELD_BASEATTACKTIME) + type);
    if (!std::isfinite(speed) || speed <= 0 || !std::isfinite(effective) || effective < 0)
        return std::nullopt;
    float base = effective / speed;
    if (!std::isfinite(base) || base < 0 || static_cast<double>(base) > std::numeric_limits<std::uint32_t>::max())
        return std::nullopt;
    return player.GetAttackTime(type);
}
std::optional<SupportPowerBudget> ForecastSupportPowerImpl(Player const& player, SpellInfo const& info,
                                                           bool allowDiscounts)
{
    static_assert(POWER_HEALTH == -2 && MAX_POWERS == 7 && POWER_RUNE == 5);
    static_assert(MAX_RUNES == 6 && RUNE_DEATH == 3 && NUM_RUNE_TYPES == 4);
    if (!info.Id || sSpellMgr->GetSpellInfo(info.Id) != &info ||
        (info.PowerType != POWER_HEALTH && (info.PowerType < 0 || info.PowerType >= MAX_POWERS)))
        return std::nullopt;
    SupportPowerBudget result;
    result.Type = info.PowerType;
    bool health = info.PowerType == POWER_HEALTH;
    result.Current = health ? player.GetHealth() : player.GetPower(static_cast<Powers>(info.PowerType));
    result.Maximum = health ? player.GetMaxHealth() : player.GetMaxPower(static_cast<Powers>(info.PowerType));
    if (!result.IsValid())
        return std::nullopt;
    if (info.HasAttribute(SPELL_ATTR1_USE_ALL_MANA))
    {
        result.CostUpperBound = result.Current;
        result.ConsumesAll = true;
    }
    else
    {
        double base = info.ManaCost;
        if (info.ManaCostPercentage)
        {
            if (info.PowerType == POWER_RUNE || info.PowerType == POWER_RUNIC_POWER)
                return std::nullopt;  // The pinned native formula does not implement these percentages.
            auto pool = health                         ? player.GetCreateHealth()
                        : info.PowerType == POWER_MANA ? player.GetCreateMana()
                                                       : result.Maximum;
            auto product = static_cast<std::uint64_t>(pool) * info.ManaCostPercentage;
            if (product > std::numeric_limits<std::uint32_t>::max())
                return std::nullopt;
            base += product / 100;
        }
        auto mask = info.GetSchoolMask();
        if (!mask || (mask & ~SPELL_SCHOOL_MASK_ALL))
            return std::nullopt;
        auto school = GetFirstSchoolInMask(mask);
        auto schoolCost = player.GetInt32Value(static_cast<uint16>(UNIT_FIELD_POWER_COST_MODIFIER) + school);
        if (allowDiscounts)
            base += schoolCost;
        else
        {
            auto withoutDiscounts =
                SchoolCostWithoutDiscounts(player, school, SPELL_AURA_MOD_POWER_COST_SCHOOL, schoolCost, 1.0);
            if (!withoutDiscounts)
                return std::nullopt;
            base += *withoutDiscounts;
        }
        if (info.HasAttribute(SPELL_ATTR4_WEAPON_SPEED_COST_SCALING))
        {
            std::optional<std::uint32_t> speed;
            if (auto const* form = sSpellShapeshiftFormStore.LookupEntry(player.GetShapeshiftForm()))
                speed = form->attackSpeed;
            else
                speed = NativeBaseAttackTime(
                    player, info.HasAttribute(SPELL_ATTR3_REQUIRES_OFF_HAND_WEAPON) ? OFF_ATTACK : BASE_ATTACK);
            if (!speed)
                return std::nullopt;
            base += *speed / 100;
        }
        if (!FitsNativeCost(base))
            return std::nullopt;
        auto modified = ForecastCostModifiers(player, info, static_cast<std::int32_t>(base), allowDiscounts);
        if (!modified)
            return std::nullopt;
        float cost = static_cast<float>(*modified);
        if (!player.IsControlledByPlayer() && info.HasAttribute(SPELL_ATTR0_SCALES_WITH_CREATURE_LEVEL))
        {
            auto const* spell = sGtNPCManaCostScalerStore.LookupEntry(info.SpellLevel - 1);
            auto const* caster = sGtNPCManaCostScalerStore.LookupEntry(player.GetLevel() - 1);
            if (spell && caster)
            {
                if (!std::isfinite(spell->ratio) || spell->ratio <= 0 || !std::isfinite(caster->ratio) ||
                    caster->ratio < 0)
                    return std::nullopt;
                cost *= caster->ratio / spell->ratio;
                if (!FitsNativeCost(cost))
                    return std::nullopt;
                cost = static_cast<float>(static_cast<std::int32_t>(cost));
            }
        }
        float multiplier = player.GetFloatValue(static_cast<uint16>(UNIT_FIELD_POWER_COST_MULTIPLIER) + school);
        if (!std::isfinite(multiplier))
            return std::nullopt;
        if (!allowDiscounts)
        {
            auto withoutDiscounts =
                SchoolCostWithoutDiscounts(player, school, SPELL_AURA_MOD_POWER_COST_SCHOOL_PCT, multiplier, 0.01);
            if (!withoutDiscounts)
                return std::nullopt;
            multiplier = static_cast<float>(*withoutDiscounts);
        }
        cost *= 1.0f + multiplier;
        if (!FitsNativeCost(cost))
            return std::nullopt;
        result.CostUpperBound = static_cast<std::uint32_t>(std::max(0, static_cast<std::int32_t>(cost)));
    }
    if (info.PowerType == POWER_RUNE && info.RuneCostID)
    {
        auto const* runes = sSpellRuneCostStore.LookupEntry(info.RuneCostID);
        if (!runes)
            return std::nullopt;
        if (!runes->NoRuneCost())
        {
            if (!player.IsClass(CLASS_DEATH_KNIGHT, CLASS_CONTEXT_ABILITY))
                return std::nullopt;
            result.RuneBased = true;
            for (std::size_t type = 0; type < result.RunesRequired.size(); ++type)
            {
                if (runes->RuneCost[type] > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()))
                    return std::nullopt;
                auto cost = ForecastCostModifiers(player, info, runes->RuneCost[type], allowDiscounts);
                if (!cost)
                    return std::nullopt;
                result.RunesRequired[type] = std::max(0, *cost);
            }
            // Normal native character initialization owns rune storage, as it does in CheckRuneCost.
            for (std::uint8_t slot = 0; slot < MAX_RUNES; ++slot)
            {
                auto type = player.GetCurrentRune(slot);
                if (type >= NUM_RUNE_TYPES)
                    return std::nullopt;
                if (!player.GetRuneCooldown(slot))
                    ++result.RunesReady[type];
            }
        }
    }
    return result.IsValid() ? std::optional{result} : std::nullopt;
}
}  // namespace

std::optional<SupportPowerBudget> ForecastSupportPower(Player const& player, SpellInfo const& info)
{
    return ForecastSupportPowerImpl(player, info, true);
}

std::optional<SupportPowerBudget> ForecastSupportPowerWithoutDiscounts(Player const& player, SpellInfo const& info)
{
    return ForecastSupportPowerImpl(player, info, false);
}
std::optional<SupportAuraPowerRate> ObserveSupportAuraPowerRate(Player const& player, SpellInfo const& info)
{
    if (!info.Id || sSpellMgr->GetSpellInfo(info.Id) != &info || !player.GetLevel() ||
        (info.PowerType != POWER_HEALTH && (info.PowerType < 0 || info.PowerType >= MAX_POWERS)))
        return std::nullopt;
    auto rate = static_cast<std::uint64_t>(info.ManaPerSecond) +
                static_cast<std::uint64_t>(info.ManaPerSecondPerLevel) * player.GetLevel();
    if (rate > static_cast<std::uint64_t>(std::numeric_limits<std::int32_t>::max()) ||
        (rate && info.HasAttribute(SPELL_ATTR2_NO_TARGET_PER_SECOND_COST)))
        return std::nullopt;
    return SupportAuraPowerRate{info.PowerType, static_cast<std::uint32_t>(rate)};
}
}  // namespace PlayerbotPve
