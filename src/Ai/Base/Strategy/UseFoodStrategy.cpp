/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "UseFoodStrategy.h"

#include "PlayerbotAIConfig.h"
#include "Playerbots.h"
#include "PveRunMapRuntime.h"

namespace
{
class PveRunRestTrigger final : public Trigger
{
public:
    PveRunRestTrigger(PlayerbotAI* ai, PlayerbotPve::PveRestResource resource)
        : Trigger(ai, resource == PlayerbotPve::PveRestResource::Health ? "pve run food" : "pve run drink"),
          _resource(resource)
    {
    }
    bool IsActive() override { return PlayerbotPve::NeedsPveRunRest(*botAI, _resource); }

private:
    PlayerbotPve::PveRestResource _resource;
};
}  // namespace

void UseFoodStrategy::InitTriggers(std::vector<TriggerNode*>& triggers)
{
    Strategy::InitTriggers(triggers);
    if (!_pveFood)
        _pveFood = std::make_unique<PveRunRestTrigger>(botAI, PlayerbotPve::PveRestResource::Health);
    if (!_pveDrink)
        _pveDrink = std::make_unique<PveRunRestTrigger>(botAI, PlayerbotPve::PveRestResource::Mana);
    // Fresh owned-run recovery precedes provisioning, quiet movement and optional buffs.
    auto* food = new TriggerNode("pve run food", {NextAction("eat", 26.1f)});
    food->setTrigger(_pveFood.get());
    triggers.push_back(food);
    auto* drink = new TriggerNode("pve run drink", {NextAction("drink", 26.2f)});
    drink->setTrigger(_pveDrink.get());
    triggers.push_back(drink);
    if (botAI->HasCheat(BotCheatMask::food))
    {
        triggers.push_back(new TriggerNode("medium health", { NextAction("eat", 4.1f) }));
        triggers.push_back(new TriggerNode("high mana", { NextAction("drink", 4.2f) }));
    }
    else
    {
        triggers.push_back(new TriggerNode("low health", { NextAction("eat", 4.1f) }));
        triggers.push_back(new TriggerNode("medium mana", { NextAction("drink", 4.2f) }));
    }
}
