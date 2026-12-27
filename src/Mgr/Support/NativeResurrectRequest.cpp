/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "NativeResurrectRequest.h"

#include <algorithm>

#include "Group.h"
#include "GroupRosterStore.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
ObjectGuid FindNativePartyResurrectCaster(Player const& target)
{
    auto const* group = target.GetGroup();
    auto const* targetSession = target.GetSession();
    if (target.IsAlive() || !target.IsInWorld() || target.IsBeingTeleported() || target.HasPreventResurectionAura() ||
        !target.isResurrectRequested() || !group || !target.FindMap() || !targetSession ||
        targetSession->IsLoggingOut() ||
        (target.HasResurrectRequestTimer() && !target.InArena() && target.HasCorpseReclaimDelay()))
        return {};
    auto const groupGuid = group->GetGUID().GetRawValue();
    auto& rosters = GroupRosterStore::Instance();
    auto roster = rosters.Snapshot(groupGuid, MonotonicNow());
    if (!roster || roster->Members.size() > 40 ||
        std::none_of(roster->Members.begin(), roster->Members.end(),
                     [&](auto const& member) {
                         return member.Guid == target.GetGUID().GetRawValue() &&
                                member.SessionEpoch == targetSession->GetSessionEpoch();
                     }))
        return {};
    // World owns membership/session enumeration. This owner-map action consumes only its fresh
    // immutable values, then resolves the one native caster on the target's current map.
    for (auto const& member : roster->Members)
    {
        ObjectGuid guid(member.Guid);
        if (guid == target.GetGUID() || !target.isResurrectRequestedBy(guid))
            continue;
        // The caster may have died after landing the offer. The native saved request remains valid.
        auto const* caster = ObjectAccessor::GetPlayer(target, guid);
        auto const* session = caster ? caster->GetSession() : nullptr;
        if (caster && session && session->GetSessionEpoch() == member.SessionEpoch && !session->IsLoggingOut() &&
            !caster->IsBeingTeleported() && caster->GetGroup() == group && caster->InSamePhase(&target) &&
            rosters.IsCurrent(groupGuid, roster->Revision, MonotonicNow(), roster->Authority))
            return guid;
        return {};
    }
    return {};
}
}  // namespace PlayerbotPve
