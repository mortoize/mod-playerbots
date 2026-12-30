/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "VoAActions.h"

#include <cmath>

#include "Creature.h"
#include "EncounterMarkers.h"
#include "Group.h"
#include "Map.h"
#include "Playerbots.h"
#include "PveGroundPath.h"
#include "SupportExecutionPolicy.h"
#include "VoATriggers.h"

bool EmalonMarkBossAction::Execute(Event /*event*/)
{
    auto* target = VoAEmalonTarget(botAI, true);
    return target && EncounterHelpers::SetBotEncounterIcon(bot, bot->GetGroup(), 7, target->GetGUID());
}

bool EmalonMarkBossAction::isUseful() { return VoAEmalonTarget(botAI, true) != nullptr; }

bool EmalonLightingNovaAction::Execute(Event /*event*/)
{
    auto* boss = VoAEmalonNova(botAI);
    if (!boss || bot->IsFalling() || bot->IsCrowdControlled() || bot->HasUnitState(UNIT_STATE_NOT_MOVE) ||
        bot->GetTransport() || !PlayerbotPve::SupportExecutionPolicy::AllowAction(*botAI, *this))
        return false;
    float angle = boss->GetAngle(bot);
    float initial = bot->GetExactDist2d(boss);
    for (float turn : {0.0f, 0.45f, -0.45f, 0.9f, -0.9f})
    {
        float x = bot->GetPositionX() + 5.5f * std::cos(angle + turn);
        float y = bot->GetPositionY() + 5.5f * std::sin(angle + turn);
        float z = bot->FindMap()->GetHeight(bot->GetPhaseMask(), x, y, bot->GetPositionZ() + 1.0f, true, 3.0f);
        if (!std::isfinite(z) || std::abs(z - bot->GetPositionZ()) > 1.5f)
            continue;
        auto path = PlayerbotPve::ObservePveGroundPath(*bot, {x, y, z});
        if (!path || path->Length > 6.0f || boss->GetExactDist2d(x, y) <= initial + 2.0f)
            continue;
        if (!VoAEmalonNova(botAI))
            return false;
        return MoveTo(bot->GetMapId(), x, y, z, false, true, true, true, MovementPriority::MOVEMENT_COMBAT, true);
    }
    return false;
}

bool EmalonLightingNovaAction::isUseful() { return VoAEmalonNova(botAI) != nullptr; }

Unit* EmalonOverchargeAction::GetTarget() { return VoAEmalonTarget(botAI, false); }

bool EmalonOverchargeAction::isUseful()
{
    auto* target = GetTarget();
    return target && AI_VALUE(Unit*, "current target") != target;
}

bool EmalonOverchargeAction::Execute(Event /*event*/)
{
    auto* target = GetTarget();
    return target && AI_VALUE(Unit*, "current target") != target && Attack(target);
}

bool EmalonFallFromFloorAction::Execute(Event /*event*/)
{
    auto* boss = VoAEmalonRecovery(botAI);
    if (!boss || bot->IsCrowdControlled() || bot->HasUnitState(UNIT_STATE_NOT_MOVE) || bot->GetTransport() ||
        bot->IsNonMeleeSpellCast(false) || !PlayerbotPve::SupportExecutionPolicy::AllowAction(*botAI, *this))
        return false;
    // A disconnected fall has no legal walking path. Leave death/recovery to the native server.
    auto const& home = boss->ToCreature()->GetHomePosition();
    auto step =
        PlayerbotPve::ObservePveLivingRouteStep(*bot, {home.GetPositionX(), home.GetPositionY(), home.GetPositionZ()});
    if (!step || step->Length <= 1.0f || step->Length > 6.0f || VoAEmalonRecovery(botAI) != boss)
        return false;
    auto const& point = step->Destination;
    if (home.GetExactDist(point[0], point[1], point[2]) + 0.25f >= bot->GetExactDist(&home))
        return false;
    return MoveTo(bot->GetMapId(), point[0], point[1], point[2], false, false, true, true,
                  MovementPriority::MOVEMENT_COMBAT);
}

bool EmalonFallFromFloorAction::isUseful() { return VoAEmalonRecovery(botAI) != nullptr; }

Unit* VoATauntAction::GetTarget() { return VoATauntTarget(botAI); }
uint32 VoATauntAction::GetSupportSpellId() { return VoATauntSpell(botAI); }
bool VoATauntAction::isUseful() { return GetTarget() != nullptr; }
bool VoATauntAction::isPossible()
{
    auto* target = GetTarget();
    return target && botAI->CanCastSpell(GetSupportSpellId(), target);
}

bool VoATauntAction::Execute(Event /*event*/)
{
    auto* target = GetTarget();
    auto id = GetSupportSpellId();
    if (!target || !id || !PlayerbotPve::SupportExecutionPolicy::AllowSpell(*botAI, id, target) ||
        !botAI->CanCastSpell(id, target) || GetTarget() != target)
        return false;
    auto selected = bot->GetTarget();
    bool cast = botAI->CastSpell(id, target);
    if (bot->GetTarget() == target->GetGUID() && selected != bot->GetTarget())
        bot->SetSelection(selected);
    return cast;
}
