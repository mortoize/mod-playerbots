/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "TocrStrategy.h"

#include <list>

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
// Paired TrialOfTheCrusader object selectors DATA_GORMOK=5, DATA_ICEHOWL=8.
InstanceScript* TrialInstance(PlayerbotAI* ai, uint32 encounter)
{
    auto* player = ai ? ai->GetBot() : nullptr;
    if (!player || !player->IsInWorld() || player->GetMapId() != 649 || !player->GetInstanceId() ||
        player->IsDuringRemoveFromWorld() || player->IsBeingTeleported() || !player->IsAlive() ||
        !player->IsInCombat() || !player->GetGroup() || !player->GetGroup()->isRaidGroup() || !player->GetSession() ||
        player->GetSession()->IsLoggingOut() || player->GetSession()->GetSessionOrigin() != SessionOrigin::Headless ||
        ai->GetMaster() || player->GetVehicle() || player->GetCharmerGUID() || ai->GetSupportState().IsPaused() ||
        ai->GetSupportState().Intent() || ai->GetSupportState().DueIntent() ||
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
    if (!lane || !ai->CanMove() || player->IsCrowdControlled() || player->IsFalling() ||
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
    return ai && BeastInstance(ai) && ai->CanMove() && !player.IsCrowdControlled() &&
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

DemonCast DemonKick(PlayerbotAI* ai)
{
    auto* boss = Jaraxxus(ai);
    auto* active = boss ? boss->GetCurrentSpell(CURRENT_GENERIC_SPELL) : nullptr;
    if (!active || active->GetSpellInfo()->Id != Tocr::Demon[boss->GetMap()->GetDifficulty()].Fireball)
        return {};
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

// instance_trial_of_the_crusader.cpp registers 34826 / 34815 with
// DATA_JARAXXUS even though the spawner can disappear before its adds.
WormOrder DemonAdd(PlayerbotAI* ai)
{
    auto* boss = Jaraxxus(ai);
    if (!boss)
        return {};
    auto* bot = ai->GetBot();
    auto* ctx = ai->GetAiObjectContext();
    if (PlayerbotAI::IsHeal(bot) || bot->IsCrowdControlled() || FlameCarrier(*bot, *boss) ||
        !ctx->GetValue<GuidVector>("prioritized targets")->Get().empty() || ctx->GetValue<Unit*>("rti target")->Get())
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
    bool two = false;
    for (auto const& member : team->Members)
        if (member.Actor->IsAlive() && team->AssistIndex(member.Actor, true) == 1)
            two = true;
    WormOrder best;
    unsigned priority = 0;
    for (auto id : {34825u, 34813u, 34826u, 34815u})
    {
        bool spawner = id == 34825 || id == 34813;
        if ((spawner && (tank || !boss->GetMap()->IsHeroic())) || (tank && slot != (two && id == 34815 ? 1 : 0)))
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
            auto rank = Tocr::AddPriority(id, boss->GetMap()->IsHeroic(), tank, controlled);
            if (!rank || (best.Enemy &&
                          (rank > priority ||
                           (rank == priority && add->GetGUID().GetRawValue() >= best.Enemy->GetGUID().GetRawValue()))))
                continue;
            uint32 taunt = 0;
            if (tank)
            {
                taunt = EncounterHelpers::EncounterTauntSpell(*bot);
                auto* info = taunt ? sSpellMgr->GetSpellInfo(taunt) : nullptr;
                if (!info || add->HasAuraType(SPELL_AURA_MOD_TAUNT) || add->HasAura(66493) ||
                    !bot->HasActiveSpell(taunt) || !bot->GetSpellHistory()->IsReady(info) ||
                    bot->GetSpellHistory()->HasGlobalCooldown(info) ||
                    !bot->IsWithinDistInMap(add, info->GetMaxRange(false)) ||
                    static_cast<Unit&>(*add).IsImmunedToSpell(info, bot) ||
                    !PlayerbotPve::SupportExecutionPolicy::AllowSpell(*ai, taunt, add))
                    continue;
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
    if (!boss || !ai->CanMove() || player->IsCrowdControlled() || player->IsFalling() ||
        player->HasUnitState(UNIT_STATE_NOT_MOVE) || player->GetTransport() ||
        std::abs(player->GetPositionZ() - Tocr::CenterZ) > 5)
        return nullptr;
    return FlameCarrier(*player, *boss) || !FlamePatches(*player, 4.0f).empty() ? boss : nullptr;
}
}  // namespace

void TocrStrategy::InitTriggers(std::vector<TriggerNode*>& triggers)
{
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
    if (auto* boss = Jaraxxus(botAI))
    {
        auto* player = botAI->GetBot();
        if ((dynamic_cast<ReachMeleeAction*>(action) || dynamic_cast<ReachSpellAction*>(action)) && FireDanger(botAI))
            return 0.0f;
        if (auto* spell = dynamic_cast<CastSpellAction*>(action))
        {
            auto id = spell->GetSupportSpellId();
            auto const* info = id ? sSpellMgr->GetSpellInfo(id) : nullptr;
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
    return order.Enemy && (order.Taunt || order.Enemy != AI_VALUE(Unit*, "current target"));
}

bool TocrDemonAddAction::Execute(Event)
{
    auto order = DemonAdd(botAI);
    if (!order.Enemy)
        return false;
    if (!order.Taunt)
        return order.Enemy != AI_VALUE(Unit*, "current target") && Attack(order.Enemy);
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
