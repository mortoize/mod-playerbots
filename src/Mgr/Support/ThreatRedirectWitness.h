/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_THREAT_REDIRECT_WITNESS_H
#define PLAYERBOTS_THREAT_REDIRECT_WITNESS_H

#include "SupportCasterRotation.h"

namespace PlayerbotPve
{
// Only an automatic assignment with no native or observed spend may release its projected cooldown.
inline bool UnspentThreatOpener(SupportTask const& task)
{
    return (task.Family == AbilityFamily::Misdirection || task.Family == AbilityFamily::TricksOfTheTrade) &&
           task.OpenerEnemyGuid && task.TargetGuid && !task.AssignmentAuthority && !task.Trigger.Authority &&
           task.Trigger.IsCurrent() && !task.PreparedIncarnation && !task.PreparedAt && !task.CastIncarnation &&
           !task.CastAt && !task.NativeSourceGuid && !task.NativeSourceEndedAt && !task.ObservedEvidence &&
           task.ObservedRecipients.empty() && task.Effects.empty();
}

// Value-only native observations suppress redundant openers. They never complete a support task.
struct ThreatRedirectWitness
{
    std::uint64_t Group;
    std::uint64_t CasterSession;
    std::uint64_t Target;
    std::uint64_t TargetSession;
    std::uint32_t Aura;
    std::uintptr_t Cookie;
    Milliseconds Expires;

    bool Matches(std::uint64_t group, std::uint64_t casterSession, std::uint64_t target, std::uint64_t targetSession,
                 std::uintptr_t cookie, Milliseconds now) const
    {
        return group && group == Group && casterSession && casterSession == CasterSession && target &&
               target == Target && targetSession && targetSession == TargetSession && cookie && cookie == Cookie &&
               now && now < Expires;
    }
};

inline bool CompetingThreatOpener(SupportTask const& task, AbilityFamily family, std::uint64_t tank,
                                  std::uint64_t session, Milliseconds now)
{
    // A prepared native opener can still start after the scheduling deadline, until effect expiry.
    bool pending = task.PreparedIncarnation && !task.CastIncarnation && task.CastWindow.Contains(task.PreparedAt) &&
                   task.PreparedAt <= now && now < task.EffectWindow.End;
    return (family == AbilityFamily::Misdirection || family == AbilityFamily::TricksOfTheTrade) &&
           task.Family == family && task.TargetGuid == tank && task.TargetSessionEpoch == session &&
           !IsTerminal(task.State) && task.Trigger.IsCurrent() && (task.CastWindow.Contains(now) || pending);
}
}  // namespace PlayerbotPve

#endif
