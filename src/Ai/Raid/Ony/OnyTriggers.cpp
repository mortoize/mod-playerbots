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
    return OnyxiaHelpers::CurrentBreathDestination(bot).has_value();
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
    return OnyxiaHelpers::CurrentFireballTarget(bot) != nullptr;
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
