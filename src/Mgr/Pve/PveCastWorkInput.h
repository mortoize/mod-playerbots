/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_CAST_WORK_INPUT_H
#define PLAYERBOTS_PVE_CAST_WORK_INPUT_H

#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>

#include "PveManaWorkload.h"

namespace PlayerbotPve
{
// Values copied from the same owner-map readiness sample as the target observation.
// Availability covers current spell requirements; this is not native cast admission or future HPS.
struct PveCastWorkInput
{
    std::uint64_t Generation = 0;
    Milliseconds SampledAt = 0;
    std::uint32_t Mana = 0;
    std::uint32_t MaximumMana = 0;
    Readiness Availability = Readiness::Unknown;
    std::optional<std::uint64_t> SingleCastMana;
    std::optional<std::uint32_t> CastOccupancyMs;
    std::optional<std::uint32_t> GlobalCooldownMs;
    std::optional<std::uint32_t> StartDelayMs;
    std::optional<std::uint32_t> PendingMana;
    bool IsValid() const;
    bool operator==(PveCastWorkInput const&) const = default;
};

std::optional<PveCastWorkInput> BuildPveCastWorkInput(PveReadinessSnapshot const& snapshot, PveSpellFact const& spell);

inline bool PveCastWorkInput::IsValid() const
{
    auto limit = static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max());
    return Generation && SampledAt && Mana <= MaximumMana && MaximumMana <= limit &&
           (Availability == Readiness::Ready || Availability == Readiness::NotReady ||
            Availability == Readiness::Unknown) &&
           (!SingleCastMana || *SingleCastMana <= limit) && (!CastOccupancyMs || *CastOccupancyMs <= 120000) &&
           (!GlobalCooldownMs || *GlobalCooldownMs <= 120000) && (!StartDelayMs || *StartDelayMs <= 120000) &&
           (!PendingMana || *PendingMana <= limit);
}

inline std::optional<PveCastWorkInput> BuildPveCastWorkInput(PveReadinessSnapshot const& snapshot,
                                                             PveSpellFact const& spell)
{
    if (!snapshot.Ticket.Actor.IsValid() || !snapshot.Ticket.Generation || !snapshot.Ticket.SampledAt ||
        snapshot.Spells.size() > SupportAbilityDefinitions.size() + 64 ||
        std::none_of(snapshot.Spells.begin(), snapshot.Spells.end(),
                     [&](auto const& observed) { return &observed == &spell; }) ||
        !spell.RequestedSpell || !spell.LearnedSpell)
        return std::nullopt;
    PveCastWorkInput result;
    result.Generation = snapshot.Ticket.Generation;
    result.SampledAt = snapshot.Ticket.SampledAt;
    result.Mana = snapshot.Mana;
    result.MaximumMana = snapshot.MaximumMana;
    result.Availability = Readiness::Ready;
    for (auto state :
         {spell.Knowledge, spell.Reagents, spell.Equipment, spell.Tools, spell.Form, spell.SchoolAvailability,
          !spell.CooldownRemaining   ? Readiness::Unknown
          : *spell.CooldownRemaining ? Readiness::NotReady
                                     : Readiness::Ready})
    {
        if (state != Readiness::Ready && state != Readiness::NotReady && state != Readiness::Unknown)
            return std::nullopt;
        if (state == Readiness::NotReady || (state == Readiness::Unknown && result.Availability == Readiness::Ready))
            result.Availability = state;
    }
    PveManaSpellWork work;
    work.Family = spell.Family;
    work.Spell = spell.Family == AbilityFamily::Unknown ? spell.RequestedSpell : 0;
    work.Casts = 1;
    if (auto cost = EstimatePveManaWorkloadCost(snapshot, std::span(&work, 1)))
        result.SingleCastMana = cost->TotalMana;
    if (snapshot.PendingCastMana)
        result.PendingMana = std::uint32_t{*snapshot.PendingCastMana};
    if (spell.CastStartDelay)
        result.StartDelayMs = std::uint32_t{*spell.CastStartDelay};
    // SummonDuration also contains ordinary aura duration in the native budget.
    // Qualify actual effect kinds: NONE, SCHOOL_DAMAGE, APPLY_AURA and HEAL only.
    bool ordinaryDirect =
        spell.Scaling && spell.Scaling->Spell == spell.LearnedSpell &&
        std::all_of(spell.Scaling->EffectTypes.begin(), spell.Scaling->EffectTypes.end(),
                    [](auto effect) { return effect == 0 || effect == 2 || effect == 6 || effect == 10; }) &&
        std::any_of(spell.Scaling->EffectTypes.begin(), spell.Scaling->EffectTypes.end(),
                    [](auto effect) { return effect == 2 || effect == 10; });
    if (ordinaryDirect && spell.Timing && !spell.Timing->ChannelDuration && !spell.Timing->TotemSlotCount &&
        !spell.Timing->ExclusivePet)
    {
        result.CastOccupancyMs = std::uint32_t{spell.Timing->CastOccupancy};
        result.GlobalCooldownMs = std::uint32_t{spell.Timing->GlobalCooldown};
    }
    return result.IsValid() ? std::optional(result) : std::nullopt;
}

}  // namespace PlayerbotPve

#endif
