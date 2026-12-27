/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "NativeResurrectRequest.h"

#include "Group.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
ObjectGuid FindNativePartyResurrectCaster(Player const& target)
{
    auto const* group = target.GetGroup();
    if (target.IsAlive() || !target.IsInWorld() || target.IsBeingTeleported() || target.HasPreventResurectionAura() ||
        !target.isResurrectRequested() || !group || !target.FindMap() || group->GetMemberSlots().size() > 40 ||
        (target.HasResurrectRequestTimer() && !target.InArena() && target.HasCorpseReclaimDelay()))
        return {};
    for (auto const& member : group->GetMemberSlots())
    {
        if (member.guid == target.GetGUID() || !target.isResurrectRequestedBy(member.guid))
            continue;
        // The caster may have died after landing the offer. The native saved request remains valid.
        auto const* caster = ObjectAccessor::GetPlayer(target, member.guid);
        auto const* session = caster ? caster->GetSession() : nullptr;
        if (caster && session && !session->IsLoggingOut() && !caster->IsBeingTeleported() &&
            caster->GetGroup() == group && caster->InSamePhase(&target))
            return member.guid;
        return {};
    }
    return {};
}
}  // namespace PlayerbotPve
