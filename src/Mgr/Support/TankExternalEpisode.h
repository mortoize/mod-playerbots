/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_TANK_EXTERNAL_EPISODE_H
#define PLAYERBOTS_TANK_EXTERNAL_EPISODE_H

#include <set>

#include "SupportCasterRotation.h"

namespace PlayerbotPve
{
// As in EncounterSupportAssignments, a pending assignment suppresses duplicates. Only its exact
// unspent failure can release another caster. A missing receipt is not a failure.
class TankExternalEpisode
{
public:
    bool Matches(std::uint64_t session, SupportTrigger const& trigger) const
    {
        return session && session == _session && trigger.Authority == _trigger.Authority &&
               trigger.SourceGuid == _trigger.SourceGuid && trigger.Occurrence == _trigger.Occurrence;
    }

    bool FromReaper(std::uint64_t session) const { return session && session == _session && _trigger.Authority; }

    TaskToken const& Pending() const { return _pending; }

    bool Available(std::uint64_t actor) const
    {
        return actor && !_pending.IsValid() && _attempts.size() < 25 && !_attempts.contains(actor);
    }

    void Record(TaskToken const& token, std::uint64_t target, std::uint64_t session, SupportTrigger const& trigger)
    {
        if (!Matches(session, trigger) || target != _target)
            _attempts.clear();

        _target = target;
        _session = session;
        _trigger = trigger;
        _pending = token;
        _attempts.insert(token.Actor.Guid);
    }

    bool Reconcile(SupportTask const* observed)
    {
        if (!_pending.IsValid())
            return true;

        if (!observed || observed->Token != _pending || observed->TargetGuid != _target ||
            !Matches(observed->TargetSessionEpoch, observed->Trigger) || !observed->Trigger.CanStart() ||
            observed->Trigger.SourceExecutedAt || observed->AssignmentAuthority || observed->Recipients.size() != 1 ||
            observed->Recipients.front() != _target ||
            (observed->Family != AbilityFamily::GuardianSpirit && observed->Family != AbilityFamily::PainSuppression &&
             observed->Family != AbilityFamily::HandOfSacrifice) ||
            !FailedBeforeSupportCast(*observed) || observed->CastAt || observed->PreparedAt ||
            !observed->ObservedRecipients.empty() || !observed->Effects.empty() ||
            (observed->Reason != SupportReason::Expired && observed->Reason != SupportReason::NativeUnavailable &&
             observed->Reason != SupportReason::StaleContext))
            return false;

        _pending = {};
        return true;
    }

private:
    std::uint64_t _target = 0;
    std::uint64_t _session = 0;
    SupportTrigger _trigger;
    TaskToken _pending;
    std::set<std::uint64_t> _attempts;
};
}  // namespace PlayerbotPve

#endif
