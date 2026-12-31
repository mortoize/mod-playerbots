/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "NexMultipliers.h"

#include "ChooseTargetActions.h"
#include "GenericSpellActions.h"
#include "MovementActions.h"
#include "NexActions.h"
#include "NexCommander.h"
#include "NexRift.h"
#include "NexTelestra.h"
#include "NexTriggers.h"
#include "Playerbots.h"
#include "ReachTargetActions.h"
#include "ThreatHelpers.h"

float FactionCommanderMultiplier::GetValue(Action* action)
{
    // Do not suppress a heal, unrelated movement or a player-directed order.
    if (dynamic_cast<ReachMeleeAction*>(action) && NexCommander::HoldMelee(*botAI, action->GetTarget()))
        return 0.0f;
    return 1.0f;
}

float TelestraMultiplier::GetValue(Action* action)
{
    if (dynamic_cast<DpsAssistAction*>(action) && NexTelestra::Select(*botAI))
        return 0.0f;
    return 1.0f;
}

float AnomalusMultiplier::GetValue(Action* action)
{
    if (dynamic_cast<DpsAssistAction*>(action) && NexRift::Select(*botAI))
        return 0.0f;
    return 1.0f;
}

float OrmorokMultiplier::GetValue(Action* action)
{
    Unit* boss = FindThreatTarget(bot, "ormorok the tree-shaper");
    if (!boss) { return 1.0f; }

    // These are used for auto ranged repositioning, need to suppress so ranged dps don't ping-pong
    if (dynamic_cast<FleeAction*>(action))
    {
        return 0.0f;
    }
    // This boss is annoying and shuffles around a lot. Don't let tank move once fight has started.
    // Extra checks are to allow the tank to close distance and engage the boss initially
    if (dynamic_cast<MovementAction*>(action) && !dynamic_cast<DodgeSpikesAction*>(action)
        && PlayerbotAI::IsTank(bot) && bot->IsWithinMeleeRange(boss)
        && AI_VALUE2(bool, "facing", "current target"))
    {
        return 0.0f;
    }
    return 1.0f;
}
