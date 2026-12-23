/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_EVENT_H
#define PLAYERBOTS_EVENT_H

#include "BotSupportState.h"
#include "WorldPacket.h"

class ObjectGuid;
class Player;

class Event
{
public:
    Event(Event const& other) = default;
    Event& operator=(Event const& other) = default;
    Event() {}
    Event(std::string const source) : source(source) {}
    Event(std::string const source, std::string const param, Player* owner = nullptr);
    Event(std::string const source, WorldPacket& packet, Player* owner = nullptr);
    Event(std::string const source, ObjectGuid object, Player* owner = nullptr);
    virtual ~Event() {}

    std::string const GetSource() { return source; }
    std::string const getParam() { return param; }
    WorldPacket& getPacket() { return packet; }
    ObjectGuid getObject();
    Player* getOwner();
    bool operator!() const { return source.empty(); }
    PlayerbotPve::SharedExecutionIntent const& GetExecutionIntent() const { return _executionIntent; }
    void SetExecutionIntent(PlayerbotPve::SharedExecutionIntent intent) { _executionIntent = std::move(intent); }

protected:
    std::string source;
    std::string param;
    WorldPacket packet;
    PlayerbotPve::SharedExecutionIntent _executionIntent;

private:
    void CaptureOwner(Player* owner);
    std::uint64_t _ownerGuid = 0;
    std::uint64_t _ownerSessionEpoch = 0;
};

#endif
