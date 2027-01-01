/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_SUPPORT_RESERVATIONS_H
#define PLAYERBOTS_SUPPORT_RESERVATIONS_H

#include <map>
#include <optional>
#include <span>

#include "GroupSupportModel.h"

namespace PlayerbotPve
{
class SupportReservations
{
public:
    static constexpr Milliseconds PlanningHorizon = 120000;
    static constexpr std::size_t MaximumTasks = 256;
    static constexpr std::size_t MaximumClaims = 8;

    void SetContext(GroupContextKey const& context);

    GroupContextKey const& Context() const { return _context; }

    SupportDecision Reserve(SupportTask const& task, Milliseconds now);

    SupportTask const* Find(TaskToken const& token) const;

    // Exact receipt lookup grants no permission to start or control a native cast.
    SupportTask const* FindObservation(TaskToken const& token) const;

    SupportTask const* Due(BotIdentity const& actor, std::uint64_t controlEpoch, Milliseconds now) const;

    SupportDecision CheckIntent(ExecutionIntent const& intent, BotIdentity const& actor, std::uint64_t controlEpoch,
                                Milliseconds now) const;

    SupportDecision CheckResource(ResourceKey const& resource, ExecutionIntent const& intent, BotIdentity const& actor,
                                  std::uint64_t controlEpoch, Milliseconds now) const;

    SupportDecision CheckTarget(ExecutionIntent const& intent, std::uint64_t target) const;

    bool HasResource(ResourceKey const& resource) const { return _resources.count(resource); }

    SupportDecision CheckUsage(ResourceKey const& resource, TimeWindow usage, ExecutionIntent const& intent,
                               BotIdentity const& actor, std::uint64_t controlEpoch, Milliseconds now) const;

    bool RefreshGuardianRecipients(TaskToken const& token, std::vector<std::uint64_t> recipients, Milliseconds now);

    bool RecordPreparation(TaskToken const& token, std::uint64_t incarnation, Milliseconds now);

    SupportDecision CheckPreparation(TaskToken const& token, std::uint64_t incarnation, BotIdentity const& actor,
                                     std::uint64_t controlEpoch, Milliseconds now) const;

    bool CancelPreparation(TaskToken const& token, std::uint64_t incarnation);

    bool RecordCast(TaskToken const& token, std::uint64_t incarnation, Milliseconds now);

    bool ObserveNativeSource(TaskToken const& token, std::uint64_t incarnation, std::uint64_t sourceGuid);
    bool ObserveNativeSourceEnd(TaskToken const& token, std::uint64_t incarnation, std::uint64_t sourceGuid,
                                Milliseconds now);

    bool Observe(TaskToken const& token, std::uint64_t incarnation, std::uint32_t evidence, std::uint64_t recipient,
                 Milliseconds now);

    bool ObserveMana(TaskToken const& token, std::uint64_t incarnation, ManaSample const& before,
                     ManaSample const& latest);

    bool ObserveCoverage(TaskToken const& token, std::uint64_t incarnation, std::uint64_t recipient,
                         TimeWindow interval, Milliseconds now);

    bool ObservePulse(TaskToken const& token, std::uint64_t incarnation, std::uint64_t recipient,
                      PulseIdentity const& pulse, Milliseconds now);

    bool Finish(TaskToken const& token, Milliseconds now);

    // A native channel displaces overlapping forecasts only before their own native preparation.
    std::size_t YieldUnstartedChannels(ResourceClaim const& active, std::span<BotIdentity const> affected);
    bool ChannelClaimConflicts(ResourceClaim const& order, std::uint64_t exceptTask = 0) const;

    void InvalidateResource(ResourceKey const& resource, SupportReason reason);

    // A real spend only invalidates overlapping forecasts. A short cooldown
    // used now must not cancel an assignment after its native recovery.
    void InvalidateUsage(ResourceKey const& resource, TimeWindow usage, SupportReason reason,
                         std::uint64_t exceptTask = 0);

    bool ReconcileCooldown(TaskToken const& token, std::uint64_t incarnation, ResourceKey const& resource,
                           Milliseconds nativeReadyAt, Milliseconds now);

    void Expire(Milliseconds now);

    std::size_t Size() const { return _tasks.size(); }

    std::vector<SupportTask> Snapshot(std::uint64_t actor = 0) const;

    std::size_t CancelActor(BotIdentity const& actor, SupportReason reason);

private:
    void CancelSource(SupportTask& task, SupportReason reason = SupportReason::StaleContext);

    RecipientEffect* GetRecipient(SupportTask& task, std::uint64_t recipient);

    struct HeldClaim
    {
        std::uint64_t TaskId;
        TimeWindow Window;
    };
    GroupContextKey _context;
    std::map<std::uint64_t, SupportTask> _tasks;
    std::map<ResourceKey, std::vector<HeldClaim>> _resources;
};
}  // namespace PlayerbotPve

#endif
