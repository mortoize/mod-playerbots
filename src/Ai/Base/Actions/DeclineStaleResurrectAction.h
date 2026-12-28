/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_DECLINE_STALE_RESURRECT_ACTION_H
#define PLAYERBOTS_DECLINE_STALE_RESURRECT_ACTION_H

#include "Action.h"

class DeclineStaleResurrectAction : public Action
{
public:
    explicit DeclineStaleResurrectAction(PlayerbotAI* ai) : Action(ai, "decline stale resurrect") {}
    bool isUseful() override;
    bool Execute(Event event) override;
};

#endif
