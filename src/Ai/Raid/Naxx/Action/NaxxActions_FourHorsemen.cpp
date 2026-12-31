/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <chrono>
#include <list>

#include "EncounterTank.h"
#include "Group.h"
#include "InstanceScript.h"
#include "NativeMapParty.h"
#include "NaxxActions.h"
#include "NaxxHorsemenPolicy.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "Playerbots.h"
#include "PveGroundPath.h"
#include "PveRunActionGuard.h"
#include "Spell.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SpellHistory.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "SupportExecutionPolicy.h"
#include "ThreatManager.h"
#include "WorldSession.h"

namespace
{
using namespace NaxxHorsemen;

bool Available(PlayerbotAI* ai, EncounterHelpers::NativeTankSource const& team)
{
    auto* player = ai ? ai->GetBot() : nullptr;
    if (!player || !player->IsAlive() || !player->IsInCombat() || player->GetVehicle() || player->GetCharmerGUID() ||
        player->GetCharmGUID() || !player->GetSession() || player->GetSession()->IsLoggingOut() ||
        player->GetSession()->GetSessionOrigin() != SessionOrigin::Headless ||
        !ai->HasStrategy("naxx", BOT_STATE_COMBAT) || ai->HasStrategy("stay", BOT_STATE_COMBAT) ||
        ai->GetSupportState().IsPaused() || ai->GetSupportState().DueIntent() ||
        (ai->GetSupportState().Intent() &&
         ai->GetSupportState().Intent()->Origin != PlayerbotPve::ExecutionOrigin::Automatic) ||
        PlayerbotAdmin::IsBlocked(player->GetGUID()) || PlayerbotAdmin::IsHeld(player->GetGUID()) ||
        PlayerbotAdmin::IsSaving(player->GetGUID()) || PlayerbotPve::HasPveAutomaticRunHold(*ai))
        return false;
    auto* master = ai->GetMaster();
    bool local =
        master && master != player &&
        std::any_of(team.Members.begin(), team.Members.end(), [&](auto const& m) { return m.Actor == master; }) &&
        master->GetSession() && !master->GetSession()->IsLoggingOut() &&
        master->GetSession()->GetSessionOrigin() == SessionOrigin::HumanClient &&
        master->GetGroup() == player->GetGroup() && player->IsWithinDistInMap(master, 100.0f);
    auto* ctx = ai->GetAiObjectContext();
    return ControllerAllows(
        master != nullptr, local, local && master->IsAlive() && master->IsInCombat(),
        !ctx->GetValue<GuidVector>("prioritized targets")->Get().empty() || ctx->GetValue<Unit*>("rti target")->Get());
}

struct Plan
{
    Creature* Target = nullptr;
    Assignment Rear{};
    uint32 SpellId = 0;
    Point Destination{};
    bool Move = false;
    bool Hold = false;
    bool Pair = false;
    bool Handoff = false;
};

bool ThreatMatches(Creature* unit, Player* expected)
{
    return unit && expected && unit->GetVictim() == expected && unit->GetThreatMgr().GetLastVictim() == expected &&
           !unit->GetThreatMgr().GetFixateTarget() && unit->IsInCombatWith(expected) &&
           unit->HasReactState(REACT_AGGRESSIVE);
}

Mark FrontMark(Player& player, Creature& boss, uint32 id)
{
    auto* aura = player.GetAura(id, boss.GetGUID());
    return aura ? Mark{aura->GetStackAmount(), aura->GetDuration()} : Mark{};
}

uint32 ReadyTaunt(Player& actor, Creature& target)
{
    auto id = EncounterHelpers::EncounterTauntSpell(actor);
    auto* ai = sPlayerbotsMgr.GetLifecycleAI(&actor);
    auto const* info = id ? sSpellMgr->GetSpellInfo(id) : nullptr;
    if (!ai || !info || !actor.HasActiveSpell(id) || !actor.GetSpellHistory()->IsReady(info) ||
        actor.GetSpellHistory()->HasGlobalCooldown(info) || !actor.IsValidAttackTarget(&target) ||
        !actor.IsInCombatWith(&target) || !actor.IsWithinLOSInMap(&target) ||
        static_cast<Unit&>(target).IsImmunedToSpell(info, &actor) ||
        !PlayerbotPve::SupportExecutionPolicy::AllowSpell(*ai, id, &target))
        return 0;
    return id;
}

bool InTauntRange(Player& actor, Creature& target, uint32 id)
{
    auto const* info = id ? sSpellMgr->GetSpellInfo(id) : nullptr;
    return info && actor.IsWithinDistInMap(&target, info->GetMaxRange(false)) && actor.IsWithinLOSInMap(&target);
}

std::uint64_t FrontNow()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

FrontIdentity Identity(Player& first, Player& partner, Player& main, Creature& thane, Creature& baron)
{
    auto* a = sPlayerbotsMgr.GetLifecycleAI(&first);
    auto* b = sPlayerbotsMgr.GetLifecycleAI(&partner);
    if (!a || !b || a->GetBot() != &first || b->GetBot() != &partner || !first.GetSession() || !partner.GetSession() ||
        !first.GetGroup() || first.GetGroup() != partner.GetGroup())
        return {};
    return {first.GetInstanceId(),
            first.GetGroup()->GetGUID().GetRawValue(),
            main.GetGUID().GetRawValue(),
            thane.GetGUID().GetRawValue(),
            baron.GetGUID().GetRawValue(),
            first.GetGUID().GetRawValue(),
            first.GetSession()->GetSessionEpoch(),
            a->GetInstanceEpoch(),
            partner.GetGUID().GetRawValue(),
            partner.GetSession()->GetSessionEpoch(),
            b->GetInstanceEpoch(),
            static_cast<std::uint64_t>(first.GetMap()->GetDifficulty())};
}

Plan FrontOrder(Player& actor, EncounterHelpers::NativeTankSource const& team, Creature& thane, Creature& baron,
                FrontRecovery& recovery)
{
    Player* main = nullptr;
    Player* assist = nullptr;
    for (auto const& member : team.Members)
        if (member.Actor->GetGUID() == team.Main)
            main = member.Actor;
        else if (team.AssistIndex(member.Actor, true) == 0)
            assist = member.Actor;
    if (!main || !assist || (&actor != main && &actor != assist))
        return {};
    for (auto* tank : {main, assist})
        if (!EncounterHelpers::IsFreeEncounterTank(tank) || !Available(sPlayerbotsMgr.GetLifecycleAI(tank), team))
            return {};
    auto holder = [&](Creature& boss) -> Player*
    {
        for (auto* tank : {main, assist})
            if (ThreatMatches(&boss, tank))
                return tank;
        return nullptr;
    };
    auto* first = holder(thane);
    auto* second = holder(baron);
    if (!first || !second)
        return {};
    auto* partner = first == main ? assist : main;
    bool split = first != second;
    auto firstId = EncounterHelpers::EncounterTauntSpell(*first);
    // ThreatManager::TauntUpdate processes every effect. A matching aura
    // alongside a different taunt does not establish exclusive control.
    auto const& effects = baron.GetAuraEffectsByType(SPELL_AURA_MOD_TAUNT);
    bool acknowledged = firstId && effects.size() == 1 && effects.front()->GetId() == firstId &&
                        effects.front()->GetCasterGUID() == first->GetGUID() &&
                        baron.GetAura(firstId, first->GetGUID());
    Plan result;
    result.Target = &actor == first ? &thane : &baron;
    result.Pair = true;
    auto safe = [&](Player& member)
    {
        auto* ai = sPlayerbotsMgr.GetLifecycleAI(&member);
        return ai && ai->CanMove() && !member.IsCrowdControlled() && !member.HasUnitState(UNIT_STATE_NOT_MOVE) &&
               !member.GetTransport() && !member.IsFalling() && !member.IsNonMeleeSpellCast(false);
    };
    auto t = FrontMark(*first, thane, 28832);
    auto b = FrontMark(*partner, baron, 28834);
    auto oppositeT = FrontMark(*first, baron, 28834);
    auto oppositeB = FrontMark(*partner, thane, 28832);
    bool fresh = FrontWindow(t, oppositeT) && FrontWindow(b, oppositeB);
    bool interference = thane.HasAuraType(SPELL_AURA_MOD_TAUNT) || (!effects.empty() && !acknowledged);
    auto now = FrontNow();
    bool witnessed = !split && recovery.Observe(Identity(*first, *partner, *main, thane, baron),
                                                {t, b, oppositeB, oppositeT}, now, true, acknowledged, interference);
    result.Handoff = witnessed;
    // A native hit must separate the victims. A cast return value, a timer
    // or a coincidental double pull is not enough. Keep class taunts out
    // of an unresolved double hold even if proof has expired.
    if (!split && !witnessed)
    {
        result.Hold = true;
        return result;
    }
    bool blocked = interference || (split && !effects.empty()) || thane.IsNonMeleeSpellCast(false) ||
                   baron.IsNonMeleeSpellCast(false) || !safe(*partner) || !safe(*first) ||
                   (!split && !recovery.CanAttempt(now));
    if (!split)
        fresh = witnessed;
    uint32 onBaron = fresh && split && !blocked ? ReadyTaunt(*first, baron) : 0;
    uint32 onThane = fresh && !blocked ? ReadyTaunt(*partner, thane) : 0;
    bool inRange = InTauntRange(*partner, thane, onThane) && (!split || InTauntRange(*first, baron, onBaron));
    auto exchange = NextExchange({true, true, fresh, split, witnessed, blocked, onBaron != 0, onThane != 0, inRange});
    bool approach = exchange == Transfer::Approach;
    if (exchange == Transfer::TakeBaron || exchange == Transfer::TakeThane || !split)
    {
        result.Hold = true;
        if (witnessed && onThane && !inRange && &actor == partner)
        {
            // Recover only via a verified in-room path toward our own lane.
            // Recheck LOS, cooldown and range from the new position next tick.
            auto seat = FrontSeat(&actor == main, true);
            auto distance = actor.GetExactDist(seat[0], seat[1], seat[2]);
            if (distance > 2.0f && distance <= 38.0f &&
                thane.GetExactDist(seat[0], seat[1], seat[2]) < actor.GetExactDist(&thane))
            {
                result.Move = true;
                result.Destination = seat;
            }
        }
        if (exchange == Transfer::TakeBaron && &actor == first)
        {
            result.Target = &baron;
            result.SpellId = onBaron;
        }
        else if (exchange == Transfer::TakeThane && &actor == partner)
        {
            result.Target = &thane;
            result.SpellId = onThane;
        }
        return result;
    }
    auto pos = FrontSeat(&actor == main, approach);
    auto distance = actor.GetExactDist(pos[0], pos[1], pos[2]);
    // Stay on the actual held target after a swap, including while its
    // taunt is active. Only drag a jointly observed autonomous pair.
    if (distance > 2.0f && distance <= 38.0f && safe(actor))
    {
        result.Move = true;
        result.Destination = pos;
    }
    result.Hold = approach && !result.Move;
    return result;
}

Plan Meteor(Player& actor, EncounterHelpers::NativeTankSource const& team, Creature& thane)
{
    Plan plan{&thane, {}};
    auto* holder = thane.GetVictim() ? thane.GetVictim()->ToPlayer() : nullptr;
    if (!holder || !ThreatMatches(&thane, holder) || !PlayerbotAI::IsTank(holder) ||
        !std::any_of(team.Members.begin(), team.Members.end(), [&](auto const& m) { return m.Actor == holder; }) ||
        !holder->IsAlive() || (holder->GetGUID() != team.Main && team.AssistIndex(holder, true) != 0) ||
        !actor.IsWithinLOSInMap(holder) || thane.IsNonMeleeSpellCast(false))
        return plan;
    auto id = sSpellMgr->GetSpellIdForDifficulty(28884, &thane);
    auto const* info = sSpellMgr->GetSpellInfo(id);
    if (!info || !SoakMeteor(actor.GetMap()->Is25ManRaid(), id, info->HasAttribute(SPELL_ATTR0_CU_SHARE_DAMAGE),
                             info->Effects[0].CalcRadius(),
                             PlayerbotAI::IsDps(&actor) && !PlayerbotAI::IsTank(&actor) && actor.GetGUID() != team.Main,
                             true, !holder->isMoving(), actor.GetExactDist(holder)))
        return plan;
    plan.Destination = {holder->GetPositionX(), holder->GetPositionY(), holder->GetPositionZ()};
    plan.Move = true;
    return plan;
}

// Paired naxxramas.h and instance_naxxramas.cpp creature selectors.
// Resolve per map action. No previous tick's native pointer survives.
Plan ObserveCurrent(PlayerbotAI* ai, FrontRecovery& recovery)
{
    auto* p = ai ? ai->GetBot() : nullptr;
    if (!p || !p->IsInWorld() || p->IsDuringRemoveFromWorld() || p->IsBeingTeleported() || p->GetMapId() != 533 ||
        !p->GetInstanceId() || p->GetMap()->GetDifficulty() > RAID_DIFFICULTY_25MAN_NORMAL || !p->GetGroup() ||
        !p->GetGroup()->isRaidGroup() || !p->IsInCombat())
        return {};
    auto* instance = p->GetInstanceScript();
    if (!instance || instance->GetBossState(12) != IN_PROGRESS)
        return {};
    auto boss = [&](uint32 key, uint32 entry) -> Creature*
    {
        auto* unit = instance->GetCreature(key);
        if (!unit || !unit->IsInWorld() || unit->IsDuringRemoveFromWorld() || unit->FindMap() != p->FindMap() ||
            !unit->IsAlive() || !unit->IsInCombat() || unit->IsInEvadeMode() || !unit->InSamePhase(p) ||
            unit->GetEntry() != entry || unit->GetScriptName() != "boss_four_horsemen")
            return nullptr;
        return unit;
    };
    auto* baron = boss(107, 30549);
    auto* sir = boss(108, 16063);
    auto* lady = boss(109, 16065);
    auto* thane = boss(110, 16064);
    if (!baron && !sir && !lady && !thane)
        return {};
    bool large = p->GetMap()->Is25ManRaid();
    auto team = EncounterHelpers::CurrentNativeTankSource(p);
    if (!team || team->Members.size() > (large ? 25u : 10u) || !Available(ai, *team))
        return {};
    if ((sir || lady) && (thane || baron || (sir && lady)))
    {
        std::vector<Candidate> pool;
        for (auto const& member : team->Members)
        {
            auto* a = member.Actor;
            if (a->GetGUID() == team->Main || !a->IsAlive() || PlayerbotAI::IsTank(a) || !a->GetSession() ||
                a->GetSession()->GetSessionOrigin() != SessionOrigin::Headless)
                continue;
            auto* owner = sPlayerbotsMgr.GetLifecycleAI(a);
            if (!owner || owner->GetBot() != a || !Available(owner, *team))
                continue;
            auto read = [&](Creature* from, uint32 spell) -> Mark
            {
                auto* aura = from ? a->GetAura(spell, from->GetGUID()) : nullptr;
                return aura ? Mark{aura->GetStackAmount(), aura->GetDuration()} : Mark{};
            };
            pool.push_back({a->GetGUID().GetRawValue(), PlayerbotAI::IsHeal(a),
                            PlayerbotAI::IsRanged(a) && PlayerbotAI::IsDps(a), true, read(sir, 28835),
                            read(lady, 28833)});
        }
        for (auto const& job : Assign(pool, large, sir != nullptr, lady != nullptr))
            if (job.Actor == p->GetGUID().GetRawValue())
                return {job.Lady ? lady : sir, job};
    }

    if (PlayerbotAI::IsHeal(p))
        return {};
    if (thane && baron && PlayerbotAI::IsTank(p))
    {
        auto order = FrontOrder(*p, *team, *thane, *baron, recovery);
        if (order.Target)
            return order;
        // A manual exchange or an unavailable partner is not an implicit
        // instruction to pull the original boss back from its current tank.
        if (ThreatMatches(thane, p))
            return {thane, {}};
        if (ThreatMatches(baron, p))
            return {baron, {}};
    }
    if (thane && !PlayerbotAI::IsTank(p))
        return Meteor(*p, *team, *thane);
    if (baron && team->AssistIndex(p, true) == 0)
        return {baron, {}};
    return {thane ? thane : baron ? baron : lady ? lady : sir, {}};
}
// All triggers, multipliers and execution use the same local action
// context. No map objects or cross-player state are cached here.
Plan Observe(PlayerbotAI* ai)
{
    auto* p = ai ? ai->GetBot() : nullptr;
    if (!p || !p->IsInWorld() || p->GetMapId() != 533)
        return {};
    auto* ctx = ai->GetAiObjectContext();
    auto* action =
        ctx ? dynamic_cast<FourHorsemenAttackInOrderAction*>(ctx->GetAction("four horsemen attack in order")) : nullptr;
    if (!action)
        return {};
    auto& recovery = action->Handoff();
    auto plan = ObserveCurrent(ai, recovery);
    if (!plan.Handoff)
        recovery.Reset();
    return plan;
}
}  // namespace

bool FourHorsemenBossHelper::UpdateBossAI()
{
    auto plan = Observe(botAI);
    frontPair = plan.Pair;
    positioning = plan.Move || plan.Hold || plan.SpellId;
    rear = plan.Rear.Actor != 0;
    return plan.Target != nullptr;
}

bool FourHorsemenAttractAlternativelyAction::Execute(Event /*event*/)
{
    auto plan = Observe(botAI);
    if (!plan.Rear.Actor || !plan.Target || bot->IsNonMeleeSpellCast(false))
        return false;

    std::list<Creature*> zones;
    bot->GetCreatureListWithEntryInGrid(zones, 16697, 120.0f);
    std::vector<NaxxHorsemen::Point> hazards;
    for (auto* zone : zones)
        if (zone && zone->IsInWorld() && zone->IsAlive() && !zone->IsDuringRemoveFromWorld() &&
            zone->FindMap() == bot->FindMap() && zone->InSamePhase(bot))
            hazards.push_back({zone->GetPositionX(), zone->GetPositionY(), zone->GetPositionZ()});

    for (float shift : {0.0f, -7.0f, 7.0f})
    {
        auto point = NaxxHorsemen::Corner(plan.Rear.Lady, plan.Rear.Support, shift);
        if (!NaxxHorsemen::Clear(point, hazards))
            continue;
        auto& [x, y, z] = point;
        bot->UpdateAllowedPositionZ(x, y, z);
        if (std::abs(z - 241.28f) > 2.0f)
            continue;
        if (bot->GetExactDist(x, y, z) <= 1.5f &&
            NaxxHorsemen::Clear({bot->GetPositionX(), bot->GetPositionY(), bot->GetPositionZ()}, hazards))
        {
            if (PlayerbotAI::IsHeal(bot) || context->GetValue<Unit*>("current target")->Get() == plan.Target ||
                !bot->IsWithinLOSInMap(plan.Target) || !bot->IsWithinDistInMap(plan.Target, 30.0f))
                return false;
            return Attack(plan.Target);
        }
        if (!IsMovingAllowed() || bot->HasUnitState(UNIT_STATE_NOT_MOVE) || bot->IsFalling() || bot->GetTransport())
            return false;
        // A far corner can exceed the 80-yard native segment limit.
        // Walk via the middle of the room and re-evaluate on the next tick.
        if (bot->GetExactDist(x, y, z) > 76.0f)
        {
            point = {2528.5f, -2956.0f, 241.4f};
            bot->UpdateAllowedPositionZ(x, y, z);
            if (!NaxxHorsemen::Clear(point, hazards) || std::abs(z - 241.4f) > 2.0f)
                return false;
        }
        auto path = PlayerbotPve::ObservePveGroundPath(*bot, point);
        if (!path || path->Points.empty() ||
            std::any_of(path->Points.begin(), path->Points.end(),
                        [](auto const& q) { return std::abs(q[2] - 241.28f) > 2.0f; }) ||
            !NaxxHorsemen::Clear(path->Points.back(), hazards))
            continue;
        NaxxHorsemen::Point from{bot->GetPositionX(), bot->GetPositionY(), bot->GetPositionZ()};
        bool safe = true;
        for (auto const& to : path->Points)
        {
            if (!NaxxHorsemen::SafeStep(from, to, hazards))
            {
                safe = false;
                break;
            }
            from = to;
        }
        if (!safe)
            continue;
        return MoveTo(bot->GetMapId(), x, y, z, false, false, false, true, MovementPriority::MOVEMENT_COMBAT);
    }
    return false;
}

Unit* FourHorsemenAttackInOrderAction::GetTarget()
{
    auto plan = Observe(botAI);
    return plan.Rear.Actor ? nullptr : plan.Target;
}

uint32 FourHorsemenAttackInOrderAction::GetSupportSpellId() { return Observe(botAI).SpellId; }

bool FourHorsemenAttackInOrderAction::Execute(Event /*event*/)
{
    auto plan = Observe(botAI);
    if (plan.Rear.Actor || !plan.Target || bot->IsNonMeleeSpellCast(false))
        return false;
    if (plan.SpellId)
    {
        if (!PlayerbotPve::SupportExecutionPolicy::AllowSpell(*botAI, plan.SpellId, plan.Target) ||
            !botAI->CanCastSpell(plan.SpellId, plan.Target))
            return false;
        auto fresh = Observe(botAI);
        if (fresh.SpellId != plan.SpellId || fresh.Target != plan.Target || fresh.Handoff != plan.Handoff)
            return false;
        // Record dispatch, not success. Even a failed dispatch must back
        // off, and a native cooldown always takes priority over a retry.
        if (fresh.Handoff && !handoff.Attempt(FrontNow()))
            return false;
        auto selected = bot->GetTarget();
        bool cast = botAI->CastSpell(plan.SpellId, plan.Target);
        if (bot->GetTarget() == plan.Target->GetGUID() && bot->GetTarget() != selected)
            bot->SetSelection(selected);
        return cast;
    }
    if (plan.Move)
    {
        auto& [x, y, z] = plan.Destination;
        if (!IsMovingAllowed() || bot->HasUnitState(UNIT_STATE_NOT_MOVE) || bot->IsFalling() || bot->GetTransport())
            return false;
        bot->UpdateAllowedPositionZ(x, y, z);
        auto path = PlayerbotPve::ObservePveGroundPath(*bot, plan.Destination);
        if (!path || path->Points.empty() || std::abs(z - 241.35f) > 2.0f ||
            std::any_of(path->Points.begin(), path->Points.end(),
                        [](auto const& q) { return std::abs(q[2] - 241.35f) > 2.0f; }))
            return false;
        return MoveTo(bot->GetMapId(), x, y, z, false, false, false, true, MovementPriority::MOVEMENT_COMBAT);
    }
    if (plan.Hold || context->GetValue<Unit*>("current target")->Get() == plan.Target)
        return false;
    if (!bot->IsWithinLOSInMap(plan.Target))
        return IsMovingAllowed() && MoveNear(plan.Target, 22.0f, MovementPriority::MOVEMENT_COMBAT);
    return Attack(plan.Target);
}
