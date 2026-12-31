/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <list>
#include <optional>
#include <set>

#include "ControlledSpellCast.h"
#include "Group.h"
#include "InstanceScript.h"
#include "NativeMapParty.h"
#include "NaxxActions.h"
#include "ObjectAccessor.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "Playerbots.h"
#include "PveGroundPath.h"
#include "PveRunActionGuard.h"
#include "RazuviousPolicy.h"
#include "SpellAuras.h"
#include "SpellHistory.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "SupportExecutionPolicy.h"
#include "TemporarySummon.h"
#include "WorldSession.h"

namespace
{
// Paired naxxramas.h and instance_naxxramas.cpp: encounter 10, object 104.
// boss_razuvious.cpp SpawnHelpers summons 2/4 pupils owned by this exact boss.
constexpr uint32 Mind = 605, Obedience = 55479, Barrier = 29061, Taunt = 29060, Strike = 61696;

Creature* Instructor(PlayerbotAI* ai)
{
    auto* player = ai ? ai->GetBot() : nullptr;
    if (!player || !player->IsInWorld() || player->GetMapId() != 533 || !player->GetInstanceId() ||
        player->GetMap()->GetDifficulty() > RAID_DIFFICULTY_25MAN_NORMAL || !player->IsAlive() ||
        !player->IsInCombat() || player->IsBeingTeleported() || player->IsDuringRemoveFromWorld() ||
        !player->GetGroup() || !player->GetGroup()->isRaidGroup() || player->GetVehicle() || player->GetCharmerGUID() ||
        !player->GetSession() || player->GetSession()->IsLoggingOut() ||
        player->GetSession()->GetSessionOrigin() != SessionOrigin::Headless || ai->GetMaster() ||
        !ai->HasStrategy("naxx", BOT_STATE_COMBAT) || ai->GetSupportState().IsPaused() ||
        (ai->GetSupportState().Intent() &&
         ai->GetSupportState().Intent()->Origin != PlayerbotPve::ExecutionOrigin::Automatic) ||
        ai->GetSupportState().DueIntent() || PlayerbotAdmin::IsBlocked(player->GetGUID()) ||
        PlayerbotAdmin::IsHeld(player->GetGUID()) || PlayerbotAdmin::IsSaving(player->GetGUID()) ||
        PlayerbotPve::HasPveAutomaticRunHold(*ai))
        return nullptr;
    auto* instance = player->GetInstanceScript();
    auto* boss = instance && instance->GetBossState(10) == IN_PROGRESS ? instance->GetCreature(104) : nullptr;
    if (!boss || boss->GetEntry() != 16061 || boss->GetScriptName() != "boss_razuvious" || !boss->IsAlive() ||
        !boss->IsInWorld() || boss->IsDuringRemoveFromWorld() || boss->FindMap() != player->FindMap() ||
        !player->InSamePhase(boss) || boss->IsInEvadeMode() || !boss->IsInCombat())
        return nullptr;
    return boss;
}

bool Pupil(Creature* unit, Creature& boss)
{
    return unit && unit->GetEntry() == 16803 && unit->IsAlive() && unit->IsInWorld() &&
           !unit->IsDuringRemoveFromWorld() && unit->FindMap() == boss.FindMap() && unit->InSamePhase(&boss) &&
           unit->ToTempSummon() && unit->ToTempSummon()->GetSummonerGUID() == boss.GetGUID() &&
           unit->GetScriptName() == "boss_razuvious_minion";
}

int ControlLeft(Creature& pupil, Player& actor)
{
    if (actor.GetCharmGUID() != pupil.GetGUID() || pupil.GetCharmerGUID() != actor.GetGUID() || !pupil.GetCharmInfo() ||
        !pupil.isPossessedByPlayer())
        return 0;
    auto const id = actor.GetMap()->Is25ManRaid() ? Mind : Obedience;
    auto* aura = pupil.GetAura(id, actor.GetGUID());
    auto* channel = actor.GetCurrentSpell(CURRENT_CHANNELED_SPELL);
    if (!aura || !channel || channel->getState() != SPELL_STATE_CASTING || channel->GetCaster() != &actor ||
        !channel->GetSpellInfo() || channel->GetSpellInfo()->Id != id)
        return 0;
    // Force Obedience (55479) is a self-targeted click with an area filter.
    // Only the priest spell has the pupil as its explicit spell target.
    return Razuvious::LiveControl(aura->GetDuration(), channel->GetCastTimeRemaining(),
                                  id == Obedience || channel->m_targets.GetUnitTargetGUID() == pupil.GetGUID());
}

bool TargetOrder(PlayerbotAI& ai)
{
    auto* ctx = ai.GetAiObjectContext();
    return !ctx->GetValue<GuidVector>("prioritized targets")->Get().empty() ||
           ctx->GetValue<Unit*>("rti target")->Get();
}

struct Plan
{
    Creature* Owned = nullptr;
    Creature* Target = nullptr;
    uint32 Crystal = 0;
    bool InRange = false;
    bool Pending = false;
    bool Controls() const { return Owned || Target || Crystal || Pending; }
};

std::list<Creature*> Pupils(Creature& boss)
{
    std::list<Creature*> result;
    boss.GetCreatureListWithEntryInGrid(result, 16803, 120.0f);
    result.remove_if([&](auto* unit) { return !Pupil(unit, boss); });
    return result;
}

Plan ControlPlan(PlayerbotAI* ai)
{
    Plan plan;
    auto* boss = Instructor(ai);
    if (!boss)
        return plan;
    auto* bot = ai->GetBot();
    bool large = bot->GetMap()->Is25ManRaid();
    if (bot->GetCharmGUID())
    {
        auto* owned = bot->GetMap()->GetCreature(bot->GetCharmGUID());
        if (Pupil(owned, *boss) && ControlLeft(*owned, *bot) > 0)
            plan.Owned = owned;
        return plan;
    }
    if (TargetOrder(*ai) || (large ? bot->getClass() != CLASS_PRIEST || PlayerbotAI::IsHeal(bot) ||
                                         !PlayerbotAI::IsDps(bot) || !bot->HasActiveSpell(Mind)
                                   : !PlayerbotAI::IsTank(bot)))
        return plan;
    auto team = EncounterHelpers::CurrentNativeTankSource(bot);
    if (!team || team->Members.size() > (large ? 25u : 10u))
        return plan;
    auto pupils = Pupils(*boss);
    if (pupils.empty() || pupils.size() > (large ? 4u : 2u))
        return plan;
    std::set<ObjectGuid> reserved;
    for (auto* pupil : pupils)
        if (pupil->GetCharmerGUID())
            reserved.insert(pupil->GetGUID());
    for (auto const& row : team->Members)
        for (auto type : {CURRENT_GENERIC_SPELL, CURRENT_CHANNELED_SPELL})
            if (auto* spell = row.Actor->GetCurrentSpell(type); spell && spell->getState() != SPELL_STATE_FINISHED &&
                                                                spell->GetSpellInfo()->Id == Mind &&
                                                                spell->GetCaster() == row.Actor)
            {
                auto guid = spell->m_targets.GetUnitTargetGUID();
                for (auto* pupil : pupils)
                    if (pupil->GetGUID() == guid)
                    {
                        reserved.insert(guid);
                        plan.Pending |= row.Actor == bot;
                    }
            }
    if (plan.Pending || reserved.size() >= 2 || reserved.size() == pupils.size())
        return plan;

    if (!large)
    {
        if (!team->Main.IsEmpty() && !bot->IsNonMeleeSpellCast(false))
            plan.Crystal = Razuvious::CrystalSpawn(team->Main == bot->GetGUID(), team->AssistIndex(bot, true));
        return plan;
    }

    auto const* info = sSpellMgr->GetSpellInfo(Mind);
    if (!info)
        return plan;
    std::vector<Razuvious::Link> links;
    for (auto const& row : team->Members)
    {
        auto* actor = row.Actor;
        if (!actor->IsAlive() || actor->getClass() != CLASS_PRIEST || !actor->HasActiveSpell(Mind) ||
            actor->GetCharmGUID() || actor->IsNonMeleeSpellCast(false) || actor->IsCrowdControlled() ||
            PlayerbotAI::IsHeal(actor) || !PlayerbotAI::IsDps(actor) || !actor->GetSpellHistory()->IsReady(info) ||
            !actor->GetSession() || actor->GetSession()->GetSessionOrigin() != SessionOrigin::Headless)
            continue;
        auto* other = sPlayerbotsMgr.GetLifecycleAI(actor);
        if (!other || Instructor(other) != boss || TargetOrder(*other) ||
            !PlayerbotPve::ForecastAvailableSupportBudget(*actor, Mind))
            continue;
        for (auto* pupil : pupils)
        {
            if (reserved.contains(pupil->GetGUID()) || !actor->IsValidAttackTarget(pupil) ||
                pupil->HasBreakableByDamageCrowdControlAura() ||
                static_cast<Unit&>(*pupil).IsImmunedToSpell(info, actor))
                continue;
            auto range = PlayerbotPve::ObserveSupportSpellMaximumRange(*actor, *pupil, *info);
            float distance = actor->GetExactDist(pupil);
            if (!range || !(distance >= 0 && distance < 100.0f))
                continue;
            if (!Razuvious::CanStage(*range, pupil->GetExactDist(boss)))
                continue;
            bool ready =
                Razuvious::CoversChase(*range, distance, actor->GetExactDist(boss)) && actor->IsWithinLOSInMap(pupil);
            if (!ready && (other->HasStrategy("stay", BOT_STATE_COMBAT) || !other->CanMove()))
                continue;
            links.push_back({actor->GetGUID().GetRawValue(), pupil->GetGUID().GetRawValue(),
                             static_cast<unsigned>(distance * 100), ready});
        }
    }
    for (auto const& pair : Razuvious::Assign(links, static_cast<unsigned>(reserved.size())))
        if (pair.Actor == bot->GetGUID().GetRawValue())
        {
            plan.Target = bot->GetMap()->GetCreature(ObjectGuid(pair.Pupil));
            plan.InRange = pair.InRange;
        }
    return plan;
}

std::optional<Razuvious::Point> ChannelApproach(Player& actor, Creature& pupil, Creature& boss, float range)
{
    if (!Razuvious::CanStage(range, pupil.GetExactDist(&boss)))
        return {};
    auto point = [](Unit& unit) -> Razuvious::Point
    { return {unit.GetPositionX(), unit.GetPositionY(), unit.GetPositionZ()}; };
    auto valid = [&](Razuvious::Point const& p)
    {
        return p[2] >= 260 && p[2] <= 287 &&
               Razuvious::CoversChase(range, pupil.GetExactDist(p[0], p[1], p[2]),
                                      boss.GetExactDist(p[0], p[1], p[2])) &&
               pupil.IsWithinLOS(p[0], p[1], p[2] + actor.GetCollisionHeight());
    };
    auto candidates = Razuvious::ChannelPositions(point(pupil), point(boss), range);
    auto distance = [&](Razuvious::Point const& p) { return actor.GetExactDist(p[0], p[1], p[2]); };
    if (distance(candidates[1]) < distance(candidates[0]))
    {
        std::swap(candidates[0], candidates[1]);
        std::swap(candidates[2], candidates[3]);
    }
    for (auto dest : candidates)
    {
        actor.UpdateAllowedPositionZ(dest[0], dest[1], dest[2]);
        if (!valid(dest))
            continue;
        auto path = PlayerbotPve::ObservePveGroundPath(actor, dest);
        // instance_naxxramas.cpp limits the fight to its native Z boundary.
        if (!path || path->Points.empty() || !valid(path->Points.back()) ||
            std::any_of(path->Points.begin(), path->Points.end(),
                        [](auto const& p) { return p[2] < 260 || p[2] > 287; }))
            continue;
        return dest;
    }
    return {};
}

bool UsePupil(PlayerbotAI& ai, Creature& boss, Creature& pupil)
{
    auto* player = ai.GetBot();
    if (!pupil.IsAIEnabled || !pupil.AI() || !pupil.IsValidAttackTarget(&boss) ||
        pupil.HasUnitState(UNIT_STATE_LOST_CONTROL) || pupil.IsNonMeleeSpellCast(false))
        return false;
    // PossessedAI::AttackStart performs a melee attack without initiating a chase.
    if (pupil.GetVictim() != &boss)
        pupil.AI()->AttackStart(&boss);
    if (pupil.GetVictim() != &boss)
        return false;
    if (!pupil.IsWithinMeleeRange(&boss))
    {
        if (ai.HasStrategy("stay", BOT_STATE_COMBAT) || pupil.HasUnitState(UNIT_STATE_NOT_MOVE))
            return false;
        // The boss may have moved during cast preparation. A possessed
        // priest cannot move to extend the tether (Unit::SetCharmedBy).
        if (player->GetMap()->Is25ManRaid())
        {
            auto* spell = sSpellMgr->GetSpellInfo(Mind);
            if (!spell)
                return false;
            auto range = PlayerbotPve::ObserveSupportSpellMaximumRange(*player, pupil, *spell);
            if (!range || !Razuvious::CoversChase(*range, player->GetExactDist(&pupil), player->GetExactDist(&boss)))
            {
                if (pupil.GetMotionMaster()->GetCurrentMovementGeneratorType() == CHASE_MOTION_TYPE)
                    pupil.GetMotionMaster()->MovementExpired();
                return false;
            }
        }
        if (pupil.GetMotionMaster()->GetCurrentMovementGeneratorType() != CHASE_MOTION_TYPE)
            pupil.GetMotionMaster()->MoveChase(&boss);
        return true;
    }
    auto* victim = boss.GetVictim();
    int protectedMs = 0;
    std::vector<Razuvious::Guard> guards;
    for (auto* candidate : Pupils(boss))
    {
        if (!candidate->GetCharmerGUID() || !candidate->IsWithinMeleeRange(&boss))
            continue;
        auto* owner = ObjectAccessor::GetPlayer(*player, candidate->GetCharmerGUID());
        if (!owner || !owner->IsAlive() || owner->GetGroup() != player->GetGroup())
            continue;
        auto left = ControlLeft(*candidate, *owner);
        auto* shield = candidate->GetAura(Barrier);
        int shieldMs = shield ? shield->GetDuration() : 0;
        if (candidate == victim)
            protectedMs = std::min(shieldMs, left);
        if (!owner->GetSession() || owner->GetSession()->GetSessionOrigin() != SessionOrigin::Headless ||
            Instructor(sPlayerbotsMgr.GetLifecycleAI(owner)) != &boss || candidate->IsNonMeleeSpellCast(false) ||
            candidate->HasUnitState(UNIT_STATE_LOST_CONTROL) || !candidate->IsWithinLOSInMap(&boss))
            continue;
        auto ready = [&](uint32 id)
        {
            auto* spell = sSpellMgr->GetSpellInfo(id);
            return spell && candidate->HasSpell(id) && candidate->GetSpellHistory()->IsReady(spell);
        };
        guards.push_back({candidate->GetGUID().GetRawValue(), left, shieldMs, ready(Barrier), ready(Taunt)});
    }
    auto order = Razuvious::GuardOrder(pupil.GetGUID().GetRawValue(), victim ? victim->GetGUID().GetRawValue() : 0,
                                       protectedMs, guards);
    if (order == Razuvious::Order::Barrier)
        return PlayerbotPve::CastCharmedSpell(ai, pupil, Barrier, pupil);
    if (order == Razuvious::Order::Taunt)
        return PlayerbotPve::CastCharmedSpell(ai, pupil, Taunt, boss);
    return PlayerbotPve::CastCharmedSpell(ai, pupil, Strike, boss);
}
}  // namespace

bool RazuviousBossHelper::UpdateBossAI() { return Instructor(botAI) != nullptr; }
bool RazuviousBossHelper::Controller() { return ControlPlan(botAI).Controls(); }
bool RazuviousBossHelper::Holding()
{
    if (!bot->GetCharmGUID() && !bot->IsNonMeleeSpellCast(false))
        return false;
    auto plan = ControlPlan(botAI);
    return plan.Owned || plan.Pending;
}

bool RazuviousUseObedienceCrystalAction::Execute(Event /*event*/)
{
    auto* boss = Instructor(botAI);
    if (!boss)
        return false;
    auto plan = ControlPlan(botAI);
    if (plan.Owned)
        return UsePupil(*botAI, *boss, *plan.Owned);
    if (bot->GetCharmGUID() || bot->IsNonMeleeSpellCast(false) || bot->IsCrowdControlled())
        return false;
    bool mobile = !botAI->HasStrategy("stay", BOT_STATE_COMBAT) && IsMovingAllowed();
    if (plan.Crystal)
    {
        // creature.sql 128352/128353, npc_spellclick_spells (29912,55479,3,0).
        // The script chooses the closest uncharmed pupil; no forced charm target.
        std::list<Creature*> crystals;
        bot->GetCreatureListWithEntryInGrid(crystals, 29912, 100.0f);
        for (auto* crystal : crystals)
        {
            if (!crystal || crystal->GetSpawnId() != plan.Crystal || !crystal->IsAlive() ||
                !crystal->HasNpcFlag(UNIT_NPC_FLAG_SPELLCLICK) || !bot->InSamePhase(crystal))
                continue;
            for (auto const& ref : bot->GetMap()->GetPlayers())
                if (auto* human = ref.GetSource();
                    human && human->GetSession() &&
                    human->GetSession()->GetSessionOrigin() == SessionOrigin::HumanClient && human->IsAlive() &&
                    human->InSamePhase(crystal) && !human->GetCharmGUID() &&
                    (human->GetTarget() == crystal->GetGUID() || human->GetExactDist(crystal) < 2.0f))
                    return false;
            if (bot->GetNPCIfCanInteractWith(crystal->GetGUID(), UNIT_NPC_FLAG_SPELLCLICK) != crystal)
                return mobile && MoveTo(crystal, 1.0f, MovementPriority::MOVEMENT_COMBAT);
            if (!bot->IsWithinLOSInMap(crystal) ||
                !PlayerbotPve::SupportExecutionPolicy::AllowSpell(*botAI, Obedience, bot))
                return false;
            if (bot->isMoving())
                bot->StopMoving();
            // The click result only acknowledges dispatch. The next observation
            // requires both ownership GUIDs and a native possession aura.
            return crystal->HandleSpellClick(bot);
        }
        return false;
    }
    if (!plan.Target || !Pupil(plan.Target, *boss) || plan.Target->GetCharmerGUID())
        return false;
    if (!plan.InRange)
    {
        auto const* info = sSpellMgr->GetSpellInfo(Mind);
        if (!mobile || !info)
            return false;
        auto range = PlayerbotPve::ObserveSupportSpellMaximumRange(*bot, *plan.Target, *info);
        if (!range)
            return false;
        auto dest = ChannelApproach(*bot, *plan.Target, *boss, *range);
        return dest && MoveTo(bot->GetMapId(), (*dest)[0], (*dest)[1], (*dest)[2], false, false, false, true,
                              MovementPriority::MOVEMENT_COMBAT);
    }
    if (bot->isMoving())
    {
        bot->StopMoving();
        return true;
    }
    if (!PlayerbotPve::SupportExecutionPolicy::AllowSpell(*botAI, Mind, plan.Target) ||
        !botAI->CanCastSpell(Mind, plan.Target))
        return false;
    return botAI->CastSpell(Mind, plan.Target);
}

bool RazuviousTargetAction::Execute(Event /*event*/)
{
    auto* boss = Instructor(botAI);
    if (!boss || bot->GetCharmGUID() || PlayerbotAI::IsHeal(bot) || TargetOrder(*botAI) || helper.Controller())
        return false;
    Creature* target = boss;
    if (PlayerbotAI::IsTank(bot))
    {
        if (!bot->GetMap()->Is25ManRaid())
            return false;
        target = nullptr;
        for (auto* pupil : Pupils(*boss))
            if (!pupil->GetCharmerGUID() && bot->IsValidAttackTarget(pupil) &&
                !pupil->HasBreakableByDamageCrowdControlAura() &&
                (!target || bot->GetExactDist(pupil) < bot->GetExactDist(target)))
                target = pupil;
    }
    return target && AI_VALUE(Unit*, "current target") != target && Attack(target);
}
