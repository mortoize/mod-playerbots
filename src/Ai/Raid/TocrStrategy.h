/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_TOCR_STRATEGY_H
#define PLAYERBOTS_TOCR_STRATEGY_H

#include "AttackAction.h"
#include "NamedObjectContext.h"
#include "Strategy.h"
#include "Trigger.h"

class TocrStrategy : public Strategy
{
public:
    explicit TocrStrategy(PlayerbotAI* ai) : Strategy(ai) {}
    std::string const getName() override { return "wotlk-tocr"; }
    void InitTriggers(std::vector<TriggerNode*>& triggers) override;
};

class TocrRiderTrigger : public Trigger
{
public:
    explicit TocrRiderTrigger(PlayerbotAI* ai) : Trigger(ai, "tocr snobold") {}
    bool IsActive() override;
};

class TocrRiderAction : public AttackAction
{
public:
    explicit TocrRiderAction(PlayerbotAI* ai) : AttackAction(ai, "tocr rescue carrier") {}
    Unit* GetTarget() override;
    bool isUseful() override;
    bool Execute(Event event) override;
};

class TocrTriggers : public NamedObjectContext<Trigger>
{
public:
    TocrTriggers()
    {
        creators["tocr snobold"] = [](PlayerbotAI* ai) -> Trigger* { return new TocrRiderTrigger(ai); };
    }
};
class TocrActions : public NamedObjectContext<Action>
{
public:
    TocrActions()
    {
        creators["tocr rescue carrier"] = [](PlayerbotAI* ai) -> Action* { return new TocrRiderAction(ai); };
    }
};

#endif
