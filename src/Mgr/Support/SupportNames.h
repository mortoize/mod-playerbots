/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_SUPPORT_NAMES_H
#define PLAYERBOTS_SUPPORT_NAMES_H

#include <string_view>

#include "GroupSupportModel.h"

namespace PlayerbotPve
{
inline constexpr std::string_view SupportName(TaskState state)
{
    switch (state)
    {
        case TaskState::Proposed:
            return "proposed";
        case TaskState::Reserved:
            return "reserved";
        case TaskState::Armed:
            return "armed";
        case TaskState::Due:
            return "due";
        case TaskState::Executing:
            return "executing";
        case TaskState::Observed:
            return "observed";
        case TaskState::Completed:
            return "completed";
        case TaskState::Blocked:
            return "blocked";
        case TaskState::Cancelled:
            return "cancelled";
        case TaskState::Expired:
            return "expired";
    }
    return "unknown";
}

inline constexpr std::string_view SupportName(TaskOutcome outcome)
{
    switch (outcome)
    {
        case TaskOutcome::Pending:
            return "pending";
        case TaskOutcome::Success:
            return "success";
        case TaskOutcome::Partial:
            return "partial";
        case TaskOutcome::Failed:
            return "failed";
        case TaskOutcome::Unknown:
            return "unknown";
    }
    return "unknown";
}

inline constexpr std::string_view SupportName(SupportReason reason)
{
    switch (reason)
    {
        case SupportReason::None:
            return "none";
        case SupportReason::InvalidIdentity:
            return "invalid identity";
        case SupportReason::StaleContext:
            return "group or pull changed";
        case SupportReason::StaleControl:
            return "controller permission changed";
        case SupportReason::UnknownTask:
            return "task no longer exists";
        case SupportReason::ResourceReserved:
            return "resource already reserved";
        case SupportReason::WrongTarget:
            return "wrong target";
        case SupportReason::NotDue:
            return "not due";
        case SupportReason::Expired:
            return "deadline expired";
        case SupportReason::NativeUnavailable:
            return "native ability not ready";
        case SupportReason::UnsafeMechanic:
            return "unsafe mechanic";
        case SupportReason::UnknownState:
            return "unknown state";
        case SupportReason::AlreadyConsumed:
            return "cast already started";
        case SupportReason::NoCapacity:
            return "no capacity";
        case SupportReason::Disabled:
            return "disabled or paused";
        case SupportReason::ConflictingClaim:
            return "conflicting claim";
        case SupportReason::ImmediateSelfSurvival:
            return "immediate self survival";
        case SupportReason::ImmediateTargetSurvival:
            return "immediate target survival";
        case SupportReason::AuthorizedOverride:
            return "authorized override";
        case SupportReason::EffectUnknown:
            return "effect not confirmed";
        case SupportReason::PartialCoverage:
            return "incomplete recipients or duration";
        case SupportReason::Cancelled:
            return "cancelled";
    }
    return "unknown";
}
}  // namespace PlayerbotPve

#endif
