/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_UKACTIONCONTEXT_H
#define PLAYERBOTS_UKACTIONCONTEXT_H

#include "NamedObjectContext.h"
#include "UKActions.h"
#include "UKDrake.h"

class WotlkDungeonUKActionContext : public NamedObjectContext<Action>
{
public:
    WotlkDungeonUKActionContext()
    {
        creators["uk skeleton pickup"] = &WotlkDungeonUKActionContext::skeleton;
        creators["attack frost tomb"] = &WotlkDungeonUKActionContext::attack_frost_tomb;
        creators["uk tomb frostbolt"] = &WotlkDungeonUKActionContext::tomb_bolt;
        creators["attack dalronn"] = &WotlkDungeonUKActionContext::attack_dalronn;
        creators["ingvar get behind"] = &WotlkDungeonUKActionContext::ingvar_get_behind;
        creators["uk drake pickup"] = &WotlkDungeonUKActionContext::pickup;
        creators["uk drake return"] = &WotlkDungeonUKActionContext::drake_return;
        creators["uk handler rescue"] = &WotlkDungeonUKActionContext::handler_rescue;
        creators["uk drake tranquilize"] = &WotlkDungeonUKActionContext::tranq;
        creators["uk drake flank"] = &WotlkDungeonUKActionContext::flank;
        creators["ingvar escape"] = &WotlkDungeonUKActionContext::ingvar_escape;
        creators["ingvar stop casting"] = &WotlkDungeonUKActionContext::ingvar_stop_casting;
        creators["ingvar dodge smash"] = &WotlkDungeonUKActionContext::ingvar_dodge_smash;
        creators["ingvar smash return"] = &WotlkDungeonUKActionContext::ingvar_smash_return;
    }
private:
    static Action* skeleton(PlayerbotAI* ai) { return new UkSkeletonPickupAction(ai); }
    static Action* attack_frost_tomb(PlayerbotAI* botAI) { return new AttackFrostTombAction(botAI); }
    static Action* tomb_bolt(PlayerbotAI* ai) { return new UkTombBoltAction(ai); }
    static Action* attack_dalronn(PlayerbotAI* botAI) { return new AttackDalronnAction(botAI); }
    static Action* ingvar_get_behind(PlayerbotAI* botAI) { return new SetBehindTargetAction(botAI); }
    static Action* pickup(PlayerbotAI* ai) { return new UkDrakePickupAction(ai); }
    static Action* drake_return(PlayerbotAI* ai) { return new UkDrakeReturnAction(ai); }
    static Action* handler_rescue(PlayerbotAI* ai) { return new UkHandlerRescueAction(ai); }
    static Action* tranq(PlayerbotAI* ai) { return new UkDrakeTranqAction(ai); }
    static Action* flank(PlayerbotAI* ai) { return new UkDrakeFlankAction(ai); }
    static Action* ingvar_escape(PlayerbotAI* botAI) { return new IngvarEscapeAction(botAI); }
    static Action* ingvar_stop_casting(PlayerbotAI* botAI) { return new IngvarStopCastingAction(botAI); }
    static Action* ingvar_dodge_smash(PlayerbotAI* botAI) { return new IngvarDodgeSmashAction(botAI); }
    static Action* ingvar_smash_return(PlayerbotAI* botAI) { return new IngvarSmashReturnAction(botAI); }
};

#endif
