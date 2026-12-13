/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "AcceptInvitationAction.h"

#include "Event.h"
#include "ObjectAccessor.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotAccess.h"
#include "PlayerbotGroupAccessOperations.h"
#include "PlayerbotSecurity.h"
#include "PlayerbotTextMgr.h"
#include "PlayerbotWorldThreadProcessor.h"
#include "Playerbots.h"
#include "WorldPacket.h"

bool AcceptInvitationAction::Execute(Event /*event*/)
{
    Group* invitation = bot->GetGroupInvite();
    Player* inviter = invitation ? ObjectAccessor::FindPlayer(invitation->GetLeaderGUID()) : nullptr;
    if (!inviter)
        return false;
    PlayerbotWorldThreadProcessor::instance().QueueOperation(std::make_unique<BotGroupAcceptOperation>(bot, inviter));
    return true;
}
