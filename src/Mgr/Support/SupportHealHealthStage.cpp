/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "SupportHealHealthStage.h"

#include <algorithm>
#include <limits>

#include "Player.h"
#include "SpellAuraEffects.h"
#include "SpellInfo.h"
#include "SupportHealingPercent.h"

namespace PlayerbotPve
{
std::optional<SupportHealHealthStage> PreviewSupportHealHealthStage(SupportDirectHealStageRange const& input,
                                                                    std::uint32_t matchingAbsorb, std::uint32_t health,
                                                                    std::uint32_t maximumHealth)
{
    constexpr auto signedMaximum = static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max());
    if (input.Minimum > input.Maximum || input.Maximum > signedMaximum || matchingAbsorb > signedMaximum || !health ||
        health > maximumHealth || maximumHealth > signedMaximum)
        return std::nullopt;
    SupportHealHealthStage result;
    result.Input = input;
    result.MatchingAbsorb = matchingAbsorb;
    result.RecipientHealth = health;
    result.RecipientMaximumHealth = maximumHealth;
    result.Absorbed = {std::min(input.Minimum, matchingAbsorb), std::min(input.Maximum, matchingAbsorb)};
    result.AfterAbsorb = {input.Minimum - result.Absorbed.Minimum, input.Maximum - result.Absorbed.Maximum};
    // Native ModifyHealth adds the signed input to signed current health before the maximum-health clamp.
    if (result.AfterAbsorb.Maximum > signedMaximum - health)
        return std::nullopt;
    auto missing = maximumHealth - health;
    result.HealthGainIfUnchanged = {std::min(result.AfterAbsorb.Minimum, missing),
                                    std::min(result.AfterAbsorb.Maximum, missing)};
    result.OverhealIfUnchanged = {result.AfterAbsorb.Minimum - result.HealthGainIfUnchanged.Minimum,
                                  result.AfterAbsorb.Maximum - result.HealthGainIfUnchanged.Maximum};
    return result;
}

bool SupportHealHealthStage::IsConsistent(SupportDirectHealStageRange const& input, std::uint32_t health,
                                          std::uint32_t maximumHealth) const
{
    auto expected = PreviewSupportHealHealthStage(input, MatchingAbsorb, health, maximumHealth);
    return expected && *this == *expected;
}

std::optional<SupportHealHealthStage> ObserveSupportHealHealthStage(Player& caster, Player& recipient,
                                                                    SpellInfo const& info,
                                                                    SupportDirectHealStageRange const& input)
{
    if (!ObserveSupportHealingPercentDone(caster, recipient, info))
        return std::nullopt;
    constexpr std::size_t maximumEffects = 256;
    auto const& effects = recipient.GetAuraEffectsByType(SPELL_AURA_SCHOOL_HEAL_ABSORB);
    if (effects.size() > maximumEffects)
        return std::nullopt;
    std::uint64_t total = 0;
    for (auto const* effect : effects)
    {
        if (!effect)
            return std::nullopt;
        if (!(effect->GetMiscValue() & info.SchoolMask) || effect->GetAmount() <= 0)
            continue;
        total += static_cast<std::uint32_t>(effect->GetAmount());
        // Native CalcHealAbsorb evaluates currentAmount + accumulatedAbsorb as int32.
        // A bounded total keeps every possible input and list order within that signed domain.
        if (total > static_cast<std::uint64_t>(std::numeric_limits<std::int32_t>::max()))
            return std::nullopt;
    }
    return PreviewSupportHealHealthStage(input, static_cast<std::uint32_t>(total), recipient.GetHealth(),
                                         recipient.GetMaxHealth());
}
}  // namespace PlayerbotPve
