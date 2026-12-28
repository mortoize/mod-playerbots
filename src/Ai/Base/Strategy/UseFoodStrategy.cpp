/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "UseFoodStrategy.h"

#include "Map.h"
#include "NativeMapParty.h"
#include "PlayerbotAIConfig.h"
#include "Playerbots.h"
#include "PveResourceTargets.h"
#include "PveRunActionGuard.h"
#include "PveRunMapRuntime.h"
#include "PveWaterPreparation.h"
#include "SupportExecutionPolicy.h"
#include "WorldSession.h"

namespace
{
// Extra ordinary self-rest demand for a quiet local headless team. This is not group
// ownership, a movement/pull grant, or a fallback for an owned run with missing readiness.
bool QuietInstancePartyCanRest(PlayerbotAI& ai)
{
    auto* player = ai.GetBot();
    auto* map = player ? player->FindMap() : nullptr;
    if (!player || !map || !map->IsDungeon() || !player->GetGroup() || !player->GetSession() ||
        player->GetSession()->GetSessionOrigin() != SessionOrigin::Headless || ai.GetMaster() ||
        ai.GetSupportState().IsPaused() || PlayerbotPve::HasPveAutomaticRunHold(ai))
        return false;
    auto party = EncounterHelpers::ObserveCurrentMapParty(player, 40);
    if (!party || party->size() < 2)
        return false;
    for (auto* member : *party)
    {
        auto* session = member->GetSession();
        auto* peer = sPlayerbotsMgr.GetLifecycleAI(member);
        if (!session || session->GetSessionOrigin() != SessionOrigin::Headless || !peer || peer->GetMaster() ||
            peer->GetSupportState().IsPaused() || PlayerbotPve::HasPveAutomaticRunHold(*peer) || !member->IsAlive() ||
            member->IsInCombat() || member->IsInFlight() || member->isMoving() || member->IsMounted() ||
            member->GetVehicle() || member->GetTransport() || member->GetCharmerGUID() || member->GetTradeData())
            return false;
    }
    return true;
}

bool QuietInstanceHealerNeedsWater(PlayerbotAI& ai)
{
    auto* player = ai.GetBot();
    if (!player || !PlayerbotAI::IsHeal(player) || player->getPowerType() != POWER_MANA ||
        !player->GetMaxPower(POWER_MANA) ||
        std::uint64_t(player->GetPower(POWER_MANA)) * 100 >=
            std::uint64_t(player->GetMaxPower(POWER_MANA)) * PlayerbotPve::DefaultHealerManaPercent)
        return false;
    return QuietInstancePartyCanRest(ai) &&
           PlayerbotPve::ObservePveRecoveryItem(*player, PlayerbotPve::PveRecoverySupplyKind::Water).has_value();
}

bool QuietInstanceNeedsFood(PlayerbotAI& ai)
{
    auto* player = ai.GetBot();
    if (!player || !player->GetMaxHealth())
        return false;
    auto target = PlayerbotAI::IsTank(player) || PlayerbotAI::IsHeal(player)
                      ? PlayerbotPve::DefaultTankHealerHealthPercent
                      : PlayerbotPve::DefaultDamageHealthPercent;
    if (std::uint64_t(player->GetHealth()) * 100 >= std::uint64_t(player->GetMaxHealth()) * target)
        return false;
    return QuietInstancePartyCanRest(ai) &&
           PlayerbotPve::ObservePveRecoveryItem(*player, PlayerbotPve::PveRecoverySupplyKind::Food).has_value();
}

class QuietInstanceFoodRestTrigger final : public Trigger
{
public:
    explicit QuietInstanceFoodRestTrigger(PlayerbotAI* ai) : Trigger(ai, "instance party health") {}
    bool IsActive() override { return QuietInstanceNeedsFood(*botAI); }
};

class QuietInstanceHealerRestTrigger final : public Trigger
{
public:
    explicit QuietInstanceHealerRestTrigger(PlayerbotAI* ai) : Trigger(ai, "instance healer mana") {}
    bool IsActive() override { return QuietInstanceHealerNeedsWater(*botAI); }
};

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
    if (!_instanceDrink)
        _instanceDrink = std::make_unique<QuietInstanceHealerRestTrigger>(botAI);
    if (!_instanceFood)
        _instanceFood = std::make_unique<QuietInstanceFoodRestTrigger>(botAI);
    // Fresh owned-run recovery precedes provisioning, quiet movement and optional buffs.
    auto* food = new TriggerNode("pve run food", {NextAction("eat", 26.1f)});
    food->setTrigger(_pveFood.get());
    triggers.push_back(food);
    auto* drink = new TriggerNode("pve run drink", {NextAction("drink", 26.2f)});
    drink->setTrigger(_pveDrink.get());
    triggers.push_back(drink);
    // Existing native drink action supplies its normal item checks, costs, aura and duration.
    auto* instanceDrink = new TriggerNode("instance healer mana", {NextAction("drink", 4.3f)});
    instanceDrink->setTrigger(_instanceDrink.get());
    triggers.push_back(instanceDrink);
    auto* instanceFood = new TriggerNode("instance party health", {NextAction("eat", 4.4f)});
    instanceFood->setTrigger(_instanceFood.get());
    triggers.push_back(instanceFood);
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
