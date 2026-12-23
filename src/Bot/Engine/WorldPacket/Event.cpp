/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "Event.h"

#include "ObjectAccessor.h"
#include "Player.h"
#include "Playerbots.h"
#include "WorldSession.h"

Event::Event(std::string const source, ObjectGuid object, Player* owner) : source(source)
{
    CaptureOwner(owner);
    packet << object;
}

Event::Event(std::string const source, std::string const param, Player* owner) : source(source), param(param)
{
    CaptureOwner(owner);
}

Event::Event(std::string const source, WorldPacket& packet, Player* owner) : source(source), packet(packet)
{
    CaptureOwner(owner);
}

void Event::CaptureOwner(Player* owner)
{
    if (!owner || !owner->GetSession())
        return;
    _ownerGuid = owner->GetGUID().GetRawValue();
    _ownerSessionEpoch = owner->GetSession()->GetSessionEpoch();
}

Player* Event::getOwner()
{
    auto guid = _ownerGuid;
    auto epoch = _ownerSessionEpoch;
    if (_executionIntent && _executionIntent->Origin == PlayerbotPve::ExecutionOrigin::AuthorizedManual)
    {
        guid = _executionIntent->IssuerGuid;
        epoch = _executionIntent->IssuerSessionEpoch;
    }
    if (!guid || !epoch)
        return nullptr;
    Player* player = ObjectAccessor::FindConnectedPlayer(ObjectGuid(guid));
    return player && player->GetSession() && player->GetSession()->GetSessionEpoch() == epoch ? player : nullptr;
}

ObjectGuid Event::getObject()
{
    if (packet.empty())
        return ObjectGuid::Empty;

    WorldPacket p(packet);
    p.rpos(0);

    ObjectGuid guid;
    p >> guid;

    return guid;
}
