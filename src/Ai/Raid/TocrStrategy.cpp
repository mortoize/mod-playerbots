/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "TocrStrategy.h"

#include <list>

#include "ChooseTargetActions.h"
#include "DynamicObject.h"
#include "EncounterTank.h"
#include "GenericSpellActions.h"
#include "Group.h"
#include "InstanceScript.h"
#include "NativeMapParty.h"
#include "ObjectMgr.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "Playerbots.h"
#include "PveGroundPath.h"
#include "PveInterruptAssignments.h"
#include "PveRunActionGuard.h"
#include "ReachTargetActions.h"
#include "Spell.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SpellHistory.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "SupportDirectHealStage.h"
#include "SupportExecutionPolicy.h"
#include "TemporarySummon.h"
#include "ThreatManager.h"
#include "TocrSnobold.h"
#include "Vehicle.h"
#include "WorldSession.h"

namespace
{
bool TrialMovementAllowed(PlayerbotAI* ai)
{
    return ai && Tocr::MovementAllowed(ai->HasStrategy("stay", BOT_STATE_COMBAT),
                                       ai->HasStrategy("stay", BOT_STATE_NON_COMBAT), ai->CanMove());
}

// A human-led party can use encounter reactions. Only a live, locally witnessed
// controller may direct such a bot. Keep explicit target orders and tank assignments.
bool TrialControllerAllows(PlayerbotAI& ai)
{
    auto* master = ai.GetMaster();
    if (!master)
        return true;
    auto* player = ai.GetBot();
    if (!ai.HasStrategy("wotlk-tocr", BOT_STATE_COMBAT) || !player || master == player)
        return false;
    auto team = EncounterHelpers::CurrentNativeTankSource(player);
    if (!team || std::none_of(team->Members.begin(), team->Members.end(),
                              [&](auto const& member) { return member.Actor == master; }))
        return false;
    auto* session = master->GetSession();
    auto* ctx = ai.GetAiObjectContext();
    return Tocr::LeaderAllowsReactions(
        session && !session->IsLoggingOut() && session->GetSessionOrigin() == SessionOrigin::HumanClient,
        master->IsAlive() && master->IsInCombat(),
        master->GetGroup() == player->GetGroup() && player->IsWithinDistInMap(master, 100.0f),
        !ctx->GetValue<GuidVector>("prioritized targets")->Get().empty(),
        ctx->GetValue<Unit*>("rti target")->Get() != nullptr);
}

// Paired TrialOfTheCrusader object selectors DATA_GORMOK=5, DATA_ICEHOWL=8.
InstanceScript* TrialInstance(PlayerbotAI* ai, uint32 encounter)
{
    auto* player = ai ? ai->GetBot() : nullptr;
    if (!player || !player->IsInWorld() || player->GetMapId() != 649 || !player->GetInstanceId() ||
        player->IsDuringRemoveFromWorld() || player->IsBeingTeleported() || !player->IsAlive() ||
        !player->IsInCombat() || !player->GetGroup() || !player->GetGroup()->isRaidGroup() || !player->GetSession() ||
        player->GetSession()->IsLoggingOut() || player->GetSession()->GetSessionOrigin() != SessionOrigin::Headless ||
        !TrialControllerAllows(*ai) || player->GetVehicle() || player->GetCharmerGUID() ||
        ai->GetSupportState().IsPaused() || ai->GetSupportState().Intent() || ai->GetSupportState().DueIntent() ||
        PlayerbotAdmin::IsBlocked(player->GetGUID()) || PlayerbotAdmin::IsHeld(player->GetGUID()) ||
        PlayerbotAdmin::IsSaving(player->GetGUID()) || PlayerbotPve::HasPveAutomaticRunHold(*ai))
        return nullptr;
    auto* map = player->GetMap()->ToInstanceMap();
    auto* instance = player->GetInstanceScript();
    if (!instance || !map || map->GetDifficulty() > 3 || !map->GetScriptId() ||
        sObjectMgr->GetScriptName(map->GetScriptId()) != "instance_trial_of_the_crusader" ||
        instance->GetBossState(encounter) != IN_PROGRESS)
        return nullptr;
    return instance;
}

InstanceScript* BeastInstance(PlayerbotAI* ai) { return TrialInstance(ai, 0); }

Creature* Beast(PlayerbotAI* ai, bool ice)
{
    auto* instance = BeastInstance(ai);
    if (!instance)
        return nullptr;
    auto* player = ai->GetBot();
    auto* map = player->FindMap();
    auto* boss = instance->GetCreature(ice ? 8 : 5);
    if (!boss || !boss->IsAlive() || !boss->IsInWorld() || boss->IsDuringRemoveFromWorld() || boss->FindMap() != map ||
        !boss->InSamePhase(player) || !boss->IsAIEnabled || !boss->AI() ||
        boss->GetEntry() != (ice ? 34797u : 34796u) ||
        boss->GetScriptName() != (ice ? "boss_icehowl" : "boss_gormok") || boss->IsInEvadeMode() ||
        !boss->IsInCombatWith(player))
        return nullptr;
    return boss;
}

Creature* GormokSwap(PlayerbotAI* ai)
{
    auto* boss = Beast(ai, false);
    if (!boss || boss->HasAuraType(SPELL_AURA_MOD_TAUNT) || boss->GetThreatMgr().GetFixateTarget())
        return nullptr;
    auto* bot = ai->GetBot();
    auto* victim = boss->GetVictim() ? boss->GetVictim()->ToPlayer() : nullptr;
    if (!victim || victim == bot || victim->GetGroup() != bot->GetGroup() ||
        !EncounterHelpers::IsFreeEncounterTank(victim) || !EncounterHelpers::IsFreeEncounterTank(bot) ||
        boss->GetThreatMgr().GetLastVictim() != victim)
        return nullptr;
    unsigned bleed = sSpellMgr->GetSpellIdForDifficulty(66331, boss);
    if (bleed != Tocr::Impale[bot->GetMap()->GetSpawnMode()])
        return nullptr;
    auto* aura = victim->GetAura(bleed, boss->GetGUID());
    if (!aura || aura->GetStackAmount() < 2)
        return nullptr;
    auto tanks = EncounterHelpers::CurrentNativeTankSource(bot);
    if (!tanks || tanks->Main.IsEmpty() || tanks->Members.size() > (bot->GetMap()->Is25ManRaid() ? 25u : 10u))
        return nullptr;
    int active = -1;
    std::array<Player*, 3> slots{};
    std::array<bool, 3> eligible{};
    // Heroic timers can release the Jormungars before Gormok dies.
    // DATA_DREADSCALE=6 and DATA_ACIDMAW=7 must keep their current tanks.
    auto* dreadscale = bot->GetInstanceScript()->GetCreature(6);
    auto* acidmaw = bot->GetInstanceScript()->GetCreature(7);
    for (auto const& row : tanks->Members)
    {
        auto* member = row.Actor;
        int role = member->GetGUID() == tanks->Main ? 0 : tanks->AssistIndex(member) + 1;
        if ((role == 0 && member->GetGUID() != tanks->Main) || role < 0 || role >= 3)
            continue;
        slots[role] = member;
        if (member == victim)
        {
            active = role;
            continue;
        }
        if ((dreadscale && dreadscale->GetVictim() == member) || (acidmaw && acidmaw->GetVictim() == member) ||
            !EncounterHelpers::IsFreeEncounterTank(member) || !member->IsInCombatWith(boss) ||
            member->IsCrowdControlled() || member->IsNonMeleeSpellCast(false) || !member->IsWithinMeleeRange(boss) ||
            !member->IsValidAttackTarget(boss) || !member->IsWithinLOSInMap(boss) ||
            std::any_of(Tocr::Impale.begin(), Tocr::Impale.end(), [&](auto id) { return member->HasAura(id); }))
            continue;
        auto* other = sPlayerbotsMgr.GetLifecycleAI(member);
        auto id = EncounterHelpers::EncounterTauntSpell(*member);
        auto const* info = id ? sSpellMgr->GetSpellInfo(id) : nullptr;
        if (!other || !info || !member->HasActiveSpell(id) || !member->GetSpellHistory()->IsReady(info) ||
            member->GetSpellHistory()->HasGlobalCooldown(info) ||
            static_cast<Unit&>(*boss).IsImmunedToSpell(info, member) || PlayerbotPve::HasPveAutomaticRunHold(*other) ||
            !PlayerbotPve::SupportExecutionPolicy::AllowSpell(*other, id, boss))
            continue;
        eligible[role] = true;
    }
    int chosen = Tocr::NextTank(active, aura->GetStackAmount(), eligible);
    return chosen >= 0 && slots[chosen] == bot ? boss : nullptr;
}

std::optional<Tocr::Lane> IcehowlLane(PlayerbotAI* ai)
{
    auto* boss = Beast(ai, true);
    if (!boss || !boss->HasReactState(REACT_PASSIVE) || boss->GetVictim())
        return {};
    // The target may already have moved. Only the original gaze stalker
    // tracks the cast position. It persists through the charge.
    Creature* mark = nullptr;
    std::list<Creature*> stalkers;
    boss->GetCreatureListWithEntryInGrid(stalkers, 35062, 120.0f);
    for (auto* unit : stalkers)
    {
        if (!unit || !unit->IsAlive() || !unit->IsInWorld() || unit->IsDuringRemoveFromWorld() ||
            unit->FindMap() != boss->FindMap() || !unit->InSamePhase(boss) || !unit->ToTempSummon() ||
            unit->ToTempSummon()->GetSummonerGUID() != boss->GetGUID())
            continue;
        if (mark)
            return {};
        mark = unit;
    }
    if (!mark || std::abs(mark->GetPositionZ() - Tocr::CenterZ) > 8)
        return {};
    return Tocr::ChargeLane(mark->GetPositionX(), mark->GetPositionY());
}

std::optional<Tocr::Lane> IcehowlDanger(PlayerbotAI* ai)
{
    auto lane = IcehowlLane(ai);
    auto* player = ai->GetBot();
    if (!lane || !TrialMovementAllowed(ai) || player->IsCrowdControlled() || player->IsFalling() ||
        player->HasUnitState(UNIT_STATE_NOT_MOVE) || player->GetTransport() ||
        std::abs(player->GetPositionZ() - Tocr::CenterZ) > 5 ||
        !Tocr::Sidestep(*lane, player->GetPositionX(), player->GetPositionY(), 1, 0))
        return {};
    return lane;
}

// trial_of_the_crusader.h DATA_DREADSCALE=6, DATA_ACIDMAW=7.
// Keep the original caster through submerge for existing toxin/bile,
// but never attack until EVENT_EMERGED clears passive and not-selectable.
Creature* Worm(InstanceScript& instance, Player& player, bool acid)
{
    auto* unit = instance.GetCreature(acid ? 7 : 6);
    if (!unit || !unit->IsInWorld() || unit->FindMap() != player.FindMap() || unit->IsDuringRemoveFromWorld() ||
        !unit->InSamePhase(&player) || unit->GetEntry() != (acid ? 35144u : 34799u) ||
        unit->GetScriptName() != (acid ? "boss_acidmaw" : "boss_dreadscale"))
        return nullptr;
    return unit;
}

bool Surfaced(Creature* unit, Player& player)
{
    return unit && unit->IsAlive() && unit->IsAIEnabled && unit->AI() && !unit->IsInEvadeMode() &&
           unit->HasReactState(REACT_AGGRESSIVE) && unit->IsInCombatWith(&player) && unit->isTargetableForAttack() &&
           !unit->HasAura(66936) && !unit->HasAura(66948) && !unit->HasAura(66969) &&
           Tocr::WormModel(unit->GetEntry() == 35144, unit->GetDisplayId()) && player.IsValidAttackTarget(unit);
}

struct WormOrder
{
    Creature* Enemy = nullptr;
    uint32 Taunt = 0;
};

WormOrder WormTarget(PlayerbotAI* ai)
{
    auto* instance = BeastInstance(ai);
    if (!instance || IcehowlLane(ai))
        return {};
    auto* bot = ai->GetBot();
    if (bot->IsCrowdControlled() || PlayerbotAI::IsHeal(bot))
        return {};
    auto* ctx = ai->GetAiObjectContext();
    if (!ctx->GetValue<GuidVector>("prioritized targets")->Get().empty() || ctx->GetValue<Unit*>("rti target")->Get())
        return {};
    auto* acid = Worm(*instance, *bot, true);
    auto* fire = Worm(*instance, *bot, false);
    if (!Surfaced(acid, *bot) && !Surfaced(fire, *bot))
        return {};
    auto team = EncounterHelpers::CurrentNativeTankSource(bot);
    if (!team || team->Main.IsEmpty() || team->Members.size() > (bot->GetMap()->Is25ManRaid() ? 25u : 10u))
        return {};
    auto* gormok = instance->GetCreature(5);
    auto* icehowl = instance->GetCreature(8);
    auto isTank = [&](Player* player)
    {
        return player && player->GetGroup() == bot->GetGroup() &&
               (team->Main == player->GetGUID() || PlayerbotAI::IsTank(player));
    };
    if (!isTank(bot))
    {
        // Do not chase an unclaimed boss immediately after Hate to Zero (63984).
        if ((gormok && gormok->IsAlive()) || (icehowl && icehowl->IsAlive()))
            return {};
        auto* focus = Surfaced(acid, *bot) ? acid : fire;
        if (!focus || !focus->GetVictim() || !isTank(focus->GetVictim()->ToPlayer()) ||
            focus->GetThreatMgr().GetLastVictim() != focus->GetVictim() || !bot->IsWithinDistInMap(focus, 40) ||
            !bot->IsWithinLOSInMap(focus))
            return {};
        return {focus, 0};
    }
    if (!EncounterHelpers::IsFreeEncounterTank(bot) || (gormok && gormok->GetVictim() == bot) ||
        (icehowl && icehowl->GetVictim() == bot))
        return {};
    for (auto* enemy : {acid, fire})
        if (Surfaced(enemy, *bot) && enemy->GetVictim() == bot)
            return {enemy, 0};
    std::array<Player*, 3> slots{};
    std::array<bool, 3> free{};
    for (auto const& row : team->Members)
    {
        auto* member = row.Actor;
        int role = member->GetGUID() == team->Main ? 0 : team->AssistIndex(member) + 1;
        if ((role == 0 && member->GetGUID() != team->Main) || role < 0 || role >= 3)
            continue;
        slots[role] = member;
        free[role] = EncounterHelpers::IsFreeEncounterTank(member) && !member->IsCrowdControlled() &&
                     !(gormok && gormok->GetVictim() == member) && !(icehowl && icehowl->GetVictim() == member) &&
                     !(fire && fire->GetVictim() == member) && !(acid && acid->GetVictim() == member);
    }
    for (auto* enemy : {acid, fire})
    {
        if (!Surfaced(enemy, *bot) || !enemy->GetVictim() || enemy->HasAuraType(SPELL_AURA_MOD_TAUNT) ||
            enemy->GetThreatMgr().GetFixateTarget() || enemy->GetThreatMgr().GetLastVictim() != enemy->GetVictim())
            continue;
        auto* partner = enemy == acid ? fire : acid;
        auto* victim = enemy->GetVictim()->ToPlayer();
        bool split = isTank(victim);
        // A threat reset can leave both bosses on one tank. Only recover
        // the other assigned target from a free bot, never a human tank.
        if (split && (!partner || !Surfaced(partner, *bot) || partner->GetVictim() != victim ||
                      !EncounterHelpers::IsFreeEncounterTank(victim)))
            continue;
        int role = Tocr::WormSlot(enemy == acid,
                                  split || (partner && partner->IsAlive() &&
                                            (!partner->GetVictim() || !isTank(partner->GetVictim()->ToPlayer()))),
                                  free);
        if (role < 0 || slots[role] != bot || bot->IsNonMeleeSpellCast(false))
            continue;
        auto id = EncounterHelpers::EncounterTauntSpell(*bot);
        auto const* info = id ? sSpellMgr->GetSpellInfo(id) : nullptr;
        if (info && bot->HasActiveSpell(id) && bot->GetSpellHistory()->IsReady(info) &&
            !bot->GetSpellHistory()->HasGlobalCooldown(info) && bot->IsWithinLOSInMap(enemy) &&
            bot->IsWithinDistInMap(enemy, info->GetMaxRange(false)) &&
            !static_cast<Unit&>(*enemy).IsImmunedToSpell(info, bot) &&
            PlayerbotPve::SupportExecutionPolicy::AllowSpell(*ai, id, enemy))
            return {enemy, id};
    }
    return {};
}

struct WormMove
{
    Unit* Anchor = nullptr;
    float Radius = 0;
    bool Approach = false;
    bool Hold = false;
};

struct WormPool
{
    Creature* Source;
    float Radius;
};

std::vector<WormPool> WormPools(Player& player)
{
    std::list<Creature*> nearby;
    std::vector<WormPool> result;
    player.GetCreatureListWithEntryInGrid(nearby, 35176, 65.0f);
    for (auto* pool : nearby)
    {
        if (!pool || !pool->IsAlive() || !pool->IsInWorld() || pool->FindMap() != player.FindMap() ||
            !pool->InSamePhase(&player))
            continue;
        auto* pulse = pool->GetAuraEffect(66882, EFFECT_0);
        if (pulse)
            result.push_back({pool, Tocr::PoolMargin(pulse->GetTickNumber())});
    }
    return result;
}

bool WormMobile(Player& player)
{
    auto* ai = sPlayerbotsMgr.GetLifecycleAI(&player);
    return ai && BeastInstance(ai) && TrialMovementAllowed(ai) && !player.IsCrowdControlled() &&
           !player.HasUnitState(UNIT_STATE_NOT_MOVE) && !player.IsFalling() && !player.GetTransport() &&
           !player.HasAura(66830);
}

WormMove WormPosition(PlayerbotAI* ai)
{
    auto* instance = BeastInstance(ai);
    if (!instance)
        return {};
    auto* bot = ai->GetBot();
    auto* acid = Worm(*instance, *bot, true);
    auto* fire = Worm(*instance, *bot, false);
    if ((!acid && !fire) || IcehowlLane(ai) || !WormMobile(*bot))
        return {};
    WormMove escape;
    float worst = 0;
    for (auto const& pool : WormPools(*bot))
    {
        float penetration = pool.Radius - bot->GetExactDist2d(pool.Source);
        if (penetration > worst)
        {
            worst = penetration;
            escape = {pool.Source, pool.Radius + 2, false, false};
        }
    }
    if (escape.Anchor)
        return escape;
    if (!acid || !fire)
        return {};
    auto mode = bot->GetMap()->GetSpawnMode();
    auto toxin = Tocr::Toxin[mode];
    auto pulse = sSpellMgr->GetSpellIdForDifficulty(66870, bot);
    auto* hit = sSpellMgr->GetSpellInfo(pulse);
    auto const* links = sSpellMgr->GetSpellLinked(pulse + SPELL_LINK_HIT);
    if (pulse != Tocr::Pulse[mode] || !hit || !links || hit->Effects[0].CalcRadius() != 10 ||
        std::find(links->begin(), links->end(), -static_cast<int>(toxin)) == links->end())
        return {};
    auto members = EncounterHelpers::ObserveCurrentMapParty(bot, mode % 2 ? 25 : 10);
    if (!members)
        return {};
    auto* gormok = instance->GetCreature(5);
    auto* icehowl = instance->GetCreature(8);
    auto fixed = [&](Player* player)
    {
        return PlayerbotAI::IsTank(player) || fire->GetVictim() == player || acid->GetVictim() == player ||
               (gormok && gormok->GetVictim() == player) || (icehowl && icehowl->GetVictim() == player);
    };
    // AuraScript spell_jormungars_paralytic_toxin_aura (2026_10_04_04.sql)
    // increments the native slow by 10 every 2s/1.5s, then applies 66830.
    // Read the live effect, including partial paralysis and existing stun.
    std::vector<Tocr::Patient> party;
    for (auto* member : *members)
    {
        if (!member->IsAlive() || !member->IsInCombat() || std::abs(member->GetPositionZ() - Tocr::CenterZ) > 5)
            continue;
        auto* slow = member->GetAuraEffect(toxin, EFFECT_0, acid->GetGUID());
        auto* bile = member->GetAura(66869, fire->GetGUID());
        if (!slow && !bile)
            continue;
        int severity = member->HasAura(66830) ? 100 : slow ? std::clamp(-slow->GetAmount(), 1, 100) : 0;
        auto* effect = bile ? bile->GetEffect(EFFECT_0) : nullptr;
        int last =
            effect ? Tocr::LastBilePulse(bile->GetDuration(), effect->GetPeriodicTimer(), effect->GetAmplitude()) : 0;
        party.push_back({member->GetGUID().GetRawValue(), member->GetPositionX(), member->GetPositionY(), severity,
                         last, fixed(member), WormMobile(*member), member->GetSpeed(MOVE_RUN)});
    }
    auto id = bot->GetGUID().GetRawValue();
    for (auto const& pair : Tocr::PairWorms(party))
    {
        if (id != pair.Mover && id != pair.Anchor)
            continue;
        auto partner = id == pair.Mover ? pair.Anchor : pair.Mover;
        auto other = std::find_if(members->begin(), members->end(),
                                  [&](auto* member) { return member->GetGUID().GetRawValue() == partner; });
        if (other == members->end())
            return {};
        if (id == pair.Anchor && fixed(bot))
            return {};
        return {*other, 7.0f, true, id == pair.Anchor || pair.InRange};
    }
    // Move uninfected free players away from Bile damage. Never pull the
    // tank, chase a patient assigned to someone else or dispel the carrier.
    if (fixed(bot) || bot->HasAura(toxin) || bot->HasAura(66869))
        return {};
    for (auto* member : *members)
        if (member->IsAlive() && member->HasAura(66869, fire->GetGUID()) && bot->GetExactDist(member) <= 10.0f)
            return {member, 12.0f, false, false};
    return {};
}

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
    if (!TrialControllerAllows(*ai))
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
// trial_of_the_crusader.h BOSS_JARAXXUS=1, DATA_JARAXXUS=10.
// Do not use the introduction, chained target, or an evading copy.
Creature* Jaraxxus(PlayerbotAI* ai)
{
    auto* instance = TrialInstance(ai, 1);
    auto* boss = instance ? instance->GetCreature(10) : nullptr;
    if (!boss || !boss->IsAlive() || !boss->IsInWorld() || boss->IsDuringRemoveFromWorld() ||
        boss->FindMap() != ai->GetBot()->FindMap() || !boss->InSamePhase(ai->GetBot()) || boss->GetEntry() != 34780 ||
        boss->GetScriptName() != "boss_jaraxxus" || !boss->IsAIEnabled || !boss->AI() || boss->IsInEvadeMode() ||
        boss->HasAura(67924) || !boss->isTargetableForAttack() || !boss->IsInCombatWith(ai->GetBot()) ||
        !ai->GetBot()->IsValidAttackTarget(boss))
        return nullptr;
    return boss;
}

bool FlameCarrier(Player& player, Creature& boss)
{
    auto const& spells = Tocr::Demon[boss.GetMap()->GetDifficulty()];
    // The warning procs a self-cast trail after 2 seconds.
    return player.HasAura(spells.Warning, boss.GetGUID()) || player.HasAura(spells.Trail) || player.HasAura(66199);
}

bool Kissed(Player& player)
{
    // spell_mistress_kiss_area uses the base value 66334 before difficulty substitution.
    return player.GetMap()->IsHeroic() &&
           (player.HasAura(66334) || player.HasAura(Tocr::Demon[player.GetMap()->GetDifficulty()].Kiss));
}

struct DemonCast
{
    Unit* Target = nullptr;
    uint32 Id = 0;
    char const* Kick = nullptr;
};

DemonCast TrialKick(PlayerbotAI* ai, Creature* boss);

DemonCast DemonKick(PlayerbotAI* ai)
{
    auto* boss = Jaraxxus(ai);
    auto* active = boss ? boss->GetCurrentSpell(CURRENT_GENERIC_SPELL) : nullptr;
    if (!active || active->GetSpellInfo()->Id != Tocr::Demon[boss->GetMap()->GetDifficulty()].Fireball)
        return {};
    return TrialKick(ai, boss);
}

DemonCast TrialKick(PlayerbotAI* ai, Creature* boss)
{
    // Reuse the shared cast identity, pending human cast check, ready
    // primary, late backup and failed attempt handling, even on add duty.
    for (auto name : {"kick", "pummel", "shield bash", "mind freeze", "counterspell", "wind shear"})
    {
        auto id = ai->GetAiObjectContext()->GetValue<uint32>("spell id", name)->Get();
        if (id && PlayerbotPve::CoordinatePveInterrupt(*ai, boss, name, id, false).value_or(false))
            return {boss, id, name};
    }
    return {};
}

SpellInfo const* DemonSpell(PlayerbotAI& ai, Unit& target, uint32 root)
{
    auto& player = *ai.GetBot();
    SpellInfo const* chosen = nullptr;
    for (auto* info = sSpellMgr->GetSpellInfo(root); info; info = info->GetNextRankSpell())
        if (player.HasActiveSpell(info->Id))
            chosen = info;
    if (!chosen || !player.GetSpellHistory()->IsReady(chosen) || player.GetSpellHistory()->HasGlobalCooldown(chosen) ||
        target.IsImmunedToSpell(chosen, &player) || !player.IsWithinLOSInMap(&target) ||
        !PlayerbotPve::SupportExecutionPolicy::AllowSpell(ai, chosen->Id, &target))
        return nullptr;
    auto range = PlayerbotPve::ObserveSupportSpellMaximumRange(player, target, *chosen);
    if (!range || *range <= 0 || !player.IsWithinDistInMap(&target, *range))
        return nullptr;
    return chosen;
}

PlayerbotAI* DemonVolunteer(Player& player, Creature& boss)
{
    if (!player.IsAlive() || player.IsCrowdControlled() || player.IsNonMeleeSpellCast(false) || !player.GetSession() ||
        player.GetSession()->GetSessionOrigin() != SessionOrigin::Headless)
        return nullptr;
    auto* other = sPlayerbotsMgr.GetLifecycleAI(&player);
    return other && Jaraxxus(other) == &boss ? other : nullptr;
}

unsigned DirectEstimate(Player& caster, Player& patient, SpellInfo const& info)
{
    for (auto const& effect : info.GetEffects())
        if (effect.Effect == SPELL_EFFECT_HEAL)
            if (auto stage = PlayerbotPve::ObserveSupportDirectHealStage(caster, patient, info, effect.EffectIndex))
                return stage->Minimum;
    return 0;
}

DemonCast DemonSupport(PlayerbotAI* ai)
{
    auto* boss = Jaraxxus(ai);
    if (!boss || ai->GetBot()->IsNonMeleeSpellCast(false) || ai->GetBot()->IsCrowdControlled())
        return {};
    auto* self = ai->GetBot();
    if (!PlayerbotAI::IsHeal(self) && !self->HasSpell(30449) && !self->HasSpell(370) && !self->HasSpell(8012) &&
        !self->HasSpell(527) && !self->HasSpell(988))
        return {};
    auto const& ids = Tocr::Demon[boss->GetMap()->GetDifficulty()];
    auto team = EncounterHelpers::CurrentNativeTankSource(self);
    if (!team || team->Members.size() > (boss->GetMap()->Is25ManRaid() ? 25u : 10u))
        return {};
    Player* patient = nullptr;
    int left = 0, duration = 0;
    bool urgentTank = false;
    for (auto const& row : team->Members)
    {
        auto* member = row.Actor;
        if (!member->IsAlive())
            continue;
        if ((member->GetGUID() == team->Main || PlayerbotAI::IsTank(member)) && member->HealthBelowPct(45))
            urgentTank = true;
        auto* aura = member->GetAura(ids.Incinerate, boss->GetGUID());
        auto* absorb = aura ? aura->GetEffect(EFFECT_0) : nullptr;
        if (absorb && absorb->GetAuraType() == SPELL_AURA_SCHOOL_HEAL_ABSORB && absorb->GetAmount() > 0 &&
            aura->GetDuration() > 0 && (!patient || aura->GetDuration() < duration))
        {
            patient = member;
            left = absorb->GetAmount();
            duration = aura->GetDuration();
        }
    }

    auto* power = boss->GetAura(ids.Power, boss->GetGUID());
    bool purge = power && power->GetStackAmount() && power->GetSpellInfo()->Dispel == DISPEL_MAGIC;
    if (!patient && !purge)
        return {};
    unsigned incoming = 0;
    for (auto const& row : team->Members)
    {
        auto* spell = row.Actor->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        if (!spell || spell->getState() != SPELL_STATE_PREPARING || spell->GetCaster() != row.Actor)
            continue;
        auto* info = spell->GetSpellInfo();
        if (spell->m_targets.GetUnitTarget() == boss &&
            (info->HasEffect(SPELL_EFFECT_STEAL_BENEFICIAL_BUFF) || info->HasEffect(SPELL_EFFECT_DISPEL)))
            purge = false;
        if (patient && spell->m_targets.GetUnitTarget() == patient && spell->GetCastTimeRemaining() > 0 &&
            spell->GetCastTimeRemaining() < duration && incoming < static_cast<unsigned>(left))
            incoming += std::min(static_cast<unsigned>(left) - incoming, DirectEstimate(*row.Actor, *patient, *info));
    }
    auto guid = self->GetGUID().GetRawValue();
    if (patient && PlayerbotAI::IsHeal(self) && incoming < static_cast<unsigned>(left))
    {
        // Elect one additional ready healer on each observation. Already
        // preparing casts (including human ones) count until they resolve.
        Tocr::Cure best;
        bool reserved = false;
        for (auto const& row : team->Members)
        {
            auto* healer = row.Actor;
            if (!healer->IsAlive() || !PlayerbotAI::IsHeal(healer) || FlameCarrier(*healer, *boss) || Kissed(*healer) ||
                healer->isMoving() || !healer->IsValidAssistTarget(patient))
                continue;
            auto* other = DemonVolunteer(*healer, *boss);
            if (!other)
                continue;
            Tocr::Cure candidate;
            for (auto root : {635u, 19750u, 2061u, 2060u, 331u, 8004u, 5185u, 50464u})
            {
                auto* info = DemonSpell(*other, *patient, root);
                if (!info || !info->HasEffect(SPELL_EFFECT_HEAL))
                    continue;
                auto budget = PlayerbotPve::ForecastAvailableSupportBudget(*healer, info->Id);
                if (!budget)
                    continue;
                Tocr::Cure option{healer->GetGUID().GetRawValue(), info->Id, budget->CastOccupancy,
                                  DirectEstimate(*healer, *patient, *info)};
                if (Tocr::NeedsCure(left, duration, incoming, option) &&
                    Tocr::FasterCure(option, candidate, left - incoming))
                    candidate = option;
            }
            if (!candidate.Guid)
                continue;
            if (urgentTank && !reserved)
            {
                reserved = true;
                continue;
            }
            if (Tocr::FasterCure(candidate, best, left - incoming))
                best = candidate;
        }
        if (best.Guid == guid)
            return {patient, best.Spell};
    }
    if (!purge)
        return {};
    Tocr::Purger chosen;
    for (auto const& row : team->Members)
    {
        auto* actor = row.Actor;
        if (!actor->IsAlive())
            continue;
        bool healer = PlayerbotAI::IsHeal(actor);
        if (healer && (urgentTank || patient))
            continue;
        auto* other = DemonVolunteer(*actor, *boss);
        if (!other)
            continue;
        for (auto root : {30449u, 370u, 527u})
        {
            auto* info = DemonSpell(*other, *boss, root);
            if (!info || !PlayerbotPve::ForecastAvailableSupportBudget(*actor, info->Id))
                continue;
            Tocr::Purger option{actor->GetGUID().GetRawValue(), info->Id, healer};
            if (Tocr::PreferredPurger(option, chosen))
                chosen = option;
        }
    }
    return chosen.Guid == guid ? DemonCast{boss, chosen.Spell} : DemonCast{};
}

bool TrialTargetOrders(PlayerbotAI& ai);

bool DemonPickupPending(EncounterHelpers::NativeTankSource const& team, Creature& add)
{
    for (auto const& row : team.Members)
    {
        auto* cast = row.Actor->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        if (!cast || cast->GetCaster() != row.Actor || !row.Actor->IsAlive())
            continue;
        auto const* info = cast->GetSpellInfo();
        auto* target = cast->m_targets.GetUnitTarget();
        // Direct class taunts use ATTACK_ME. Righteous Defense (31789)
        // instead targets the friendly player the add is currently hitting.
        if (info && target &&
            Tocr::DemonIntervention(cast->getState() != SPELL_STATE_FINISHED, info->HasEffect(SPELL_EFFECT_ATTACK_ME),
                                    target == &add, info->Id == 31789, target == add.GetVictim()))
            return true;
    }
    return false;
}

uint32 DemonPickupSpell(Player* actor, Creature& add, Creature& boss)
{
    if (!actor || !EncounterHelpers::IsFreeEncounterTank(actor) || boss.GetVictim() == actor ||
        PlayerbotAI::IsHeal(actor) || FlameCarrier(*actor, boss) || !actor->IsValidAttackTarget(&add) ||
        !actor->IsWithinLOSInMap(&add))
        return 0;
    auto* volunteer = DemonVolunteer(*actor, boss);
    if (!volunteer || TrialTargetOrders(*volunteer))
        return 0;
    auto id = EncounterHelpers::EncounterTauntSpell(*actor);
    auto const* info = id ? sSpellMgr->GetSpellInfo(id) : nullptr;
    if (!info || !info->HasEffect(SPELL_EFFECT_ATTACK_ME) || !actor->HasActiveSpell(id) ||
        !actor->GetSpellHistory()->IsReady(info) || actor->GetSpellHistory()->HasGlobalCooldown(info) ||
        !actor->IsWithinDistInMap(&add, info->GetMaxRange(false)) ||
        static_cast<Unit&>(add).IsImmunedToSpell(info, actor) ||
        !PlayerbotPve::ForecastAvailableSupportBudget(*actor, id) ||
        !PlayerbotPve::SupportExecutionPolicy::AllowSpell(*volunteer, id, &add))
        return 0;
    return id;
}

// instance_trial_of_the_crusader.cpp registers 34826 / 34815 with
// DATA_JARAXXUS even though the spawner can disappear before its adds.
WormOrder DemonAdd(PlayerbotAI* ai)
{
    auto* boss = Jaraxxus(ai);
    if (!boss)
        return {};
    auto* bot = ai->GetBot();
    if (PlayerbotAI::IsHeal(bot) || bot->IsCrowdControlled() || FlameCarrier(*bot, *boss) || TrialTargetOrders(*ai))
        return {};
    auto team = EncounterHelpers::CurrentNativeTankSource(bot);
    if (!team || team->Main.IsEmpty() || team->Main == bot->GetGUID() || boss->GetVictim() == bot ||
        team->Members.size() > (boss->GetMap()->Is25ManRaid() ? 25u : 10u))
        return {};
    auto tank = PlayerbotAI::IsTank(bot);
    auto slot = team->AssistIndex(bot, true);
    if (tank &&
        (slot < 0 || slot > 1 || !EncounterHelpers::IsFreeEncounterTank(bot) || bot->IsNonMeleeSpellCast(false)))
        return {};
    std::array<Player*, 2> assistants{};
    if (tank)
        for (auto const& member : team->Members)
        {
            auto index = team->AssistIndex(member.Actor, true);
            if (index >= 0 && index < 2)
                assistants[index] = member.Actor;
        }
    WormOrder best;
    unsigned priority = 0;
    for (auto id : {34825u, 34813u, 34826u, 34815u})
    {
        bool spawner = id == 34825 || id == 34813;
        if (spawner && (tank || !boss->GetMap()->IsHeroic()))
            continue;
        std::list<Creature*> entries;
        bot->GetCreatureListWithEntryInGrid(entries, id, 40.0f);
        for (auto* add : entries)
        {
            if (!add || add->GetEntry() != id || !add->IsInWorld() || add->IsDuringRemoveFromWorld() ||
                add->FindMap() != boss->FindMap() || !add->IsAlive() || !add->InSamePhase(bot) ||
                !add->ToTempSummon() || !add->isTargetableForAttack() || add->HasBreakableByDamageCrowdControlAura() ||
                !bot->IsValidAttackTarget(add) || !bot->IsWithinLOSInMap(add))
                continue;
            bool controlled = false;
            if (spawner)
            {
                if (add->ToTempSummon()->GetSummonerGUID() != boss->GetGUID())
                    continue;
            }
            else
            {
                auto* victim = add->GetVictim() ? add->GetVictim()->ToPlayer() : nullptr;
                if (!victim || victim->GetGroup() != bot->GetGroup() || !victim->IsAlive() ||
                    !add->IsInCombatWith(victim) || add->IsInEvadeMode() ||
                    add->GetScriptName() != (id == 34826 ? "npc_mistress_of_pain" : "npc_fel_infernal") ||
                    add->GetThreatMgr().GetLastVictim() != victim || add->GetThreatMgr().GetFixateTarget())
                    continue;
                controlled = victim->GetGUID() == team->Main || PlayerbotAI::IsTank(victim);
            }
            bool const holding = add->GetVictim() == bot;
            auto rank = Tocr::AddPriority(id, boss->GetMap()->IsHeroic(), tank, controlled, holding);
            if (!rank || (best.Enemy &&
                          (rank > priority ||
                           (rank == priority && add->GetGUID().GetRawValue() >= best.Enemy->GetGUID().GetRawValue()))))
                continue;
            uint32 taunt = 0;
            if (tank && !holding)
            {
                if (add->HasAuraType(SPELL_AURA_MOD_TAUNT) || add->HasAura(66493))
                    continue;
                std::array<uint32, 2> spells{DemonPickupSpell(assistants[0], *add, *boss),
                                             DemonPickupSpell(assistants[1], *add, *boss)};
                int owner =
                    Tocr::DemonPickupSlot(id, {spells[0] != 0, spells[1] != 0}, DemonPickupPending(*team, *add));
                if (owner < 0 || slot != owner || assistants[owner] != bot)
                    continue;
                taunt = spells[owner];
            }
            priority = rank;
            best = {add, taunt};
        }
    }
    return best;
}

std::list<Creature*> FlamePatches(Player& player, float radius)
{
    std::list<Creature*> patches;
    player.GetCreatureListWithEntryInGrid(patches, 34784, radius);
    patches.remove_if(
        [&](Creature* flame)
        {
            return !flame || !flame->IsInWorld() || !flame->IsAlive() || flame->IsDuringRemoveFromWorld() ||
                   flame->FindMap() != player.FindMap() || !flame->InSamePhase(&player) || !flame->HasAura(66201) ||
                   flame->GetExactDist2d(&player) > radius;
        });
    return patches;
}

Creature* FireDanger(PlayerbotAI* ai)
{
    auto* boss = Jaraxxus(ai);
    auto* player = ai->GetBot();
    if (!boss || !TrialMovementAllowed(ai) || player->IsCrowdControlled() || player->IsFalling() ||
        player->HasUnitState(UNIT_STATE_NOT_MOVE) || player->GetTransport() ||
        std::abs(player->GetPositionZ() - Tocr::CenterZ) > 5)
        return nullptr;
    return FlameCarrier(*player, *boss) || !FlamePatches(*player, 4.0f).empty() ? boss : nullptr;
}
// instance_trial_of_the_crusader.cpp releases 6/10 map summons and
// turns on BOSS_FACTION_CHAMPIONS=2. JustEngagedWith places each in
// combat with the zone. Observe those exact native references only.
struct TrialOpponent
{
    Creature* Enemy;
    Tocr::EnemyChampion Data;
};

bool TrialControl(SpellInfo const& info)
{
    return info.HasAura(SPELL_AURA_MOD_CONFUSE) || info.HasAura(SPELL_AURA_MOD_FEAR) ||
           info.HasAura(SPELL_AURA_TRANSFORM) || info.HasAura(SPELL_AURA_MOD_STUN) ||
           info.HasAura(SPELL_AURA_MOD_ROOT) || info.HasAura(SPELL_AURA_MOD_PACIFY_SILENCE);
}

bool IncomingControl(Player& member, Creature& enemy)
{
    auto* spell = member.GetCurrentSpell(CURRENT_GENERIC_SPELL);
    return spell && spell->GetCaster() == &member && spell->getState() == SPELL_STATE_PREPARING &&
           spell->m_targets.GetUnitTarget() == &enemy && TrialControl(*spell->GetSpellInfo());
}

bool ProtectedChampion(Creature& enemy)
{
    return enemy.HasBreakableByDamageCrowdControlAura() || enemy.HasAura(33786) || enemy.HasAura(51514) ||
           enemy.HasAura(65802) || enemy.HasAura(66010) || enemy.HasAura(66009);
}

bool TrialTargetOrders(PlayerbotAI& ai)
{
    auto* ctx = ai.GetAiObjectContext();
    return !ctx->GetValue<GuidVector>("prioritized targets")->Get().empty() ||
           ctx->GetValue<Unit*>("rti target")->Get();
}

std::vector<TrialOpponent> Opponents(Player& player, std::vector<Player*> const& party)
{
    std::vector<TrialOpponent> result;
    auto const& sources = player.GetThreatMgr().GetThreatenedByMeList();
    if (sources.size() > 64)
        return {};
    for (auto const& [guid, ref] : sources)
    {
        auto* enemy = ref ? ref->GetOwner() : nullptr;
        if (!enemy || enemy->GetGUID() != guid || ref->GetVictim() != &player || !enemy->IsInWorld() ||
            enemy->IsDuringRemoveFromWorld() || !enemy->IsAlive() || enemy->FindMap() != player.FindMap() ||
            !enemy->InSamePhase(&player) || !enemy->IsAIEnabled || !enemy->AI() || !enemy->ToTempSummon() ||
            enemy->IsInEvadeMode() || !enemy->HasReactState(REACT_AGGRESSIVE) || !enemy->IsInCombatWith(&player) ||
            enemy->IsControlledByPlayer())
            continue;
        auto role = Tocr::ChampionType(enemy->GetEntry(), enemy->GetScriptName());
        if (role == Tocr::ChampionRole::Unknown)
            continue;
        Tocr::EnemyChampion row;
        row.Role = role;
        row.Guid = guid.GetRawValue();
        row.Health = static_cast<unsigned>(enemy->GetHealthPct());
        row.Protected =
            ProtectedChampion(*enemy) || !enemy->isTargetableForAttack() || !player.IsValidAttackTarget(enemy);
        row.Busy = enemy->IsCrowdControlled() || enemy->HasFearAura() || enemy->isFrozen();
        row.Damaged = !enemy->getAttackers().empty() || enemy->HasAuraType(SPELL_AURA_PERIODIC_DAMAGE) ||
                      enemy->HasAuraType(SPELL_AURA_PERIODIC_DAMAGE_PERCENT) ||
                      enemy->HasAuraType(SPELL_AURA_PERIODIC_LEECH);
        for (auto* member : party)
        {
            if (!member->IsAlive())
                continue;
            if (member->GetVictim() == enemy && member->GetSession() &&
                member->GetSession()->GetSessionOrigin() != SessionOrigin::Headless)
                ++row.Players;
            // RecalculateThreat changes victims every 8750..9250 ms.
            // Use the current threatened healer, never a permanent tank slot.
            if (enemy->GetVictim() == member && PlayerbotAI::IsHeal(member))
                row.HealerHealth = static_cast<unsigned>(member->GetHealthPct());
            if (IncomingControl(*member, *enemy))
                row.Protected = true;
            auto* cast = member->GetCurrentSpell(CURRENT_GENERIC_SPELL);
            if (cast && cast->getState() == SPELL_STATE_PREPARING && cast->m_targets.GetUnitTarget() == enemy &&
                !cast->GetSpellInfo()->IsPositive())
                row.Damaged = true;
        }
        result.push_back({enemy, row});
    }
    if (result.size() > (player.GetMap()->Is25ManRaid() ? 10u : 6u))
        return {};
    return result;
}

DemonCast ChampionControl(PlayerbotAI* ai, std::vector<TrialOpponent>& enemies, std::vector<Player*> const& party,
                          std::uint64_t focus)
{
    auto* bot = ai->GetBot();
    if (PlayerbotAI::IsHeal(bot) || bot->IsNonMeleeSpellCast(false))
        return {};
    std::sort(enemies.begin(), enemies.end(),
              [&](auto const& a, auto const& b)
              {
                  auto x = Tocr::PeelPriority(a.Data, focus), y = Tocr::PeelPriority(b.Data, focus);
                  if (x != y)
                      return x < y;
                  return a.Data.HealerHealth != b.Data.HealerHealth ? a.Data.HealerHealth < b.Data.HealerHealth
                                                                    : a.Data.Guid < b.Data.Guid;
              });
    std::vector<std::uint64_t> assigned;
    for (auto const& row : enemies)
    {
        if (!Tocr::PeelPriority(row.Data, focus))
            continue;
        auto* enemy = row.Enemy;
        Tocr::Controller best;
        for (auto* actor : party)
        {
            auto guid = actor->GetGUID().GetRawValue();
            if (!actor->IsAlive() || !actor->GetSession() ||
                actor->GetSession()->GetSessionOrigin() != SessionOrigin::Headless || actor->IsCrowdControlled() ||
                PlayerbotAI::IsHeal(actor) || actor->IsNonMeleeSpellCast(false) ||
                std::find(assigned.begin(), assigned.end(), guid) != assigned.end() || !actor->IsInCombatWith(enemy) ||
                !actor->IsValidAttackTarget(enemy))
                continue;
            auto* other = sPlayerbotsMgr.GetLifecycleAI(actor);
            if (!other || !TrialInstance(other, 2) || TrialTargetOrders(*other))
                continue;
            // Single-target only. Hammer can protect a healer under
            // ongoing damage. Do not sheep, blind or hex through DoTs.
            for (auto root : {853u, 2094u, 20066u, 51514u, 118u, 33786u})
            {
                if (row.Data.Damaged && root != 853)
                    continue;
                auto* info = DemonSpell(*other, *enemy, root);
                if (!info || !info->CheckTargetCreatureType(enemy) || !TrialControl(*info) ||
                    info->CheckTarget(actor, enemy, false) != SPELL_CAST_OK ||
                    !info->Effects[EFFECT_0].IsEffect(SPELL_EFFECT_APPLY_AURA) ||
                    enemy->IsImmunedToSpellEffect(info, EFFECT_0, actor))
                    continue;
                // Don't replace another active single-target CC from this caster.
                bool occupied = false;
                for (auto const& held : enemies)
                    if (held.Enemy->HasAura(info->Id, actor->GetGUID()))
                        occupied = true;
                if (occupied)
                    continue;
                auto budget = PlayerbotPve::ForecastAvailableSupportBudget(*actor, info->Id);
                if (!budget || (budget->CastOccupancy > 1 && actor->isMoving()))
                    continue;
                Tocr::Controller option{guid, info->Id, budget->CastOccupancy, root == 853};
                if (Tocr::PreferControl(row.Data, option, best))
                    best = option;
            }
        }
        if (best.Guid == bot->GetGUID().GetRawValue())
            return {enemy, best.Spell};
        if (best.Guid)
            assigned.push_back(best.Guid);
    }
    return {};
}

DemonCast ChampionKick(PlayerbotAI* ai, std::vector<TrialOpponent>& enemies)
{
    auto difficulty = ai->GetBot()->GetMap()->GetDifficulty();
    auto remaining = [difficulty](TrialOpponent const& row)
    {
        auto* spell = row.Enemy->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        return spell && Tocr::ChampionHeal(spell->GetSpellInfo()->Id, difficulty) ? spell->GetCastTimeRemaining() : 0;
    };
    std::sort(enemies.begin(), enemies.end(), [&](auto const& a, auto const& b)
              { return remaining(a) != remaining(b) ? remaining(a) < remaining(b) : a.Data.Guid < b.Data.Guid; });
    for (auto const& row : enemies)
        if (!row.Data.Protected && row.Data.Role == Tocr::ChampionRole::Heal && remaining(row) > 0)
            if (auto cast = TrialKick(ai, row.Enemy); cast.Target)
                return cast;
    for (auto const& row : enemies)
    {
        auto* spell = row.Enemy->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        if (!spell || row.Data.Protected || row.Enemy->GetScriptName() != "npc_toc_warlock" ||
            spell->GetSpellInfo()->Id != Tocr::Affliction[difficulty])
            continue;
        auto* victim = spell->m_targets.GetUnitTarget();
        if (victim && victim->IsPlayer() && victim->ToPlayer()->GetGroup() == ai->GetBot()->GetGroup() &&
            PlayerbotAI::IsHeal(victim->ToPlayer()))
            if (auto cast = TrialKick(ai, row.Enemy); cast.Target)
                return cast;
    }
    return {};
}

struct ChampionOrder
{
    DemonCast Choice;
    bool Stop = false;
};

ChampionOrder ChampionDecision(PlayerbotAI* ai, ChampionTask job)
{
    if (!TrialInstance(ai, 2))
        return {};
    auto* bot = ai->GetBot();
    if (bot->IsCrowdControlled() || TrialTargetOrders(*ai))
        return {};
    auto party = EncounterHelpers::ObserveCurrentMapParty(bot, bot->GetMap()->Is25ManRaid() ? 25 : 10);
    if (!party)
        return {};
    auto enemies = Opponents(*bot, *party);
    if (job == ChampionTask::Kick)
        return {ChampionKick(ai, enemies)};
    Tocr::EnemyChampion best;
    Creature* selected = nullptr;
    bool release = false;
    for (auto const& row : enemies)
    {
        if (row.Enemy == bot->GetVictim() && row.Data.Protected)
            release = true;
        if (Tocr::PreferFocus(row.Data, best))
        {
            best = row.Data;
            selected = row.Enemy;
        }
    }
    if (job == ChampionTask::Peel)
        return selected ? ChampionOrder{ChampionControl(ai, enemies, *party, best.Guid)} : ChampionOrder{};
    auto* current = ai->GetAiObjectContext()->GetValue<Unit*>("current target")->Get();
    if (selected && !PlayerbotAI::IsHeal(bot) && (selected != current || release) &&
        bot->IsWithinDistInMap(selected, 60.0f) && bot->IsWithinLOSInMap(selected))
        return {{selected, 0}, release};
    return {{}, release};
}

// Generic actions share the native CC evidence. Stop harmful cleave
// while an ally holds a champion, but never block helpful raid actions.
bool ChampionConflict(PlayerbotAI* ai, Action* action)
{
    if (dynamic_cast<TocrChampionAction*>(action) || !TrialInstance(ai, 2) || TrialTargetOrders(*ai))
        return false;
    auto* spell = dynamic_cast<CastSpellAction*>(action);
    auto* attack = dynamic_cast<AttackAction*>(action);
    if (!spell && !attack)
        return false;
    auto const* info = spell ? sSpellMgr->GetSpellInfo(spell->GetSupportSpellId()) : nullptr;
    if (spell && !info)
        return false;
    auto* player = ai->GetBot();
    if (info && info->HasEffect(SPELL_EFFECT_DISPEL))
    {
        auto* recipient = action->GetTarget();
        auto mode = player->GetMap()->GetDifficulty();
        if (recipient && recipient->IsPlayer() && recipient->GetMap() == player->GetMap())
        {
            auto* aura = recipient->GetAura(Tocr::Affliction[mode]);
            if (aura)
                for (auto const& effect : info->GetEffects())
                    if (effect.Effect == SPELL_EFFECT_DISPEL &&
                        Tocr::Backlash(recipient->ToPlayer()->GetGroup() == player->GetGroup(),
                                       effect.MiscValue == DISPEL_MAGIC || effect.MiscValue == DISPEL_ALL,
                                       aura->GetId(), mode))
                        return true;
        }
    }
    if (info && info->IsPositive())
        return false;
    auto* target = action->GetTarget();
    bool area = info && (info->IsAffectingArea() || info->IsTargetingArea());
    auto const& sources = player->GetThreatMgr().GetThreatenedByMeList();
    if (sources.size() > 64)
        return false;
    for (auto const& [guid, ref] : sources)
    {
        auto* enemy = ref ? ref->GetOwner() : nullptr;
        if (!enemy || (!area && target != enemy) || enemy->GetGUID() != guid || !enemy->IsInWorld() ||
            enemy->IsDuringRemoveFromWorld() || enemy->FindMap() != player->FindMap() || !enemy->IsAlive() ||
            Tocr::ChampionType(enemy->GetEntry(), enemy->GetScriptName()) == Tocr::ChampionRole::Unknown)
            continue;
        if (ProtectedChampion(*enemy))
            return true;
        if (target == enemy && info && TrialControl(*info) && !info->HasEffect(SPELL_EFFECT_SCHOOL_DAMAGE))
            return true;
    }
    return false;
}

struct TrialOrder
{
    DemonCast Cast;
    bool Travel = false;
};

bool TrialMoving(PlayerbotAI* ai)
{
    auto* player = ai->GetBot();
    return TrialMovementAllowed(ai) && !player->IsCrowdControlled() && !player->IsFalling() &&
           !player->HasUnitState(UNIT_STATE_NOT_MOVE) && !player->GetTransport();
}

using Tocr::Colour;

// trial_of_the_crusader.h DATA_LIGHTBANE=11 and DATA_DARKBANE=12.
// EVENT_SCENE_304 sets IN_PROGRESS 3250 ms before the pair is released.
Creature* Twin(InstanceScript& instance, Player& player, bool light)
{
    auto* boss = instance.GetCreature(light ? 11 : 12);
    if (!boss || !boss->IsInWorld() || boss->IsDuringRemoveFromWorld() || boss->FindMap() != player.FindMap() ||
        !boss->InSamePhase(&player) || !boss->IsAlive() || boss->IsInEvadeMode() || !boss->AI() || !boss->IsAIEnabled ||
        !boss->HasReactState(REACT_AGGRESSIVE) || !boss->isTargetableForAttack() || !boss->IsInCombatWith(&player) ||
        !player.IsValidAttackTarget(boss) || boss->GetEntry() != (light ? 34497u : 34496u) ||
        boss->GetScriptName() != (light ? "boss_fjola" : "boss_eydis"))
        return nullptr;
    return boss;
}

bool TrialCasting(Creature& actor, uint32 root)
{
    auto* active = actor.GetCurrentSpell(CURRENT_GENERIC_SPELL);
    return active && active->GetCaster() == &actor && active->GetCastTimeRemaining() > 0 &&
           active->GetSpellInfo()->Id == sSpellMgr->GetSpellIdForDifficulty(root, &actor);
}

bool TrialAura(Unit& actor, uint32 root) { return actor.HasAura(sSpellMgr->GetSpellIdForDifficulty(root, &actor)); }

// db_world/2026_11_21_03.sql replaces old gossip with exactly one
// self-targeted spellclick per essence. No equivalent direct cast.
bool TwinClickData(Creature& essence)
{
    auto [first, last] = sObjectMgr->GetSpellClickInfoMapBounds(essence.GetEntry());
    if (first == last)
        return false;
    auto const& click = first->second;
    return ++first == last && Tocr::EssenceRecord(essence.GetEntry(), click.spellId, click.castFlags, click.userType) &&
           sSpellMgr->GetSpellInfo(click.spellId);
}

bool TwinClickReady(Player& player, Creature& essence)
{
    return player.GetExactDist(&essence) <= 4 && player.IsWithinLOSInMap(&essence) &&
           player.GetNPCIfCanInteractWith(essence.GetGUID(), UNIT_NPC_FLAG_SPELLCLICK) == &essence &&
           player.CanSeeSpellClickOn(&essence) && TwinClickData(essence);
}

TrialOrder EssenceOrder(PlayerbotAI* ai, Creature& owner, Tocr::TwinState const& state)
{
    auto* player = ai->GetBot();
    bool light = owner.GetEntry() == 34497;
    if ((light ? Colour::Light : Colour::Dark) == state.Essence)
        return {};
    std::list<Creature*> entries;
    owner.GetCreatureListWithEntryInGrid(entries, light ? 34568 : 34567, 120.0f);
    Creature* nearest = nullptr;
    for (auto* essence : entries)
    {
        if (!essence || !essence->IsInWorld() || essence->IsDuringRemoveFromWorld() || !essence->IsAlive() ||
            essence->FindMap() != player->FindMap() || !essence->InSamePhase(player) || !essence->ToTempSummon() ||
            essence->ToTempSummon()->GetSummonerGUID() != owner.GetGUID() ||
            !essence->HasNpcFlag(UNIT_NPC_FLAG_SPELLCLICK) || !TwinClickData(*essence) ||
            !player->CanSeeSpellClickOn(essence))
            continue;
        if (TwinClickReady(*player, *essence))
            return {{essence, 0}};
        if (!nearest || player->GetExactDist(essence) < player->GetExactDist(nearest))
            nearest = essence;
    }
    if (!nearest || !TrialMoving(ai) || !Tocr::MayLeavePosition(state))
        return {};
    return {{nearest, 0}, true};
}

// trial_of_the_crusader.h DATA_ANUBARAK=14. The boss remains the
// encounter anchor through submerge, never a valid target then.
Creature* Anub(PlayerbotAI* ai)
{
    auto* instance = TrialInstance(ai, 4);
    auto* boss = instance ? instance->GetCreature(14) : nullptr;
    auto* player = ai->GetBot();
    if (!boss || !boss->IsInWorld() || boss->IsDuringRemoveFromWorld() || !boss->IsAlive() ||
        boss->FindMap() != player->FindMap() || !boss->InSamePhase(player) || !boss->IsAIEnabled || !boss->AI() ||
        boss->IsInEvadeMode() || boss->GetEntry() != 34564 || boss->GetScriptName() != "boss_anubarak_trial" ||
        !boss->IsInCombatWith(player))
        return nullptr;
    return boss;
}

bool AnubLocal(Creature* npc, Creature& boss)
{
    return npc && npc->IsInWorld() && !npc->IsDuringRemoveFromWorld() && npc->IsAlive() &&
           npc->FindMap() == boss.FindMap() && npc->InSamePhase(&boss) && npc->ToTempSummon() && npc->IsAIEnabled &&
           npc->AI() && !npc->IsInEvadeMode();
}

// NPC_FROST_SPHERE remains alive in flight, on the ground and during
// the 1500 ms despawn. Only Land creates the 66193 persistent area.
struct AnubIce
{
    std::vector<Creature*> Air;
    std::vector<Creature*> Ground;
    bool Falling = false;
};

AnubIce IceState(Creature& boss)
{
    std::list<Creature*> nearby;
    boss.GetCreatureListWithEntryInGrid(nearby, 34606, 180.0f);
    AnubIce ice;
    for (auto* sphere : nearby)
    {
        if (!AnubLocal(sphere, boss) || sphere->ToTempSummon()->GetSummonerGUID() != boss.GetGUID() ||
            sphere->GetScriptName() != "npc_frost_sphere")
            continue;
        if (sphere->HasAura(67539) && sphere->isTargetableForAttack())
        {
            ice.Air.push_back(sphere);
            continue;
        }
        if (!sphere->HasAura(66185))
        {
            ice.Falling = true;
            continue;
        }
        auto* patch = sphere->GetDynObject(sSpellMgr->GetSpellIdForDifficulty(66193, sphere));
        if (patch && patch->IsInWorld() && patch->FindMap() == boss.FindMap() &&
            patch->GetCasterGUID() == sphere->GetGUID() && patch->GetDuration() > 0 && patch->GetRadius() >= 5.9f &&
            patch->GetExactDist(sphere) < 1.0f && sphere->HasAura(65882))
            ice.Ground.push_back(sphere);
    }
    auto byGuid = [](auto* a, auto* b) { return a->GetGUID().GetRawValue() < b->GetGUID().GetRawValue(); };
    std::sort(ice.Ground.begin(), ice.Ground.end(), byGuid);
    std::sort(ice.Air.begin(), ice.Air.end(), byGuid);
    return ice;
}

Creature* Pursuit(Player& player, Creature& boss)
{
    if (!boss.HasAura(65981))
        return nullptr;
    std::list<Creature*> spikes;
    boss.GetCreatureListWithEntryInGrid(spikes, 34660, 180.0f);
    for (auto* spike : spikes)
    {
        if (!AnubLocal(spike, boss) || spike->ToTempSummon()->GetSummonerGUID() != boss.GetGUID() ||
            spike->GetScriptName() != "npc_anubarak_spike" || !spike->HasAura(65921))
            continue;
        auto* marked = spike->GetVictim() ? spike->GetVictim()->ToPlayer() : nullptr;
        if (marked && marked->IsAlive() && marked->GetGroup() == player.GetGroup() &&
            marked->HasAura(67574, spike->GetGUID()))
            return spike;
    }
    return nullptr;
}

bool InSpikeLane(Player& player, Creature& spike)
{
    auto* victim = spike.GetVictim();
    if (!victim)
        return false;
    auto x = player.GetPositionX(), y = player.GetPositionY();
    return victim == &player || Tocr::PoolSegment(spike.GetPositionX() - x, spike.GetPositionY() - y,
                                                  victim->GetPositionX() - x, victim->GetPositionY() - y) < 8;
}

std::optional<std::array<float, 3>> AnubStep(Player& player, Creature& spike, float x, float y)
{
    float z = player.GetMap()->GetHeight(player.GetPhaseMask(), x, y, 149.0f, true, 13);
    if (!std::isfinite(z) || std::abs(z - 142.12f) > 5)
        return {};
    auto path = PlayerbotPve::ObservePveGroundPath(player, {x, y, z});
    if (!path || path->Points.empty() || path->Length > 72)
        return {};
    auto prev = path->Start;
    auto sx = spike.GetPositionX(), sy = spike.GetPositionY();
    for (auto const& p : path->Points)
    {
        if (std::abs(p[2] - 142.12f) > 5 || !Tocr::ClearFire(prev[0] - sx, prev[1] - sy, p[0] - sx, p[1] - sy, 8))
            return {};
        prev = p;
    }
    if (std::hypot(prev[0] - sx, prev[1] - sy) < 8 || std::hypot(prev[0] - x, prev[1] - y) > 1)
        return {};
    return std::array{x, y, z};
}

std::optional<std::array<float, 3>> SpikeStep(Player& player, Creature& boss, Creature& spike)
{
    auto x = player.GetPositionX(), y = player.GetPositionY(), sx = spike.GetPositionX(), sy = spike.GetPositionY();
    if (spike.GetVictim() != &player)
    {
        auto* marked = spike.GetVictim();
        if (!marked)
            return {};
        auto dx = marked->GetPositionX() - sx, dy = marked->GetPositionY() - sy;
        auto length = std::hypot(dx, dy);
        if (length < 0.5f)
            return {};
        auto side = ((y - sy) * dx - (x - sx) * dy) / length;
        auto offset = (side > 0 ? 11.0f : -11.0f) - side;
        return AnubStep(player, spike, x - dy * offset / length, y + dx * offset / length);
    }

    auto ice = IceState(boss);
    std::sort(ice.Ground.begin(), ice.Ground.end(),
              [&](auto* a, auto* b) { return a->GetExactDist2d(&player) < b->GetExactDist2d(&player); });
    for (auto* sphere : ice.Ground)
    {
        auto ix = sphere->GetPositionX(), iy = sphere->GetPositionY();
        if (Tocr::HoldsLane(sx, sy, x, y, ix, iy))
            return {};
        auto point = Tocr::BeyondIce(sx, sy, ix, iy);
        if (point)
            if (auto step = AnubStep(player, spike, (*point)[0], (*point)[1]))
                return step;
    }
    // No proven landing or clear approach: keep moving away normally.
    auto outward = std::atan2(y - sy, x - sx);
    for (auto angle : {0.0f, 0.65f, -0.65f, 1.2f, -1.2f})
        if (auto step = AnubStep(player, spike, x + 12 * std::cos(outward + angle), y + 12 * std::sin(outward + angle)))
            return step;
    return {};
}

PlayerbotAI* AnubVolunteer(Player& player, Creature& boss)
{
    if (!player.GetSession() || player.GetSession()->GetSessionOrigin() != SessionOrigin::Headless ||
        !player.IsAlive() || player.IsCrowdControlled() || player.IsNonMeleeSpellCast(false) || player.HasAura(67574))
        return nullptr;
    auto* ai = sPlayerbotsMgr.GetLifecycleAI(&player);
    return ai && Anub(ai) == &boss && !TrialTargetOrders(*ai) ? ai : nullptr;
}

// BossAI deliberately keeps spheres out of zone combat. Elect a single
// ranged bot for a normal learned damaging spell. Do not mark the sphere
// down until DamageTaken, MoveFall and Land have run on the server.
TrialOrder DropIce(PlayerbotAI* ai, Creature& boss, std::vector<Player*> const& party)
{
    auto* bot = ai->GetBot();
    if (!PlayerbotAI::IsRanged(bot) || PlayerbotAI::IsHeal(bot) || PlayerbotAI::IsTank(bot) ||
        (boss.HealthBelowPct(30) && !boss.HasAura(65981)) || TrialAura(*bot, 66118))
        return {};
    auto ice = IceState(boss);
    if (!Tocr::NeedSphere(boss.GetMap()->IsHeroic(), TrialAura(boss, 66118), ice.Falling, ice.Ground.size(),
                          boss.GetMap()->Is25ManRaid()))
        return {};
    for (auto* sphere : ice.Air)
        for (auto* member : party)
        {
            auto* active = member->GetCurrentSpell(CURRENT_GENERIC_SPELL);
            if (member->GetVictim() == sphere || (active && active->m_targets.GetUnitTarget() == sphere))
                return {};
        }

    Player* shooter = nullptr;
    DemonCast chosen;
    float best = 0;
    for (auto* actor : party)
    {
        if (!actor->IsAlive() || !PlayerbotAI::IsRanged(actor) || PlayerbotAI::IsHeal(actor) ||
            PlayerbotAI::IsTank(actor))
            continue;
        auto* other = AnubVolunteer(*actor, boss);
        if (!other)
            continue;
        for (auto* sphere : ice.Air)
        {
            auto distance = sphere->GetExactDist2d(&boss);
            if (!actor->IsValidAttackTarget(sphere) ||
                (shooter && (distance > best ||
                             (distance == best && actor->GetGUID().GetRawValue() >= shooter->GetGUID().GetRawValue()))))
                continue;
            for (auto root : {2136u, 3044u, 8042u, 8921u, 403u, 686u, 5176u, 585u})
            {
                auto* info = DemonSpell(*other, *sphere, root);
                if (!info || !info->HasEffect(SPELL_EFFECT_SCHOOL_DAMAGE) || info->IsAffectingArea() ||
                    info->CheckTarget(actor, sphere, false) != SPELL_CAST_OK)
                    continue;
                auto budget = PlayerbotPve::ForecastAvailableSupportBudget(*actor, info->Id);
                if (!budget || (actor->isMoving() && budget->CastOccupancy > 1))
                    continue;
                shooter = actor;
                chosen = {sphere, info->Id};
                best = distance;
                break;
            }
        }
    }
    return shooter == bot ? TrialOrder{chosen} : TrialOrder{};
}

struct ColdTarget
{
    Player* Patient;
    unsigned Missing;
    int Deadline;
};

TrialOrder HealCold(PlayerbotAI* ai, Creature& boss, std::vector<Player*> const& party)
{
    if (!PlayerbotAI::IsHeal(ai->GetBot()))
        return {};
    std::vector<ColdTarget> patients;
    bool urgent = false;
    for (auto* member : party)
    {
        if (!member->IsAlive())
            continue;
        if (PlayerbotAI::IsTank(member) && member->HealthBelowPct(40))
            urgent = true;
        auto* aura = member->GetAura(sSpellMgr->GetSpellIdForDifficulty(66013, &boss), boss.GetGUID());
        auto* frost = aura ? aura->GetEffect(EFFECT_0) : nullptr;
        if (!frost || frost->GetAmplitude() != 3000)
            continue;
        auto* swarm = member->GetAura(sSpellMgr->GetSpellIdForDifficulty(66118, &boss), boss.GetGUID());
        auto* drain = swarm ? swarm->GetEffect(EFFECT_0) : nullptr;
        if (swarm && (!drain || drain->GetAmplitude() != 1000))
            continue;
        auto next = frost->GetPeriodicTimer();
        auto need = Tocr::ColdNeed(member->GetHealth(), frost->GetAmount(), next, aura->GetDuration(),
                                   drain ? drain->GetAmount() : 0, drain ? drain->GetPeriodicTimer() : 0);
        if (!need)
            continue;
        for (auto* ally : party)
        {
            auto* cast = ally->GetCurrentSpell(CURRENT_GENERIC_SPELL);
            if (cast && cast->GetCaster() == ally && cast->getState() == SPELL_STATE_PREPARING &&
                cast->m_targets.GetUnitTarget() == member && cast->GetCastTimeRemaining() > 0 &&
                cast->GetCastTimeRemaining() < next)
                need -= std::min(need, DirectEstimate(*ally, *member, *cast->GetSpellInfo()));
        }
        if (need)
            patients.push_back({member, need, next});
    }
    std::sort(patients.begin(), patients.end(),
              [](auto const& a, auto const& b)
              {
                  if (a.Deadline != b.Deadline)
                      return a.Deadline < b.Deadline;
                  if (a.Missing != b.Missing)
                      return a.Missing > b.Missing;
                  return a.Patient->GetGUID().GetRawValue() < b.Patient->GetGUID().GetRawValue();
              });
    std::vector<std::uint64_t> assigned;
    for (auto const& row : patients)
    {
        Tocr::Cure best;
        for (auto* actor : party)
        {
            auto guid = actor->GetGUID().GetRawValue();
            if (!actor->IsAlive() || !PlayerbotAI::IsHeal(actor) || !actor->IsValidAssistTarget(row.Patient) ||
                std::find(assigned.begin(), assigned.end(), guid) != assigned.end())
                continue;
            auto* other = AnubVolunteer(*actor, boss);
            if (!other)
                continue;
            for (auto root : {19750u, 635u, 2061u, 2060u, 8004u, 331u, 50464u, 5185u})
            {
                auto* info = DemonSpell(*other, *row.Patient, root);
                if (!info || !info->HasEffect(SPELL_EFFECT_HEAL))
                    continue;
                auto budget = PlayerbotPve::ForecastAvailableSupportBudget(*actor, info->Id);
                if (!budget || (actor->isMoving() && budget->CastOccupancy > 1))
                    continue;
                Tocr::Cure option{guid, info->Id, budget->CastOccupancy, DirectEstimate(*actor, *row.Patient, *info)};
                if (Tocr::NeedsCure(row.Missing, row.Deadline, 0, option) &&
                    Tocr::FasterCure(option, best, row.Missing))
                    best = option;
            }
        }
        if (!best.Guid)
            continue;
        // Keep a healer free for the tank if current health is critical.
        if (urgent && !PlayerbotAI::IsTank(row.Patient))
        {
            bool spare = false;
            for (auto* actor : party)
            {
                auto guid = actor->GetGUID().GetRawValue();
                if (guid != best.Guid && actor->IsAlive() && PlayerbotAI::IsHeal(actor) &&
                    std::find(assigned.begin(), assigned.end(), guid) == assigned.end() && AnubVolunteer(*actor, boss))
                    spare = true;
            }
            if (!spare)
                continue;
        }
        if (best.Guid == ai->GetBot()->GetGUID().GetRawValue())
            return {{row.Patient, best.Spell}};
        assigned.push_back(best.Guid);
    }
    return {};
}

// The burrows summon 34607 and 34605. The pre-pull 35763
// Skittering Scarabs are not part of this roster.
std::vector<Creature*> AnubAdds(Player& player, Creature& boss)
{
    auto const& sources = player.GetThreatMgr().GetThreatenedByMeList();
    if (sources.size() > 96)
        return {};
    std::vector<Creature*> result;
    for (auto const& [guid, ref] : sources)
    {
        auto* add = ref ? ref->GetOwner() : nullptr;
        if (!AnubLocal(add, boss) || add->GetGUID() != guid || ref->GetVictim() != &player ||
            (add->GetEntry() != 34607 && add->GetEntry() != 34605) ||
            add->GetScriptName() != (add->GetEntry() == 34607 ? "npc_nerubian_burrower" : "npc_swarm_scarab") ||
            !add->IsInCombatWith(&player) || !add->isTargetableForAttack() ||
            add->HasBreakableByDamageCrowdControlAura() || !player.IsValidAttackTarget(add) || add->HasAura(68394) ||
            add->HasAura(67322))
            continue;
        result.push_back(add);
    }
    std::sort(result.begin(), result.end(),
              [](auto* a, auto* b) { return a->GetGUID().GetRawValue() < b->GetGUID().GetRawValue(); });
    return result;
}

TrialOrder BurrowOrder(PlayerbotAI* ai, Creature& boss, std::vector<Creature*> const& adds)
{
    auto* player = ai->GetBot();
    if (PlayerbotAI::IsHeal(player) || TrialTargetOrders(*ai) || player->HasAura(67574))
        return {};
    auto team = EncounterHelpers::CurrentNativeTankSource(player);
    if (!team || team->Main.IsEmpty() || team->Members.size() > (player->GetMap()->Is25ManRaid() ? 25u : 10u))
        return {};
    auto tank = [&](Unit* actor)
    {
        return actor && actor->IsPlayer() && actor->ToPlayer()->GetGroup() == player->GetGroup() &&
               (actor->GetGUID() == team->Main || PlayerbotAI::IsTank(actor->ToPlayer()));
    };
    bool underground = boss.HasAura(65981) || boss.HasAura(65982) || !boss.isTargetableForAttack();
    bool swarm = TrialAura(*player, 66118) || TrialAura(boss, 66118);
    Creature* chosen = nullptr;
    int best = 0;
    if (!underground && tank(boss.GetVictim()) && player->IsValidAttackTarget(&boss) && player->IsWithinLOSInMap(&boss))
    {
        chosen = &boss;
        best = Tocr::AnubRank(34564, false, swarm, true, false);
    }
    auto slot = team->AssistIndex(player, true);
    bool main = player->GetGUID() == team->Main || boss.GetVictim() == player;
    bool off = !main && slot >= 0 && slot < 2 && EncounterHelpers::IsFreeEncounterTank(player);
    unsigned count = 1;
    for (auto const& member : team->Members)
        if (member.Actor->IsAlive() && team->AssistIndex(member.Actor, true) == 1)
            count = 2;
    unsigned index = 0;
    Creature* held = nullptr;
    for (auto* add : adds)
    {
        auto* victim = add->GetVictim();
        bool burrower = add->GetEntry() == 34607;
        int assigned = burrower ? Tocr::BurrowerSlot(index++, count) : -1;
        if (!victim || !victim->IsPlayer() || victim->ToPlayer()->GetGroup() != player->GetGroup() ||
            add->GetThreatMgr().GetLastVictim() != victim || !player->IsWithinLOSInMap(add))
            continue;
        if (off && burrower)
        {
            if (victim == player && !held)
                held = add;
            if (assigned == slot && !tank(victim) && !add->HasAuraType(SPELL_AURA_MOD_TAUNT) &&
                !add->GetThreatMgr().GetFixateTarget())
            {
                auto id = EncounterHelpers::EncounterTauntSpell(*player);
                auto* info = id ? sSpellMgr->GetSpellInfo(id) : nullptr;
                if (info && player->HasActiveSpell(id) && player->GetSpellHistory()->IsReady(info) &&
                    !player->GetSpellHistory()->HasGlobalCooldown(info) &&
                    player->IsWithinDistInMap(add, info->GetMaxRange(false)) &&
                    !static_cast<Unit&>(*add).IsImmunedToSpell(info, player))
                    return {{add, id}};
            }
        }
        if (main && !underground)
            continue;
        auto rank =
            Tocr::AnubRank(add->GetEntry(), underground, swarm, tank(victim), PlayerbotAI::IsHeal(victim->ToPlayer()));
        if (rank && (!best || rank < best) && player->IsWithinDistInMap(add, 45.0f))
        {
            chosen = add;
            best = rank;
        }
    }
    if (held)
    {
        chosen = held;
        if (!underground && !TrialAura(*held, 66193) && TrialMoving(ai))
        {
            auto ice = IceState(boss);
            if (!ice.Ground.empty())
            {
                auto* patch = ice.Ground[static_cast<unsigned>(slot) % ice.Ground.size()];
                if (patch->GetExactDist2d(player) > 2.0f && patch->GetExactDist2d(player) < 42)
                    return {{patch, 0}, true};
            }
        }
    }
    return chosen && ai->GetAiObjectContext()->GetValue<Unit*>("current target")->Get() != chosen
               ? TrialOrder{{chosen, 0}}
               : TrialOrder{};
}

TrialOrder AnubDecision(PlayerbotAI* ai, TrialJob job)
{
    auto* boss = Anub(ai);
    auto* player = ai->GetBot();
    if (!boss || player->IsCrowdControlled())
        return {};
    if (job == TrialJob::Spike)
    {
        auto* spike = Pursuit(*player, *boss);
        return spike && TrialMoving(ai) && InSpikeLane(*player, *spike) ? TrialOrder{{spike, 0}, true} : TrialOrder{};
    }
    if (job == TrialJob::Cold || job == TrialJob::Sphere)
    {
        auto party = EncounterHelpers::ObserveCurrentMapParty(player, player->GetMap()->Is25ManRaid() ? 25 : 10);
        if (!party)
            return {};
        return job == TrialJob::Cold ? HealCold(ai, *boss, *party) : DropIce(ai, *boss, *party);
    }
    if (job == TrialJob::Strike)
    {
        if (!boss->GetMap()->IsHeroic())
            return {};
        for (auto* enemy : AnubAdds(*player, *boss))
            if (enemy->GetEntry() == 34607 && TrialCasting(*enemy, 66134))
                if (auto cast = TrialKick(ai, enemy); cast.Target)
                    return {cast};
        return {};
    }
    return BurrowOrder(ai, *boss, AnubAdds(*player, *boss));
}

std::optional<std::array<float, 3>> FrostStep(Player& player, Creature& patch)
{
    auto x = patch.GetPositionX(), y = patch.GetPositionY(), z = patch.GetPositionZ();
    auto path = PlayerbotPve::ObservePveGroundPath(player, {x, y, z});
    if (!path || path->Points.empty() || path->Length > 50)
        return {};
    for (auto const& p : path->Points)
        if (std::abs(p[2] - 142.12f) > 5)
            return {};
    auto const& end = path->Points.back();
    if (patch.GetExactDist(end[0], end[1], end[2]) > 2)
        return {};
    return std::array{x, y, z};
}
TrialOrder TrialDecision(PlayerbotAI* ai, TrialJob job)
{
    if (job == TrialJob::Spike || job == TrialJob::Strike || job == TrialJob::Sphere || job == TrialJob::Cold ||
        job == TrialJob::Burrow)
        return AnubDecision(ai, job);
    auto* instance = TrialInstance(ai, 3);
    if (!instance || ai->GetBot()->IsCrowdControlled())
        return {};
    auto* player = ai->GetBot();
    auto* light = Twin(*instance, *player, true);
    auto* dark = Twin(*instance, *player, false);
    if (!light || !dark)
        return {};
    bool lightCast = TrialCasting(*light, 65876), darkCast = TrialCasting(*dark, 65875);
    bool lightShield = TrialAura(*light, 65858), darkShield = TrialAura(*dark, 65874);
    if (job == TrialJob::Pact)
    {
        if (Tocr::PactKick(lightCast, lightShield))
            return {TrialKick(ai, light)};
        if (Tocr::PactKick(darkCast, darkShield))
            return {TrialKick(ai, dark)};
        return {};
    }
    if (TrialTargetOrders(*ai) && job == TrialJob::Twin)
        return {};
    auto main = EncounterHelpers::CurrentNativeTankSource(player);
    if (!main || main->Members.size() > (player->GetMap()->Is25ManRaid() ? 25u : 10u))
        return {};
    auto isTank = [&](Unit* actor)
    {
        return actor && actor->IsPlayer() && actor->ToPlayer()->GetGroup() == player->GetGroup() &&
               (actor->GetGUID() == main->Main || PlayerbotAI::IsTank(actor->ToPlayer()));
    };
    Colour assigned = Colour::None;
    if (isTank(player))
    {
        if (main->Main.IsEmpty() || !EncounterHelpers::IsFreeEncounterTank(player))
            return {};
        if (light->GetVictim() == player || dark->GetVictim() == player)
            assigned = light->GetVictim() == player ? Colour::Light : Colour::Dark;
        else if (main->Main == player->GetGUID())
            assigned = isTank(light->GetVictim()) ? Colour::Dark : Colour::Light;
        else if (main->AssistIndex(player, true) == 0)
            assigned =
                !isTank(light->GetVictim()) && isTank(dark->GetVictim()) && light->GetVictim() != dark->GetVictim()
                    ? Colour::Light
                    : Colour::Dark;
        else
            return {};
    }
    // NativeTankSource is GUID ordered. Alternate the initial colour
    // by role so healing and damage are both split in bot-only raids.
    unsigned index = 0;
    for (auto const& member : main->Members)
    {
        if (member.Actor == player)
            break;
        if (!isTank(member.Actor) && PlayerbotAI::IsHeal(member.Actor) == PlayerbotAI::IsHeal(player))
            ++index;
    }
    bool hasLight = TrialAura(*player, 65686), hasDark = TrialAura(*player, 65684);
    if (hasLight && hasDark)
        return {};
    Tocr::TwinState state{Tocr::ColourOf(hasLight, hasDark),
                          Tocr::ColourOf(TrialCasting(*light, 66046) || TrialAura(*light, 66046),
                                         TrialCasting(*dark, 66058) || TrialAura(*dark, 66058)),
                          Tocr::ColourOf(TrialAura(*player, 67297), TrialAura(*player, 67282)),
                          Tocr::ColourOf(lightCast || lightShield, darkCast || darkShield),
                          assigned,
                          index % 2 ? Colour::Dark : Colour::Light};
    if (job == TrialJob::Essence)
        return EssenceOrder(ai, Tocr::Desired(state) == Colour::Light ? *light : *dark, state);
    auto target = Tocr::TwinTarget(state);
    if (target == Colour::None || PlayerbotAI::IsHeal(player))
        return {};
    auto* boss = target == Colour::Light ? light : dark;
    auto* victim = boss->GetVictim();
    if (!victim || boss->GetThreatMgr().GetLastVictim() != victim || !player->IsWithinLOSInMap(boss))
        return {};
    if (assigned != Colour::None && victim != player)
    {
        // Only split a double pickup between free bot tanks. Never
        // take a human tank's target or disturb a taunt or fixate.
        if ((isTank(victim) &&
             (light->GetVictim() != dark->GetVictim() || !EncounterHelpers::IsFreeEncounterTank(victim->ToPlayer()))) ||
            boss->HasAuraType(SPELL_AURA_MOD_TAUNT) || boss->GetThreatMgr().GetFixateTarget())
            return {};
        auto id = EncounterHelpers::EncounterTauntSpell(*player);
        auto const* info = id ? sSpellMgr->GetSpellInfo(id) : nullptr;
        if (!info || !player->HasActiveSpell(id) || !player->GetSpellHistory()->IsReady(info) ||
            player->GetSpellHistory()->HasGlobalCooldown(info) ||
            !player->IsWithinDistInMap(boss, info->GetMaxRange(false)) ||
            static_cast<Unit&>(*boss).IsImmunedToSpell(info, player))
            return {};
        return {{boss, id}};
    }
    if (!isTank(victim) || ai->GetAiObjectContext()->GetValue<Unit*>("current target")->Get() == boss)
        return {};
    return {{boss, 0}};
}

// 66312/66314 trigger within three yards, Unleashed Light/Dark damages
// in six yards. Sample the live roaming orbs before every ground move.
std::optional<std::array<float, 3>> TwinPath(Player& player, Creature& essence)
{
    std::list<Creature*> orbs;
    player.GetCreatureListWithEntryInGrid(orbs, {34628, 34630}, 95.0f);
    if (orbs.size() > 32)
        return {};
    bool light = TrialAura(player, 65686), dark = TrialAura(player, 65684);
    float angle = essence.GetAngle(&player);
    for (auto turn : {0.0f, 1.3f, -1.3f, 3.14f})
    {
        float x = essence.GetPositionX() + 2.1f * std::cos(angle + turn);
        float y = essence.GetPositionY() + 2.1f * std::sin(angle + turn);
        float z = player.GetMap()->GetHeight(player.GetPhaseMask(), x, y, Tocr::CenterZ + 5, true, 9);
        if (!std::isfinite(z) || std::abs(z - Tocr::CenterZ) > 4)
            continue;
        auto path = PlayerbotPve::ObservePveGroundPath(player, {x, y, z});
        if (!path || path->Points.empty() || path->Length > 75)
            continue;
        auto const& end = path->Points.back();
        if (essence.GetExactDist(end[0], end[1], end[2]) > 3.5f)
            continue;
        bool safe = true;
        auto previous = path->Start;
        for (auto const& p : path->Points)
        {
            if (std::abs(p[2] - Tocr::CenterZ) > 4 || std::hypot(p[0] - Tocr::CenterX, p[1] - Tocr::CenterY) > 49)
                safe = false;
            for (auto* orb : orbs)
            {
                if (!orb || !orb->IsAlive() || !orb->IsInWorld() || orb->IsDuringRemoveFromWorld() ||
                    !orb->InSamePhase(&player) || (orb->GetEntry() == 34630 ? light : dark))
                    continue;
                float px = orb->GetPositionX(), py = orb->GetPositionY();
                if (!Tocr::ClearFire(previous[0] - px, previous[1] - py, p[0] - px, p[1] - py, 6.5f) ||
                    orb->GetExactDist2d(end[0], end[1]) < 6.5f)
                    safe = false;
            }
            previous = p;
        }
        if (safe)
            return std::array{x, y, z};
    }
    return {};
}
}  // namespace

void TocrStrategy::InitTriggers(std::vector<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("tocr spike pursuit", {NextAction("tocr guide spike", ACTION_RAID + 12)}));
    triggers.push_back(
        new TriggerNode("tocr shadow strike", {NextAction("tocr stop shadow strike", ACTION_RAID + 10)}));
    triggers.push_back(new TriggerNode("tocr frost supply", {NextAction("tocr drop sphere", ACTION_RAID + 4)}));
    triggers.push_back(new TriggerNode("tocr penetrating cold", {NextAction("tocr heal cold", ACTION_RAID + 9)}));
    triggers.push_back(new TriggerNode("tocr anub formation", {NextAction("tocr fight burrowers", ACTION_RAID + 2)}));
    triggers.push_back(new TriggerNode("tocr twin essence", {NextAction("tocr change essence", ACTION_RAID + 9)}));
    triggers.push_back(new TriggerNode("tocr twin pact", {NextAction("tocr interrupt pact", ACTION_RAID + 10)}));
    triggers.push_back(new TriggerNode("tocr twin focus", {NextAction("tocr attack twin", ACTION_RAID + 2)}));
    triggers.push_back(
        new TriggerNode("tocr champion heal", {NextAction("tocr deny champion heal", ACTION_RAID + 10)}));
    triggers.push_back(
        new TriggerNode("tocr champion pressure", {NextAction("tocr control champion", ACTION_RAID + 8)}));
    triggers.push_back(new TriggerNode("tocr champion target", {NextAction("tocr focus champion", ACTION_RAID + 1)}));
    triggers.push_back(new TriggerNode("tocr fel fireball", {NextAction("tocr interrupt fireball", ACTION_RAID + 10)}));
    triggers.push_back(new TriggerNode("tocr legion flame", {NextAction("tocr escape flame", ACTION_RAID + 9)}));
    triggers.push_back(
        new TriggerNode("tocr nether power or flesh", {NextAction("tocr assist jaraxxus", ACTION_RAID + 7)}));
    triggers.push_back(new TriggerNode("tocr demon adds", {NextAction("tocr stop adds", ACTION_RAID)}));
    triggers.push_back(new TriggerNode("tocr charge", {NextAction("tocr dodge icehowl", ACTION_RAID + 10)}));
    triggers.push_back(new TriggerNode("tocr worm hazard", {NextAction("tocr worm positioning", ACTION_RAID + 8)}));
    triggers.push_back(new TriggerNode("tocr worms", {NextAction("tocr worm target", ACTION_RAID - 1)}));
    triggers.push_back(new TriggerNode("tocr impale", {NextAction("tocr swap gormok", ACTION_RAID + 5)}));
    triggers.push_back(new TriggerNode("tocr snobold", {NextAction("tocr rescue carrier", ACTION_RAID)}));
}

void TocrStrategy::InitMultipliers(std::vector<Multiplier*>& multipliers)
{
    multipliers.push_back(new TocrBeastsMultiplier(botAI));
}

float TocrBeastsMultiplier::GetValue(Action* action)
{
    if (!action)
        return 1.0f;
    if ((dynamic_cast<ReachMeleeAction*>(action) || dynamic_cast<ReachSpellAction*>(action)) &&
        TrialDecision(botAI, TrialJob::Essence).Travel)
        return 0.0f;
    if ((dynamic_cast<ReachMeleeAction*>(action) || dynamic_cast<ReachSpellAction*>(action)) &&
        TrialInstance(botAI, 4) &&
        (AnubDecision(botAI, TrialJob::Spike).Travel || AnubDecision(botAI, TrialJob::Burrow).Travel))
        return 0.0f;
    if (ChampionConflict(botAI, action))
        return 0.0f;
    if (auto* boss = Jaraxxus(botAI))
    {
        auto* player = botAI->GetBot();
        // Keep ordinary assists from bouncing a damage dealer back to the boss
        // during a heroic spawner burn, or pulling a tank off its own add.
        // DemonAdd yields to explicit targets and rechecks the current native victim.
        if (dynamic_cast<DpsAssistAction*>(action) || dynamic_cast<TankAssistAction*>(action))
        {
            auto* current = botAI->GetAiObjectContext()->GetValue<Unit*>("current target")->Get();
            if (current && current != boss && current->IsCreature() && current == DemonAdd(botAI).Enemy)
                return 0.0f;
        }
        if ((dynamic_cast<ReachMeleeAction*>(action) || dynamic_cast<ReachSpellAction*>(action)) && FireDanger(botAI))
            return 0.0f;
        if (auto* spell = dynamic_cast<CastSpellAction*>(action))
        {
            auto id = spell->GetSupportSpellId();
            auto const* info = id ? sSpellMgr->GetSpellInfo(id) : nullptr;
            // Generic single-target taunt actions would otherwise bypass the
            // election, including during an active human pickup.
            if (info && info->HasEffect(SPELL_EFFECT_ATTACK_ME))
            {
                auto* target = action->GetTarget();
                auto* add = target ? target->ToCreature() : nullptr;
                if (add && add->ToTempSummon() && add->IsAlive() && add->FindMap() == boss->FindMap() &&
                    (add->GetEntry() == 34815 || add->GetEntry() == 34826) &&
                    add->GetScriptName() == (add->GetEntry() == 34826 ? "npc_mistress_of_pain" : "npc_fel_infernal"))
                {
                    auto team = EncounterHelpers::CurrentNativeTankSource(player);
                    auto* victim = add->GetVictim() ? add->GetVictim()->ToPlayer() : nullptr;
                    if (team && !team->Main.IsEmpty() &&
                        team->Members.size() <= (boss->GetMap()->Is25ManRaid() ? 25u : 10u) && victim &&
                        victim->GetGroup() == player->GetGroup())
                    {
                        bool autonomous = !botAI->GetMaster() && !TrialTargetOrders(*botAI);
                        bool held = victim->GetGUID() == team->Main || PlayerbotAI::IsTank(victim);
                        bool pending = add->HasAuraType(SPELL_AURA_MOD_TAUNT) || add->HasAura(66493) ||
                                       DemonPickupPending(*team, *add);
                        bool assigned = false;
                        if (autonomous && !held && !pending)
                            for (auto const& row : team->Members)
                            {
                                int slot = team->AssistIndex(row.Actor, true);
                                if (slot >= 0 && slot < 2 && DemonPickupSpell(row.Actor, *add, *boss))
                                {
                                    assigned = true;
                                    break;
                                }
                            }
                        if (Tocr::ReserveDemonTaunt(add->GetEntry(), autonomous, assigned, held, pending))
                            return 0.0f;
                    }
                }
            }
            // A 500 ms Kiss tick interrupts a cast and locks the school.
            // Keep instant casts and unrelated actions available.
            if (info && Kissed(*player) &&
                (info->IsChanneled() || (info->CastTimeEntry && info->CastTimeEntry->CastTime > 0)))
                return 0.0f;
            if (info && (info->HasEffect(SPELL_EFFECT_STEAL_BENEFICIAL_BUFF) || info->HasEffect(SPELL_EFFECT_DISPEL)) &&
                boss->HasAura(Tocr::Demon[boss->GetMap()->GetDifficulty()].Power, boss->GetGUID()) &&
                action->GetTarget() == boss)
                return 0.0f;
        }
    }
    // Do not chase back into the lane during the gaze or charge.
    if ((dynamic_cast<ReachMeleeAction*>(action) || dynamic_cast<ReachSpellAction*>(action)) && IcehowlLane(botAI))
        return 0.0f;
    if ((dynamic_cast<ReachMeleeAction*>(action) || dynamic_cast<ReachSpellAction*>(action)) &&
        WormPosition(botAI).Anchor)
        return 0.0f;
    auto name = action->getName();
    if (name == "taunt" || name == "dark command" || name == "hand of reckoning" || name == "growl")
    {
        if (auto* instance = BeastInstance(botAI))
        {
            auto* target = action->GetTarget();
            if (target && (target == instance->GetCreature(6) || target == instance->GetCreature(7)))
                return 0.0f;
        }
        auto* boss = Beast(botAI, false);
        if (boss && action->GetTarget() == boss && boss->GetVictim() && boss->GetVictim()->IsPlayer() &&
            PlayerbotAI::IsTank(boss->GetVictim()->ToPlayer()))
            return 0.0f;  // Leave emergency pickup of a loose boss and other enemies alone.
    }
    return 1.0f;
}

bool TocrWormTrigger::IsActive()
{
    if (!movement)
        return WormTarget(botAI).Enemy != nullptr;
    auto move = WormPosition(botAI);
    return move.Anchor && !move.Hold;
}

Unit* TocrWormAction::GetTarget() { return WormTarget(botAI).Enemy; }
uint32 TocrWormAction::GetSupportSpellId() { return WormTarget(botAI).Taunt; }

bool TocrWormAction::isUseful()
{
    auto order = WormTarget(botAI);
    return order.Enemy && (order.Taunt || order.Enemy != AI_VALUE(Unit*, "current target"));
}

bool TocrWormAction::Execute(Event)
{
    auto order = WormTarget(botAI);
    if (!order.Enemy)
        return false;
    if (!order.Taunt)
        return order.Enemy != AI_VALUE(Unit*, "current target") && Attack(order.Enemy);
    if (!PlayerbotPve::SupportExecutionPolicy::AllowSpell(*botAI, order.Taunt, order.Enemy) ||
        !botAI->CanCastSpell(order.Taunt, order.Enemy))
        return false;
    auto fresh = WormTarget(botAI);
    if (fresh.Taunt != order.Taunt || fresh.Enemy != order.Enemy)
        return false;
    auto selected = bot->GetTarget();
    bool cast = botAI->CastSpell(order.Taunt, order.Enemy);
    if (bot->GetTarget() == order.Enemy->GetGUID() && bot->GetTarget() != selected)
        bot->SetSelection(selected);
    return cast;
}

bool TocrWormMoveAction::isUseful()
{
    auto move = WormPosition(botAI);
    return move.Anchor && !move.Hold;
}

bool TocrWormMoveAction::Execute(Event)
{
    auto move = WormPosition(botAI);
    if (!move.Anchor || move.Hold || !PlayerbotPve::SupportExecutionPolicy::AllowAction(*botAI, *this))
        return false;
    auto pools = WormPools(*bot);
    auto* anchor = move.Anchor;
    float angle = anchor->GetAngle(bot);
    auto distance = bot->GetExactDist2d(anchor);
    for (float turn : {0.0f, 0.65f, -0.65f, 1.25f, -1.25f, 1.8f, -1.8f})
    {
        float x = anchor->GetPositionX() + move.Radius * std::cos(angle + turn);
        float y = anchor->GetPositionY() + move.Radius * std::sin(angle + turn);
        if (std::hypot(x - Tocr::CenterX, y - Tocr::CenterY) > 47)
            continue;
        float z = bot->FindMap()->GetHeight(bot->GetPhaseMask(), x, y, Tocr::CenterZ + 4, true, 8);
        if (!std::isfinite(z) || std::abs(z - Tocr::CenterZ) > 4)
            continue;
        auto path = PlayerbotPve::ObservePveGroundPath(*bot, {x, y, z});
        if (!path || path->Points.empty() || path->Length > 65)
            continue;
        auto const& end = path->Points.back();
        auto finalDistance = anchor->GetExactDist(end[0], end[1], end[2]);
        if (move.Approach ? finalDistance > 8.5f || finalDistance >= distance : finalDistance <= move.Radius - 1.0f)
            continue;
        bool clear = true;
        for (auto const& pool : pools)
        {
            float required = std::min(pool.Radius, pool.Source->GetExactDist2d(bot));
            auto prev = path->Start;
            for (auto const& p : path->Points)
            {
                auto px = pool.Source->GetPositionX(), py = pool.Source->GetPositionY();
                auto clearance = Tocr::PoolSegment(prev[0] - px, prev[1] - py, p[0] - px, p[1] - py);
                if (clearance + 0.1f < required)
                    clear = false;
                required = std::min(pool.Radius, std::max(required, pool.Source->GetExactDist2d(p[0], p[1])));
                prev = p;
            }
            if (pool.Source->GetExactDist2d(end[0], end[1]) < pool.Radius)
                clear = false;
        }
        if (!clear)
            continue;
        auto fresh = WormPosition(botAI);
        if (fresh.Anchor != anchor || fresh.Hold || fresh.Approach != move.Approach || fresh.Radius != move.Radius)
            return false;
        return MoveTo(649, x, y, z, false, true, true, true, MovementPriority::MOVEMENT_FORCED, true);
    }
    return false;
}

bool TocrImpaleTrigger::IsActive() { return GormokSwap(botAI) != nullptr; }
Unit* TocrGormokAction::GetTarget() { return GormokSwap(botAI); }
uint32 TocrGormokAction::GetSupportSpellId() { return EncounterHelpers::EncounterTauntSpell(*bot); }
bool TocrGormokAction::isUseful() { return GetTarget() != nullptr; }

bool TocrGormokAction::isPossible()
{
    auto* target = GetTarget();
    return target && botAI->CanCastSpell(GetSupportSpellId(), target);
}

bool TocrGormokAction::Execute(Event)
{
    auto* target = GetTarget();
    auto spell = GetSupportSpellId();
    if (!target || !spell || !PlayerbotPve::SupportExecutionPolicy::AllowSpell(*botAI, spell, target) ||
        !botAI->CanCastSpell(spell, target) || GetTarget() != target)
        return false;
    auto selected = bot->GetTarget();
    bool cast = botAI->CastSpell(spell, target);
    if (bot->GetTarget() == target->GetGUID() && bot->GetTarget() != selected)
        bot->SetSelection(selected);
    return cast;
}

bool TocrChargeTrigger::IsActive() { return IcehowlDanger(botAI).has_value(); }
bool TocrDodgeAction::isUseful() { return IcehowlDanger(botAI).has_value(); }

bool TocrDodgeAction::Execute(Event)
{
    auto lane = IcehowlDanger(botAI);
    if (!lane || !PlayerbotPve::SupportExecutionPolicy::AllowAction(*botAI, *this))
        return false;
    int side = (bot->GetGUID().GetCounter() & 1) ? 1 : -1;
    auto x = bot->GetPositionX(), y = bot->GetPositionY(), z = bot->GetPositionZ();
    auto initial = std::abs(lane->Side(x, y));
    for (float offset : {0.0f, 4.0f, -4.0f, 8.0f, -8.0f})
    {
        auto point = Tocr::Sidestep(*lane, x, y, side, offset);
        if (!point)
            return false;
        auto [dx, dy] = *point;
        float dz = bot->FindMap()->GetHeight(bot->GetPhaseMask(), dx, dy, z + 2.0f, true, 6.0f);
        if (!std::isfinite(dz) || std::abs(dz - z) > 3.0f)
            continue;
        auto path = PlayerbotPve::ObservePveGroundPath(*bot, {dx, dy, dz});
        if (!path || path->Length > 22.0f || path->Points.empty())
            continue;
        float sign = lane->Side(dx, dy) > 0 ? 1.0f : -1.0f;
        bool valid = true;
        float best = initial;
        for (auto const& p : path->Points)
        {
            float clearance = sign * lane->Side(p[0], p[1]);
            if (clearance + 0.6f < best || std::abs(p[2] - Tocr::CenterZ) > 5.0f ||
                std::hypot(p[0] - Tocr::CenterX, p[1] - Tocr::CenterY) > 56.0f)
            {
                valid = false;
                break;
            }
            best = std::max(best, clearance);
        }
        auto const& end = path->Points.back();
        if (!valid || sign * lane->Side(end[0], end[1]) < 14.0f)
            continue;
        auto current = IcehowlDanger(botAI);
        if (!current || current->X != lane->X || current->Y != lane->Y)
            return false;
        return MoveTo(649, dx, dy, dz, false, true, true, true, MovementPriority::MOVEMENT_FORCED, true);
    }
    return false;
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

bool TocrDemonTrigger::IsActive()
{
    switch (job)
    {
        case DemonJob::Interrupt:
            return DemonKick(botAI).Target != nullptr;
        case DemonJob::Support:
            return DemonSupport(botAI).Target != nullptr;
        case DemonJob::Move:
            return FireDanger(botAI) != nullptr;
        case DemonJob::Add:
            return DemonAdd(botAI).Enemy != nullptr;
    }
    return false;
}

Unit* TocrDemonCastAction::GetTarget() { return (interrupt ? DemonKick(botAI) : DemonSupport(botAI)).Target; }

uint32 TocrDemonCastAction::GetSupportSpellId() { return (interrupt ? DemonKick(botAI) : DemonSupport(botAI)).Id; }

bool TocrDemonCastAction::isUseful() { return GetTarget() != nullptr; }

bool TocrDemonCastAction::Execute(Event)
{
    auto order = interrupt ? DemonKick(botAI) : DemonSupport(botAI);
    if (!order.Target || !order.Id || !PlayerbotPve::SupportExecutionPolicy::AllowSpell(*botAI, order.Id, order.Target))
        return false;
    auto selected = bot->GetTarget();
    bool cast = false;
    if (order.Kick)
        cast = PlayerbotPve::CoordinatePveInterrupt(*botAI, order.Target, order.Kick, order.Id, true).value_or(false);
    else
    {
        if (!botAI->CanCastSpell(order.Id, order.Target))
            return false;
        auto fresh = DemonSupport(botAI);
        if (fresh.Id != order.Id || fresh.Target != order.Target)
            return false;
        cast = botAI->CastSpell(order.Id, order.Target);
    }
    if (bot->GetTarget() == order.Target->GetGUID() && bot->GetTarget() != selected)
        bot->SetSelection(selected);
    return cast;
}

bool TocrDemonMoveAction::isUseful() { return FireDanger(botAI) != nullptr; }

bool TocrDemonMoveAction::Execute(Event)
{
    auto* boss = FireDanger(botAI);
    if (!boss || !PlayerbotPve::SupportExecutionPolicy::AllowAction(*botAI, *this))
        return false;
    auto party = EncounterHelpers::ObserveCurrentMapParty(bot, boss->GetMap()->Is25ManRaid() ? 25 : 10);
    if (!party)
        return false;
    bool carrier = FlameCarrier(*bot, *boss);
    auto patches = FlamePatches(*bot, 24.0f);
    auto ax = bot->GetPositionX(), ay = bot->GetPositionY();
    auto outward = std::atan2(ay - Tocr::CenterY, ax - Tocr::CenterX);
    // Keep peeling along the rim rather than stopping at the first
    // safe point. Do not drag a trail across another raid member.
    for (auto offset : {0.0f, 0.6f, -0.6f, 1.15f, -1.15f, 1.8f, -1.8f, 2.4f, -2.4f, 3.14f})
    {
        float step = carrier ? 11.0f : 7.0f;
        float x = ax + step * std::cos(outward + offset);
        float y = ay + step * std::sin(outward + offset);
        if (std::hypot(x - Tocr::CenterX, y - Tocr::CenterY) > 47)
            continue;
        float z = bot->FindMap()->GetHeight(bot->GetPhaseMask(), x, y, Tocr::CenterZ + 4, true, 8);
        if (!std::isfinite(z) || std::abs(z - Tocr::CenterZ) > 4)
            continue;
        auto path = PlayerbotPve::ObservePveGroundPath(*bot, {x, y, z});
        if (!path || path->Points.empty() || path->Length > step + 4)
            continue;
        auto const& end = path->Points.back();
        if (bot->GetExactDist2d(end[0], end[1]) < step - 1)
            continue;
        auto safe = [&](Unit* source, float margin)
        {
            auto px = source->GetPositionX(), py = source->GetPositionY();
            auto prev = path->Start;
            for (auto const& point : path->Points)
            {
                if (std::abs(point[2] - Tocr::CenterZ) > 4 ||
                    std::hypot(point[0] - Tocr::CenterX, point[1] - Tocr::CenterY) > 48 ||
                    !Tocr::ClearFire(prev[0] - px, prev[1] - py, point[0] - px, point[1] - py, margin))
                    return false;
                prev = point;
            }
            return source->GetExactDist2d(end[0], end[1]) > margin;
        };
        bool clear = true;
        for (auto* patch : patches)
            if (!safe(patch, 4.0f))
                clear = false;
        if (carrier)
            for (auto* player : *party)
                if (player != bot && player->IsAlive() && !safe(player, 4.5f))
                    clear = false;
        if (!clear)
            continue;
        if (FireDanger(botAI) != boss || FlameCarrier(*bot, *boss) != carrier)
            return false;
        return MoveTo(649, x, y, z, false, true, true, true, MovementPriority::MOVEMENT_FORCED, true);
    }
    return false;
}

Unit* TocrDemonAddAction::GetTarget() { return DemonAdd(botAI).Enemy; }
uint32 TocrDemonAddAction::GetSupportSpellId() { return DemonAdd(botAI).Taunt; }
bool TocrDemonAddAction::isUseful()
{
    auto order = DemonAdd(botAI);
    return order.Enemy && Tocr::DemonEngage(order.Enemy != AI_VALUE(Unit*, "current target"), PlayerbotAI::IsTank(bot),
                                            bot->GetVictim() == order.Enemy, order.Taunt != 0);
}

bool TocrDemonAddAction::Execute(Event)
{
    auto order = DemonAdd(botAI);
    if (!order.Enemy)
        return false;
    if (!order.Taunt)
        return Tocr::DemonEngage(order.Enemy != AI_VALUE(Unit*, "current target"), PlayerbotAI::IsTank(bot),
                                 bot->GetVictim() == order.Enemy, false) &&
               Attack(order.Enemy);
    if (!PlayerbotPve::SupportExecutionPolicy::AllowSpell(*botAI, order.Taunt, order.Enemy) ||
        !botAI->CanCastSpell(order.Taunt, order.Enemy))
        return false;
    auto fresh = DemonAdd(botAI);
    if (fresh.Taunt != order.Taunt || fresh.Enemy != order.Enemy)
        return false;
    auto selected = bot->GetTarget();
    bool cast = botAI->CastSpell(order.Taunt, order.Enemy);
    if (bot->GetTarget() == order.Enemy->GetGUID() && bot->GetTarget() != selected)
        bot->SetSelection(selected);
    return cast;
}

bool TocrChampionTrigger::IsActive()
{
    auto order = ChampionDecision(botAI, job);
    return order.Stop || order.Choice.Target;
}

Unit* TocrChampionAction::GetTarget() { return ChampionDecision(botAI, job).Choice.Target; }
uint32 TocrChampionAction::GetSupportSpellId() { return ChampionDecision(botAI, job).Choice.Id; }

bool TocrChampionAction::isUseful()
{
    auto order = ChampionDecision(botAI, job);
    return order.Stop || order.Choice.Target;
}

bool TocrChampionAction::Execute(Event)
{
    if (!PlayerbotPve::SupportExecutionPolicy::AllowAction(*botAI, *this))
        return false;
    auto order = ChampionDecision(botAI, job);
    auto cast = order.Choice;
    if (job == ChampionTask::Focus)
    {
        bool stopped = order.Stop && bot->AttackStop();
        return (cast.Target && Attack(cast.Target)) || stopped;
    }
    if (!cast.Target || !cast.Id || !PlayerbotPve::SupportExecutionPolicy::AllowSpell(*botAI, cast.Id, cast.Target))
        return false;
    auto selected = bot->GetTarget();
    bool accepted = false;
    if (cast.Kick)
        accepted = PlayerbotPve::CoordinatePveInterrupt(*botAI, cast.Target, cast.Kick, cast.Id, true).value_or(false);
    else
    {
        if (!botAI->CanCastSpell(cast.Id, cast.Target))
            return false;
        auto fresh = ChampionDecision(botAI, job).Choice;
        if (fresh.Target != cast.Target || fresh.Id != cast.Id)
            return false;
        accepted = botAI->CastSpell(cast.Id, cast.Target);
    }
    if (bot->GetTarget() == cast.Target->GetGUID() && bot->GetTarget() != selected)
        bot->SetSelection(selected);
    return accepted;
}

bool TocrTrialTrigger::IsActive() { return TrialDecision(botAI, job).Cast.Target != nullptr; }
Unit* TocrTrialAction::GetTarget() { return TrialDecision(botAI, job).Cast.Target; }
uint32 TocrTrialAction::GetSupportSpellId() { return TrialDecision(botAI, job).Cast.Id; }
bool TocrTrialAction::isUseful() { return GetTarget() != nullptr; }

bool TocrTrialAction::Execute(Event)
{
    if (!PlayerbotPve::SupportExecutionPolicy::AllowAction(*botAI, *this))
        return false;
    auto order = TrialDecision(botAI, job);
    auto cast = order.Cast;
    if (!cast.Target)
        return false;
    if (order.Travel && (job == TrialJob::Spike || job == TrialJob::Burrow))
    {
        auto* boss = Anub(botAI);
        auto* npc = cast.Target->ToCreature();
        if (!boss || !npc)
            return false;
        auto point = job == TrialJob::Spike ? SpikeStep(*bot, *boss, *npc) : FrostStep(*bot, *npc);
        if (!point)
            return false;
        auto current = TrialDecision(botAI, job);
        if (!current.Travel || current.Cast.Target != npc)
            return false;
        auto [x, y, z] = *point;
        return MoveTo(649, x, y, z, false, true, true, true, MovementPriority::MOVEMENT_FORCED, true);
    }
    if (job == TrialJob::Essence)
    {
        auto* essence = cast.Target->ToCreature();
        if (!essence)
            return false;
        if (order.Travel)
        {
            auto point = TwinPath(*bot, *essence);
            if (!point)
                return false;
            auto current = TrialDecision(botAI, job);
            if (current.Cast.Target != essence || !current.Travel)
                return false;
            auto [x, y, z] = *point;
            return MoveTo(649, x, y, z, false, true, true, true, MovementPriority::MOVEMENT_FORCED, true);
        }
        auto id = essence->GetEntry() == 34568 ? 65686u : 65684u;
        // HandleSpellClick checks the original SQL conditions. A click
        // alone is not proof of an aura, nor permission to set one.
        return TwinClickReady(*bot, *essence) && PlayerbotPve::SupportExecutionPolicy::AllowSpell(*botAI, id, bot) &&
               essence->HandleSpellClick(bot) && TrialAura(*bot, id);
    }
    if (!cast.Id)
        return Attack(cast.Target);
    if (!PlayerbotPve::SupportExecutionPolicy::AllowSpell(*botAI, cast.Id, cast.Target))
        return false;
    auto selected = bot->GetTarget();
    bool accepted = false;
    if (cast.Kick)
        accepted = PlayerbotPve::CoordinatePveInterrupt(*botAI, cast.Target, cast.Kick, cast.Id, true).value_or(false);
    else
    {
        if (!botAI->CanCastSpell(cast.Id, cast.Target))
            return false;
        auto fresh = TrialDecision(botAI, job).Cast;
        if (fresh.Target != cast.Target || fresh.Id != cast.Id)
            return false;
        accepted = botAI->CastSpell(cast.Id, cast.Target);
    }
    if (bot->GetTarget() == cast.Target->GetGUID() && bot->GetTarget() != selected)
        bot->SetSelection(selected);
    return accepted;
}
