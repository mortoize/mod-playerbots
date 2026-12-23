/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveNativeAdmission.h"

#include <algorithm>

#include "DBCStores.h"
#include "Group.h"
#include "GroupMgr.h"
#include "InstanceSaveMgr.h"
#include "MapMgr.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
bool ExactPremade(PveNativeBindingSnapshot const& expected, std::uint64_t ownedGroup)
{
    ObjectGuid guid(ownedGroup);
    auto* group = guid.IsGroup() ? sGroupMgr->GetGroupByGUID(guid.GetCounter()) : nullptr;
    auto const* entry = sMapStore.LookupEntry(expected.Map);
    if (!group || !entry || group->isLFGGroup() || group->isBGGroup() || group->isBFGroup() ||
        group->GetLeaderGUID().GetRawValue() != expected.Leader ||
        group->GetMemberSlots().size() != expected.Members.size() ||
        (entry->IsRaid() ? group->GetRaidDifficulty() : group->GetDungeonDifficulty()) != expected.RequestedDifficulty)
        return false;

    for (auto const& member : expected.Members)
    {
        auto* player = ObjectAccessor::FindConnectedPlayer(ObjectGuid(member.Guid));
        auto* session = player ? player->GetSession() : nullptr;
        if (!player || !session || session->IsLoggingOut() || session->GetSessionOrigin() != SessionOrigin::Headless ||
            session->GetSessionEpoch() != member.SessionEpoch || player->GetGroup() != group ||
            !group->IsMember(player->GetGUID()) || !player->IsInWorld() || player->IsBeingTeleported() ||
            player->IsGameMaster() || !player->IsAlive() || player->IsInCombat() ||
            player->GetDifficulty(entry->IsRaid()) != expected.RequestedDifficulty)
            return false;
    }
    return true;
}
}  // namespace

PveNativeAdmissionReport CheckPveNativeAdmission(PveNativeBindingSnapshot const& expected, std::uint64_t ownedGroup)
{
    PveNativeAdmissionReport report;
    if (!ExactPremade(expected, ownedGroup) || !MatchesPveNativeBindings(expected))
        return report;

    for (auto const& member : expected.Members)
    {
        if (!ExactPremade(expected, ownedGroup) || !MatchesPveNativeBindings(expected))
            return report;

        auto* player = ObjectAccessor::FindConnectedPlayer(ObjectGuid(member.Guid));
        if (!player)
            return report;

        auto reason = sMapMgr->PlayerCannotEnter(expected.Map, player, false);
        // Native hooks can remove actors or change their group. Resolve every object again after the call.
        if (!ExactPremade(expected, ownedGroup) || !MatchesPveNativeBindings(expected))
            return report;

        player = ObjectAccessor::FindConnectedPlayer(ObjectGuid(member.Guid));
        if (!player)
            return report;

        auto destination = sInstanceSaveMgr->PlayerGetDestinationInstanceId(
            player, expected.Map, static_cast<Difficulty>(expected.RequestedDifficulty));
        report.Members.push_back({member.Guid, member.SessionEpoch, destination, static_cast<std::uint8_t>(reason)});
        if (reason != Map::CAN_ENTER || destination != expected.DestinationInstance)
        {
            report.State = Readiness::NotReady;
            return report;
        }
    }
    report.State = Readiness::Ready;
    return report;
}
}  // namespace PlayerbotPve
