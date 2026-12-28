/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_WATER_TRADE_H
#define PLAYERBOTS_PVE_WATER_TRADE_H

#include "Action.h"
#include "Trigger.h"

namespace PlayerbotPve
{
bool HasPveWaterTradeDemand(PlayerbotAI& ai);
bool QueuePveWaterTrade(PlayerbotAI& ai);
bool HasPveFoodTradeDemand(PlayerbotAI& ai);
bool QueuePveFoodTrade(PlayerbotAI& ai);

class PveWaterTradeAction final : public Action
{
public:
    explicit PveWaterTradeAction(PlayerbotAI* ai) : Action(ai, "pve supply water") {}
    bool isUseful() override { return HasPveWaterTradeDemand(*botAI); }
    bool isPossible() override { return HasPveWaterTradeDemand(*botAI); }
    bool Execute(Event) override
    {
        if (!QueuePveWaterTrade(*botAI))
            return false;
        SetDuration(1000);
        return true;
    }
};

class PveWaterTradeTrigger final : public Trigger
{
public:
    explicit PveWaterTradeTrigger(PlayerbotAI* ai) : Trigger(ai, "pve supply water", 1) {}
    bool IsActive() override { return HasPveWaterTradeDemand(*botAI); }
};
class PveFoodTradeAction final : public Action
{
public:
    explicit PveFoodTradeAction(PlayerbotAI* ai) : Action(ai, "pve supply food") {}
    bool isUseful() override { return HasPveFoodTradeDemand(*botAI); }
    bool isPossible() override { return HasPveFoodTradeDemand(*botAI); }
    bool Execute(Event) override
    {
        if (!QueuePveFoodTrade(*botAI))
            return false;
        SetDuration(1000);
        return true;
    }
};
class PveFoodTradeTrigger final : public Trigger
{
public:
    explicit PveFoodTradeTrigger(PlayerbotAI* ai) : Trigger(ai, "pve supply food", 1) {}
    bool IsActive() override { return HasPveFoodTradeDemand(*botAI); }
};
}  // namespace PlayerbotPve
#endif
