/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_ENTRANCE_MUSTER_ACTION_H
#define PLAYERBOTS_PVE_ENTRANCE_MUSTER_ACTION_H

#include "Action.h"
#include "PveEntranceMuster.h"
#include "Trigger.h"

namespace PlayerbotPve
{
class PveEntranceMusterAction final : public Action
{
public:
    explicit PveEntranceMusterAction(PlayerbotAI* ai) : Action(ai, "pve entry muster") {}
    bool isUseful() override { return HasPveEntranceMusterTask(*botAI); }
    bool isPossible() override { return HasPveEntranceMusterTask(*botAI); }
    bool Execute(Event) override { return ExecutePveEntranceMuster(*botAI); }
};

class PveEntranceMusterTrigger final : public Trigger
{
public:
    explicit PveEntranceMusterTrigger(PlayerbotAI* ai) : Trigger(ai, "pve entry muster", 0) {}
    bool IsActive() override { return HasPveEntranceMusterTask(*botAI); }
};
class PveRouteApproachAction final : public Action
{
public:
    explicit PveRouteApproachAction(PlayerbotAI* ai) : Action(ai, "pve route approach") {}
    bool isUseful() override { return HasPveRouteApproachTask(*botAI); }
    bool isPossible() override { return HasPveRouteApproachTask(*botAI); }
    bool Execute(Event) override { return ExecutePveRouteApproach(*botAI); }
};

class PveRouteApproachTrigger final : public Trigger
{
public:
    explicit PveRouteApproachTrigger(PlayerbotAI* ai) : Trigger(ai, "pve route approach", 0) {}
    bool IsActive() override { return HasPveRouteApproachTask(*botAI); }
};
}  // namespace PlayerbotPve

#endif
