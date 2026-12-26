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
    if (!FindUtgardeKeepThreatTarget(bot, 23953))
    {
        return 1.0f;
    }

    // Suppress auto-targeting behaviour only when a tomb is up
    if (dynamic_cast<DpsAssistAction*>(action))
    {
        GuidVector members = AI_VALUE(GuidVector, "group members");
        for (auto& member : members)
        {
            Unit* unit = botAI->GetUnit(member);
            if (unit && unit->HasAura(SPELL_FROST_TOMB))
            {
                return 0.0f;
            }
        }
    }
    return 1.0f;
}

float SkarvaldAndDalronnMultiplier::GetValue(Action* action)
{
    // Only need to deal with Dalronn here. If he's dead, just fall back to normal dps strat
    Unit* dalronn = FindUtgardeKeepThreatTarget(bot, 24201);
    if (!dalronn) { return 1.0f; }

    // Only suppress DpsAssistAction if Dalronn is alive
    if (dalronn->isTargetableForAttack() && dynamic_cast<DpsAssistAction*>(action))
    {
        return 0.0f;
    }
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
        !dynamic_cast<AvoidAoeAction*>(action) && !dynamic_cast<FleeAction*>(action) &&
        !dynamic_cast<FleeWithPetAction*>(action))
        return 0.0f;

    // If boss is casting a roar, do not allow beginning a spell cast that is non-instant
    if (boss->HasUnitState(UNIT_STATE_CASTING))
    {
        if (boss->FindCurrentSpellBySpellId(SPELL_STAGGERING_ROAR) ||
            boss->FindCurrentSpellBySpellId(SPELL_DREADFUL_ROAR))
        {
            if (dynamic_cast<CastSpellAction*>(action))
            {
                uint32 spellId = AI_VALUE2(uint32, "spell id", action->getName());
                SpellInfo const* spellInfo = sSpellMgr->GetSpellInfo(spellId);
                if (!spellInfo) { return 1.0f; }

                uint32 castTime = spellInfo->CalcCastTime(bot);
                auto incoming = IngvarRoarCastRemaining(bot);
                if (castTime && incoming && std::uint64_t(castTime) + IngvarCastStopMargin >= *incoming)
                    return 0.0f;
            }
        }
        // Done with non-tank logic
        if (!isTank) { return 1.0f; }
    }
    return 1.0f;
}
