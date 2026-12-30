/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveUkForgeHealing.h"

#include <algorithm>

#include "PveRunMapStore.h"
#include "SharedDefines.h"

namespace PlayerbotPve
{
std::optional<PveUkForgeHealing> ForecastPveUkForgeHealing(PveRunMapReadiness const& report,
                                                           PveStagedRunFrame const& frame, Milliseconds now,
                                                           std::uint32_t horizonMs)
{
    constexpr std::uint32_t FlashHeal = 2061;
    constexpr std::uint32_t MaximumHorizonMs = 120000;
    constexpr std::uint32_t ReservePercent = 20;
    if (frame.ProfileId != 574 || frame.ProfileVersion != 1 || frame.Difficulty > 1 || frame.Members.size() != 5 ||
        horizonMs > MaximumHorizonMs || !IsPveHealingTargetsReportCurrent(report, frame, now))
        return std::nullopt;

    auto healer = std::find_if(frame.Members.begin(), frame.Members.end(),
                               [](auto const& member) { return member.Role == Role::Healer; });
    if (healer == frame.Members.end() || healer->Actor.Class != CLASS_PRIEST)
        return std::nullopt;

    auto const& targets = *report.HealingTargets;
    auto fact = std::find_if(targets.begin(), targets.end(), [](auto const& target)
                             { return target.CanonicalRoot == FlashHeal && target.Source.Effect == 0; });
    if (fact == targets.end() || fact->Source.Caster != healer->Actor.Ticket.Actor || !fact->IfTakenUnchanged ||
        !fact->CastInput)
        return std::nullopt;

    auto const& input = *fact->CastInput;
    if (input.Availability != Readiness::Ready || !input.MaximumMana || !input.SingleCastMana ||
        !input.CastOccupancyMs || !*input.CastOccupancyMs || !input.GlobalCooldownMs || !input.StartDelayMs ||
        !input.PendingMana)
        return std::nullopt;

    PveUkForgeHealing result;
    result.Caster = fact->Source.Caster;
    result.Recipient = fact->Source.Recipient;
    result.Spell = fact->Source.LearnedSpell;
    result.FirstHealAtMs = *input.StartDelayMs + *input.CastOccupancyMs;
    result.CadenceMs = std::max(*input.CastOccupancyMs, *input.GlobalCooldownMs);
    result.ManaPerCast = static_cast<std::uint32_t>(*input.SingleCastMana);
    result.PendingMana = *input.PendingMana;
    result.ManaRemaining = input.Mana - std::min(input.Mana, result.PendingMana);
    result.HealingPerCastMinimum = fact->IfTakenUnchanged->AfterAbsorb.Minimum;
    auto reserve = (std::uint64_t{input.MaximumMana} * ReservePercent + 99) / 100;
    if (horizonMs < result.FirstHealAtMs || result.PendingMana > input.Mana || result.ManaRemaining < reserve)
        return result;

    result.Casts = 1 + (horizonMs - result.FirstHealAtMs) / result.CadenceMs;
    if (result.ManaPerCast)
    {
        auto affordable = (result.ManaRemaining - reserve) / result.ManaPerCast;
        result.Casts = static_cast<std::uint32_t>(std::min<std::uint64_t>(result.Casts, affordable));
        result.ManaRemaining -= result.Casts * result.ManaPerCast;
    }
    result.PotentialHealingMinimum = std::uint64_t{result.Casts} * result.HealingPerCastMinimum;
    return result;
}
}  // namespace PlayerbotPve
