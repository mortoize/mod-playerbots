/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "SupportReservations.h"

#include <algorithm>
#include <iterator>

#include "AutomaticManaSupport.h"
#include "ChannelCoveragePolicy.h"
#include "GuardianCoveragePolicy.h"
#include "ThreatRedirectWitness.h"

namespace PlayerbotPve
{
void SupportReservations::SetContext(GroupContextKey const& context)
{
    if (_context == context)
        return;

    for (auto& [id, task] : _tasks)
    {
        task.AssignmentRevoked = true;
        if (!IsTerminal(task.State) && !task.PreparedIncarnation && !task.CastIncarnation)
            CancelSource(task);
    }
    _context = context;
}

std::size_t SupportReservations::CancelActor(BotIdentity const& actor, SupportReason reason)
{
    std::size_t cancelled = 0;
    for (auto& [id, task] : _tasks)
    {
        if (task.Token.Actor != actor || IsTerminal(task.State) || task.AssignmentRevoked)
            continue;

        task.AssignmentRevoked = true;
        task.Reason = reason;
        if (!task.PreparedIncarnation && !task.CastIncarnation)
            CancelSource(task, reason);
        ++cancelled;
    }
    return cancelled;
}

bool SupportReservations::ChannelClaimConflicts(ResourceClaim const& order, std::uint64_t exceptTask) const
{
    if (!IsChannelCoverageKey(order.Resource) || order.Resource.TargetGuid != _context.GroupGuid ||
        !order.Window.IsValid())
        return true;
    for (auto const& [key, claims] : _resources)
        if (SameChannelCoverage(key, order.Resource))
            for (auto const& claim : claims)
                if (claim.TaskId != exceptTask && claim.Window.Overlaps(order.Window))
                    return true;
    return false;
}

std::size_t SupportReservations::YieldUnstartedChannels(ResourceClaim const& active,
                                                        std::span<BotIdentity const> affected)
{
    if (!IsChannelCoverageKey(active.Resource) || active.Resource.TargetGuid != _context.GroupGuid ||
        !active.Window.IsValid() || affected.empty() || affected.size() > 40)
        return 0;
    std::size_t count = 0;
    for (auto& [id, task] : _tasks)
    {
        if (!IsSharedChannel(task.Family) || task.Token.Context != _context || IsTerminal(task.State) ||
            task.CastIncarnation || task.PreparedIncarnation || task.AssignmentRevoked ||
            std::find(affected.begin(), affected.end(), task.Token.Actor) == affected.end())
            continue;
        for (auto const& claim : task.Claims)
            if (SameChannelCoverage(active.Resource, claim.Resource) && active.Window.Overlaps(claim.Window))
            {
                task.AssignmentRevoked = true;
                CancelSource(task, SupportReason::NativeUnavailable);
                ++count;
                break;
            }
    }
    return count;
}

SupportDecision SupportReservations::Reserve(SupportTask const& task, Milliseconds now)
{
    if (!task.Token.IsValid() || task.Token.Context != _context || !task.Trigger.CanStart() || task.AssignmentRevoked ||
        task.PreparedIncarnation || task.CastIncarnation || task.NativeSourceGuid || task.NativeSourceEndedAt)
        return SupportDecision::Reject(SupportReason::StaleContext);
    if (!task.CastWindow.IsValid() || !task.EffectWindow.IsValid() || task.CastWindow.End <= now ||
        (task.CastWindow.Begin > now && task.CastWindow.Begin - now > PlanningHorizon) || task.Claims.empty() ||
        task.Claims.size() > MaximumClaims || task.Recipients.size() > 25 || task.MinimumRecipients > 25 ||
        task.MinimumPulses > 64 ||
        (task.CoverageWindow.IsValid() &&
         (task.CoverageWindow.Begin < task.EffectWindow.Begin || task.CoverageWindow.End > task.EffectWindow.End)))
        return SupportDecision::Reject(SupportReason::UnknownState);
    if (_tasks.count(task.Token.Id) || _tasks.size() >= MaximumTasks)
        return SupportDecision::Reject(SupportReason::ConflictingClaim);
    std::vector<ResourceKey> seen;
    for (auto const& claim : task.Claims)
    {
        if (!claim.Resource.IsValid() || !claim.Window.IsValid() || claim.Window.End <= now ||
            (claim.Resource.ActorGuid && claim.Resource.ActorGuid != task.Token.Actor.Guid))
            return SupportDecision::Reject(SupportReason::UnknownState);
        if (std::find(seen.begin(), seen.end(), claim.Resource) != seen.end())
            return SupportDecision::Reject(SupportReason::ConflictingClaim);
        if (IsChannelCoverageKey(claim.Resource) && ChannelClaimConflicts(claim))
            return SupportDecision::Reject(SupportReason::ResourceReserved);
        seen.push_back(claim.Resource);
        auto found = _resources.find(claim.Resource);
        if (found == _resources.end())
            continue;
        for (auto const& other : found->second)
            if (claim.Window.Overlaps(other.Window))
                return SupportDecision::Reject(SupportReason::ResourceReserved);
    }
    auto copy = task;
    copy.State = TaskState::Reserved;
    _tasks.emplace(task.Token.Id, std::move(copy));
    for (auto const& claim : task.Claims)
        _resources[claim.Resource].push_back({task.Token.Id, claim.Window});
    return SupportDecision::Allow();
}

SupportTask const* SupportReservations::Find(TaskToken const& token) const
{
    return token.Context == _context ? FindObservation(token) : nullptr;
}

SupportTask const* SupportReservations::FindObservation(TaskToken const& token) const
{
    auto found = _tasks.find(token.Id);
    if (!token.IsValid() || found == _tasks.end() || found->second.Token != token)
        return nullptr;
    return &found->second;
}

SupportTask const* SupportReservations::Due(BotIdentity const& actor, std::uint64_t controlEpoch,
                                            Milliseconds now) const
{
    SupportTask const* result = nullptr;
    for (auto const& [id, task] : _tasks)
    {
        if (task.Token.Actor != actor || task.Token.ActorControlEpoch != controlEpoch ||
            task.Token.Context != _context || task.AssignmentRevoked || IsTerminal(task.State) ||
            task.State == TaskState::Blocked || task.CastIncarnation || task.PreparedIncarnation ||
            !task.CastWindow.Contains(now) || !task.Trigger.CanStart())
            continue;
        if (!result || task.CastWindow.End < result->CastWindow.End)
            result = &task;
    }
    return result;
}

SupportDecision SupportReservations::CheckIntent(ExecutionIntent const& intent, BotIdentity const& actor,
                                                 std::uint64_t controlEpoch, Milliseconds now) const
{
    if (intent.Origin == ExecutionOrigin::Automatic)
        return SupportDecision::Allow();
    if (!actor.IsValid() || intent.Actor != actor)
        return SupportDecision::Reject(SupportReason::InvalidIdentity);
    if (!controlEpoch || intent.ActorControlEpoch != controlEpoch)
        return SupportDecision::Reject(SupportReason::StaleControl);
    if (intent.Origin == ExecutionOrigin::AuthorizedManual)
        return intent.IssuerGuid && intent.IssuerSessionEpoch ? SupportDecision::Allow()
                                                              : SupportDecision::Reject(SupportReason::InvalidIdentity);
    if (intent.Origin == ExecutionOrigin::Emergency)
        return IsEmergencyReason(intent.Reason) ? SupportDecision::Allow()
                                                : SupportDecision::Reject(SupportReason::UnsafeMechanic);
    auto const* task = Find(intent.Token);
    if (!task)
        return SupportDecision::Reject(SupportReason::UnknownTask);
    auto decision = CheckTaskIdentity(*task, _context, actor, controlEpoch);
    if (!decision.Allowed)
        return decision;
    if (intent.Origin == ExecutionOrigin::OwnedCleanup)
        return task->CastIncarnation ? SupportDecision::Allow()
                                     : SupportDecision::Reject(SupportReason::AlreadyConsumed);
    if (!task->Trigger.CanStart())
        return SupportDecision::Reject(SupportReason::StaleContext);
    if (task->AssignmentRevoked || IsTerminal(task->State) || task->State == TaskState::Blocked)
        return SupportDecision::Reject(SupportReason::Cancelled);
    if (now >= task->CastWindow.End)
        return SupportDecision::Reject(SupportReason::Expired);
    if (now < task->CastWindow.Begin)
        return SupportDecision::Reject(SupportReason::NotDue);
    if (task->CastIncarnation || task->PreparedIncarnation)
        return SupportDecision::Reject(SupportReason::AlreadyConsumed);
    return SupportDecision::Allow();
}

SupportDecision SupportReservations::CheckResource(ResourceKey const& resource, ExecutionIntent const& intent,
                                                   BotIdentity const& actor, std::uint64_t controlEpoch,
                                                   Milliseconds now) const
{
    auto decision = CheckIntent(intent, actor, controlEpoch, now);
    if (!decision.Allowed)
        return decision;
    auto found = _resources.find(resource);
    if (intent.Origin == ExecutionOrigin::AssignedTask || intent.Origin == ExecutionOrigin::OwnedCleanup)
    {
        if (found != _resources.end() &&
            std::any_of(found->second.begin(), found->second.end(),
                        [&](HeldClaim const& held) { return held.TaskId == intent.Token.Id && held.Window.End > now; }))
            return SupportDecision::Allow();
        return SupportDecision::Reject(SupportReason::UnsafeMechanic);
    }
    if (found == _resources.end())
        return SupportDecision::Allow();
    for (auto const& held : found->second)
    {
        if (held.Window.End <= now)
            continue;
        if (intent.Origin == ExecutionOrigin::AuthorizedManual || intent.Origin == ExecutionOrigin::Emergency)
            continue;
        return SupportDecision::Reject(SupportReason::ResourceReserved);
    }
    return SupportDecision::Allow();
}

SupportDecision SupportReservations::CheckTarget(ExecutionIntent const& intent, std::uint64_t target) const
{
    if (intent.Origin != ExecutionOrigin::AssignedTask && intent.Origin != ExecutionOrigin::OwnedCleanup)
        return SupportDecision::Allow();
    auto const* task = Find(intent.Token);
    if (!task)
        return SupportDecision::Reject(SupportReason::UnknownTask);
    if (task->TargetGuid && task->TargetGuid != target)
        return SupportDecision::Reject(SupportReason::WrongTarget);
    return SupportDecision::Allow();
}

SupportDecision SupportReservations::CheckUsage(ResourceKey const& resource, TimeWindow usage,
                                                ExecutionIntent const& intent, BotIdentity const& actor,
                                                std::uint64_t controlEpoch, Milliseconds now) const
{
    auto decision = CheckIntent(intent, actor, controlEpoch, now);
    if (!decision.Allowed)
        return decision;
    if (!usage.IsValid() || usage.Begin < now)
        return SupportDecision::Reject(SupportReason::UnknownState);
    auto found = _resources.find(resource);
    bool const assigned =
        intent.Origin == ExecutionOrigin::AssignedTask || intent.Origin == ExecutionOrigin::OwnedCleanup;
    if (assigned)
    {
        if (found == _resources.end() || std::none_of(found->second.begin(), found->second.end(),
                                                      [&](HeldClaim const& held)
                                                      {
                                                          return held.TaskId == intent.Token.Id &&
                                                                 held.Window.Contains(now) &&
                                                                 held.Window.Begin <= usage.Begin &&
                                                                 held.Window.End >= usage.End;
                                                      }))
            return SupportDecision::Reject(SupportReason::UnsafeMechanic);
    }
    if (intent.Origin == ExecutionOrigin::AuthorizedManual || intent.Origin == ExecutionOrigin::Emergency)
        return SupportDecision::Allow();
    if (IsChannelCoverageKey(resource) && ChannelClaimConflicts({resource, usage}, assigned ? intent.Token.Id : 0))
        return SupportDecision::Reject(SupportReason::ResourceReserved);
    if (found != _resources.end())
        for (auto const& held : found->second)
            if ((!assigned || held.TaskId != intent.Token.Id) && held.Window.Overlaps(usage))
                return SupportDecision::Reject(SupportReason::ResourceReserved);
    return SupportDecision::Allow();
}

bool SupportReservations::RefreshGuardianRecipients(TaskToken const& token, std::vector<std::uint64_t> recipients,
                                                     Milliseconds now)
{
    auto found = _tasks.find(token.Id);
    if (found == _tasks.end() || token.Context != _context || found->second.Token != token || recipients.empty() ||
        recipients.size() > 25)
        return false;

    auto& task = found->second;
    if (!UntouchedEncounterGuardian(task) || task.AssignmentRevoked || IsTerminal(task.State) ||
        task.State == TaskState::Blocked || !task.CastWindow.Contains(now) || now >= task.CoverageWindow.Begin)
        return false;

    std::sort(recipients.begin(), recipients.end());
    if (!recipients.front() || std::adjacent_find(recipients.begin(), recipients.end()) != recipients.end())
        return false;
    task.Recipients = std::move(recipients);
    return true;
}

bool SupportReservations::RecordPreparation(TaskToken const& token, std::uint64_t incarnation, Milliseconds now)
{
    auto found = _tasks.find(token.Id);
    if (!incarnation || found == _tasks.end() || found->second.Token != token || token.Context != _context ||
        found->second.CastIncarnation || found->second.PreparedIncarnation || !found->second.Trigger.CanStart() ||
        !found->second.CastWindow.Contains(now) || IsTerminal(found->second.State) ||
        found->second.State == TaskState::Blocked || found->second.AssignmentRevoked)
        return false;
    found->second.PreparedIncarnation = incarnation;
    found->second.PreparedAt = now;
    found->second.State = TaskState::Armed;
    return true;
}

SupportDecision SupportReservations::CheckPreparation(TaskToken const& token, std::uint64_t incarnation,
                                                      BotIdentity const& actor, std::uint64_t controlEpoch,
                                                      Milliseconds now) const
{
    auto const* task = Find(token);
    if (!task)
        return SupportDecision::Reject(SupportReason::UnknownTask);
    auto decision = CheckTaskIdentity(*task, _context, actor, controlEpoch);
    if (!decision.Allowed)
        return decision;
    if (!task->Trigger.CanStart())
        return SupportDecision::Reject(SupportReason::StaleContext);
    if (!incarnation || task->AssignmentRevoked || task->PreparedIncarnation != incarnation || task->CastIncarnation ||
        IsTerminal(task->State) || task->State == TaskState::Blocked)
        return SupportDecision::Reject(SupportReason::AlreadyConsumed);
    if (!task->CastWindow.Contains(task->PreparedAt) || now < task->PreparedAt || now >= task->EffectWindow.End)
        return SupportDecision::Reject(SupportReason::Expired);
    return SupportDecision::Allow();
}

bool SupportReservations::CancelPreparation(TaskToken const& token, std::uint64_t incarnation)
{
    auto found = _tasks.find(token.Id);
    if (found == _tasks.end() || found->second.Token != token || found->second.CastIncarnation || !incarnation ||
        found->second.PreparedIncarnation != incarnation ||
        (IsTerminal(found->second.State) &&
         !(found->second.State == TaskState::Cancelled && found->second.Reason == SupportReason::StaleContext)))
        return false;
    found->second.PreparedIncarnation = 0;
    found->second.PreparedAt = 0;
    if (!found->second.Trigger.CanStart() || found->second.AssignmentRevoked || token.Context != _context)
    {
        CancelSource(found->second);
        return true;
    }
    if (found->second.State != TaskState::Blocked)
        found->second.State = TaskState::Reserved;
    return true;
}

bool SupportReservations::RecordCast(TaskToken const& token, std::uint64_t incarnation, Milliseconds now)
{
    // This records an actual native spend; source validity authorizes admission, not observation of that spend.
    auto found = _tasks.find(token.Id);
    if (!incarnation || found == _tasks.end() || found->second.Token != token || found->second.CastIncarnation ||
        (found->second.PreparedIncarnation
             ? found->second.PreparedIncarnation != incarnation ||
                   !found->second.CastWindow.Contains(found->second.PreparedAt) || now < found->second.PreparedAt
             : token.Context != _context || found->second.AssignmentRevoked ||
                   !found->second.CastWindow.Contains(now) || IsTerminal(found->second.State) ||
                   found->second.State == TaskState::Blocked))
        return false;
    auto& task = found->second;
    if (!IsTerminal(task.State))
        task.State = TaskState::Executing;
    task.CastIncarnation = incarnation;
    task.CastAt = now;
    return true;
}

bool SupportReservations::ObserveNativeSource(TaskToken const& token, std::uint64_t incarnation,
                                              std::uint64_t sourceGuid)
{
    auto const* task = FindObservation(token);
    if (!task || !incarnation || task->CastIncarnation != incarnation || !sourceGuid ||
        (task->NativeSourceGuid && task->NativeSourceGuid != sourceGuid) || task->NativeSourceEndedAt)
        return false;
    _tasks.at(token.Id).NativeSourceGuid = sourceGuid;
    return true;
}

bool SupportReservations::ObserveNativeSourceEnd(TaskToken const& token, std::uint64_t incarnation,
                                                 std::uint64_t sourceGuid, Milliseconds now)
{
    auto const* task = FindObservation(token);
    if (!task || !incarnation || task->CastIncarnation != incarnation || !sourceGuid ||
        task->NativeSourceGuid != sourceGuid || !now || now < task->CastAt || task->NativeSourceEndedAt)
        return false;
    _tasks.at(token.Id).NativeSourceEndedAt = now;
    return true;
}

bool SupportReservations::Observe(TaskToken const& token, std::uint64_t incarnation, std::uint32_t evidence,
                                  std::uint64_t recipient, Milliseconds now)
{
    auto found = _tasks.find(token.Id);
    if (found == _tasks.end() || found->second.Token != token || !incarnation ||
        found->second.CastIncarnation != incarnation || IsTerminal(found->second.State) ||
        !found->second.Trigger.IsCurrent() || !found->second.EffectWindow.Contains(now))
        return false;
    auto& task = found->second;
    RecipientEffect* recipientEffect = nullptr;
    if (recipient && (evidence & EffectEvidenceMask))
    {
        recipientEffect = GetRecipient(task, recipient);
        if (!recipientEffect)
            return false;
    }
    task.ObservedEvidence |= evidence;
    if (recipientEffect)
        recipientEffect->Evidence |= evidence & EffectEvidenceMask;
    task.State = TaskState::Observed;
    return true;
}

bool SupportReservations::ObserveMana(TaskToken const& token, std::uint64_t incarnation, ManaSample const& before,
                                      ManaSample const& latest)
{
    auto found = _tasks.find(token.Id);
    if (found == _tasks.end() || found->second.Token != token || !incarnation ||
        found->second.CastIncarnation != incarnation || !before.IsValid() || !latest.IsValid() ||
        !found->second.Trigger.IsCurrent() || before.Guid != latest.Guid ||
        before.SessionEpoch != latest.SessionEpoch || latest.Sequence <= before.Sequence ||
        latest.SampledAt < before.SampledAt)
        return false;
    auto& task = found->second;
    if ((IsTerminal(task.State) && (task.State != TaskState::Completed || task.Outcome != TaskOutcome::Success)) ||
        before.SampledAt < task.CastWindow.Begin || !task.EffectWindow.Contains(latest.SampledAt) ||
        (task.TargetGuid == before.Guid && task.TargetSessionEpoch && task.TargetSessionEpoch != before.SessionEpoch))
        return false;
    auto observation =
        std::find_if(task.ManaObservations.begin(), task.ManaObservations.end(),
                     [&](ManaResourceObservation const& value) { return value.Before.Guid == before.Guid; });
    if (observation != task.ManaObservations.end())
    {
        if (observation->Before != before || latest.Sequence <= observation->Latest.Sequence ||
            latest.SampledAt < observation->Latest.SampledAt)
            return false;
        observation->Latest = latest;
    }
    else
    {
        if (task.ManaObservations.size() >= 25)
            return false;
        task.ManaObservations.push_back({before, latest, std::nullopt});
    }
    return true;
}

bool SupportReservations::ObserveCoverage(TaskToken const& token, std::uint64_t incarnation, std::uint64_t recipient,
                                          TimeWindow interval, Milliseconds now)
{
    auto const* current = FindObservation(token);
    if (!current || !interval.IsValid() || interval.End > now || interval.Begin < current->EffectWindow.Begin ||
        interval.End > current->EffectWindow.End ||
        !Observe(token, incarnation, EVIDENCE_AURA, recipient, std::min(now, current->EffectWindow.End - 1)))
        return false;
    auto& task = _tasks.at(token.Id);
    auto* effect = GetRecipient(task, recipient);
    if (!effect)
        return false;
    auto& coverage = effect->Coverage;
    coverage.push_back(interval);
    std::sort(coverage.begin(), coverage.end(),
              [](TimeWindow const& left, TimeWindow const& right) { return left.Begin < right.Begin; });
    std::vector<TimeWindow> merged;
    for (auto const& next : coverage)
    {
        if (!merged.empty() && next.Begin <= merged.back().End)
            merged.back().End = std::max(merged.back().End, next.End);
        else
            merged.push_back(next);
    }
    // Bounded storage; fragmented coverage cannot accidentally become continuous coverage.
    if (merged.size() > 64)
        merged.resize(64);
    coverage = std::move(merged);
    return true;
}

bool SupportReservations::ObservePulse(TaskToken const& token, std::uint64_t incarnation, std::uint64_t recipient,
                                       PulseIdentity const& pulse, Milliseconds now)
{
    if (!pulse.IsValid() || !Observe(token, incarnation, EVIDENCE_RECIPIENTS, recipient, now))
        return false;
    auto* effect = GetRecipient(_tasks.at(token.Id), recipient);
    if (!effect)
        return false;
    if (std::find(effect->Pulses.begin(), effect->Pulses.end(), pulse) == effect->Pulses.end() &&
        effect->Pulses.size() < 64)
        effect->Pulses.push_back(pulse);
    return true;
}

bool SupportReservations::Finish(TaskToken const& token, Milliseconds now)
{
    auto found = _tasks.find(token.Id);
    if (found == _tasks.end() || found->second.Token != token || IsTerminal(found->second.State))
        return false;
    auto& task = found->second;
    if (!task.Trigger.IsCurrent())
    {
        CancelSource(task);
        return true;
    }
    bool const evidence = (task.RequiredEvidence & EffectEvidenceMask) &&
                          (task.ObservedEvidence & task.RequiredEvidence) == task.RequiredEvidence;
    if (evidence && task.HasExactCoverage(now))
    {
        task.State = TaskState::Completed;
        task.Outcome = TaskOutcome::Success;
    }
    else if (now >= task.EffectWindow.End)
    {
        task.State = TaskState::Completed;
        task.Outcome = task.ObservedRecipients.empty() ? TaskOutcome::Unknown : TaskOutcome::Partial;
        task.Reason =
            task.Outcome == TaskOutcome::Unknown ? SupportReason::EffectUnknown : SupportReason::PartialCoverage;
    }
    else
        return false;
    return true;
}

void SupportReservations::InvalidateResource(ResourceKey const& resource, SupportReason reason)
{
    auto found = _resources.find(resource);
    if (found == _resources.end())
        return;
    for (auto const& held : found->second)
    {
        auto task = _tasks.find(held.TaskId);
        if (task == _tasks.end() || IsTerminal(task->second.State))
            continue;
        task->second.State = TaskState::Blocked;
        task->second.Reason = reason;
    }
}

void SupportReservations::InvalidateUsage(ResourceKey const& resource, TimeWindow usage, SupportReason reason,
                                          std::uint64_t exceptTask)
{
    auto found = _resources.find(resource);
    if (!usage.IsValid() || found == _resources.end())
        return;
    for (auto const& held : found->second)
    {
        if (held.TaskId == exceptTask || !held.Window.Overlaps(usage))
            continue;
        auto task = _tasks.find(held.TaskId);
        if (task == _tasks.end() || IsTerminal(task->second.State))
            continue;
        task->second.State = TaskState::Blocked;
        task->second.Reason = reason;
    }
}

bool SupportReservations::ReconcileCooldown(TaskToken const& token, std::uint64_t incarnation,
                                            ResourceKey const& resource, Milliseconds nativeReadyAt, Milliseconds now)
{
    auto found = _tasks.find(token.Id);
    if (found == _tasks.end() || found->second.Token != token || !incarnation ||
        found->second.CastIncarnation != incarnation || resource.Kind != ResourceKind::SpellCooldown ||
        nativeReadyAt < now)
        return false;
    auto& claims = found->second.Claims;
    auto claim = std::find_if(claims.begin(), claims.end(),
                              [&](ResourceClaim const& value) { return value.Resource == resource; });
    if (claim == claims.end())
        return false;
    auto held = _resources.find(resource);
    if (held == _resources.end())
    {
        if (nativeReadyAt <= now)
            return true;
        held = _resources.emplace(resource, std::vector<HeldClaim>{}).first;
    }
    auto current = std::find_if(held->second.begin(), held->second.end(),
                                [&](HeldClaim const& value) { return value.TaskId == token.Id; });
    if (current == held->second.end())
    {
        held->second.push_back({token.Id, {claim->Window.Begin, nativeReadyAt}});
        current = std::prev(held->second.end());
    }
    current->Window.End = nativeReadyAt;
    claim->Window.End = nativeReadyAt;
    if (nativeReadyAt > now)
        InvalidateUsage(resource, {now, nativeReadyAt}, SupportReason::NativeUnavailable, token.Id);
    return true;
}

void SupportReservations::Expire(Milliseconds now)
{
    for (auto& [id, task] : _tasks)
    {
        if (!IsTerminal(task.State) &&
            (!task.Trigger.IsCurrent() || (!task.CastIncarnation && !task.Trigger.CanStart())))
            CancelSource(task);
        else if (!IsTerminal(task.State) && !task.CastIncarnation &&
                 (task.PreparedIncarnation ? now >= task.EffectWindow.End : now >= task.CastWindow.End))
        {
            // Release only this task's unused forecasts when no native spend was possible.
            if (((task.Family == AbilityFamily::Rebirth || task.Family == AbilityFamily::Heroism ||
                  IsSharedChannel(task.Family)) &&
                 !task.PreparedIncarnation) ||
                UnspentThreatOpener(task) || UntouchedEncounterGuardian(task) || UnspentDemandTide(task) ||
                UnspentDemandInnervate(task))
                CancelSource(task, SupportReason::Expired);

            task.State = TaskState::Expired;
            task.Outcome = TaskOutcome::Failed;
            task.Reason = SupportReason::Expired;
        }
        else if (!IsTerminal(task.State) && task.CastIncarnation && now >= task.EffectWindow.End)
            Finish(task.Token, now);
    }
    for (auto it = _resources.begin(); it != _resources.end();)
    {
        std::erase_if(it->second, [now](HeldClaim const& claim) { return claim.Window.End <= now; });
        if (it->second.empty())
            it = _resources.erase(it);
        else
            ++it;
    }
    std::erase_if(_tasks,
                  [now](auto const& entry)
                  {
                      auto const& task = entry.second;
                      return IsTerminal(task.State) && now >= task.EffectWindow.End &&
                             ((!task.PreparedIncarnation && !task.CastIncarnation) ||
                              std::all_of(task.Claims.begin(), task.Claims.end(),
                                          [now](ResourceClaim const& claim) { return claim.Window.End <= now; }));
                  });
}

std::vector<SupportTask> SupportReservations::Snapshot(std::uint64_t actor) const
{
    std::vector<SupportTask> result;
    for (auto const& [id, task] : _tasks)
        if (!actor || task.Token.Actor.Guid == actor)
            result.push_back(task);
    return result;
}

void SupportReservations::CancelSource(SupportTask& task, SupportReason reason)
{
    task.State = TaskState::Cancelled;
    task.Outcome = TaskOutcome::Failed;
    task.Reason = reason;
    // A prepared or executed native cast may have spent capacity. Keep it until native reconciliation.
    if (task.CastIncarnation || task.PreparedIncarnation)
        return;
    for (auto it = _resources.begin(); it != _resources.end();)
    {
        std::erase_if(it->second, [&](HeldClaim const& held) { return held.TaskId == task.Token.Id; });
        if (it->second.empty())
            it = _resources.erase(it);
        else
            ++it;
    }
}

RecipientEffect* SupportReservations::GetRecipient(SupportTask& task, std::uint64_t recipient)
{
    if (!recipient)
        return nullptr;
    auto found = std::find_if(task.Effects.begin(), task.Effects.end(),
                              [recipient](RecipientEffect const& effect) { return effect.Guid == recipient; });
    if (found != task.Effects.end())
        return &*found;
    if (task.Effects.size() >= 25)
        return nullptr;
    task.ObservedRecipients.push_back(recipient);
    task.Effects.push_back({recipient, 0, {}, {}});
    return &task.Effects.back();
}
}  // namespace PlayerbotPve
