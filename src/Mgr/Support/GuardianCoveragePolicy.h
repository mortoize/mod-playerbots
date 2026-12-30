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

constexpr bool GuardianLastsThroughImpact(int amount, int schoolMask, int duration, Milliseconds remaining)
{
    // Spell.dbc 70940, effect 0, all seven WotLK schools.
    return amount <= -20 && (schoolMask & 127) == 127 && duration > 0 &&
           static_cast<Milliseconds>(duration) > remaining;
}
}  // namespace PlayerbotPve

#endif
