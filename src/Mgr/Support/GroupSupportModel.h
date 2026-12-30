/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_GROUP_SUPPORT_MODEL_H
#define PLAYERBOTS_GROUP_SUPPORT_MODEL_H

#include <algorithm>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <string_view>
#include <tuple>
#include <vector>

#include "BotActivityStore.h"
#include "SupportAbilityCatalog.h"
#include "SupportTrigger.h"

namespace PlayerbotPve
{
class ManualAuthorization;
class EmergencyAuthorization;
struct GroupContextKey
{
    std::uint64_t GroupGuid = 0;
    std::uint32_t MapId = 0;
    std::uint32_t InstanceId = 0;
    std::uint64_t MapIncarnation = 0;
    std::uint64_t RosterRevision = 0;
    std::uint64_t ControlEpoch = 0;
    std::uint64_t PullEpoch = 0;
    std::uint64_t PlanRevision = 0;
    std::uint64_t WorldRosterRevision = 0;

    bool IsValid() const
    {
        return GroupGuid && MapIncarnation && RosterRevision && ControlEpoch && PullEpoch && PlanRevision;
    }
    bool operator==(GroupContextKey const&) const = default;
};

struct TaskToken
{
    GroupContextKey Context;
    BotIdentity Actor;
    std::uint64_t Id = 0;
    std::uint64_t Revision = 0;
    std::uint64_t ActorControlEpoch = 0;
    std::uint64_t ActorSpatialEpoch = 1;

    bool IsValid() const
    {
        return Context.IsValid() && Actor.IsValid() && Id && Revision && ActorControlEpoch && ActorSpatialEpoch;
    }
    bool operator==(TaskToken const&) const = default;
};

enum class ControlMode : std::uint8_t
{
    SupportOnly,
    Autonomous,
    Paused
};

enum class Role : std::uint8_t
{
    Unknown,
    Tank,
    Healer,
    Damage,
    Vehicle,
    Controller
};

enum class ExecutionOrigin : std::uint8_t
{
    Automatic,
    AssignedTask,
    AuthorizedManual,
    Emergency,
    OwnedCleanup
};

enum class SupportReason : std::uint16_t
{
    None,
    InvalidIdentity,
    StaleContext,
    StaleControl,
    UnknownTask,
    ResourceReserved,
    WrongTarget,
    NotDue,
    Expired,
    NativeUnavailable,
    UnsafeMechanic,
    UnknownState,
    AlreadyConsumed,
    NoCapacity,
    Disabled,
    ConflictingClaim,
    ImmediateSelfSurvival,
    ImmediateTargetSurvival,
    AuthorizedOverride,
    EffectUnknown,
    PartialCoverage,
    Cancelled
};

enum class TaskState : std::uint8_t
{
    Proposed,
    Reserved,
    Armed,
    Due,
    Executing,
    Observed,
    Completed,
    Blocked,
    Cancelled,
    Expired
};

enum class TaskOutcome : std::uint8_t
{
    Pending,
    Success,
    Partial,
    Failed,
    Unknown
};

enum Evidence : std::uint32_t
{
    EVIDENCE_CAST_PREPARED = 1,
    EVIDENCE_CAST_EXECUTED = 2,
    EVIDENCE_AURA = 4,
    EVIDENCE_SUMMON = 8,
    EVIDENCE_RECIPIENTS = 16,
    EVIDENCE_THREAT_PROC = 32,
    EVIDENCE_REZ_OFFER = 64,
    EVIDENCE_ALIVE = 128,
    EVIDENCE_NATIVE_EFFECT = 256,
    EVIDENCE_CHANNEL = 512,
    EVIDENCE_CHANNEL_FINISHED = 2048,
    EVIDENCE_REDIRECT_CANCELLED = 1024,
    EVIDENCE_ELIGIBLE_COVERAGE = 4096
};

constexpr std::uint32_t EffectEvidenceMask = EVIDENCE_AURA | EVIDENCE_SUMMON | EVIDENCE_RECIPIENTS |
                                             EVIDENCE_THREAT_PROC | EVIDENCE_REZ_OFFER | EVIDENCE_ALIVE |
                                             EVIDENCE_NATIVE_EFFECT | EVIDENCE_CHANNEL | EVIDENCE_REDIRECT_CANCELLED |
                                             EVIDENCE_CHANNEL_FINISHED | EVIDENCE_ELIGIBLE_COVERAGE;

enum class ResourceKind : std::uint8_t
{
    SpellCooldown,
    ItemCooldown,
    Channel,
    TotemSlot,
    Pet,
    TargetAura,
    ControlledUnit
};

struct ResourceKey
{
    std::uint64_t ActorGuid = 0;
    ResourceKind Kind = ResourceKind::SpellCooldown;
    std::uint32_t Value = 0;
    std::uint64_t TargetGuid = 0;

    bool IsValid() const { return (ActorGuid || TargetGuid) && Value; }
    bool operator==(ResourceKey const&) const = default;
    bool operator<(ResourceKey const& other) const
    {
        return std::tie(ActorGuid, Kind, Value, TargetGuid) <
               std::tie(other.ActorGuid, other.Kind, other.Value, other.TargetGuid);
    }
};

struct TimeWindow
{
    Milliseconds Begin = 0;
    Milliseconds End = 0;

    bool IsValid() const { return Begin && End > Begin; }
    bool Contains(Milliseconds now) const { return now >= Begin && now < End; }
    bool Overlaps(TimeWindow const& other) const { return Begin < other.End && other.Begin < End; }
};

struct ResourceClaim
{
    ResourceKey Resource;
    TimeWindow Window;
};

struct ExecutionIntent
{
    ExecutionOrigin Origin = ExecutionOrigin::Automatic;
    TaskToken Token;
    BotIdentity Actor;
    std::uint64_t ActorControlEpoch = 0;
    std::uint64_t IssuerGuid = 0;
    std::uint64_t IssuerSessionEpoch = 0;
    SupportReason Reason = SupportReason::None;
    std::shared_ptr<ManualAuthorization const> Authorization;
    std::shared_ptr<EmergencyAuthorization const> Emergency;
};

struct PulseIdentity
{
    std::uint64_t SourceGuid = 0;
    std::uint64_t Generation = 0;
    std::uint32_t Tick = 0;

    bool IsValid() const { return SourceGuid && Generation && Tick; }
    bool operator==(PulseIdentity const&) const = default;
};

struct RecipientEffect
{
    std::uint64_t Guid = 0;
    std::uint32_t Evidence = 0;
    std::vector<TimeWindow> Coverage;
    std::vector<PulseIdentity> Pulses;

    bool Covers(TimeWindow const& window, Milliseconds now) const
    {
        if (!window.IsValid())
            return true;
        if (now < window.End)
            return false;
        Milliseconds covered = window.Begin;
        for (auto const& interval : Coverage)
        {
            if (interval.Begin > covered)
                break;
            covered = std::max(covered, interval.End);
            if (covered >= window.End)
                return true;
        }
        return false;
    }
};

struct ManaSample
{
    std::uint64_t Guid = 0;
    std::uint64_t SessionEpoch = 0;
    std::uint64_t Sequence = 0;
    Milliseconds SampledAt = 0;
    std::uint32_t Current = 0;
    std::uint32_t Maximum = 0;

    bool IsValid() const { return Guid && SessionEpoch && Sequence && SampledAt && Maximum && Current <= Maximum; }
    bool operator==(ManaSample const&) const = default;
};

struct ManaResourceObservation
{
    ManaSample Before;
    ManaSample Latest;
    std::optional<std::uint32_t> AttributedGain;

    std::int64_t ObservedResourceChange() const
    {
        return static_cast<std::int64_t>(Latest.Current) - static_cast<std::int64_t>(Before.Current);
    }
};

struct SupportTask
{
    TaskToken Token;
    AbilityFamily Family = AbilityFamily::Unknown;
    std::uint64_t TargetGuid = 0;
    bool TargetNeedsEffect = true;
    std::vector<std::uint64_t> Recipients;
    TimeWindow CastWindow;
    TimeWindow EffectWindow;
    std::vector<ResourceClaim> Claims;
    TaskState State = TaskState::Proposed;
    TaskOutcome Outcome = TaskOutcome::Pending;
    SupportReason Reason = SupportReason::None;
    bool AssignmentRevoked = false;
    std::uint32_t RequiredEvidence = 0;
    std::uint32_t ObservedEvidence = 0;
    std::uint8_t MinimumRecipients = 1;
    std::vector<std::uint64_t> ObservedRecipients;
    // Evidence acceptance is separate from the wider observation/timeout window.
    TimeWindow CoverageWindow;
    std::uint8_t MinimumPulses = 0;
    std::uint32_t RecipientEvidence = 0;
    std::vector<RecipientEffect> Effects;
    std::uint64_t PreparedIncarnation = 0;
    Milliseconds PreparedAt = 0;
    std::uint64_t CastIncarnation = 0;
    Milliseconds CastAt = 0;
    std::uint64_t NativeSourceGuid = 0;
    Milliseconds NativeSourceEndedAt = 0;
    std::shared_ptr<ExecutionIntent const> AssignmentAuthority;
    std::uint64_t TargetSessionEpoch = 0;
    std::vector<ManaResourceObservation> ManaObservations;
    SupportTrigger Trigger{};
    // Only automatic threat openers bind a live enemy. Explicit assignments retain their own target policy.
    std::uint64_t OpenerEnemyGuid = 0;

    bool HasExactCoverage(Milliseconds now) const
    {
        auto coverage = CoverageWindow;
        if (Trigger.SourceExecutedAt)
        {
            auto actual = Trigger.SourceExecutedAt->load(std::memory_order_acquire);
            if (!actual || !CastAt || actual < CastAt || !coverage.IsValid())
                return false;
            auto duration = coverage.End - coverage.Begin;
            if (actual > std::numeric_limits<Milliseconds>::max() - duration || actual < EffectWindow.Begin ||
                actual + duration > EffectWindow.End)
                return false;
            coverage = {actual, actual + duration};
        }
        auto covered = [&](std::uint64_t guid)
        {
            auto effect = std::find_if(Effects.begin(), Effects.end(),
                                       [guid](RecipientEffect const& candidate) { return candidate.Guid == guid; });
            return effect != Effects.end() && (effect->Evidence & RecipientEvidence) == RecipientEvidence &&
                   effect->Pulses.size() >= MinimumPulses && effect->Covers(coverage, now);
        };
        if (std::count_if(Effects.begin(), Effects.end(),
                          [&](RecipientEffect const& effect) { return covered(effect.Guid); }) < MinimumRecipients)
            return false;
        return (!TargetNeedsEffect || !TargetGuid || covered(TargetGuid)) &&
               std::all_of(Recipients.begin(), Recipients.end(), covered);
    }
};

struct SupportDecision
{
    bool Allowed = false;
    SupportReason Reason = SupportReason::UnknownState;

    static SupportDecision Allow() { return {true, SupportReason::None}; }
    static SupportDecision Reject(SupportReason reason) { return {false, reason}; }
};

inline bool IsTerminal(TaskState state)
{
    return state == TaskState::Completed || state == TaskState::Cancelled || state == TaskState::Expired;
}

inline SupportDecision CheckTaskIdentity(SupportTask const& task, GroupContextKey const& context,
                                         BotIdentity const& actor, std::uint64_t controlEpoch)
{
    if (!actor.IsValid() || task.Token.Actor != actor)
        return SupportDecision::Reject(SupportReason::InvalidIdentity);
    if (!context.IsValid() || task.Token.Context != context)
        return SupportDecision::Reject(SupportReason::StaleContext);
    if (!controlEpoch || task.Token.ActorControlEpoch != controlEpoch)
        return SupportDecision::Reject(SupportReason::StaleControl);
    if (!task.Token.IsValid())
        return SupportDecision::Reject(SupportReason::UnknownTask);
    return SupportDecision::Allow();
}

inline bool IsEmergencyReason(SupportReason reason)
{
    return reason == SupportReason::ImmediateSelfSurvival || reason == SupportReason::ImmediateTargetSurvival;
}
}  // namespace PlayerbotPve

#endif
