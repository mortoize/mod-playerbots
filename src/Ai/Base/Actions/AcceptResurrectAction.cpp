/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "AcceptResurrectAction.h"

#include "Event.h"
#include "NativeResurrectRequest.h"
#include "Playerbots.h"
#include "SupportExecutionPolicy.h"

bool AcceptResurrectAction::Execute(Event event)
{
    if (bot->IsAlive() || bot->HasPreventResurectionAura() || !bot->isResurrectRequested())
        return false;

    if (!event.getPacket().empty())
    {
        if (event.getPacket().size() < sizeof(uint64))
            return false;
        WorldPacket p(event.getPacket());
        p.rpos(0);
        p >> _casterGuid;
        if (!bot->isResurrectRequestedBy(_casterGuid))
        {
            _casterGuid = ObjectGuid::Empty;
            return false;
        }
    }
    else if (!_casterGuid || !bot->isResurrectRequestedBy(_casterGuid))
        _casterGuid = PlayerbotPve::FindNativePartyResurrectCaster(*bot);

    if (!_casterGuid || !bot->isResurrectRequestedBy(_casterGuid))
        return false;

    // The core refuses accepts during the corpse-reclaim delay and deletes the
    // request; hold until the delay ends. The pending trigger re-runs this action.
    if (bot->HasResurrectRequestTimer() && !bot->InArena() && bot->HasCorpseReclaimDelay())
        return false;

    // Event/cached sender identity is not current execution permission. Recheck the
    // same scope and native run/corpse admission as the engine at final dispatch.
    if (!PlayerbotPve::SupportExecutionPolicy::AllowAction(*botAI, *this))
    {
        _casterGuid = ObjectGuid::Empty;
        return false;
    }

    WorldPacket packet(CMSG_RESURRECT_RESPONSE, 8 + 1);
    packet << _casterGuid;
    packet << uint8(1);                                        // accept
    bot->GetSession()->HandleResurrectResponseOpcode(packet);

    return true;  // Native dispatch only; a pending teleport/resurrection is not an observed alive result.
}
