/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_GROUP_SUPPORT_AI_H
#define PLAYERBOTS_GROUP_SUPPORT_AI_H

#include "Action.h"
#include "NamedObjectContext.h"
#include "PveEntranceMusterAction.h"
#include "PveNexusOpening.h"
#include "PveOpeningPull.h"
#include "PveWaterPreparation.h"
#include "PveWaterTrade.h"
#include "Strategy.h"
#include "Trigger.h"

namespace PlayerbotPve
{
// Only for an empty combat target. Never suppress dropping a selected enemy.
bool HasTargetlessWarderAction(PlayerbotAI& ai);

class AssignedSupportCastAction : public Action
{
public:
    explicit AssignedSupportCastAction(PlayerbotAI* ai) : Action(ai, "assigned support cast") {}
    bool Execute(Event event) override;
    bool isUseful() override;
    bool isPossible() override;
    Unit* GetTarget() override;
    uint32 GetSupportSpellId() override;
};

class PveCommandAction : public Action
{
public:
    explicit PveCommandAction(PlayerbotAI* ai) : Action(ai, "pve") {}
    bool Execute(Event event) override;
};

class AssignedSupportDueTrigger : public Trigger
{
public:
    explicit AssignedSupportDueTrigger(PlayerbotAI* ai) : Trigger(ai, "assigned support due", 0) {}
    Event Check() override;
};

class GroupSupportStrategy : public Strategy
{
public:
    explicit GroupSupportStrategy(PlayerbotAI* ai) : Strategy(ai) {}
    std::string const getName() override { return "group support"; }
    void InitTriggers(std::vector<TriggerNode*>& triggers) override;
};

class GroupSupportActionContext : public NamedObjectContext<Action>
{
public:
    GroupSupportActionContext()
    {
        creators["warder frostbolt"] = &WarderBolt;
        creators["warder shield slam"] = &WarderSlam;
        creators["warder tank heal"] = &WarderHeal;
        creators["assigned support cast"] = &Assigned;
        creators["pve"] = &Command;
        creators["pve entry muster"] = &Muster;
        creators["pve route approach"] = &Approach;
        creators["pve opening pull"] = &Opening;
        creators["pve nexus opening"] = &Sphere;
        creators["pve prepare water"] = &Water;
        creators["pve supply water"] = &SupplyWater;
        creators["pve prepare food"] = &Food;
        creators["pve supply food"] = &SupplyFood;
    }

private:
    static Action* WarderSlam(PlayerbotAI* ai);
    static Action* WarderBolt(PlayerbotAI* ai);
    static Action* WarderHeal(PlayerbotAI* ai);
    static Action* Assigned(PlayerbotAI* ai) { return new AssignedSupportCastAction(ai); }
    static Action* Command(PlayerbotAI* ai) { return new PveCommandAction(ai); }
    static Action* Muster(PlayerbotAI* ai) { return new PveEntranceMusterAction(ai); }
    static Action* Approach(PlayerbotAI* ai) { return new PveRouteApproachAction(ai); }
    static Action* Sphere(PlayerbotAI* ai) { return new NexusOpeningAction(ai); }
    static Action* Opening(PlayerbotAI* ai) { return new PveOpeningPullAction(ai); }
    static Action* Water(PlayerbotAI* ai) { return new PveWaterPreparationAction(ai); }
    static Action* SupplyWater(PlayerbotAI* ai) { return new PveWaterTradeAction(ai); }
    static Action* Food(PlayerbotAI* ai) { return new PveFoodPreparationAction(ai); }
    static Action* SupplyFood(PlayerbotAI* ai) { return new PveFoodTradeAction(ai); }
};

class GroupSupportTriggerContext : public NamedObjectContext<Trigger>
{
public:
    GroupSupportTriggerContext()
    {
        creators["warder frostbolt"] = &WarderBolt;
        creators["warder shield slam"] = &WarderSlam;
        creators["warder tank heal"] = &WarderHeal;
        creators["assigned support due"] = &Due;
        creators["pve entry muster"] = &Muster;
        creators["pve route approach"] = &Approach;
        creators["pve opening pull"] = &Opening;
        creators["pve nexus opening"] = &Sphere;
        creators["pve prepare water"] = &Water;
        creators["pve supply water"] = &SupplyWater;
        creators["pve prepare food"] = &Food;
        creators["pve supply food"] = &SupplyFood;
    }

private:
    static Trigger* WarderSlam(PlayerbotAI* ai);
    static Trigger* WarderBolt(PlayerbotAI* ai);
    static Trigger* WarderHeal(PlayerbotAI* ai);
    static Trigger* Due(PlayerbotAI* ai) { return new AssignedSupportDueTrigger(ai); }
    static Trigger* Muster(PlayerbotAI* ai) { return new PveEntranceMusterTrigger(ai); }
    static Trigger* Approach(PlayerbotAI* ai) { return new PveRouteApproachTrigger(ai); }
    static Trigger* Sphere(PlayerbotAI* ai) { return new NexusOpeningTrigger(ai); }
    static Trigger* Opening(PlayerbotAI* ai) { return new PveOpeningPullTrigger(ai); }
    static Trigger* Water(PlayerbotAI* ai) { return new PveWaterPreparationTrigger(ai); }
    static Trigger* SupplyWater(PlayerbotAI* ai) { return new PveWaterTradeTrigger(ai); }
    static Trigger* Food(PlayerbotAI* ai) { return new PveFoodPreparationTrigger(ai); }
    static Trigger* SupplyFood(PlayerbotAI* ai) { return new PveFoodTradeTrigger(ai); }
};

class GroupSupportStrategyContext : public NamedObjectContext<Strategy>
{
public:
    GroupSupportStrategyContext() { creators["group support"] = &Support; }

private:
    static Strategy* Support(PlayerbotAI* ai) { return new GroupSupportStrategy(ai); }
};
}  // namespace PlayerbotPve

#endif
