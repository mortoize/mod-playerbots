/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PlayerbotOperation.h"

#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "WorldSession.h"

namespace
{
Player* Controller(Player* player)
{
    auto* ai = sPlayerbotsMgr.GetLifecycleAI(player);
    return ai && ai->GetMaster() ? ai->GetMaster() : player;
}
}  // namespace
void PlayerbotOperation::CaptureAccess()
{
    if (_captured)
        return;
    _captured = true;
    if (HandlesOwnAccess() || !GetBotGuid())
        return;
    Player* actor = ObjectAccessor::FindConnectedPlayer(GetBotGuid());
    if (!actor || !actor->GetSession() || actor->GetSession()->GetSessionOrigin() == SessionOrigin::Unknown)
        return;
    _sessionEpoch = actor->GetSession()->GetSessionEpoch();
    if (auto* ai = sPlayerbotsMgr.GetLifecycleAI(actor))
        _aiEpoch = ai->GetInstanceEpoch();
    if (Player* controller = Controller(actor))
    {
        _controller = controller->GetGUID();
        _authorization = PlayerbotAccess::Capture(_controller);
    }
}
bool PlayerbotOperation::CheckAccess() const
{
    if (HandlesOwnAccess())
        return true;
    if (!_captured)
        return false;
    if (!GetBotGuid())
        return sPlayerbotAIConfig.Enabled || IsAccessCleanup();
    Player* actor = ObjectAccessor::FindConnectedPlayer(GetBotGuid());
    if (!actor || !actor->GetSession() || !_sessionEpoch || actor->GetSession()->GetSessionEpoch() != _sessionEpoch)
        return false;
    auto* ai = sPlayerbotsMgr.GetLifecycleAI(actor);
    if (_aiEpoch && (!ai || ai->GetInstanceEpoch() != _aiEpoch))
        return false;
    Player* controller = Controller(actor);
    if (!controller || controller->GetGUID() != _controller || !PlayerbotAccess::IsCurrent(controller, _authorization))
        return false;
    if (IsAccessCleanup())
        return true;
    return sPlayerbotAIConfig.Enabled && !PlayerbotAdmin::IsBlocked(actor->GetGUID()) &&
           PlayerbotAccess::CanUse(controller);
}
