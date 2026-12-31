/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "OnyTriggers.h"
#include "EncounterHelpers.h"
#include "GenericTriggers.h"
#include "NearestNpcsValue.h"
#include "ObjectAccessor.h"
#include "OnyHelpers.h"
#include "PlayerbotAI.h"
#include "Playerbots.h"

OnyxiaDeepBreathTrigger::OnyxiaDeepBreathTrigger(PlayerbotAI* botAI) : Trigger(botAI, "ony deep breath warning") {}

bool OnyxiaDeepBreathTrigger::IsActive()
{
    Unit* boss = OnyxiaHelpers::FindOnyxia(bot);
    if (!boss || !boss->HasUnitState(UNIT_STATE_CASTING))
        return false;

    // Check if Onyxia is casting
    Spell* currentSpell = boss->GetCurrentSpell(CURRENT_GENERIC_SPELL);

    if (!currentSpell || !currentSpell->m_spellInfo)
        return false;

    uint32 spellId = currentSpell->m_spellInfo->Id;

    if (spellId == 17086 ||  // North to South
        spellId == 18351 ||  // South to North
        spellId == 18576 ||  // East to West
        spellId == 18609 ||  // West to East
        spellId == 18584 ||  // Southeast to Northwest
        spellId == 18617 ||  // Northwest to Southeast
        spellId == 18596 ||  // Southwest to Northeast
        spellId == 18564     // Northeast to Southwest
    )
    {
        return true;
    }

    return false;
}

OnyxiaNearTailTrigger::OnyxiaNearTailTrigger(PlayerbotAI* botAI) : Trigger(botAI, "ony near tail") {}

bool OnyxiaNearTailTrigger::IsActive()
{
    Unit* boss = OnyxiaHelpers::FindOnyxia(bot);
    if (!boss || PlayerbotAI::IsTank(bot))
        return false;

    // Skip if Onyxia is in air or transitioning
    if (!boss->IsInCombat() || boss->IsFlying() || !boss->GetVictim())
        return false;

    return true;
}
RaidOnyxiaFireballSplashTrigger::RaidOnyxiaFireballSplashTrigger(PlayerbotAI* botAI)
    : Trigger(botAI, "ony fireball splash incoming")
{
}

bool RaidOnyxiaFireballSplashTrigger::IsActive()
{
    Unit* boss = OnyxiaHelpers::FindOnyxia(bot);
    if (!boss || !boss->HasUnitState(UNIT_STATE_CASTING))
        return false;

    // Check if Onyxia is casting Fireball
    Spell* currentSpell = boss->GetCurrentSpell(CURRENT_GENERIC_SPELL);
    if (!currentSpell || !currentSpell->m_spellInfo ||
        !OnyxiaHelpers::Fireball(currentSpell->m_spellInfo->Id, bot->GetMap()->GetDifficulty()))
        return false;

    GuidVector nearbyUnits = AI_VALUE(GuidVector, "nearest friendly players");

    for (ObjectGuid guid : nearbyUnits)
    {
        Unit* unit = botAI->GetUnit(guid);
        if (!unit || unit == bot || !unit->IsAlive())
            continue;

        if (bot->GetDistance(unit) < 8.0f)
            return true;
    }

    return false;
}

RaidOnyxiaWhelpsSpawnTrigger::RaidOnyxiaWhelpsSpawnTrigger(PlayerbotAI* botAI) : Trigger(botAI, "ony whelps spawn") {}

bool RaidOnyxiaWhelpsSpawnTrigger::IsActive()
{
    if (OnyxiaHelpers::SelectGuardPickup(botAI))
        return true;
    auto* target = OnyxiaHelpers::SelectCombatTarget(botAI);
    return target && (target != AI_VALUE(Unit*, "current target") || bot->GetVictim() != target ||
                      OnyxiaHelpers::SelectDisarmTarget(botAI));
}

bool OnyxiaPhaseThreeThreatHoldTrigger::IsActive()
{
    Unit* onyxia = OnyxiaHelpers::FindOnyxia(bot);
    return onyxia && onyxia->GetHealthPct() <= OnyxiaHelpers::ONYXIA_PHASE_THREE_HEALTH_PCT &&
           OnyxiaHelpers::IsAttackingOnyxia(bot, *onyxia) &&
           OnyxiaHelpers::MustHoldPhaseThreeThreat(bot, onyxia, OnyxiaHelpers::THREAT_LEAD_KEEP);
}

bool OnyxiaNoEncounterInProgressTrigger::IsActive()
{
    if (EncounterHelpers::IsEncounterInProgress(bot, OnyxiaHelpers::ONYXIAS_LAIR_MAP_ID))
        return false;

    return EncounterHelpers::IsMechanicTrackerBot(bot, OnyxiaHelpers::ONYXIAS_LAIR_MAP_ID);
}

OnyxiaAvoidEggsTrigger::OnyxiaAvoidEggsTrigger(PlayerbotAI* botAI) : Trigger(botAI, "ony avoid eggs") {}

bool OnyxiaAvoidEggsTrigger::IsActive()
{
    Position botPos = Position(bot->GetPositionX(), bot->GetPositionY(), bot->GetPositionZ());

    if (botPos.GetExactDist2d(-35.0f, -165.0f) <= 5.0f)
        return true;

    if (botPos.GetExactDist2d(-35.0f, -260.0f) <= 5.0f)
        return true;

    return false;
}
