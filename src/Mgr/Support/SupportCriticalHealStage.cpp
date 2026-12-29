/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "SupportCriticalHealStage.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "Player.h"
#include "SpellAuraEffects.h"
#include "SpellInfo.h"
#include "SupportHealingPercent.h"
#include "SupportOutputSpellModifiers.h"

namespace PlayerbotPve
{
namespace
{
bool FitsSignedFloat(float value)
{
    return std::isfinite(value) && static_cast<double>(value) >= std::numeric_limits<std::int32_t>::min() &&
           static_cast<double>(value) <= std::numeric_limits<std::int32_t>::max();
}
}  // namespace

std::optional<SupportDirectHealStageRange> ObserveSupportCriticalHealStage(Player& caster, SpellInfo const& info,
                                                                           SupportDirectHealStageRange const& taken)
{
    if (taken.Minimum > taken.Maximum || taken.Maximum > std::numeric_limits<std::int32_t>::max() ||
        (info.DmgClass != SPELL_DAMAGE_CLASS_MAGIC && info.DmgClass != SPELL_DAMAGE_CLASS_NONE) ||
        !ObserveSupportHealingPercentDone(caster, caster, info))
        return std::nullopt;
    auto transform = ObserveSupportCriticalHealingModifier(caster, info);
    if (!transform)
        return std::nullopt;
    auto const& effects = caster.GetAuraEffectsByType(SPELL_AURA_MOD_CRITICAL_HEALING_AMOUNT);
    if (effects.size() > 256 ||
        !std::all_of(effects.begin(), effects.end(), [](auto const* effect)
                     { return effect && effect->GetAmount() != std::numeric_limits<std::int32_t>::min(); }))
        return std::nullopt;
    // The pinned multiplier getter reads aura amounts/stack rules only. The full native critical
    // helper applies spell mods and must never be used as a planning/observation API.
    float multiplier = caster.GetTotalAuraMultiplier(SPELL_AURA_MOD_CRITICAL_HEALING_AMOUNT);
    if (!std::isfinite(multiplier) || multiplier < 0.0f)
        return std::nullopt;
    auto bonus = [&](std::uint32_t value) -> std::optional<std::int32_t>
    {
        // Native MAGIC/NONE first halves using integer division, then ApplySpellMod converts its
        // int32 input to float and truncates once after additive percentages and the flat term.
        auto modified = transform->Preview(static_cast<float>(value / 2));
        if (!modified || !FitsSignedFloat(*modified))
            return std::nullopt;
        return static_cast<std::int32_t>(*modified);
    };
    auto first = bonus(taken.Minimum);
    auto last = bonus(taken.Maximum);
    if (!first || !last)
        return std::nullopt;
    // Keep a conservative envelope even when a negative modifier makes damage+positiveBonus
    // nonmonotone. Independent source/bonus bounds include an interior zero-bonus crossing.
    std::uint64_t minimum = static_cast<std::uint64_t>(taken.Minimum) + std::max(0, std::min(*first, *last));
    std::uint64_t maximum = static_cast<std::uint64_t>(taken.Maximum) + std::max(0, std::max(*first, *last));
    if (maximum > std::numeric_limits<std::uint32_t>::max())
        return std::nullopt;
    auto finish = [&](std::uint64_t value) -> std::optional<std::uint32_t>
    {
        float native = static_cast<float>(static_cast<std::uint32_t>(value)) * multiplier;
        if (!FitsSignedFloat(native) || native < 0.0f)
            return std::nullopt;
        return static_cast<std::uint32_t>(static_cast<std::int32_t>(native));
    };
    auto low = finish(minimum);
    auto high = finish(maximum);
    if (!low || !high || *low > *high)
        return std::nullopt;
    return SupportDirectHealStageRange{*low, *high};
}
}  // namespace PlayerbotPve
