/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "DeclineStaleResurrectAction.h"

#include "Event.h"
#include "NativeResurrectRequest.h"
#include "Playerbots.h"
#include "SupportExecutionPolicy.h"

bool DeclineStaleResurrectAction::isUseful()
{
    return !PlayerbotPve::FindStaleNativePartyResurrectCaster(*botAI).IsEmpty();
}

bool DeclineStaleResurrectAction::Execute(Event)
{
    if (!PlayerbotPve::SupportExecutionPolicy::AllowAction(*botAI, *this))
        return false;
    auto caster = PlayerbotPve::FindStaleNativePartyResurrectCaster(*botAI);
    if (caster.IsEmpty() || !bot->isResurrectRequestedBy(caster))
        return false;
    // The core's decline handler clears any saved request; fence this exact original source
    // immediately before owner-map dispatch. No accept, teleport, release or request-data setter.
    WorldPacket packet(CMSG_RESURRECT_RESPONSE, 9);
    packet << caster << uint8(0);
    bot->GetSession()->HandleResurrectResponseOpcode(packet);
    if (bot->isResurrectRequested())
        return false;
    PlayerbotPve::RemoveNativePartyResurrectOffer(bot->GetGUID().GetRawValue(), botAI->GetInstanceEpoch());
    return true;
}
