/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_SUPPORT_CASTER_ROTATION_H
#define PLAYERBOTS_SUPPORT_CASTER_ROTATION_H

#include "GroupSupportModel.h"

namespace PlayerbotPve
{
// Order only. The planner must recheck the native spell, coverage and current authority for each actor.
class SupportCasterRotation
{
public:
    bool Before(std::uint64_t left, std::uint64_t right) const
    {
        if ((left > _last) != (right > _last))
            return left > _last;

        return left < right;
    }

    void Record(std::uint64_t guid) { _last = guid; }

private:
    std::uint64_t _last = 0;
};

inline bool FailedBeforeSupportCast(SupportTask const& task)
{
    return IsTerminal(task.State) && task.Outcome == TaskOutcome::Failed && !task.PreparedIncarnation &&
           !task.CastIncarnation && !task.NativeSourceGuid && !task.ObservedEvidence;
}
}  // namespace PlayerbotPve

#endif
