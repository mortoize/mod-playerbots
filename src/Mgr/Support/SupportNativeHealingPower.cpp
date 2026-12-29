/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "SupportNativeHealingPower.h"

#include <cmath>
#include <limits>

#include "Player.h"
#include "SpellAuraEffects.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "SupportNativeAttackPower.h"

namespace PlayerbotPve
{
namespace
{
constexpr auto NativeLimit = std::numeric_limits<std::int32_t>::max();

bool AddAbsoluteBudget(std::uint64_t& budget, std::int32_t amount)
{
    auto wide = static_cast<std::int64_t>(amount);
    budget += static_cast<std::uint64_t>(wide < 0 ? -wide : wide);
    return budget <= NativeLimit;
}

bool AddFloatBudget(std::uint64_t& budget, float worst)
{
    if (!std::isfinite(worst) || worst < 0 || static_cast<double>(worst) > NativeLimit)
        return false;
    budget += static_cast<std::uint64_t>(std::ceil(worst));
    return budget <= NativeLimit;
}
bool BoundedEffects(Player const& caster, AuraType type)
{
    auto const& effects = caster.GetAuraEffectsByType(type);
    if (effects.size() > 256)
        return false;
    for (auto const* effect : effects)
        if (!effect || !effect->GetBase() || !effect->GetSpellInfo() || effect->GetEffIndex() >= MAX_SPELL_EFFECTS ||
            effect->GetBase()->GetEffect(effect->GetEffIndex()) != effect ||
            effect->GetSpellInfo()->Effects[effect->GetEffIndex()].ApplyAuraName != type)
            return false;
    return true;
}
}  // namespace

std::optional<std::int32_t> ObserveSupportNativeHealingPower(Player& caster, SpellInfo const& info)
{
    if (!info.Id || sSpellMgr->GetSpellInfo(info.Id) != &info)
        return std::nullopt;
    return ObserveSupportNativeHealingPower(caster, info.SchoolMask);
}

std::optional<std::int32_t> ObserveSupportNativeHealingPower(Player& caster, std::uint32_t schoolMask)
{
    if (!schoolMask || (schoolMask & ~127u) || !caster.IsInWorld() || caster.IsDuringRemoveFromWorld() ||
        caster.IsBeingTeleported())
        return std::nullopt;
    std::uint64_t budget =
        static_cast<std::uint64_t>(caster.GetBaseSpellPowerBonus()) + caster.GetBaseSpellHealingBonus();
    if (budget > NativeLimit)
        return std::nullopt;
    auto const& fixed = caster.GetAuraEffectsByType(SPELL_AURA_MOD_HEALING_DONE);
    auto const& stat = caster.GetAuraEffectsByType(SPELL_AURA_MOD_SPELL_HEALING_OF_STAT_PERCENT);
    auto const& attack = caster.GetAuraEffectsByType(SPELL_AURA_MOD_SPELL_HEALING_OF_ATTACK_POWER);
    if (!BoundedEffects(caster, SPELL_AURA_MOD_HEALING_DONE) ||
        !BoundedEffects(caster, SPELL_AURA_MOD_SPELL_HEALING_OF_STAT_PERCENT) ||
        !BoundedEffects(caster, SPELL_AURA_MOD_SPELL_HEALING_OF_ATTACK_POWER))
        return std::nullopt;
    for (auto const* effect : fixed)
    {
        if (!effect)
            return std::nullopt;
        if ((!effect->GetMiscValue() || (effect->GetMiscValue() & schoolMask)) &&
            !AddAbsoluteBudget(budget, effect->GetAmount()))
            return std::nullopt;
    }
    for (auto const* effect : stat)
    {
        if (!effect || !effect->GetSpellInfo() || effect->GetEffIndex() >= MAX_SPELL_EFFECTS)
            return std::nullopt;
        auto nativeStat = effect->GetSpellInfo()->Effects[effect->GetEffIndex()].MiscValue;
        if (nativeStat < 0 || nativeStat >= MAX_STATS)
            return std::nullopt;
        float value = caster.GetStat(static_cast<Stats>(nativeStat));
        float percent = static_cast<float>(effect->GetAmount());
        if (!std::isfinite(value) || value < 0 || !AddFloatBudget(budget, value * std::abs(percent) / 100.0f))
            return std::nullopt;
    }
    std::uint64_t attackPercent = 0;
    for (auto const* effect : attack)
    {
        if (!effect)
            return std::nullopt;
        if (effect->GetMiscValue() & schoolMask)
        {
            if (!AddAbsoluteBudget(attackPercent, effect->GetAmount()))
                return std::nullopt;
        }
    }
    // The native base getter evaluates AP conversion even with no matching AP-percent aura.
    auto attackPower = ObserveSupportNativeAttackPower(caster, BASE_ATTACK);
    if (!attackPower || !AddFloatBudget(budget, *attackPower * static_cast<float>(attackPercent) / 100.0f))
        return std::nullopt;
    // The absolute budget bounds every native sum prefix, same-effect subset and float-to-int
    // conversion. Cancellation cannot turn malformed/unsafe inputs into an admitted native call.
    return caster.SpellBaseHealingBonusDone(static_cast<SpellSchoolMask>(schoolMask));
}
}  // namespace PlayerbotPve
