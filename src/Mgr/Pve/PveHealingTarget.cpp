/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveHealingTarget.h"

#include <algorithm>
#include <limits>
#include <set>
#include <tuple>

#include "Group.h"
#include "Map.h"
#include "Player.h"
#include "PveManaWorkload.h"
#include "PveReadinessRuntime.h"
#include "PveRunMapStore.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "SupportCriticalHealStage.h"
#include "SupportDirectHealTakenStage.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
bool PveHealingCastInput::IsValid() const
{
    auto limit = static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max());
    return Generation && SampledAt && Mana <= MaximumMana && MaximumMana <= limit &&
           (Availability == Readiness::Ready || Availability == Readiness::NotReady ||
            Availability == Readiness::Unknown) &&
           (!SingleCastMana || *SingleCastMana <= limit) && (!CastOccupancyMs || *CastOccupancyMs <= 120000) &&
           (!GlobalCooldownMs || *GlobalCooldownMs <= 120000) && (!StartDelayMs || *StartDelayMs <= 120000) &&
           (!PendingMana || *PendingMana <= limit);
}

std::optional<PveHealingCastInput> BuildPveHealingCastInput(PveReadinessSnapshot const& snapshot,
                                                            PveSpellFact const& spell)
{
    if (!snapshot.Ticket.Actor.IsValid() || !snapshot.Ticket.Generation || !snapshot.Ticket.SampledAt ||
        snapshot.Spells.size() > SupportAbilityDefinitions.size() + 64 ||
        std::none_of(snapshot.Spells.begin(), snapshot.Spells.end(),
                     [&](auto const& observed) { return &observed == &spell; }) ||
        !spell.RequestedSpell || !spell.LearnedSpell)
        return std::nullopt;
    PveHealingCastInput result;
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
    if (spell.Timing && !spell.Timing->ChannelDuration && !spell.Timing->SummonDuration &&
        !spell.Timing->TotemSlotCount && !spell.Timing->ExclusivePet)
    {
        result.CastOccupancyMs = std::uint32_t{spell.Timing->CastOccupancy};
        result.GlobalCooldownMs = std::uint32_t{spell.Timing->GlobalCooldown};
    }
    return result.IsValid() ? std::optional(result) : std::nullopt;
}

bool PveHealingTargetRequest::IsValid() const
{
    return Caster.IsValid() && Recipient.IsValid() && RequestedSpell && LearnedSpell && Effect < 3;
}

bool IsPveSimpleDirectHealRoot(std::uint32_t root)
{
    switch (root)
    {
        case 635:
        case 19750:
        case 2060:
        case 2061:
        case 331:
        case 8004:
        case 5185:
        case 8936:
            return true;
        default:
            return false;
    }
}

bool PveHealingTargetFact::IsCurrent(PveHealingTargetRequest const& expected, std::uint64_t group, std::uint32_t map,
                                     std::uint32_t instance, std::uint8_t difficulty, std::uint32_t commonPhase,
                                     Milliseconds now) const
{
    return Source.IsValid() && Source == expected && CanonicalRoot && group && Group == group && MapId == map &&
           InstanceId == instance && Difficulty == difficulty && commonPhase &&
           (CasterPhaseMask & RecipientPhaseMask & commonPhase) && CasterHealth && CasterMaximumHealth &&
           CasterHealth <= CasterMaximumHealth && RecipientHealth && RecipientMaximumHealth &&
           RecipientHealth <= RecipientMaximumHealth && SampledAt && now >= SampledAt &&
           now - SampledAt <= MaximumAge && Done.Minimum <= Done.Maximum && Taken.Minimum <= Taken.Maximum &&
           Done.Maximum <= std::numeric_limits<std::int32_t>::max() &&
           Taken.Maximum <= std::numeric_limits<std::int32_t>::max() &&
           (!CastInput || (CastInput->IsValid() && CastInput->SampledAt <= SampledAt && now >= CastInput->SampledAt &&
                           now - CastInput->SampledAt <= MaximumAge)) &&
           (!IfCritical || (IfCritical->Minimum <= IfCritical->Maximum &&
                            IfCritical->Maximum <= std::numeric_limits<std::int32_t>::max())) &&
           (!IfTakenUnchanged || IfTakenUnchanged->IsConsistent(Taken, RecipientHealth, RecipientMaximumHealth)) &&
           (!IfCriticalUnchanged ||
            (IfCritical && IfCriticalUnchanged->IsConsistent(*IfCritical, RecipientHealth, RecipientMaximumHealth)));
}

std::optional<PveHealingTargetFact> ObservePveHealingTarget(Player& caster, PlayerbotAI* casterAi, Player& recipient,
                                                            PlayerbotAI* recipientAi,
                                                            PveHealingTargetRequest const& request)
{
    static_assert(MAX_SPELL_EFFECTS == 3);
    if (!request.IsValid() || CapturePveActor(&caster, casterAi) != request.Caster ||
        CapturePveActor(&recipient, recipientAi) != request.Recipient || caster.GetSession()->IsLoggingOut() ||
        recipient.GetSession()->IsLoggingOut() || !caster.GetMap() || caster.GetMap() != recipient.GetMap() ||
        !caster.GetGroup() || caster.GetGroup() != recipient.GetGroup())
        return std::nullopt;
    auto const* info = sSpellMgr->GetSpellInfo(request.LearnedSpell);
    auto const* requested = sSpellMgr->GetSpellInfo(request.RequestedSpell);
    if (!info || !requested || info->GetFirstRankSpell()->Id != requested->GetFirstRankSpell()->Id)
        return std::nullopt;
    PveHealingTargetFact result;
    result.Source = request;
    result.CanonicalRoot = info->GetFirstRankSpell()->Id;
    result.Group = caster.GetGroup()->GetGUID().GetRawValue();
    auto* map = caster.GetMap();
    result.MapId = map->GetId();
    result.InstanceId = map->GetInstanceId();
    result.Difficulty = map->GetDifficulty();
    result.CasterPhaseMask = caster.GetPhaseMask();
    result.RecipientPhaseMask = recipient.GetPhaseMask();
    result.CasterHealth = caster.GetHealth();
    result.CasterMaximumHealth = caster.GetMaxHealth();
    result.RecipientHealth = recipient.GetHealth();
    result.RecipientMaximumHealth = recipient.GetMaxHealth();
    auto done = ObserveSupportDirectHealStage(caster, recipient, *info, request.Effect);
    if (!done)
        return std::nullopt;
    auto taken = ObserveSupportDirectHealTakenStage(caster, recipient, *info, *done);
    if (taken)
    {
        result.IfCritical = ObserveSupportCriticalHealStage(caster, *info, *taken);
        result.IfTakenUnchanged = ObserveSupportHealHealthStage(caster, recipient, *info, *taken);
        if (result.IfCritical)
            result.IfCriticalUnchanged = ObserveSupportHealHealthStage(caster, recipient, *info, *result.IfCritical);
    }
    if (!taken || CapturePveActor(&caster, casterAi) != request.Caster ||
        CapturePveActor(&recipient, recipientAi) != request.Recipient || caster.GetSession()->IsLoggingOut() ||
        recipient.GetSession()->IsLoggingOut() || caster.GetMap() != map || recipient.GetMap() != map ||
        !caster.GetGroup() || caster.GetGroup() != recipient.GetGroup() ||
        caster.GetGroup()->GetGUID().GetRawValue() != result.Group || caster.GetPhaseMask() != result.CasterPhaseMask ||
        recipient.GetPhaseMask() != result.RecipientPhaseMask || caster.GetHealth() != result.CasterHealth ||
        caster.GetMaxHealth() != result.CasterMaximumHealth || recipient.GetHealth() != result.RecipientHealth ||
        recipient.GetMaxHealth() != result.RecipientMaximumHealth)
        return std::nullopt;
    result.Done = *done;
    result.Taken = *taken;
    result.SampledAt = MonotonicNow();
    if (!result.IsCurrent(request, result.Group, result.MapId, result.InstanceId, result.Difficulty,
                          result.CasterPhaseMask & result.RecipientPhaseMask, result.SampledAt))
        return std::nullopt;
    return result;
}

bool IsPveHealingTargetsReportCurrent(PveRunMapReadiness const& report, PveStagedRunFrame const& frame,
                                      Milliseconds now)
{
    if (!report.HealingTargets || report.HealingTargets->empty() ||
        report.HealingTargets->size() > PveHealingTargetFact::MaximumFacts || report.Control != frame.Control ||
        report.Publication != frame.Publication || !frame.IsCurrent(now) || !report.SampledAt ||
        report.SampledAt > now || now - report.SampledAt > PveHealingTargetFact::MaximumAge)
        return false;
    std::set<std::tuple<std::uint64_t, std::uint64_t, std::uint32_t, std::uint8_t>> seen;
    auto origin = frame.SourcePublishedAt ? frame.SourcePublishedAt : frame.PublishedAt;
    if (!origin || origin > frame.PublishedAt)
        return false;
    for (auto const& fact : *report.HealingTargets)
    {
        auto caster = std::find_if(frame.Members.begin(), frame.Members.end(),
                                   [&](auto const& m) { return m.Actor.Ticket.Actor == fact.Source.Caster; });
        auto recipient = std::find_if(frame.Members.begin(), frame.Members.end(),
                                      [&](auto const& m) { return m.Actor.Ticket.Actor == fact.Source.Recipient; });
        if (caster == frame.Members.end() || recipient == frame.Members.end() || caster->Role != Role::Healer ||
            recipient->Role != Role::Tank || !IsPveSimpleDirectHealRoot(fact.CanonicalRoot) ||
            !seen.emplace(fact.Source.Caster.Guid, fact.Source.Recipient.Guid, fact.CanonicalRoot, fact.Source.Effect)
                 .second ||
            (fact.CastInput &&
             (fact.CastInput->Generation != caster->Actor.Ticket.Generation || fact.CastInput->SampledAt < origin)) ||
            fact.SampledAt < origin || fact.SampledAt > report.SampledAt ||
            !fact.IsCurrent(fact.Source, frame.Group, frame.ProfileId, frame.Instance, frame.Difficulty,
                            caster->Actor.PhaseMask & recipient->Actor.PhaseMask, now))
            return false;
    }
    return true;
}
}  // namespace PlayerbotPve
