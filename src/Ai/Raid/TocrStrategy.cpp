/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "TocrStrategy.h"

#include "Group.h"
#include "InstanceScript.h"
#include "NativeMapParty.h"
#include "ObjectMgr.h"
#include "PlayerbotAdminMgr.h"
#include "Playerbots.h"
#include "PveRunActionGuard.h"
#include "TocrSnobold.h"
#include "Vehicle.h"
#include "WorldSession.h"

namespace
{
Unit* RiderTarget(PlayerbotAI* ai)
{
    auto* bot = ai ? ai->GetBot() : nullptr;
    if (!bot || !bot->IsInWorld() || !bot->IsAlive() || !bot->IsInCombat() || bot->GetMapId() != 649 ||
        !bot->GetGroup() || !bot->GetGroup()->isRaidGroup() || !bot->GetSession() ||
        bot->GetSession()->GetSessionOrigin() != SessionOrigin::Headless || bot->IsBeingTeleported() ||
        bot->IsDuringRemoveFromWorld() || bot->GetVehicle() || bot->GetCharmerGUID() || bot->IsCrowdControlled() ||
        ai->GetSupportState().IsPaused() || ai->GetSupportState().Intent() || ai->GetSupportState().DueIntent() ||
        PlayerbotAdmin::IsBlocked(bot->GetGUID()) || PlayerbotAdmin::IsHeld(bot->GetGUID()) ||
        PlayerbotAdmin::IsSaving(bot->GetGUID()) || PlayerbotPve::HasPveAutomaticRunHold(*ai) ||
        PlayerbotAI::IsHeal(bot) || PlayerbotAI::IsTank(bot))
        return nullptr;
    auto* instance = bot->GetInstanceScript();
    auto* map = bot->GetMap()->ToInstanceMap();
    if (!instance || !map || map->GetDifficulty() > 3 || !map->GetScriptId() ||
        sObjectMgr->GetScriptName(map->GetScriptId()) != "instance_trial_of_the_crusader" ||
        instance->GetBossState(0) != IN_PROGRESS)
        return nullptr;
    auto* ctx = ai->GetAiObjectContext();
    if (!ctx->GetValue<GuidVector>("prioritized targets")->Get().empty() || ctx->GetValue<Unit*>("rti target")->Get())
        return nullptr;
    auto team = EncounterHelpers::CurrentNativeTankSource(bot);
    if (!team || team->Main == bot->GetGUID() || team->AssistIndex(bot) >= 0 ||
        team->Members.size() > (map->GetDifficulty() % 2 ? 25u : 10u))
        return nullptr;
    auto* current = ctx->GetValue<Unit*>("current target")->Get();
    Creature* selected = nullptr;
    Tocr::Rider best;
    for (auto const& member : team->Members)
    {
        auto* carrier = member.Actor;
        if (!carrier || carrier == bot || !carrier->IsAlive() || !carrier->IsInCombat() || !carrier->InSamePhase(bot))
            continue;
        auto* kit = carrier->GetVehicleKit();
        if (!kit || !kit->GetVehicleInfo() || kit->GetVehicleInfo()->m_ID != 497)
            continue;
        auto* passenger = kit->GetPassenger(0);
        auto* add = passenger ? passenger->ToCreature() : nullptr;
        if (!add || !add->IsInWorld() || add->IsDuringRemoveFromWorld() || !add->IsAlive() || add->FindMap() != map ||
            !add->InSamePhase(bot) || add->GetScriptName() != "npc_snobold_vassal" || !add->IsAIEnabled || !add->AI() ||
            add->IsInEvadeMode() || !add->IsInCombatWith(carrier) || !add->GetVehicleBase() || !add->GetVictim() ||
            !Tocr::Mounted(kit->GetVehicleInfo()->m_ID, add->GetEntry(), bot->GetGUID().GetRawValue(),
                           carrier->GetGUID().GetRawValue(), add->GetVehicleBase()->GetGUID().GetRawValue(),
                           add->GetVictim()->GetGUID().GetRawValue()) ||
            !carrier->HasAura(66406, add->GetGUID()) || add->HasBreakableByDamageCrowdControlAura() ||
            !add->isTargetableForAttack() || !bot->IsValidAttackTarget(add) || !bot->IsWithinDistInMap(add, 40.0f) ||
            !bot->IsWithinLOSInMap(add))
            continue;
        Tocr::Rider row{add->GetGUID().GetRawValue(), PlayerbotAI::IsHeal(carrier), current == add};
        if (row.Before(best))
        {
            best = row;
            selected = add;
        }
    }
    return selected;
}
}  // namespace

void TocrStrategy::InitTriggers(std::vector<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("tocr snobold", {NextAction("tocr rescue carrier", ACTION_RAID)}));
}

bool TocrRiderTrigger::IsActive() { return RiderTarget(botAI) != nullptr; }
Unit* TocrRiderAction::GetTarget() { return RiderTarget(botAI); }
bool TocrRiderAction::isUseful()
{
    auto* target = GetTarget();
    return target && (target != AI_VALUE(Unit*, "current target") || bot->GetVictim() != target);
}
bool TocrRiderAction::Execute(Event)
{
    auto* target = GetTarget();
    return target && (target != AI_VALUE(Unit*, "current target") || bot->GetVictim() != target) && Attack(target);
}
