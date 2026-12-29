/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "SupportNativeDamagePower.h"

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
            effect->GetSpellInfo()->Effects[effect->GetEffIndex()].ApplyAuraName != type)
            return false;
    return true;
}

}  // namespace

std::optional<std::int32_t> ObserveSupportNativeDamagePower(Player& caster, SpellInfo const& info)
{
    if (!info.Id || sSpellMgr->GetSpellInfo(info.Id) != &info)
        return std::nullopt;
    return ObserveSupportNativeDamagePower(caster, info.SchoolMask);
}

std::optional<std::int32_t> ObserveSupportNativeDamagePower(Player& caster, std::uint32_t schoolMask)
{
    if (!schoolMask || (schoolMask & ~127u) || !caster.IsInWorld() || caster.IsDuringRemoveFromWorld() ||
        caster.IsBeingTeleported())
        return std::nullopt;
    std::uint64_t budget =
        static_cast<std::uint64_t>(caster.GetBaseSpellPowerBonus()) + caster.GetBaseSpellDamageBonus();
    if (budget > NativeLimit || !BoundedEffects(caster, SPELL_AURA_MOD_DAMAGE_DONE) ||
        !BoundedEffects(caster, SPELL_AURA_MOD_SPELL_DAMAGE_OF_STAT_PERCENT) ||
        !BoundedEffects(caster, SPELL_AURA_MOD_SPELL_DAMAGE_OF_ATTACK_POWER))
        return std::nullopt;
    for (auto const* effect : caster.GetAuraEffectsByType(SPELL_AURA_MOD_DAMAGE_DONE))
    {
        auto const* aura = effect->GetSpellInfo();
        if ((effect->GetMiscValue() & schoolMask) && aura->EquippedItemClass == -1 &&
            !aura->EquippedItemInventoryTypeMask && !AddAbsoluteBudget(budget, effect->GetAmount()))
            return std::nullopt;
    }
    for (auto const* effect : caster.GetAuraEffectsByType(SPELL_AURA_MOD_SPELL_DAMAGE_OF_STAT_PERCENT))
    {
        if (!(effect->GetMiscValue() & schoolMask))
            continue;
        // The native damage getter uses MiscValueB; the healing getter uses a different field.
        auto stat = effect->GetMiscValueB();
        if (stat < 0 || stat >= MAX_STATS)
            return std::nullopt;
        float value = caster.GetStat(static_cast<Stats>(stat));
        float percent = static_cast<float>(effect->GetAmount());
        if (!std::isfinite(value) || value < 0 || !AddFloatBudget(budget, value * std::abs(percent) / 100.0f))
            return std::nullopt;
    }
    std::uint64_t attackPercent = 0;
    for (auto const* effect : caster.GetAuraEffectsByType(SPELL_AURA_MOD_SPELL_DAMAGE_OF_ATTACK_POWER))
        if ((effect->GetMiscValue() & schoolMask) && !AddAbsoluteBudget(attackPercent, effect->GetAmount()))
            return std::nullopt;
    // The native getter evaluates AP conversion even without a matching percentage. Its AP
    // getter first adds signed32 base plus two signed16 modifiers; cancellation cannot hide
    // an overflowing native prefix. No recipient-bonus AP branch is used here.
    auto attackPower = ObserveSupportNativeAttackPower(caster, BASE_ATTACK);
    if (!attackPower || !AddFloatBudget(budget, *attackPower * static_cast<float>(attackPercent) / 100.0f))
        return std::nullopt;
    // Absolute budgets bound every native sum prefix, same-effect subset and float-to-int conversion.
    return caster.SpellBaseDamageBonusDone(static_cast<SpellSchoolMask>(schoolMask));
}
}  // namespace PlayerbotPve
