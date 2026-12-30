/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_HOR_WAVE_STRATEGY_H
#define PLAYERBOTS_HOR_WAVE_STRATEGY_H

#include "Strategy.h"

class WotlkDungeonHoRStrategy : public Strategy
{
public:
    WotlkDungeonHoRStrategy(PlayerbotAI* ai) : Strategy(ai) {}
    std::string const getName() override { return "wotlk-hor"; }
    void InitTriggers(std::vector<TriggerNode*>& triggers) override;
    bool HasTargetExclusions() const override { return true; }
    void AppendTargetExclusions(GuidSet& exclusions, TargetValueExclusionType type) override;
    void InitMultipliers(std::vector<Multiplier*>& multipliers) override;
};

class WotlkDungeonHoRActionContext : public NamedObjectContext<Action>
{
public:
    WotlkDungeonHoRActionContext();
};

class WotlkDungeonHoRTriggerContext : public NamedObjectContext<Trigger>
{
public:
    WotlkDungeonHoRTriggerContext();
};

#endif
