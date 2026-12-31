/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "HoRWaveStrategy.h"

#include <algorithm>
#include <list>
#include <optional>

#include "AttackAction.h"
#include "ChooseTargetActions.h"
#include "Creature.h"
#include "DynamicObject.h"
#include "EncounterTank.h"
#include "GenericSpellActions.h"
#include "Group.h"
#include "GroupRosterStore.h"
#include "HoRNative.h"
#include "HoRWavePolicy.h"
#include "InstanceScript.h"
#include "LFG.h"
#include "Map.h"
#include "NativeMapParty.h"
#include "ObjectMgr.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "Playerbots.h"
#include "PveContent.h"
#include "PveGroundPath.h"
#include "PveInterruptAssignments.h"
#include "PveReadinessRuntime.h"
#include "PveRunActionGuard.h"
#include "PveRunMapStore.h"
#include "ReachTargetActions.h"
#include "RtiTargetValue.h"
#include "Spell.h"
#include "SpellAuras.h"
#include "SpellHistory.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "SupportExecutionPolicy.h"
#include "TemporarySummon.h"
#include "ThreatHelpers.h"
#include "WaitForAttackStrategy.h"
#include "WorldSession.h"

namespace
{
using PlayerbotPve::Role;

struct Wave
{
    std::vector<Player*> Party;
    std::vector<Creature*> Enemies;
    PlayerbotPve::GroupRosterSnapshot Roster;
    Role Assigned = Role::Unknown;
    ObjectGuid Order;
    bool HumanLed = false;
    Creature* Boss = nullptr;
    Creature* King = nullptr;
    Creature* Escort = nullptr;
    bool Winter = false;
    GuidSet Protected;
};

Role Assignment(Player& player, PlayerbotPve::GroupRosterSnapshot const& roster)
{
    auto found = std::find_if(roster.Members.begin(), roster.Members.end(),
                              [&](auto const& row) { return row.Guid == player.GetGUID().GetRawValue(); });
    if (found == roster.Members.end() || !player.GetSession() || player.GetSession()->IsLoggingOut() ||
        found->SessionEpoch != player.GetSession()->GetSessionEpoch())
        return Role::Unknown;
    if (found->Flags & MEMBER_FLAG_MAINTANK)
        return Role::Tank;
    auto roles = found->Roles & (lfg::PLAYER_ROLE_TANK | lfg::PLAYER_ROLE_HEALER | lfg::PLAYER_ROLE_DAMAGE);
    if (roles)
        return roles == lfg::PLAYER_ROLE_HEALER   ? Role::Healer
               : roles == lfg::PLAYER_ROLE_TANK   ? Role::Tank
               : roles == lfg::PLAYER_ROLE_DAMAGE ? Role::Damage
                                                  : Role::Unknown;
    return PlayerbotAI::IsHeal(&player) ? Role::Healer : PlayerbotAI::IsTank(&player) ? Role::Tank : Role::Damage;
}

bool Controlled(Creature& enemy, Wave const& wave)
{
    if (enemy.IsCrowdControlled() || enemy.HasBreakableByDamageCrowdControlAura() || enemy.HasFearAura() ||
        enemy.isFrozen() || enemy.HasUnitState(UNIT_STATE_CONFUSED | UNIT_STATE_STUNNED))
        return true;
    auto* group = wave.Party.front()->GetGroup();
    if (group->GetTargetIcon(RtiTargetValue::moonIndex) == enemy.GetGUID() ||
        group->GetTargetIcon(RtiTargetValue::squareIndex) == enemy.GetGUID())
        return true;
    for (auto* member : wave.Party)
        if (auto* peer = sPlayerbotsMgr.GetLifecycleAI(member))
        {
            auto* context = peer->GetAiObjectContext();
            auto index = RtiTargetValue::GetRtiIndex(context->GetValue<std::string>("rti cc")->Get());
            if (index >= 0 && index < 8 && group->GetTargetIcon(index) == enemy.GetGUID())
                return true;
        }
    return false;
}

// The escort starts at 5% and ordinary damage cannot kill it. Once Harvest
// Soul lands, scripted Kill follows. Protect living players and clear summons.
// No gossip, quest, wall or encounter state changes are issued here.
bool CaptureEscape(Player& bot, InstanceScript& instance, Wave& wave)
{
    auto* map = bot.GetMap();
    auto* native = map->ToInstanceMap();
    if (!native || native->GetInstanceScript() != &instance || !native->GetScriptId() ||
        sObjectMgr->GetScriptName(native->GetScriptId()) != "instance_halls_of_reflection" ||
        !PlayerbotPve::IsPveContentCoreCurrent())
        return false;
    auto source = [&](uint32 slot, uint32 spawn, uint32 original, std::string_view script) -> Creature*
    {
        auto* npc = map->GetCreature(instance.GetGuidData(slot));
        auto const* data = sObjectMgr->GetCreatureData(spawn);
        if (!npc || !data || !data->dbData || data->mapid != 668 || data->id != original ||
            !(data->spawnMask & (1u << map->GetDifficulty())) || !(data->phaseMask & bot.GetPhaseMask()) ||
            npc->GetSpawnId() != spawn || npc->GetCreatureData() != data || npc->GetScriptName() != script ||
            !npc->IsInWorld() || npc->FindMap() != map || !npc->InSamePhase(&bot) || !npc->IsAlive() ||
            !npc->IsVisible() || !npc->isActiveObject() || !npc->IsAIEnabled || !npc->AI() ||
            npc->IsDuringRemoveFromWorld() || npc->IsInEvadeMode() || npc->GetCharmerOrOwnerGUID() ||
            npc->IsControlledByPlayer())
            return nullptr;
        return npc;
    };
    auto* king = source(HoRWave::PursuerSlot, 1972025, HoRWave::Pursuer, "npc_hor_lich_king");
    auto* escort = source(HoRWave::EscortSlot, 1972026, 37554, "npc_hor_leader_second");
    auto team = instance.GetTeamIdInInstance();
    if (!king || !escort || king->GetEntry() != HoRWave::Pursuer || (team != TEAM_ALLIANCE && team != TEAM_HORDE) ||
        !HoRWave::OriginalEscort(escort->GetEntry(), escort->GetSpawnId(), team == TEAM_ALLIANCE) ||
        escort->HasNpcFlag(UNIT_NPC_FLAG_GOSSIP) ||
        !HoRWave::EscapeWindow(instance.GetBossState(1) == DONE,
                               instance.GetBossState(HoRWave::PursuerSlot) == IN_PROGRESS,
                               instance.GetData(HoRWave::WaveNumber), escort->IsAlive(), escort->HasAura(70070)))
        return false;
    wave.King = king;
    wave.Escort = escort;
    wave.Winter = king->HasAura(69780, king->GetGUID());
    return true;
}

bool SafeEngagement(Wave const& wave, Creature& enemy)
{
    if (!wave.King)
        return true;
    return HoRWave::SafeSummonPosition(wave.Winter, enemy.GetExactDist2d(wave.King),
                                       enemy.GetPositionX() - wave.King->GetPositionX(),
                                       enemy.GetPositionY() - wave.King->GetPositionY());
}

// Original ACTION_WAVE_ENGAGE puts each activated creature in zone combat.
// Resolve only native current threat references, never nearby idle spawns.
// This observation remains local to the current map and decision.
std::optional<Wave> Observe(PlayerbotAI& ai, bool includeBoss = false)
{
    auto* bot = ai.GetBot();
    auto* map = bot ? bot->FindMap() : nullptr;
    auto* group = bot ? bot->GetGroup() : nullptr;
    if (!map || map->GetId() != 668 || !map->GetInstanceId() || map->GetDifficulty() > 1 || !group ||
        !bot->IsInWorld() || bot->IsDuringRemoveFromWorld() || bot->IsBeingTeleported() || !bot->IsAlive() ||
        !bot->IsInCombat() || bot->GetCombatManager().HasPvPCombat() || bot->GetTransport() || bot->GetVehicle() ||
        bot->GetCharmerGUID() || bot->HasUnitState(UNIT_STATE_LOST_CONTROL) || !bot->GetSession() ||
        bot->GetSession()->GetSessionOrigin() != SessionOrigin::Headless || sPlayerbotsMgr.GetLifecycleAI(bot) != &ai ||
        ai.GetSupportState().IsPaused() || ai.GetSupportState().DueIntent() ||
        PlayerbotAdmin::IsBlocked(bot->GetGUID()) || PlayerbotAdmin::IsHeld(bot->GetGUID()) ||
        PlayerbotAdmin::IsSaving(bot->GetGUID()))
        return std::nullopt;
    auto const& intent = ai.GetSupportState().Intent();
    if (intent && intent->Origin != PlayerbotPve::ExecutionOrigin::Automatic)
        return std::nullopt;
    auto* instance = bot->GetInstanceScript();
    uint32 stage = instance ? instance->GetData(HoRWave::WaveNumber) : 0;
    bool bossStage = includeBoss && (stage == 5 || stage == 10);
    bool escape = instance && stage == 0 && instance->GetBossState(HoRWave::PursuerSlot) == IN_PROGRESS;
    if (!instance || (!escape && !bossStage && !HoRWave::Active(stage)))
        return std::nullopt;
    auto now = PlayerbotPve::MonotonicNow();
    auto guid = group->GetGUID().GetRawValue();
    auto roster = PlayerbotPve::GroupRosterStore::Instance().Snapshot(guid, now);
    auto party = EncounterHelpers::ObserveCurrentMapParty(bot, 5);
    if (!roster || roster->Raid || !roster->Authority || !roster->Authority->load(std::memory_order_acquire) ||
        !party || party->size() != roster->Members.size() || party->size() < 2)
        return std::nullopt;
    Wave wave;
    wave.Roster = std::move(*roster);
    wave.Party = std::move(*party);
    wave.Assigned = Assignment(*bot, wave.Roster);
    if (wave.Assigned == Role::Unknown)
        return std::nullopt;
    if (PlayerbotPve::HasPveAutomaticRunHold(ai))
    {
        auto actor = PlayerbotPve::CapturePveActor(bot, &ai);
        auto owner = PlayerbotPve::PveRunOwnershipStore::Instance().Read(guid, actor, now);
        if (!owner || owner->ProfileId != 668 || owner->Instance != map->GetInstanceId() ||
            owner->Difficulty != map->GetDifficulty() || !PlayerbotPve::IsPveRunWaiting(ai) ||
            std::none_of(owner->Members.begin(), owner->Members.end(),
                         [&](auto const& row) { return row.Actor == actor && row.AssignedRole == wave.Assigned; }))
            return std::nullopt;
    }

    auto* context = ai.GetAiObjectContext();
    auto priority = context->GetValue<GuidVector>("prioritized targets")->Get();
    if (!priority.empty())
        return std::nullopt;  // Keep the command path in charge.
    auto index = RtiTargetValue::GetRtiIndex(context->GetValue<std::string>("rti")->Get());
    if (index >= 0 && index < 8)
        wave.Order = group->GetTargetIcon(index);
    if (!wave.Order)
        wave.Order = group->GetTargetIcon(RtiTargetValue::skullIndex);

    bool sawLeader = false, sawMaster = !ai.GetMaster();
    for (auto* member : wave.Party)
    {
        bool leader = member->GetGUID().GetRawValue() == wave.Roster.LeaderGuid;
        bool master = member == ai.GetMaster();
        if (!member->GetSession() || member->GetSession()->IsLoggingOut())
            return std::nullopt;
        auto found = std::find_if(wave.Roster.Members.begin(), wave.Roster.Members.end(),
                                  [&](auto const& row) { return row.Guid == member->GetGUID().GetRawValue(); });
        if (found == wave.Roster.Members.end() || !found->SessionEpoch ||
            found->SessionEpoch != member->GetSession()->GetSessionEpoch())
            return std::nullopt;
        sawLeader |= leader;
        sawMaster |= master;
        if ((leader || master) && member->GetSession()->GetSessionOrigin() == SessionOrigin::HumanClient)
        {
            wave.HumanLed = true;
            if (!wave.Order && member->IsAlive() && member->GetVictim())
                wave.Order = member->GetVictim()->GetGUID();
        }
    }
    if (!sawLeader || !sawMaster)
        return std::nullopt;

    if (bossStage)
    {
        // Original ObjectData indices DATA_FALRIC=0 and DATA_MARWYN=1.
        uint32 slot = stage == 5 ? 0u : 1u;
        uint32 entry = stage == 5 ? HoRWave::Falric : HoRWave::Marwyn;
        auto* boss = map->GetCreature(instance->GetGuidData(slot));
        if (!boss ||
            !HoRWave::BossWindow(stage, boss->GetEntry(), boss->GetSpawnId(),
                                 instance->GetBossState(slot) == IN_PROGRESS, instance->GetBossState(0) == DONE) ||
            boss->GetScriptName() != (stage == 5 ? "boss_falric" : "boss_marwyn") || !boss->IsVisible() ||
            !boss->IsAIEnabled || !boss->AI() || boss->IsDuringRemoveFromWorld() || boss->IsInEvadeMode() ||
            boss->GetCharmerOrOwnerGUID() || boss->IsControlledByPlayer() || !boss->IsEngagedBy(bot) ||
            !bot->IsInCombatWith(boss) ||
            FindNativeThreatTarget(bot, {668, entry, "instance_halls_of_reflection", NativeThreatSourceKind::Spawn,
                                         boss->GetSpawnId()}) != boss ||
            !wave.Roster.Authority->load(std::memory_order_acquire))
            return std::nullopt;
        wave.Boss = boss;
        return wave;
    }

    if (escape && !CaptureEscape(*bot, *instance, wave))
        return std::nullopt;
    auto const& sources = bot->GetThreatMgr().GetThreatenedByMeList();
    if (sources.size() > 64)
        return std::nullopt;
    for (auto const& [id, reference] : sources)
    {
        auto* enemy = map->GetCreature(id);
        if (!enemy || !reference || reference->GetOwner() != enemy)
            continue;
        if (escape)
        {
            auto* summon = enemy->ToTempSummon();
            if (!summon || enemy->GetSpawnId() || !enemy->IsInWorld() || !enemy->IsAlive() || enemy->FindMap() != map ||
                !enemy->InSamePhase(bot) || enemy->IsDuringRemoveFromWorld() || enemy->IsInEvadeMode() ||
                !enemy->IsAIEnabled || !enemy->AI() || enemy->GetCharmerGUID() || enemy->IsControlledByPlayer() ||
                !enemy->IsEngagedBy(bot) || !bot->IsInCombatWith(enemy))
                continue;
            auto expected =
                HoRWave::EscapeSummon(enemy->GetEntry(), enemy->GetUInt32Value(UNIT_CREATED_BY_SPELL),
                                      summon->GetSummonerGUID().GetRawValue(), wave.King->GetGUID().GetRawValue());
            auto const& home = enemy->GetHomePosition();
            if (expected.empty() || enemy->GetScriptName() != expected ||
                summon->GetSummonType() != TEMPSUMMON_DEAD_DESPAWN ||
                !HoRWave::WallHome(home.GetPositionX(), home.GetPositionY(), home.GetPositionZ()))
                continue;
            if (Controlled(*enemy, wave))
                wave.Protected.insert(id);
            else if (enemy->isTargetableForAttack() && bot->IsValidAttackTarget(enemy))
                wave.Enemies.push_back(enemy);
            continue;
        }
        auto script = HoRWave::Script(enemy->GetEntry(), enemy->GetSpawnId());
        if (script.empty() || enemy->GetScriptName() != script || !enemy->IsVisible() || !enemy->IsAIEnabled ||
            !enemy->AI() || enemy->IsDuringRemoveFromWorld() || enemy->IsInEvadeMode() ||
            enemy->GetCharmerOrOwnerGUID() || enemy->IsControlledByPlayer() || !enemy->IsEngagedBy(bot) ||
            !bot->IsInCombatWith(enemy) || enemy->HasUnitFlag(UNIT_FLAG_NOT_SELECTABLE) ||
            enemy->HasUnitFlag(UNIT_FLAG_NON_ATTACKABLE) ||
            FindNativeThreatTarget(bot, {668, enemy->GetEntry(), "instance_halls_of_reflection",
                                         NativeThreatSourceKind::Spawn, enemy->GetSpawnId()}) != enemy)
            continue;
        if (Controlled(*enemy, wave))
        {
            wave.Protected.insert(id);
            continue;
        }
        wave.Enemies.push_back(enemy);
    }
    if ((!escape && wave.Protected.empty() && wave.Enemies.empty()) ||
        !wave.Roster.Authority->load(std::memory_order_acquire))
        return std::nullopt;
    return wave;
}

HoRWave::Priority Interrupt(Creature& enemy)
{
    auto* cast = enemy.GetCurrentSpell(CURRENT_GENERIC_SPELL);
    if (!cast || cast->GetCaster() != &enemy || cast->IsTriggered() || !cast->IsInterruptable() ||
        cast->GetCurrentContainer() != CURRENT_GENERIC_SPELL || cast->getState() != SPELL_STATE_PREPARING ||
        cast->GetCastTimeRemaining() <= 0 || !cast->GetSpellInfo() ||
        !PlayerbotPve::InterruptibleCreatureSpell(*cast->GetSpellInfo(), false))
        return {};
    unsigned rank = HoRWave::InterruptRank(enemy.GetEntry(), cast->GetSpellInfo()->Id, enemy.GetMap()->IsHeroic());
    if (rank == 5 && !cast->GetSpellInfo()->HasEffect(SPELL_EFFECT_HEAL))
        return {};
    return {enemy.GetGUID().GetRawValue(), rank, static_cast<uint32>(cast->GetCastTimeRemaining())};
}

Unit* Focus(PlayerbotAI& ai, Wave const& wave)
{
    auto* bot = ai.GetBot();
    bool tank = wave.Escort && wave.Assigned == Role::Tank;
    if ((!tank && (wave.Assigned != Role::Damage || PlayerbotAI::IsTank(bot))) || PlayerbotAI::IsHeal(bot) ||
        WaitForAttackStrategy::ShouldWait(&ai) || bot->IsNonMeleeSpellCast(false))
        return nullptr;
    HoRWave::Priority best;
    Creature* chosen = nullptr;
    for (auto* enemy : wave.Enemies)
    {
        auto guid = enemy->GetGUID().GetRawValue();
        if (!HoRWave::MayFocus(guid, false, wave.HumanLed, wave.Order.GetRawValue()) ||
            !bot->IsWithinDistInMap(enemy, 40.0f) || !bot->IsWithinLOSInMap(enemy))
            continue;
        if (wave.Escort && !SafeEngagement(wave, *enemy))
            continue;
        auto* victim = enemy->GetVictim();
        bool healer =
            victim && std::any_of(wave.Party.begin(), wave.Party.end(), [&](auto* player)
                                  { return player == victim && Assignment(*player, wave.Roster) == Role::Healer; });
        auto rank = HoRWave::FocusRank(enemy->GetEntry(), Interrupt(*enemy).Rank, healer);
        if (wave.Escort)
        {
            // Let the tank receive approaching summons instead of charging into Winter.
            bool loose = victim && victim != bot &&
                         std::any_of(wave.Party.begin(), wave.Party.end(),
                                     [&](auto* player) { return player->IsAlive() && player == victim; });
            if (tank && !bot->IsWithinMeleeRange(enemy))
                continue;
            rank = HoRWave::EscapePriority(enemy->GetEntry(), healer, tank, loose, Interrupt(*enemy).Rank == 4);
        }
        HoRWave::Priority candidate{guid, rank, static_cast<uint32>(enemy->GetHealthPct() * 100)};
        if (candidate.Better(best))
        {
            best = candidate;
            chosen = enemy;
        }
    }
    return chosen;
}

class FocusAction : public AttackAction
{
public:
    FocusAction(PlayerbotAI* ai) : AttackAction(ai, "hor wave focus") {}
    Unit* GetTarget() override
    {
        auto wave = Observe(*botAI);
        return wave ? Focus(*botAI, *wave) : nullptr;
    }
    bool isUseful() override
    {
        auto* target = GetTarget();
        return target && AI_VALUE(Unit*, "current target") != target;
    }
    bool Execute(Event) override
    {
        auto* target = GetTarget();
        return target && AI_VALUE(Unit*, "current target") != target && Attack(target);
    }
};

enum class Response
{
    Heal,
    Pickup,
    Kick,
    Cleanse,
    Shield,
    Focus
};

struct Plan
{
    Unit* Target = nullptr;
    uint32 SpellId = 0;
    std::string Name;
};

bool HealPending(Player& member, Wave const& wave)
{
    for (auto* peer : wave.Party)
    {
        auto* spell = peer->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        if (peer->IsAlive() && spell && spell->getState() == SPELL_STATE_PREPARING &&
            spell->m_targets.GetUnitTarget() == &member && spell->GetSpellInfo() &&
            spell->GetSpellInfo()->HasEffect(SPELL_EFFECT_HEAL))
            return true;
    }
    return false;
}

uint32 ReadySpell(PlayerbotAI& ai, std::string const& name, uint32 root, SpellEffects effect)
{
    auto* player = ai.GetBot();
    uint32 id = ai.GetAiObjectContext()->GetValue<uint32>("spell id", name)->Get();
    auto const* info = sSpellMgr->GetSpellInfo(id);
    return info && info->GetFirstRankSpell() && info->GetFirstRankSpell()->Id == root && info->HasEffect(effect) &&
                   player->HasActiveSpell(id) && player->GetSpellHistory()->IsReady(info) &&
                   !player->GetSpellHistory()->HasGlobalCooldown(info)
               ? id
               : 0;
}

bool Admitted(PlayerbotAI& ai, uint32 id, Unit* target)
{
    auto* player = ai.GetBot();
    auto const* info = sSpellMgr->GetSpellInfo(id);
    auto budget = PlayerbotPve::ForecastAvailableSupportBudget(*player, id);
    if (!info || !info->RangeEntry || !budget || (budget->CastOccupancy > 1 && player->isMoving()))
        return false;
    if (info->RangeEntry->Flags & SPELL_RANGE_MELEE)
    {
        if (!player->IsWithinMeleeRange(target))
            return false;
    }
    else if (target != player)
    {
        auto range = PlayerbotPve::ObserveSupportSpellMaximumRange(*player, *target, *info);
        if (!range || !player->IsWithinDistInMap(target, *range))
            return false;
    }
    return PlayerbotPve::AllowPveRunWaitingSpell(ai, id, target) &&
           PlayerbotPve::SupportExecutionPolicy::AllowSpell(ai, id, target);
}

// The well is a ground aura. Its periodic spell targets the affected unit
// itself (SpellAuraEffects.cpp::HandlePeriodicTriggerSpellAuraTick).
Aura* WellCurse(Player& member, Creature& boss)
{
    if (boss.GetEntry() != HoRWave::Marwyn)
        return nullptr;
    auto id = boss.GetMap()->IsHeroic() ? 72450u : 72383u;
    auto* aura = member.GetAura(id, member.GetGUID());
    return aura ? aura : member.GetAura(id, boss.GetGUID());
}

}  // namespace

namespace HoRNative
{
Aura* Despair(Player& member, Creature& boss)
{
    if (boss.GetEntry() != HoRWave::Falric)
        return nullptr;
    auto* aura = member.GetAura(HoRWave::Despair, boss.GetGUID());
    return aura && aura->GetDuration() > 0 && aura->GetSpellInfo()->Dispel == DISPEL_MAGIC &&
                   aura->GetSpellInfo()->Effects[EFFECT_0].TriggerSpell == 72428
               ? aura
               : nullptr;
}

bool Shared(Player& member, Creature& boss)
{
    return boss.GetEntry() == HoRWave::Marwyn &&
           member.HasAura(boss.GetMap()->IsHeroic() ? 72369 : 72368, boss.GetGUID());
}

unsigned BossPressure(Player& member, Creature& boss, bool incoming)
{
    bool heroic = boss.GetMap()->IsHeroic();
    auto source = boss.GetGUID();
    bool falric = boss.GetEntry() == HoRWave::Falric;
    unsigned stage = 0;
    if (falric)
        for (auto aura : {72395u, 72396u, 72397u})
            if (member.HasAura(aura, source))
                stage = aura - 72394;
    bool horror = falric && member.HasAura(heroic ? 72452 : 72435, source);
    bool flesh = !falric && member.HasAura(heroic ? 72436 : 72363, source);
    bool vulnerable = falric ? member.HasAura(heroic ? 72453 : 72422, source) : WellCurse(member, boss) != nullptr;
    return HoRWave::BossHealRank(member.GetHealthPct(), boss.GetVictim() == &member, Shared(member, boss), flesh,
                                 vulnerable, horror, stage, incoming);
}

}  // namespace HoRNative

namespace
{
using HoRNative::BossPressure;
using HoRNative::Shared;

Plan Heal(PlayerbotAI& ai, Wave const& wave)
{
    auto* bot = ai.GetBot();
    if (wave.Assigned != Role::Healer || ai.HasStrategy("focus heal targets", BOT_STATE_COMBAT) ||
        !ai.GetAiObjectContext()->GetValue<std::list<ObjectGuid>>("focus heal targets")->Get().empty())
        return {};
    uint32 id = 0;
    switch (bot->getClass())
    {
        case CLASS_PRIEST:
            id = ReadySpell(ai, "flash heal", 2061, SPELL_EFFECT_HEAL);
            break;
        case CLASS_DRUID:
            id = ReadySpell(ai, "nourish", 50464, SPELL_EFFECT_HEAL);
            break;
        case CLASS_PALADIN:
            id = ReadySpell(ai, "flash of light", 19750, SPELL_EFFECT_HEAL);
            break;
        case CLASS_SHAMAN:
            id = ReadySpell(ai, "lesser healing wave", 8004, SPELL_EFFECT_HEAL);
            break;
        default:
            return {};
    }
    if (!id)
        return {};
    Plan chosen;
    HoRWave::Priority best;
    bool heroic = bot->GetMap()->IsHeroic();
    for (auto* member : wave.Party)
    {
        if (!member->IsAlive() || !member->IsInCombat() || member->GetCharmerGUID() ||
            !bot->IsValidAssistTarget(member) || !bot->IsWithinLOSInMap(member) ||
            member->GetMaxNegativeAuraModifier(SPELL_AURA_MOD_HEALING_PCT) <= -100)
            continue;
        bool attacked = false, periodic = false;
        for (auto* enemy : wave.Enemies)
        {
            attacked |= enemy->GetVictim() == member;
            auto source = enemy->GetGUID();
            if (wave.Escort)
            {
                periodic |=
                    member->HasAura(heroic ? 70183 : 70144, source) || member->HasAura(heroic ? 70181 : 70176, source);
                continue;
            }
            // SpellDifficulty rows 2157, 2134, 2161 and 2162.
            periodic |=
                member->HasAura(heroic ? 72319 : 72318, source) || member->HasAura(heroic ? 72121 : 72120, source) ||
                member->HasAura(heroic ? 72330 : 72329, source) || member->HasAura(heroic ? 72334 : 72333, source);
        }
        float health = member->GetHealthPct();
        bool incoming = HealPending(*member, wave);
        auto rank = wave.Boss ? BossPressure(*member, *wave.Boss, incoming)
                              : HoRWave::HealRank(health, attacked, periodic, incoming);
        if (!rank)
            continue;
        HoRWave::Priority candidate{member->GetGUID().GetRawValue(), rank, static_cast<uint32>(health * 100)};
        if (candidate.Better(best) && Admitted(ai, id, member))
        {
            best = candidate;
            chosen = {member, id, {}};
        }
    }
    return chosen;
}

Plan Kick(PlayerbotAI& ai, Wave const& wave)
{
    auto* bot = ai.GetBot();
    if (wave.Assigned == Role::Healer || bot->GetHealthPct() <= 25)
        return {};
    Plan chosen;
    HoRWave::Priority best;
    auto consider = [&](char const* name, uint32 root)
    {
        uint32 id = ReadySpell(ai, name, root, SPELL_EFFECT_INTERRUPT_CAST);
        if (!id)
            return;
        for (auto* enemy : wave.Enemies)
        {
            auto candidate = Interrupt(*enemy);
            if (candidate.Better(best) &&
                !static_cast<Unit*>(enemy)->IsImmunedToSpell(sSpellMgr->GetSpellInfo(id), bot) &&
                bot->IsWithinLOSInMap(enemy) && Admitted(ai, id, enemy))
            {
                best = candidate;
                chosen = {enemy, id, name};
            }
        }
    };
    switch (bot->getClass())
    {
        case CLASS_ROGUE:
            consider("kick", 1766);
            break;
        case CLASS_WARRIOR:
            consider("pummel", 6552);
            consider("shield bash", 72);
            break;
        case CLASS_DEATH_KNIGHT:
            consider("mind freeze", 47528);
            break;
        case CLASS_MAGE:
            consider("counterspell", 2139);
            break;
        case CLASS_SHAMAN:
            consider("wind shear", 57994);
            break;
    }
    return chosen;
}

bool DispelPending(Player& target, Wave const& wave, uint32 kind)
{
    for (auto* peer : wave.Party)
    {
        auto* cast = peer->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        if (!cast || !peer->IsAlive() || cast->getState() != SPELL_STATE_PREPARING || !cast->GetSpellInfo())
            continue;
        if (cast->m_targets.GetUnitTarget() != &target && cast->GetSpellInfo()->Id != 32375)
            continue;
        for (auto const& effect : cast->GetSpellInfo()->GetEffects())
            if (effect.Effect == SPELL_EFFECT_DISPEL && effect.MiscValue == static_cast<int32>(kind))
                return true;
    }
    return false;
}

// SpellDifficulty.dbc 1584 (10s Curse of Doom) and 1582 (8s Vomit Spray).
// Only an observed hostile source can nominate a dispel. Recheck spell kind,
// range and the pending direct dispel on every execution.
Plan EscapeCleanse(PlayerbotAI& ai, Wave const& wave)
{
    auto* bot = ai.GetBot();
    if (bot->GetHealthPct() <= 25 ||
        (wave.Assigned == Role::Healer &&
         std::any_of(wave.Party.begin(), wave.Party.end(), [&](auto* p)
                     { return p->IsAlive() && p->GetHealthPct() <= 30 && bot->IsWithinDistInMap(p, 40.0f); })))
        return {};
    bool heroic = bot->GetMap()->IsHeroic();
    uint32 curse = 0, disease = 0;
    switch (bot->getClass())
    {
        case CLASS_MAGE:
            curse = ReadySpell(ai, "remove curse", 475, SPELL_EFFECT_DISPEL);
            break;
        case CLASS_DRUID:
            curse = ReadySpell(ai, "remove curse", 2782, SPELL_EFFECT_DISPEL);
            break;
        case CLASS_PALADIN:
            disease = ReadySpell(ai, "cleanse", 4987, SPELL_EFFECT_DISPEL);
            break;
        case CLASS_PRIEST:
            disease = ReadySpell(ai, "cure disease", 528, SPELL_EFFECT_DISPEL);
            break;
        case CLASS_SHAMAN:
            curse = ReadySpell(ai, "cleanse spirit", 51886, SPELL_EFFECT_DISPEL);
            disease = curse ? curse : ReadySpell(ai, "cure toxins", 526, SPELL_EFFECT_DISPEL);
            break;
    }
    Plan chosen;
    HoRWave::Priority best;
    for (auto* enemy : wave.Enemies)
    {
        bool doom = enemy->GetEntry() == HoRWave::Witch;
        auto id = doom ? curse : disease;
        if (!id || (!doom && enemy->GetEntry() != HoRWave::Abomination))
            continue;
        auto kind = doom ? DISPEL_CURSE : DISPEL_DISEASE;
        auto const* info = sSpellMgr->GetSpellInfo(id);
        if (!info || std::none_of(std::begin(info->Effects), std::end(info->Effects),
                                  [&](auto const& effect) {
                                      return effect.Effect == SPELL_EFFECT_DISPEL &&
                                             effect.MiscValue == static_cast<int32>(kind);
                                  }))
            continue;
        auto debuff = doom ? (heroic ? 70183 : 70144) : (heroic ? 70181 : 70176);
        for (auto* member : wave.Party)
        {
            auto* aura = member->GetAura(debuff, enemy->GetGUID());
            if (!aura || aura->GetDuration() <= 0 || aura->GetSpellInfo()->Dispel != kind || !member->IsAlive() ||
                !member->IsInCombat() || member->GetCharmerGUID() || !bot->IsValidAssistTarget(member) ||
                !bot->IsWithinLOSInMap(member) || DispelPending(*member, wave, kind))
                continue;
            unsigned rank = doom ? 3 : enemy->GetVictim() == member ? 2 : 1;
            HoRWave::Priority candidate{member->GetGUID().GetRawValue(), rank,
                                        static_cast<uint32>(aura->GetDuration())};
            if (candidate.Better(best) && Admitted(ai, id, member))
            {
                chosen = {member, id, {}};
                best = candidate;
            }
        }
    }
    return chosen;
}

Plan Cleanse(PlayerbotAI& ai, Wave const& wave)
{
    auto* bot = ai.GetBot();
    if (!wave.Boss || bot->GetHealthPct() <= 25)
        return {};
    bool falric = wave.Boss->GetEntry() == HoRWave::Falric;
    auto kind = falric ? DISPEL_MAGIC : DISPEL_CURSE;
    uint32 id = 0;
    if (falric)
    {
        if (bot->getClass() == CLASS_PRIEST)
            id = ReadySpell(ai, "dispel magic", 527, SPELL_EFFECT_DISPEL);
        else if (bot->getClass() == CLASS_PALADIN)
            id = ReadySpell(ai, "cleanse", 4987, SPELL_EFFECT_DISPEL);
    }
    else
    {
        if (bot->getClass() == CLASS_MAGE)
            id = ReadySpell(ai, "remove curse", 475, SPELL_EFFECT_DISPEL);
        else if (bot->getClass() == CLASS_DRUID)
            id = ReadySpell(ai, "remove curse", 2782, SPELL_EFFECT_DISPEL);
        else if (bot->getClass() == CLASS_SHAMAN)
            id = ReadySpell(ai, "cleanse spirit", 51886, SPELL_EFFECT_DISPEL);
    }
    auto const* info = id ? sSpellMgr->GetSpellInfo(id) : nullptr;
    if (!info ||
        std::none_of(std::begin(info->Effects), std::end(info->Effects), [&](auto const& effect)
                     { return effect.Effect == SPELL_EFFECT_DISPEL && effect.MiscValue == static_cast<int32>(kind); }))
        return {};
    bool rescueNeeded = wave.Assigned == Role::Healer &&
                        std::any_of(wave.Party.begin(), wave.Party.end(),
                                    [&](auto* player)
                                    {
                                        return player->IsAlive() && player->GetHealthPct() <= 25 &&
                                               bot->IsWithinDistInMap(player, 40.0f) && bot->IsWithinLOSInMap(player);
                                    });
    Plan chosen;
    HoRWave::Priority best;
    for (auto* member : wave.Party)
    {
        auto* aura = falric ? HoRNative::Despair(*member, *wave.Boss) : WellCurse(*member, *wave.Boss);
        if (!aura || aura->GetDuration() <= 0 || aura->GetSpellInfo()->Dispel != kind || !member->IsAlive() ||
            !member->IsInCombat() || member->GetCharmerGUID() || !bot->IsValidAssistTarget(member) ||
            !bot->IsWithinLOSInMap(member))
            continue;
        unsigned rank = HoRWave::CleanseRank(falric, Assignment(*member, wave.Roster) == Role::Healer,
                                             wave.Boss->GetVictim() == member, Shared(*member, *wave.Boss),
                                             aura->GetDuration(), DispelPending(*member, wave, kind), rescueNeeded);
        auto urgency =
            falric ? static_cast<uint32>(aura->GetDuration()) : static_cast<uint32>(member->GetHealthPct() * 100);
        HoRWave::Priority candidate{member->GetGUID().GetRawValue(), rank, urgency};
        if (candidate.Better(best) && Admitted(ai, id, member))
        {
            chosen = {member, id, {}};
            best = candidate;
        }
    }
    return chosen;
}

// Defiling Horror has mechanic 24, not Fear Ward's 5. SpellInfoCorrections
// gives both effects 200 yd. Protect the healer before control is lost,
// then cover an exposed tank. No assumptions about the event clock.
Plan Shield(PlayerbotAI& ai, Wave const& wave)
{
    auto* bot = ai.GetBot();
    if (!wave.Boss || wave.Boss->GetEntry() != HoRWave::Falric || bot->getClass() != CLASS_PRIEST ||
        ai.HasStrategy("focus heal targets", BOT_STATE_COMBAT) ||
        !ai.GetAiObjectContext()->GetValue<std::list<ObjectGuid>>("focus heal targets")->Get().empty())
        return {};
    auto id = ReadySpell(ai, "power word: shield", 17, SPELL_EFFECT_APPLY_AURA);
    if (!id)
        return {};
    Plan chosen;
    HoRWave::Priority best;
    for (auto* member : wave.Party)
    {
        if (!member->IsAlive() || !member->IsInCombat() || member->GetCharmerGUID() || member->HasAura(6788) ||
            member->HasAuraType(SPELL_AURA_SCHOOL_ABSORB) || !bot->IsValidAssistTarget(member) ||
            !bot->IsWithinLOSInMap(member))
            continue;
        bool healer = Assignment(*member, wave.Roster) == Role::Healer;
        if (!healer && wave.Boss->GetVictim() != member)
            continue;
        HoRWave::Priority candidate{member->GetGUID().GetRawValue(), healer ? 2u : 1u,
                                    static_cast<uint32>(member->GetHealthPct() * 100)};
        if (candidate.Better(best) && Admitted(ai, id, member))
        {
            chosen = {member, id, {}};
            best = candidate;
        }
    }
    return chosen;
}

bool TauntCovered(Creature& enemy, Wave const& wave)
{
    if (enemy.HasAuraType(SPELL_AURA_MOD_TAUNT))
        return true;
    for (auto* peer : wave.Party)
    {
        auto* cast = peer->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        if (cast && cast->getState() == SPELL_STATE_PREPARING && cast->m_targets.GetUnitTarget() == &enemy &&
            cast->GetSpellInfo() &&
            (cast->GetSpellInfo()->HasEffect(SPELL_EFFECT_ATTACK_ME) ||
             cast->GetSpellInfo()->HasAura(SPELL_AURA_MOD_TAUNT)))
            return true;
    }
    return false;
}

// halls_of_reflection.cpp: npc_hor_lich_king::JustSummoned adds 1000 threat
// on the nearest player. npc_hor_raging_ghoul can retarget for Leap (70150).
// Wait for actual melee contact and matching native threat before peeling.
// Receive from the escort's side without starting an attack or a chase.
Plan EscapePickup(PlayerbotAI& ai, Wave const& wave)
{
    auto* bot = ai.GetBot();
    auto* king = wave.King;
    if (!king || !wave.Escort || wave.Assigned != Role::Tank || PlayerbotAI::IsHeal(bot) ||
        ai.GetSupportState().Intent() || WaitForAttackStrategy::ShouldWait(&ai) ||
        bot->GetExactDist(wave.Escort) >= 22 ||
        HoRWave::CaptureRisk(wave.Winter, wave.Escort->GetPositionX(), wave.Escort->GetExactDist2d(king)))
        return {};
    float dx = bot->GetPositionX() - king->GetPositionX(), dy = bot->GetPositionY() - king->GetPositionY();
    if (!HoRWave::SafeSummonPosition(wave.Winter, bot->GetExactDist2d(king), dx, dy) ||
        (wave.Winter && bot->GetExactDist2d(king) < 16))
        return {};
    auto id = EncounterHelpers::EncounterTauntSpell(*bot);
    auto const* info = id ? sSpellMgr->GetSpellInfo(id) : nullptr;
    if (!info || !bot->HasActiveSpell(id) || !info->Effects[0].IsEffect(SPELL_EFFECT_ATTACK_ME) ||
        info->Effects[1].ApplyAuraName != SPELL_AURA_MOD_TAUNT || info->IsTargetingArea() ||
        !bot->GetSpellHistory()->IsReady(info) || bot->GetSpellHistory()->HasGlobalCooldown(info))
        return {};
    HoRWave::Priority best;
    Plan chosen;
    for (auto* member : wave.Party)
    {
        if (member == bot)
            continue;
        auto role = Assignment(*member, wave.Roster);
        if (role != Role::Healer && role != Role::Damage)
            return {};  // No implicit tank swap or unresolved role.
        if (!member->IsAlive() || member->GetCharmerGUID() || member->GetVehicle() || member->GetTransport())
            continue;
        for (auto* enemy : wave.Enemies)
        {
            if (enemy->GetVictim() != member || enemy->GetThreatMgr().GetLastVictim() != member ||
                !enemy->IsEngagedBy(member) || !enemy->IsInCombatWith(member) || !SafeEngagement(wave, *enemy) ||
                enemy->IsEvadingAttacks() || enemy->HasUnitState(UNIT_STATE_JUMPING | UNIT_STATE_CHARGING))
                continue;
            auto guid = enemy->GetGUID().GetRawValue();
            unsigned rank = HoRWave::EscapePickupRank(
                enemy->GetEntry(), guid, role == Role::Healer, enemy->IsWithinMeleeRange(member),
                TauntCovered(*enemy, wave), Controlled(*enemy, wave), wave.HumanLed, wave.Order.GetRawValue());
            HoRWave::Priority candidate{guid, rank, static_cast<uint32>(member->GetHealthPct() * 100)};
            if (!candidate.Better(best) || !bot->IsWithinLOSInMap(enemy) ||
                (wave.Winter && !HoRWave::EscapeSegment(enemy->GetPositionX() - king->GetPositionX(),
                                                        enemy->GetPositionY() - king->GetPositionY(), dx, dy)) ||
                static_cast<Unit&>(*enemy).IsImmunedToSpell(info, bot) ||
                enemy->IsImmunedToSpellEffect(info, EFFECT_0, bot) ||
                enemy->IsImmunedToSpellEffect(info, EFFECT_1, bot) || !Admitted(ai, id, enemy))
                continue;
            chosen = {enemy, id, {}};
            best = candidate;
        }
    }
    return chosen;
}

Plan SelectResponse(PlayerbotAI& ai, Response response)
{
    auto wave = Observe(ai, response != Response::Focus && response != Response::Kick && response != Response::Pickup);
    if (!wave || ai.GetBot()->IsNonMeleeSpellCast(false))
        return {};
    if (response == Response::Pickup)
        return EscapePickup(ai, *wave);
    if (response == Response::Cleanse)
        return wave->Escort ? EscapeCleanse(ai, *wave) : Cleanse(ai, *wave);
    if (response == Response::Shield)
        return Shield(ai, *wave);
    if (response == Response::Focus)
    {
        auto* target = Focus(ai, *wave);
        if (!target || target == ai.GetAiObjectContext()->GetValue<Unit*>("current target")->Get())
            return {};
        return {target, 0, {}};
    }
    return response == Response::Heal ? Heal(ai, *wave) : Kick(ai, *wave);
}

bool Coordinate(PlayerbotAI& ai, Plan const& plan, bool execute)
{
    return PlayerbotPve::CoordinatePveInterrupt(ai, plan.Target, plan.Name, plan.SpellId, execute).value_or(false);
}

class WaveSpellAction : public Action
{
public:
    WaveSpellAction(PlayerbotAI* ai, Response response)
        : Action(ai, response == Response::Heal      ? "hor wave heal"
                     : response == Response::Pickup  ? "hor escape pickup"
                     : response == Response::Cleanse ? "hor boss cleanse"
                     : response == Response::Shield  ? "hor falric shield"
                                                     : "hor wave interrupt"),
          _response(response)
    {
    }

    Unit* GetTarget() override { return SelectResponse(*botAI, _response).Target; }
    uint32 GetSupportSpellId() override { return SelectResponse(*botAI, _response).SpellId; }
    bool isUseful() override { return GetTarget() != nullptr; }
    bool isPossible() override
    {
        auto plan = SelectResponse(*botAI, _response);
        return plan.Target && (_response != Response::Kick || Coordinate(*botAI, plan, false));
    }
    bool Execute(Event) override
    {
        auto plan = SelectResponse(*botAI, _response);
        if (!plan.Target || !botAI->CanCastSpell(plan.SpellId, plan.Target))
            return false;
        auto selected = bot->GetTarget();
        bool cast =
            _response != Response::Kick ? botAI->CastSpell(plan.SpellId, plan.Target) : Coordinate(*botAI, plan, true);
        if (bot->GetTarget() == plan.Target->GetGUID() && selected != bot->GetTarget())
            bot->SetSelection(selected);
        return cast;
    }

private:
    Response _response;
};

class WaveTrigger : public Trigger
{
public:
    WaveTrigger(PlayerbotAI* ai, char const* name, Response response) : Trigger(ai, name, 0), _response(response) {}
    bool IsActive() override
    {
        auto plan = SelectResponse(*botAI, _response);
        return plan.Target && (_response != Response::Kick || Coordinate(*botAI, plan, false));
    }

private:
    Response _response;
};

// Original 72362 is a dynamic object with a 3 yd radius, 8 s duration,
// 2 s pulses and a 13 s recast. The subsequent curse can outlast the well.
DynamicObject* CurrentWell(PlayerbotAI& ai)
{
    auto* bot = ai.GetBot();
    if (ai.HasStrategy("stay", BOT_STATE_COMBAT) || ai.HasStrategy("stay", BOT_STATE_NON_COMBAT) ||
        bot->HasUnitState(UNIT_STATE_ROOT) || bot->IsNonMeleeSpellCast(false) || bot->IsInFlight() || bot->IsFlying() ||
        bot->isSwimming())
        return nullptr;
    auto wave = Observe(ai, true);
    auto* boss = wave ? wave->Boss : nullptr;
    if (!boss || boss->GetEntry() != HoRWave::Marwyn)
        return nullptr;
    auto* well = boss->GetDynObject(HoRWave::Well);
    if (!well || well->GetCaster() != boss || well->GetCasterGUID() != boss->GetGUID() || !well->IsInWorld() ||
        well->FindMap() != bot->FindMap() || !well->InSamePhase(bot) || well->GetSpellId() != HoRWave::Well ||
        !HoRWave::NeedsWellExit(well->GetRadius(), bot->GetExactDist2d(well),
                                bot->GetPositionZ() - well->GetPositionZ(), well->GetDuration()))
        return nullptr;
    return well;
}

class WellTrigger : public Trigger
{
public:
    WellTrigger(PlayerbotAI* ai) : Trigger(ai, "hor marwyn well", 0) {}
    bool IsActive() override { return CurrentWell(*botAI) != nullptr; }
};

class WellAction : public MovementAction
{
public:
    WellAction(PlayerbotAI* ai) : MovementAction(ai, "hor marwyn well") {}
    bool isUseful() override { return CurrentWell(*botAI) != nullptr; }

    bool Execute(Event) override
    {
        auto* well = CurrentWell(*botAI);
        if (!well || !IsMovingAllowed() || !PlayerbotPve::AllowPveRunWaitingAction(*botAI, *this))
            return false;
        float start = bot->GetExactDist2d(well);
        float radius = well->GetRadius();
        float angle = start > 0.1f ? well->GetAngle(bot) : bot->GetOrientation();
        auto* boss = well->GetCaster();
        // Keep a tank in melee where possible. Reject routes turning back into the pool.
        std::optional<Position> fallback;
        for (int step : {0, 1, -1, 2, -2, 3, -3})
        {
            float heading = angle + static_cast<float>(step) * 0.5235988f;
            float x = well->GetPositionX() + (radius + 2.0f) * std::cos(heading);
            float y = well->GetPositionY() + (radius + 2.0f) * std::sin(heading);
            // The paired three-float overload passes a squared distance; use the relative-angle form.
            auto end = bot->GetFirstCollisionPosition(bot->GetExactDist2d(x, y), bot->GetRelativeAngle(x, y));
            float z = end.GetPositionZ();
            x = end.GetPositionX();
            y = end.GetPositionY();
            if (!bot->IsWithinLOS(x, y, z + 1.0f) || !boss->IsWithinLOS(x, y, z + 1.0f) ||
                end.GetExactDist(boss) > std::max(35.0f, bot->GetExactDist(boss)))
                continue;
            auto path = PlayerbotPve::ObservePveGroundPath(*bot, {x, y, z});
            if (!path ||
                !HoRWave::SafeExit(radius, start, end.GetExactDist2d(well), path->Length, z - bot->GetPositionZ()))
                continue;
            float previous = start;
            bool outward = true;
            for (auto const& point : path->Points)
            {
                auto distance = well->GetExactDist2d(point[0], point[1]);
                if (!std::isfinite(distance) || distance + 0.1f < previous)
                {
                    outward = false;
                    break;
                }
                previous = std::max(previous, distance);
            }
            if (!outward || previous < radius + 1.0f)
                continue;
            if (!fallback || end.GetExactDist(boss) < fallback->GetExactDist(boss))
                fallback = end;
            if (boss->GetVictim() != bot || end.GetExactDist(boss) <= bot->GetMeleeRange(boss))
                break;
        }
        if (!fallback || CurrentWell(*botAI) != well || !PlayerbotPve::AllowPveRunWaitingAction(*botAI, *this))
            return false;
        return MoveTo(668, fallback->GetPositionX(), fallback->GetPositionY(), fallback->GetPositionZ(), false, false,
                      true, true, MovementPriority::MOVEMENT_COMBAT, true);
    }
};

bool ProtectSharedTarget(PlayerbotAI& ai, Action* action)
{
    auto* spell = dynamic_cast<CastSpellAction*>(action);
    if (!spell)
        return false;
    auto name = spell->getSpell();
    if (name != "dispel magic" && name != "mass dispel" && name != "cleanse")
        return false;
    auto wave = Observe(ai, true);
    if (!wave || !wave->Boss || wave->Boss->GetEntry() != HoRWave::Marwyn)
        return false;
    auto* info = sSpellMgr->GetSpellInfo(spell->GetSupportSpellId());
    bool magic =
        info && std::any_of(std::begin(info->Effects), std::end(info->Effects), [](auto const& effect)
                            { return effect.Effect == SPELL_EFFECT_DISPEL && effect.MiscValue == DISPEL_MAGIC; });
    bool mass = name == "mass dispel";
    auto* target = mass ? nullptr : action->GetTarget();
    for (auto* member : wave->Party)
        if (member->IsAlive() && Shared(*member, *wave->Boss) &&
            HoRWave::ProtectShared(magic, mass, member == target, true))
            return true;
    return false;
}

// Follow only the live escort, never predict a wall release from elapsed time
// or an empty threat list. npc_hor_lich_king schedules more summons mid-wave.
struct EscapeStep
{
    Creature* King;
    Creature* Escort;
    Player* Guide;
    bool Winter;
};

std::optional<EscapeStep> EscapeIntent(PlayerbotAI& ai)
{
    auto* bot = ai.GetBot();
    if (bot->HasUnitState(UNIT_STATE_ROOT) || bot->IsNonMeleeSpellCast(false) || bot->IsInFlight() || bot->IsFlying() ||
        bot->isSwimming() || bot->IsFalling())
        return std::nullopt;
    auto wave = Observe(ai);
    if (!wave || !wave->Escort)
        return std::nullopt;
    auto* king = wave->King;
    auto* escort = wave->Escort;
    bool danger = wave->Winter &&
                  (bot->GetExactDist2d(king) < 16 || HoRWave::ZapRisk(bot->GetPositionX() - king->GetPositionX(),
                                                                      bot->GetPositionY() - king->GetPositionY()));
    bool stay = ai.HasStrategy("stay", BOT_STATE_COMBAT) || ai.HasStrategy("stay", BOT_STATE_NON_COMBAT);
    Player* guide = nullptr;
    if (wave->HumanLed)
        for (auto* member : wave->Party)
            if (member->GetSession()->GetSessionOrigin() == SessionOrigin::HumanClient &&
                (member == ai.GetMaster() || member->GetGUID().GetRawValue() == wave->Roster.LeaderGuid) &&
                member->IsAlive() && !member->GetCharmerGUID() && !member->GetVehicle() && !member->GetTransport())
            {
                guide = member;
                if (member == ai.GetMaster())
                    break;
            }
    if (!HoRWave::EscortMove(bot->GetExactDist(escort), danger, wave->HumanLed, guide != nullptr, stay) ||
        HoRWave::CaptureRisk(wave->Winter, escort->GetPositionX(), escort->GetExactDist2d(king)))
        return std::nullopt;
    // At a wall, finish the local pack before regrouping unless threatened.
    if (!danger && !escort->isMoving() && bot->GetExactDist(escort) < 22 && !wave->Enemies.empty())
        return std::nullopt;
    if (!danger && wave->Assigned == Role::Healer)
        for (auto* member : wave->Party)
            if (member->IsAlive() && member->GetHealthPct() <= 30 && bot->IsWithinDistInMap(member, 40.0f) &&
                bot->IsWithinLOSInMap(member))
                return std::nullopt;
    return EscapeStep{king, escort, guide, wave->Winter};
}

class EscapeTrigger : public Trigger
{
public:
    EscapeTrigger(PlayerbotAI* ai) : Trigger(ai, "hor escort regroup", 0) {}
    bool IsActive() override { return EscapeIntent(*botAI).has_value(); }
};

class EscapeAction : public MovementAction
{
public:
    EscapeAction(PlayerbotAI* ai) : MovementAction(ai, "hor escort regroup") {}
    bool isUseful() override { return EscapeIntent(*botAI).has_value(); }

    bool Execute(Event) override
    {
        auto step = EscapeIntent(*botAI);
        if (!step || !IsMovingAllowed() || !PlayerbotPve::AllowPveRunWaitingAction(*botAI, *this))
            return false;
        auto* king = step->King;
        auto* escort = step->Escort;
        auto* guide = step->Guide;
        float start = bot->GetExactDist(escort);
        float horizontal = bot->GetExactDist2d(escort);
        if (horizontal < 2.0f || !std::isfinite(horizontal))
            return false;
        // Never pass the escort or drag a player-led group out of range.
        // Recompute the short ground path at execution, including the final segment.
        float heading = bot->GetRelativeAngle(escort);
        for (float limit : {16.0f, 10.0f, 6.0f})
        {
            auto end = bot->GetFirstCollisionPosition(std::min(limit, horizontal - 1.5f), heading);
            float x = end.GetPositionX(), y = end.GetPositionY(), z = end.GetPositionZ();
            if (end.GetExactDist(escort) > start - 1.0f || !bot->IsWithinLOS(x, y, z + 1.0f) ||
                (guide && end.GetExactDist(guide) > std::max(10.0f, bot->GetExactDist(guide))))
                continue;
            auto path = PlayerbotPve::ObservePveGroundPath(*bot, {x, y, z});
            if (!path || path->Length > limit + 2.0f)
                continue;
            if (step->Winter)
            {
                float ax = bot->GetPositionX() - king->GetPositionX();
                float ay = bot->GetPositionY() - king->GetPositionY();
                auto safe = [&](float px, float py)
                {
                    float bx = px - king->GetPositionX(), by = py - king->GetPositionY();
                    bool ok = HoRWave::EscapeSegment(ax, ay, bx, by);
                    ax = bx;
                    ay = by;
                    return ok;
                };
                if (!std::all_of(path->Points.begin(), path->Points.end(),
                                 [&](auto const& point) { return safe(point[0], point[1]); }) ||
                    !safe(x, y))
                    continue;
            }
            auto fresh = EscapeIntent(*botAI);
            if (!fresh || fresh->King != king || fresh->Escort != escort || fresh->Guide != guide ||
                fresh->Winter != step->Winter || !PlayerbotPve::AllowPveRunWaitingAction(*botAI, *this))
                return false;
            return MoveTo(668, x, y, z, false, false, true, true, MovementPriority::MOVEMENT_COMBAT, true);
        }
        return false;
    }
};

bool UnsafeChase(PlayerbotAI& ai, Action* action)
{
    if (!dynamic_cast<ReachMeleeAction*>(action) && !dynamic_cast<ReachSpellAction*>(action) &&
        !dynamic_cast<AttackAction*>(action))
        return false;
    auto* instance = ai.GetBot()->GetInstanceScript();
    if (!instance || instance->GetBossState(HoRWave::PursuerSlot) != IN_PROGRESS)
        return false;
    auto wave = Observe(ai);
    if (!wave || !wave->King)
        return false;
    auto* target = action->GetTarget();
    if (target == wave->King)
        return true;
    for (auto* enemy : wave->Enemies)
        if (target == enemy)
            return !SafeEngagement(*wave, *enemy);
    return false;
}
class WaveMultiplier : public Multiplier
{
public:
    WaveMultiplier(PlayerbotAI* ai) : Multiplier(ai, "hor wave") {}
    float GetValue(Action* action) override
    {
        if (!action)
            return 1.0f;
        if (ProtectSharedTarget(*botAI, action) || UnsafeChase(*botAI, action))
            return 0.0f;
        bool aoeAssist = dynamic_cast<DpsAoeAction*>(action) != nullptr;
        bool assist = aoeAssist || dynamic_cast<DpsAssistAction*>(action) != nullptr;
        bool area = aoeAssist || action->getThreatType() == Action::ActionThreatType::Aoe;
        if (!assist && !area)
            return 1.0f;
        auto wave = Observe(*botAI);
        if (wave && ((area && !wave->Protected.empty()) || (assist && Focus(*botAI, *wave))))
            return 0.0f;
        return 1.0f;
    }
};
}  // namespace

void WotlkDungeonHoRStrategy::AppendTargetExclusions(GuidSet& exclusions, TargetValueExclusionType)
{
    if (auto wave = Observe(*botAI))
    {
        exclusions.insert(wave->Protected.begin(), wave->Protected.end());
        if (wave->King)
        {
            exclusions.insert(wave->King->GetGUID());
            for (auto* add : wave->Enemies)
                if (!SafeEngagement(*wave, *add))
                    exclusions.insert(add->GetGUID());
        }
    }
}

void WotlkDungeonHoRStrategy::InitMultipliers(std::vector<Multiplier*>& multipliers)
{
    multipliers.push_back(new WaveMultiplier(botAI));
}

void WotlkDungeonHoRStrategy::InitTriggers(std::vector<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("hor escape pickup", {NextAction("hor escape pickup", ACTION_RAID + 1)}));
    triggers.push_back(new TriggerNode("hor escort regroup", {NextAction("hor escort regroup", ACTION_RAID + 7)}));
    triggers.push_back(new TriggerNode("hor marwyn well", {NextAction("hor marwyn well", ACTION_RAID + 8)}));
    triggers.push_back(new TriggerNode("hor boss cleanse", {NextAction("hor boss cleanse", ACTION_RAID + 5)}));
    triggers.push_back(new TriggerNode("hor falric shield", {NextAction("hor falric shield", ACTION_RAID + 1)}));
    triggers.push_back(new TriggerNode("hor wave heal", {NextAction("hor wave heal", ACTION_RAID + 3)}));
    triggers.push_back(new TriggerNode("hor wave interrupt", {NextAction("hor wave interrupt", ACTION_RAID + 2)}));
    triggers.push_back(new TriggerNode("hor wave focus", {NextAction("hor wave focus", ACTION_MOVE + 1)}));
}

WotlkDungeonHoRActionContext::WotlkDungeonHoRActionContext()
{
    creators["hor escape pickup"] = [](PlayerbotAI* ai) -> Action*
    { return new WaveSpellAction(ai, Response::Pickup); };
    creators["hor escort regroup"] = [](PlayerbotAI* ai) -> Action* { return new EscapeAction(ai); };
    creators["hor marwyn well"] = [](PlayerbotAI* ai) -> Action* { return new WellAction(ai); };
    creators["hor boss cleanse"] = [](PlayerbotAI* ai) -> Action*
    { return new WaveSpellAction(ai, Response::Cleanse); };
    creators["hor falric shield"] = [](PlayerbotAI* ai) -> Action*
    { return new WaveSpellAction(ai, Response::Shield); };
    creators["hor wave heal"] = [](PlayerbotAI* ai) -> Action* { return new WaveSpellAction(ai, Response::Heal); };
    creators["hor wave interrupt"] = [](PlayerbotAI* ai) -> Action* { return new WaveSpellAction(ai, Response::Kick); };
    creators["hor wave focus"] = [](PlayerbotAI* ai) -> Action* { return new FocusAction(ai); };
}

WotlkDungeonHoRTriggerContext::WotlkDungeonHoRTriggerContext()
{
    creators["hor escape pickup"] = [](PlayerbotAI* ai) -> Trigger*
    { return new WaveTrigger(ai, "hor escape pickup", Response::Pickup); };
    creators["hor escort regroup"] = [](PlayerbotAI* ai) -> Trigger* { return new EscapeTrigger(ai); };
    creators["hor marwyn well"] = [](PlayerbotAI* ai) -> Trigger* { return new WellTrigger(ai); };
    creators["hor boss cleanse"] = [](PlayerbotAI* ai) -> Trigger*
    { return new WaveTrigger(ai, "hor boss cleanse", Response::Cleanse); };
    creators["hor falric shield"] = [](PlayerbotAI* ai) -> Trigger*
    { return new WaveTrigger(ai, "hor falric shield", Response::Shield); };
    creators["hor wave heal"] = [](PlayerbotAI* ai) -> Trigger*
    { return new WaveTrigger(ai, "hor wave heal", Response::Heal); };
    creators["hor wave interrupt"] = [](PlayerbotAI* ai) -> Trigger*
    { return new WaveTrigger(ai, "hor wave interrupt", Response::Kick); };
    creators["hor wave focus"] = [](PlayerbotAI* ai) -> Trigger*
    { return new WaveTrigger(ai, "hor wave focus", Response::Focus); };
}
