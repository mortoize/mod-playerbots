/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_GROUP_ACCESS_OPERATIONS_H
#define PLAYERBOTS_GROUP_ACCESS_OPERATIONS_H

#include "Group.h"
#include "ObjectAccessor.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotAccess.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "PlayerbotOperation.h"
#include "PlayerbotSecurity.h"
#include "PlayerbotTextMgr.h"
#include "RandomPlayerbotMgr.h"
#include "UseMeetingStoneAction.h"
#include "WorldPacket.h"
#include "WorldSession.h"

namespace PlayerbotGroupAccess
{
inline Player* Controller(Player* player)
{
    auto* ai = sPlayerbotsMgr.GetLifecycleAI(player);
    return ai && ai->GetMaster() ? ai->GetMaster() : player;
}
struct Fence
{
    ObjectGuid Guid;
    PlayerbotAccess::Identity Identity;
    uint64 SessionEpoch = 0;
    uint64 AiEpoch = 0;
    explicit Fence(Player* player)
    {
        if (player && player->GetSession())
            SessionEpoch = player->GetSession()->GetSessionEpoch();
        if (auto* ai = sPlayerbotsMgr.GetLifecycleAI(player))
            AiEpoch = ai->GetInstanceEpoch();
        if (Player* controller = Controller(player))
        {
            Guid = controller->GetGUID();
            Identity = PlayerbotAccess::Capture(Guid);
        }
    }
    bool Allows(Player* player) const
    {
        if (!player || !player->GetSession() || !SessionEpoch ||
            player->GetSession()->GetSessionEpoch() != SessionEpoch || PlayerbotAdmin::IsBlocked(player->GetGUID()))
            return false;
        if (AiEpoch)
        {
            auto* ai = sPlayerbotsMgr.GetLifecycleAI(player);
            if (!ai || ai->GetInstanceEpoch() != AiEpoch)
                return false;
        }
        Player* controller = Controller(player);
        return controller && controller->GetGUID() == Guid && PlayerbotAccess::CanUse(controller) &&
               PlayerbotAccess::IsCurrent(controller, Identity);
    }
};
}  // namespace PlayerbotGroupAccess

class BotGroupOfferOperation : public PlayerbotOperation
{
public:
    bool HandlesOwnAccess() const override { return true; }
    BotGroupOfferOperation(Player* inviter, Player* target)
        : _inviter(inviter->GetGUID()), _target(target->GetGUID()), _inviterFence(inviter), _targetFence(target)
    {
    }
    bool Execute() override
    {
        Player* inviter = ObjectAccessor::FindConnectedPlayer(_inviter);
        Player* target = ObjectAccessor::FindConnectedPlayer(_target);
        if (!inviter || !target || !_inviterFence.Allows(inviter) || !_targetFence.Allows(target))
            return false;
        WorldPacket packet;
        packet << target->GetName() << uint32(0);
        inviter->GetSession()->HandleGroupInviteOpcode(packet);
        return true;
    }
    std::string GetName() const override { return "AuthorizedGroupOffer"; }

private:
    ObjectGuid _inviter, _target;
    PlayerbotGroupAccess::Fence _inviterFence, _targetFence;
};

class BotGroupAcceptOperation : public PlayerbotOperation
{
public:
    bool HandlesOwnAccess() const override { return true; }
    BotGroupAcceptOperation(Player* bot, Player* inviter)
        : _bot(bot->GetGUID()),
          _inviter(inviter->GetGUID()),
          _invitation(bot->GetGroupInvite()->GetGUID()),
          _botFence(bot),
          _inviterFence(inviter)
    {
    }
    bool Execute() override
    {
        Player* bot = ObjectAccessor::FindConnectedPlayer(_bot);
        Player* inviter = ObjectAccessor::FindConnectedPlayer(_inviter);
        if (!bot || !bot->GetGroupInvite() || bot->GetGroupInvite()->GetGUID() != _invitation)
            return false;
        auto* ai = sPlayerbotsMgr.GetLifecycleAI(bot);
        if (!inviter || !ai || !_botFence.Allows(bot) || !_inviterFence.Allows(inviter) ||
            !ai->GetSecurity()->CheckLevelFor(PLAYERBOT_SECURITY_INVITE, false, inviter))
        {
            bot->UninviteFromGroup();
            if (inviter)
            {
                WorldPacket decline(SMSG_GROUP_DECLINE, 10);
                decline << bot->GetName();
                inviter->SendDirectMessage(&decline);
            }
            return false;
        }
        if (bot->isAFK() && bot->GetSession()->GetSessionOrigin() == SessionOrigin::Headless)
            bot->ToggleAFK();
        WorldPacket accept;
        accept << uint32(0);
        bot->GetSession()->HandleGroupAcceptOpcode(accept);
        if (!bot->GetGroup() || !bot->GetGroup()->IsMember(_inviter))
            return false;
        if (sRandomPlayerbotMgr.IsRandomBot(bot))
            ai->SetMaster(inviter);
        ai->ResetStrategies();
        ai->ChangeStrategy("+follow,-lfg,-bg", BOT_STATE_NON_COMBAT);
        ai->Reset();
        ai->TellMaster(PlayerbotTextMgr::instance().GetBotTextOrDefault("hello", "Hello", {}));
        if (sPlayerbotAIConfig.SummonWhenGroup && bot->GetDistance(inviter) > sPlayerbotAIConfig.SightDistance)
        {
            SummonAction summon(ai, "group summon");
            summon.Teleport(inviter, bot, true);
        }
        return true;
    }
    std::string GetName() const override { return "AuthorizedGroupAccept"; }

private:
    ObjectGuid _bot, _inviter, _invitation;
    PlayerbotGroupAccess::Fence _botFence, _inviterFence;
};
#endif
