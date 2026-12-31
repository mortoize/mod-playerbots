/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "OnyActions.h"

#include "EncounterTank.h"
#include "GenericSpellActions.h"
#include "LastMovementValue.h"
#include "MovementActions.h"
#include "OnyHelpers.h"
#include "Playerbots.h"
#include "PositionAction.h"

bool RaidOnyxiaMoveToSideAction::Execute(Event /*event*/)
{
    Unit* boss = OnyxiaHelpers::FindOnyxia(bot);
    if (!boss)
        return false;

    float angleToBot = boss->GetAngle(bot);
    float bossFacing = boss->GetOrientation();
    float diff = fabs(angleToBot - bossFacing);
    if (diff > M_PI)
        diff = 2 * M_PI - diff;

    float distance = bot->GetDistance(boss);

    // Too close (30 yards) and either in front or behind
    if (distance <= 30.0f && (diff < M_PI / 4 || diff > 3 * M_PI / 4))
    {
        float offsetAngle = bossFacing + M_PI_2;  // 90° to the right
        float offsetDist = 15.0f;

        float sideX = boss->GetPositionX() + offsetDist * cos(offsetAngle);
        float sideY = boss->GetPositionY() + offsetDist * sin(offsetAngle);

        // bot->Yell("Too close to front or tail — moving to side of Onyxia!", LANG_UNIVERSAL);
        return MoveTo(boss->GetMapId(), sideX, sideY, boss->GetPositionZ(), false, false, false, false,
                      MovementPriority::MOVEMENT_COMBAT);
    }

    return false;
}

bool RaidOnyxiaSpreadOutAction::Execute(Event /*event*/)
{
    Unit* boss = OnyxiaHelpers::FindOnyxia(bot);

    if (!boss)
        return false;

    // Trigger may fire on one tick, but the action can execute on a later tick.
    // By that time the cast may have finished, so current spell can be null.
    Spell* currentSpell = boss->GetCurrentSpell(CURRENT_GENERIC_SPELL);
    if (!currentSpell || !currentSpell->m_spellInfo)
        return false;

    // Fireball
    if (!OnyxiaHelpers::Fireball(currentSpell->m_spellInfo->Id, bot->GetMap()->GetDifficulty()))
        return false;

    Unit* unitTarget = currentSpell->m_targets.GetUnitTarget();
    Player* target = unitTarget ? unitTarget->ToPlayer() : nullptr;
    if (!target || target != bot)
        return false;

    // bot->Yell("Spreading out — I'm the Fireball target!", LANG_UNIVERSAL);
    return MoveFromGroup(9.0f);  // move 9 yards
}

bool RaidOnyxiaMoveToSafeZoneAction::Execute(Event /*event*/)
{
    Unit* boss = OnyxiaHelpers::FindOnyxia(bot);
    if (!boss)
        return false;

    Spell* currentSpell = boss->GetCurrentSpell(CURRENT_GENERIC_SPELL);
    if (!currentSpell || !currentSpell->m_spellInfo)
        return false;

    uint32 spellId = currentSpell->m_spellInfo->Id;

    std::vector<SafeZone> safeZones = GetSafeZonesForBreath(spellId);
    if (safeZones.empty())
        return false;

    // Find closest safe zone
    SafeZone* bestZone = nullptr;
    float bestDist = std::numeric_limits<float>::max();

    for (auto& zone : safeZones)
    {
        float dist = bot->GetExactDist2d(zone.pos.GetPositionX(), zone.pos.GetPositionY());
        if (dist < bestDist)
        {
            bestDist = dist;
            bestZone = &zone;
        }
    }

    if (!bestZone)
        return false;

    if (bot->IsWithinDist2d(bestZone->pos.GetPositionX(), bestZone->pos.GetPositionY(), bestZone->radius))
        return false;  // Already safe

    // Stop channeling spell first
    bot->AttackStop();
    bot->CastStop();

    // bot->Yell("Moving to Safe Zone!", LANG_UNIVERSAL);
    return MoveTo(bot->GetMapId(), bestZone->pos.GetPositionX(), bestZone->pos.GetPositionY(), bestZone->pos.GetPositionZ(),
                  false, false, false, false, MovementPriority::MOVEMENT_COMBAT);
}

Unit* RaidOnyxiaKillWhelpsAction::GetTarget() { return OnyxiaHelpers::SelectCombatTarget(botAI); }

bool RaidOnyxiaKillWhelpsAction::isUseful()
{
    auto* target = GetTarget();
    return target && (target != AI_VALUE(Unit*, "current target") || bot->GetVictim() != target);
}

bool RaidOnyxiaKillWhelpsAction::Execute(Event /*event*/)
{
    auto* target = GetTarget();
    return target && (target != AI_VALUE(Unit*, "current target") || bot->GetVictim() != target) && Attack(target);
}

Unit* OnyxiaGuardPickupAction::GetTarget() { return OnyxiaHelpers::SelectGuardPickup(botAI); }
uint32 OnyxiaGuardPickupAction::GetSupportSpellId() { return EncounterHelpers::EncounterTauntSpell(*bot); }
bool OnyxiaGuardPickupAction::isUseful() { return GetTarget() != nullptr; }
bool OnyxiaGuardPickupAction::isPossible()
{
    auto* guard = GetTarget();
    return guard && botAI->CanCastSpell(GetSupportSpellId(), guard);
}
bool OnyxiaGuardPickupAction::Execute(Event /*event*/)
{
    auto* guard = GetTarget();
    auto id = GetSupportSpellId();
    if (!guard || !id || !botAI->CanCastSpell(id, guard) || GetTarget() != guard)
        return false;
    auto selected = bot->GetTarget();
    bool cast = botAI->CastSpell(id, guard);
    if (bot->GetTarget() == guard->GetGUID() && bot->GetTarget() != selected)
        bot->SetSelection(selected);
    return cast;
}

Unit* OnyxiaGuardDisarmAction::GetTarget() { return OnyxiaHelpers::SelectDisarmTarget(botAI); }
bool OnyxiaGuardDisarmAction::isUseful() { return GetTarget() != nullptr; }
bool OnyxiaGuardDisarmAction::isPossible()
{
    auto* guard = GetTarget();
    return guard && botAI->CanCastSpell(676, guard);
}

bool OnyxiaGuardDisarmAction::Execute(Event /*event*/)
{
    auto* guard = GetTarget();
    if (!guard || !botAI->CanCastSpell(676, guard))
        return false;
    auto selected = bot->GetTarget();
    bool cast = botAI->CastSpell(676, guard);
    if (bot->GetTarget() == guard->GetGUID() && selected != bot->GetTarget())
        bot->SetSelection(selected);
    return cast;
}

bool OnyxiaStopAttackAction::Execute(Event /*event*/)
{
    Unit* onyxia = OnyxiaHelpers::FindOnyxia(bot);
    return onyxia && OnyxiaHelpers::MustHoldPhaseThreeThreat(bot, onyxia, OnyxiaHelpers::THREAT_LEAD_KEEP) &&
           OnyxiaHelpers::StopAttackingOnyxia(bot, *onyxia);
}

bool OnyxiaResetEncounterStateAction::Execute(Event /*event*/)
{
    return OnyxiaHelpers::ResetHoldState(bot->GetInstanceId());
}

bool OnyxiaAvoidEggsAction::Execute(Event /*event*/)
{
    Position botPos = Position(bot->GetPositionX(), bot->GetPositionY(), bot->GetPositionZ());

    float x, y;

    // get safe zone slightly away from eggs (Can this be dynamic?)
    if (botPos.GetExactDist2d(-36.0f, -164.0f) <= 5.0f)
    {
        x = -10.0f;
        y = -180.0f;
    }
    else if (botPos.GetExactDist2d(-34.0f, -262.0f) <= 5.0f)
    {
        x = -16.0f;
        y = -250.0f;
    }
    else
    {
        return false;  // Not in danger zone
    }

    // bot->Yell("Too close to eggs — backing off!", LANG_UNIVERSAL);

    return MoveTo(bot->GetMapId(), x, y, bot->GetPositionZ(), false, false, false, false,
                  MovementPriority::MOVEMENT_COMBAT);
}
