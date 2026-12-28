/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_CANCELCHANNELACTION_H
#define PLAYERBOTS_CANCELCHANNELACTION_H

#include "Action.h"

class PlayerbotAI;

class CancelChannelAction : public Action
{
public:
    CancelChannelAction(PlayerbotAI* botAI, std::string const& name = "cancel channel", uint32 expectedRoot = 0,
                        std::string const& predicate = "")
        : Action(botAI, name), expectedRoot(expectedRoot), predicate(predicate)
    {
    }

    bool isUseful() override;
    bool Execute(Event event) override;

private:
    uint32 expectedRoot;
    std::string predicate;
};

#endif
