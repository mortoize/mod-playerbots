/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "OnyActions.h"

#include <algorithm>
#include <cmath>
#include <list>
#include <numbers>

#include "EncounterTank.h"
#include "GameObject.h"
#include "GenericSpellActions.h"
#include "LastMovementValue.h"
#include "Map.h"
#include "MovementActions.h"
#include "NativeMapParty.h"
#include "OnyHelpers.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "Playerbots.h"
#include "PositionAction.h"
#include "SupportExecutionPolicy.h"
#include "WorldSession.h"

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

namespace
{
bool FireballMover(Player& member, ObjectGuid main)
{
    using namespace OnyxiaHelpers;
    auto* ai = sPlayerbotsMgr.GetLifecycleAI(&member);
    auto* session = member.GetSession();
    auto const guid = member.GetGUID();
    if (!session || session->GetSessionOrigin() != SessionOrigin::Headless || session->IsLoggingOut() || !ai ||
        !ai->HasStrategy("onyxia", BOT_STATE_COMBAT) || !member.IsInCombat() || member.GetVehicle() ||
        member.GetCharmerGUID() || !ai->CanMove())
        return false;

    auto const& state = ai->GetSupportState();
    bool const available = !state.IsPaused() && !state.Intent() && !state.DueIntent() &&
                           !PlayerbotAdmin::IsBlocked(guid) && !PlayerbotAdmin::IsHeld(guid) &&
                           !PlayerbotAdmin::IsSaving(guid);
    auto role = guid == main                    ? Assignment::MainTank
                : PlayerbotAI::IsTank(&member)   ? Assignment::OffTank
                : PlayerbotAI::IsHeal(&member)   ? Assignment::Healer
                : PlayerbotAI::IsRanged(&member) ? Assignment::Ranged
                                                 : Assignment::Melee;
    return CanSpread(role, available, member.IsNonMeleeSpellCast(false, false, true));
}
}  // namespace

bool RaidOnyxiaSpreadOutAction::Execute(Event /*event*/)
{
    using namespace OnyxiaHelpers;
    auto* target = CurrentFireballTarget(bot);
    if (!target || !PlayerbotPve::SupportExecutionPolicy::AllowAction(*botAI, *this))
        return false;
    auto* boss = FindOnyxia(bot);
    if (!boss)
        return false;
    if (boss->GetEntry() == Id(OnyNpcs::NPC_ONYXIA_40))
        return target == bot && MoveFromGroup(SpreadDistance);

    auto roster = EncounterHelpers::CurrentNativeTankSource(bot);
    if (!roster || roster->Members.size() > (bot->GetMap()->Is25ManRaid() ? 25u : 10u))
        return false;
    auto const& members = roster->Members;
    if (std::none_of(members.begin(), members.end(), [target](auto const& row) { return row.Actor == target; }))
        return false;
    auto const movable = FireballMover(*bot, roster->Main);
    bool const mobileTarget = target == bot ? movable : FireballMover(*target, roster->Main);
    auto const duty = SpreadDuty(target == bot, movable, mobileTarget);
    if (duty == Spread::Stay)
        return false;

    // A mobile target leaves the cluster. Around a client or a locked role, only exposed bystanders move.
    Player* avoid = target == bot ? nullptr : target;
    if (!avoid)
        for (auto const& row : members)
        {
            auto* other = row.Actor;
            if (other != bot && other->IsAlive() && InSplash(bot->GetExactDist(other)) &&
                (!avoid || bot->GetExactDist(other) < bot->GetExactDist(avoid)))
                avoid = other;
        }
    if (!avoid)
        return false;

    constexpr uint32 OnyxiaEgg = 176511;
    std::list<GameObject*> eggs;
    bot->GetGameObjectListWithEntryInGrid(eggs, OnyxiaEgg, SpreadDistance + EggClearance + 0.1f);
    float const distance = bot->GetExactDist2d(avoid);
    float const angle = distance > 0.01f ? avoid->GetAngle(bot) : bot->GetOrientation();
    float const step = duty == Spread::Isolate ? SpreadDistance : SpreadDistance - distance;
    auto clear = [&](float x, float y)
    {
        if (!SpreadEndpoint(x, y, avoid->GetPositionX(), avoid->GetPositionY(), bot->GetExactDist2d(x, y)))
            return false;
        if (duty == Spread::Isolate)
            for (auto const& row : members)
                if (row.Actor != bot && row.Actor->IsAlive() && InSplash(row.Actor->GetExactDist2d(x, y)))
                    return false;
        for (auto* egg : eggs)
            if (egg && egg->isSpawned() &&
                !AvoidEgg(bot->GetPositionX(), bot->GetPositionY(), x, y, egg->GetPositionX(), egg->GetPositionY()))
                return false;
        return true;
    };
    for (int offset : {0, 1, -1, 2, -2, 3, -3, 4})
    {
        float const turn = offset * std::numbers::pi_v<float> / 4.0f;
        float x = bot->GetPositionX() + std::cos(angle + turn) * step;
        float y = bot->GetPositionY() + std::sin(angle + turn) * step;
        if (!clear(x, y))
            continue;
        float z = bot->GetMapWaterOrGroundLevel(x, y, bot->GetPositionZ());
        if (!std::isfinite(z) || z <= INVALID_HEIGHT ||
            !bot->GetMap()->CheckCollisionAndGetValidCoords(bot, bot->GetPositionX(), bot->GetPositionY(),
                                                            bot->GetPositionZ(), x, y, z, true) ||
            !clear(x, y) || !bot->IsWithinLOS(x, y, z))
            continue;
        if (CurrentFireballTarget(bot) != target || !FireballMover(*bot, roster->Main) ||
            !PlayerbotPve::SupportExecutionPolicy::AllowAction(*botAI, *this))
            return false;
        return MoveTo(bot->GetMapId(), x, y, z, false, false, false, false, MovementPriority::MOVEMENT_COMBAT);
    }
    return false;
}

bool RaidOnyxiaMoveToSafeZoneAction::Execute(Event /*event*/)
{
    auto const refuge = OnyxiaHelpers::CurrentBreathDestination(bot);
    if (!refuge)
        return false;

    bot->AttackStop();
    bot->CastStop();
    return MoveTo(bot->GetMapId(), refuge->X, refuge->Y, refuge->Z, false, false, false, false,
                  MovementPriority::MOVEMENT_COMBAT);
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
