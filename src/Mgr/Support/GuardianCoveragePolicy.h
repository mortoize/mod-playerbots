/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_GUARDIAN_COVERAGE_POLICY_H
#define PLAYERBOTS_GUARDIAN_COVERAGE_POLICY_H

#include "SupportCasterRotation.h"

namespace PlayerbotPve
{
// The automatic task's observation deadline extends beyond the mitigation itself. A separate
// occurrence must consult live area effects after the first cast, never its accounting deadline.
inline bool GuardianOrderConflicts(SupportTask const& task, SupportTrigger const& trigger, Milliseconds impact)
{
    if ((task.Family != AbilityFamily::DivineGuardian && task.Family != AbilityFamily::DivineSacrifice) ||
        !task.Trigger.IsCurrent() || FailedBeforeSupportCast(task))
        return false;

    if (trigger.Authority && task.Trigger.Authority == trigger.Authority)
        return true;

    if (!task.EffectWindow.Contains(impact))
        return false;

    return task.AssignmentAuthority || task.Family == AbilityFamily::DivineSacrifice ||
           !task.Trigger.SourceExecutedAt || !task.CastIncarnation;
}

// The class strategies can also spend 64205. A pending group order owns this cast window.
inline bool PendingGuardianOrder(SupportTask const& task, Milliseconds now)
{
    if ((task.Family != AbilityFamily::DivineGuardian && task.Family != AbilityFamily::DivineSacrifice) ||
        IsTerminal(task.State) || !task.Trigger.IsCurrent())
        return false;

    if (task.CastIncarnation)
        return false;

    return (task.PreparedIncarnation && task.EffectWindow.Contains(now)) ||
           (!task.AssignmentRevoked && task.Trigger.CanStart() && task.CastWindow.Contains(now));
}

// A human Guardian may have covered the impact after scheduling. Its aura is not a bot cooldown spend.
inline bool UntouchedEncounterGuardian(SupportTask const& task)
{
    return task.Family == AbilityFamily::DivineGuardian && !task.AssignmentAuthority && task.Trigger.SourceExecutedAt &&
           task.Trigger.Authority && task.Trigger.CanStart() && task.TargetGuid == task.Token.Actor.Guid &&
           task.CoverageWindow.IsValid() && !task.PreparedIncarnation && !task.PreparedAt && !task.CastIncarnation &&
           !task.CastAt && !task.NativeSourceGuid && !task.NativeSourceEndedAt && !task.ObservedEvidence &&
           task.Effects.empty() && task.ObservedRecipients.empty();
}

constexpr bool GuardianLastsThroughImpact(int amount, int schoolMask, int duration, Milliseconds remaining)
{
    // Spell.dbc 70940, effect 0, all seven WotLK schools.
    return amount <= -20 && (schoolMask & 127) == 127 && duration > 0 &&
           static_cast<Milliseconds>(duration) > remaining;
}
}  // namespace PlayerbotPve

#endif
