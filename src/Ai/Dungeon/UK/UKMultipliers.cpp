/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "UKMultipliers.h"
#include "ChooseTargetActions.h"
#include "GenericSpellActions.h"
#include "Playerbots.h"
#include "ThreatHelpers.h"
#include "UKActions.h"
#include "UKTriggers.h"

float PrinceKelesethMultiplier::GetValue(Action* action)
{
    if (dynamic_cast<DpsAssistAction*>(action) && SelectUtgardeKeepRescueTarget(botAI))
        return 0.0f;
    return 1.0f;
}

float SkarvaldAndDalronnMultiplier::GetValue(Action* action)
{
    if (dynamic_cast<DpsAssistAction*>(action) && SelectUtgardeKeepPairTarget(botAI))
        return 0.0f;

    return 1.0f;
}

float IngvarThePlundererMultiplier::GetValue(Action* action)
{
    Unit* boss = FindUtgardeKeepThreatTarget(bot, 23954);
    if (!boss) { return 1.0f; }
    bool isTank = PlayerbotAI::IsTank(bot);

    // A chase already in progress must not prevent the actual smash dodge. Only a current
    // native smash constrains ordinary movement; survival movement retains its priority.
    if (isTank && AI_VALUE(Unit*, "current target") == boss && IngvarSmashCastRemaining(bot) &&
        dynamic_cast<MovementAction*>(action) && !dynamic_cast<IngvarDodgeSmashAction*>(action) &&
        !dynamic_cast<IngvarEscapeAction*>(action) && !dynamic_cast<AvoidAoeAction*>(action) &&
        !dynamic_cast<FleeAction*>(action) && !dynamic_cast<FleeWithPetAction*>(action))
        return 0.0f;

    // A channel can have zero preparation time but still overlap the native interrupt.
    // Resolve the action's actual spell, including actions whose names differ from the spell.
    if (auto* cast = dynamic_cast<CastSpellAction*>(action))
        if (auto incoming = IngvarRoarCastRemaining(bot))
            if (auto const* info = sSpellMgr->GetSpellInfo(cast->GetSupportSpellId()))
            {
                std::uint64_t duration = info->CalcCastTime(bot);
                if (info->IsChanneled())
                {
                    if (info->GetMaxDuration() <= 0)
                        return 0.0f;
                    duration += static_cast<std::uint32_t>(info->GetMaxDuration());
                }
                if (duration && duration + IngvarCastStopMargin >= *incoming)
                    return 0.0f;
            }
    return 1.0f;
}
