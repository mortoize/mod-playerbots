/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "GroupRosterRuntime.h"

#include "Group.h"
#include "GroupRosterStore.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotAccess.h"
#include "PlayerbotMgr.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
bool PublishWorldGroupRoster(Group* group, std::uint64_t now)
{
    if (!group || !now || !sPlayerbotAIConfig.Enabled || !sPlayerbotAIConfig.GroupSupportEnabled)
        return false;
    auto& store = GroupRosterStore::Instance();
    auto guid = group->GetGUID().GetRawValue();
    auto revision = store.Ensure(guid);
    if (!revision)
        return false;
    GroupRosterSnapshot snapshot;
    snapshot.GroupGuid = guid;
    snapshot.LeaderGuid = group->GetLeaderGUID().GetRawValue();
    snapshot.Raid = group->isRaidGroup();
    snapshot.DungeonDifficulty = group->GetDungeonDifficulty();
    snapshot.RaidDifficulty = group->GetRaidDifficulty();
    auto access = PlayerbotAccess::Capture(group->GetLeaderGUID());
    snapshot.LeaderAccessGeneration = access.Generation;
    snapshot.LeaderInternal = access.Internal;
    if (Player* leader = ObjectAccessor::FindConnectedPlayer(group->GetLeaderGUID()))
        if (leader->GetSession())
            snapshot.LeaderSessionEpoch = leader->GetSession()->GetSessionEpoch();
    for (auto const& member : group->GetMemberSlots())
    {
        GroupRosterMember record;
        record.Guid = member.guid.GetRawValue();
        record.Subgroup = member.group;
        record.Flags = member.flags;
        record.Roles = member.roles;
        if (Player* player = ObjectAccessor::FindConnectedPlayer(member.guid))
            if (auto* session = player->GetSession())
            {
                record.SessionEpoch = session->GetSessionEpoch();
                record.Kind =
                    session->GetSessionOrigin() == SessionOrigin::HumanClient ? RosterMemberKind::Human
                    : session->GetSessionOrigin() == SessionOrigin::Headless && sPlayerbotsMgr.GetLifecycleAI(player)
                        ? RosterMemberKind::Bot
                        : RosterMemberKind::Unknown;
            }
        snapshot.Members.push_back(record);
    }
    return store.Publish(std::move(snapshot), revision, now);
}

void UpdateWorldGroupRosters()
{
    static Milliseconds nextUpdate = 0;
    auto now = MonotonicNow();
    if (now < nextUpdate)
        return;
    nextUpdate = now + 250;
    auto& store = GroupRosterStore::Instance();
    if (!sPlayerbotAIConfig.Enabled || !sPlayerbotAIConfig.GroupSupportEnabled)
    {
        store.Clear();
        return;
    }
    auto bots = sPlayerbotsMgr.GetLifecycleGuids();
    std::map<std::uint64_t, Group*> groups;
    for (auto const& guid : bots)
        if (Player* player = ObjectAccessor::FindConnectedPlayer(guid))
            if (Group* group = player->GetGroup())
                groups.emplace(group->GetGUID().GetRawValue(), group);
    std::vector<std::uint64_t> retained;
    retained.reserve(groups.size());
    for (auto const& [guid, group] : groups)
    {
        retained.push_back(guid);
        PublishWorldGroupRoster(group, now);
    }
    store.Retain(retained);
}
}  // namespace PlayerbotPve
