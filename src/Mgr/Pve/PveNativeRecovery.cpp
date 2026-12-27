/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveNativeRecovery.h"

#include "GroupMgr.h"
#include "LFGMgr.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAIConfig.h"
#include "TC9Sidecar.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
PveRecoveryNativeProof CapturePveNativeRecoveryProof(PveStoredRun const& stored, PveAuthorityWitness const& policy)
{
    ObjectGuid group(stored.Run.GroupGuid);
    if (!policy || !policy->load() || !sPlayerbotAIConfig.Enabled || !sPlayerbotAIConfig.GroupSupportEnabled ||
        sToCloud9Sidecar->ClusterModeEnabled() || !group.IsGroup() || stored.Members.empty() ||
        stored.Members.size() > 25)
        return {};
    if (sGroupMgr->GetGroupByGUID(group.GetCounter()))
        return {PveRecoveryNativeState::Present, {}};
    if (sLFGMgr->GetState(group) != lfg::LFG_STATE_NONE)
        return {};
    for (auto const& observed : stored.Members)
    {
        ObjectGuid guid(observed.Member.Guid);
        if (observed.Human || !guid.IsPlayer() || sLFGMgr->GetState(guid) != lfg::LFG_STATE_NONE)
            return {};
        auto* player = ObjectAccessor::FindConnectedPlayer(guid);
        if (player && (!player->GetSession() || player->GetSession()->IsLoggingOut() || player->GetGroup() ||
                       player->GetGroupInvite() || player->GetSession()->GetSessionOrigin() != SessionOrigin::Headless))
            return {PveRecoveryNativeState::Present, {}};
    }
    // At a new boot an absent group cannot later become that old incarnation again.
    // A subsequently reused numeric GUID is a different group and is never mutated here.
    // Offline characters are not adopted; only the expired old DB claim may be retired.
    return policy->load() ? PveRecoveryNativeProof{PveRecoveryNativeState::Cleared, policy} : PveRecoveryNativeProof{};
}
}  // namespace PlayerbotPve
