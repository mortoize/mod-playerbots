/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "NexActions.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "CellImpl.h"
#include "Creature.h"
#include "Group.h"
#include "InstanceScript.h"
#include "Map.h"
#include "MovementTypedefs.h"
#include "NativeMapParty.h"
#include "NexCommander.h"
#include "NexKeristrasza.h"
#include "NexMultipliers.h"
#include "NexRift.h"
#include "NexTelestra.h"
#include "NexTriggers.h"
#include "ObjectMgr.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "Playerbots.h"
#include "PveDungeonGoals.h"
#include "PveGroundPath.h"
#include "PveNexusSpheres.h"
#include "PveRunActionGuard.h"
#include "RtiTargetValue.h"
#include "Spell.h"
#include "SpellAuras.h"
#include "SpellHistory.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "SupportExecutionPolicy.h"
#include "TemporarySummon.h"
#include "ThreatHelpers.h"
#include "ThreatManager.h"
#include "WorldSession.h"

namespace
{
Player* AutomaticNexusActor(PlayerbotAI& ai)
{
    auto* player = ai.GetBot();
    auto* map = player ? player->FindMap() : nullptr;
    if (!map || map->GetId() != 576 || !map->GetInstanceId() || map->GetDifficulty() > 1 || !player->IsInWorld() ||
        player->IsDuringRemoveFromWorld() || !player->IsAlive() || player->IsBeingTeleported() ||
        !player->IsInCombat() || player->GetCombatManager().HasPvPCombat() || !player->GetSession() ||
        player->GetSession()->GetSessionOrigin() != SessionOrigin::Headless ||
        sPlayerbotsMgr.GetLifecycleAI(player) != &ai || player->GetSession()->IsLoggingOut() ||
        player->GetCharmerGUID() || player->GetVehicle() || player->GetTransport() || player->m_mover != player ||
        player->HasUnitState(UNIT_STATE_LOST_CONTROL) || ai.GetSupportState().IsPaused() ||
        ai.GetSupportState().DueIntent() || PlayerbotAdmin::IsBlocked(player->GetGUID()) ||
        PlayerbotAdmin::IsHeld(player->GetGUID()) || PlayerbotAdmin::IsSaving(player->GetGUID()))
        return nullptr;
    auto const& intent = ai.GetSupportState().Intent();
    if (intent && intent->Origin != PlayerbotPve::ExecutionOrigin::Automatic)
        return nullptr;
    return player;
}

Creature* SpinningCommander(PlayerbotAI& ai)
{
    auto* player = AutomaticNexusActor(ai);
    if (!player || !player->GetGroup() || !ai.CanMove() || player->IsRooted() || player->IsFalling() ||
        player->HasUnitState(UNIT_STATE_NOT_MOVE) || ai.HasStrategy("stay", BOT_STATE_COMBAT) ||
        ai.HasStrategy("stay", BOT_STATE_NON_COMBAT) || ai.HasStrategy("guard", BOT_STATE_COMBAT) ||
        ai.HasStrategy("guard", BOT_STATE_NON_COMBAT))
        return nullptr;
    auto* map = player->GetMap();
    auto* instance = player->GetInstanceScript();
    if (!instance || !map->ToInstanceMap() || map->ToInstanceMap()->GetScriptName() != "instance_nexus")
        return nullptr;
    auto mode = map->GetDifficulty();
    uint32 spawn = mode == 0 ? 247105 : 4764;
    auto [first, last] = map->GetCreatureBySpawnIdStore().equal_range(spawn);
    if (first == last)
        return nullptr;
    auto* boss = first->second;
    if (++first != last || !boss || boss->GetMap() != map || !boss->IsInWorld() || !boss->IsAlive() ||
        !boss->InSamePhase(player) || !player->IsInCombatWith(boss) || boss->IsInEvadeMode() ||
        boss->GetSpawnId() != spawn || boss->isMoving() || !player->IsValidAttackTarget(boss))
        return nullptr;
    auto* spell = boss->GetCurrentSpell(CURRENT_GENERIC_SPELL);
    auto const* info = spell ? spell->GetSpellInfo() : nullptr;
    if (!info || info->Id != SPELL_WHIRLWIND || spell->GetCaster() != boss ||
        info->Effects[EFFECT_0].Effect != SPELL_EFFECT_TRIGGER_SPELL)
        return nullptr;
    auto const* data = sObjectMgr->GetCreatureData(spawn);
    if (!data || !data->dbData || data->mapid != 576 || !(data->spawnMask & (1u << mode)) ||
        boss->GetCreatureData() != data ||
        !NexCommander::Source(mode, spawn, data->id, boss->GetEntry(), boss->GetAIName() == "SmartAI",
                              boss->GetScriptName() == "boss_commander_stoutbeard",
                              instance->GetBossState(4) == IN_PROGRESS))
        return nullptr;
    auto const* hit = sSpellMgr->GetSpellInfo(info->Effects[EFFECT_0].TriggerSpell);
    return hit && hit->Effects[EFFECT_0].Effect == SPELL_EFFECT_WEAPON_PERCENT_DAMAGE &&
                   NexCommander::Windup(info->Id, hit->Id, hit->Effects[EFFECT_0].CalcRadius(boss),
                                        spell->getState() == SPELL_STATE_PREPARING, spell->GetCastTimeRemaining())
               ? boss
               : nullptr;
}

struct CommanderNeighbors
{
    Player& Actor;
    struct Obstacle
    {
        NexCommander::Point Position;
        float Margin;
    };
    std::array<Obstacle, 64> Nearby{};
    unsigned Visited = 0, Count = 0;
    bool Unknown = false;

    void Visit(CreatureMapType& objects)
    {
        for (auto it = objects.begin(); it != objects.end() && !Unknown; ++it)
        {
            if (++Visited > 256)
            {
                Unknown = true;
                return;
            }
            auto* mob = it->GetSource();
            if (!mob || !mob->IsAlive() || !mob->InSamePhase(&Actor) || mob->IsInCombatWith(&Actor) ||
                (!mob->IsHostileTo(&Actor) && !Actor.IsHostileTo(mob)) || Actor.GetExactDist(mob) > 60.0f)
                continue;
            float radius = std::max(mob->GetAggroRange(&Actor), mob->GetAttackDistance(&Actor));
            float margin = radius + mob->GetCombatReach() + Actor.GetCombatReach() + 2.0f;
            if (Count == Nearby.size() || !std::isfinite(radius) || radius < 0.0f)
            {
                Unknown = true;
                return;
            }
            Nearby[Count++] = {{mob->GetPositionX(), mob->GetPositionY(), mob->GetPositionZ()}, margin};
        }
    }

    template <class T>
    void Visit(GridRefMgr<T>&)
    {
    }

    bool Clear(PlayerbotPve::PveGroundPathObservation const& path) const
    {
        if (Unknown || path.Points.size() < 2 || path.Points.size() > 64)
            return false;
        for (unsigned i = 0; i < Count; ++i)
            for (std::size_t j = 1; j < path.Points.size(); ++j)
                if (!NexCommander::Clears(path.Points[j - 1], path.Points[j], Nearby[i].Position, Nearby[i].Margin))
                    return false;
        return true;
    }
};

Creature* CurrentTelestra(PlayerbotAI& ai, bool split)
{
    auto* player = AutomaticNexusActor(ai);
    if (!player)
        return nullptr;
    auto* map = player->GetMap();
    auto* instance = player->GetInstanceScript();
    if (!instance || instance->GetBossState(0) != IN_PROGRESS || !player->GetGroup())
        return nullptr;
    // PveDungeonGoals: Nexus goal 1 is spawn 126480. The summoner remains
    // in combat but is deliberately not selectable until the clones merge.
    auto anchors = PlayerbotPve::ObservePveDungeonGoalAnchors(*map, 1, 1, player->GetPhaseMask());
    if (!anchors || anchors->size() != 1)
        return nullptr;
    auto* boss = map->GetCreature(ObjectGuid(anchors->front().Guid));
    if (!boss || boss->GetEntry() != NPC_TELESTRA || boss->GetScriptName() != "boss_magus_telestra" ||
        !boss->IsAlive() || boss->IsInEvadeMode() || !player->IsInCombatWith(boss) ||
        !NexTelestra::Phase(split, boss->HasAura(47710), boss->HasUnitFlag(UNIT_FLAG_NOT_SELECTABLE)))
        return nullptr;
    return boss;
}
}  // namespace

bool NexCommander::Threatened(PlayerbotAI& ai)
{
    auto* boss = SpinningCommander(ai);
    auto* player = ai.GetBot();
    return boss &&
           Retreat(player->GetExactDist(boss), player->IsImmobilizedState(), player->IsNonMeleeSpellCast(false));
}

bool NexCommander::HoldMelee(PlayerbotAI& ai, Unit* target) { return target && target == SpinningCommander(ai); }

bool MoveFromWhirlwindAction::Execute(Event)
{
    auto* boss = SpinningCommander(*botAI);
    if (!boss ||
        !NexCommander::Retreat(bot->GetExactDist(boss), bot->IsImmobilizedState(), bot->IsNonMeleeSpellCast(false)) ||
        !PlayerbotPve::SupportExecutionPolicy::AllowAction(*botAI, *this))
        return false;
    auto* map = bot->GetMap();
    auto* cast = boss->GetCurrentSpell(CURRENT_GENERIC_SPELL);
    if (!cast)
        return false;

    // Sample only the loaded combat neighborhood. Check the full path, not just its landing.
    CommanderNeighbors neighbors{*bot};
    Cell::VisitObjects(bot->GetPositionX(), bot->GetPositionY(), map, neighbors, 60.0f);
    if (neighbors.Unknown)
        return false;
    float angle = boss->GetAngle(bot);
    auto speed = bot->GetSpeed(MOVE_RUN);
    for (float turn : {0.0f, 0.39f, -0.39f, 0.78f, -0.78f})
    {
        auto x = boss->GetPositionX() + 9.5f * std::cos(angle + turn);
        auto y = boss->GetPositionY() + 9.5f * std::sin(angle + turn);
        auto z = map->GetHeight(bot->GetPhaseMask(), x, y, bot->GetPositionZ() + 1.0f, true, 3.0f);
        if (!std::isfinite(z) || std::abs(z - bot->GetPositionZ()) > 1.0f ||
            !NexCommander::Timely(bot->GetExactDist(x, y, z), speed, cast->GetCastTimeRemaining(),
                                  boss->GetExactDist(x, y, z)))
            continue;
        auto path = PlayerbotPve::ObservePveGroundPath(*bot, {x, y, z});
        if (!path || !neighbors.Clear(*path))
            continue;
        auto const& end = path->Points.back();
        if (std::hypot(end[0] - x, end[1] - y, end[2] - z) > 0.25f ||
            !NexCommander::Timely(path->Length, speed, cast->GetCastTimeRemaining(),
                                  boss->GetExactDist(end[0], end[1], end[2])))
            continue;
        return MoveTo(map->GetId(), x, y, z, false, false, true, true, MovementPriority::MOVEMENT_COMBAT);
    }
    return false;
}

bool NexTelestra::Firebomb(PlayerbotAI& ai)
{
    return CurrentTelestra(ai, false) && !PlayerbotAI::IsMelee(ai.GetBot()) &&
           !ai.HasStrategy("stay", BOT_STATE_COMBAT) && !ai.HasStrategy("stay", BOT_STATE_NON_COMBAT) &&
           !ai.HasStrategy("guard", BOT_STATE_COMBAT) && !ai.HasStrategy("guard", BOT_STATE_NON_COMBAT) && ai.CanMove();
}

bool FirebombSpreadAction::Execute(Event /*event*/)
{
    if (!NexTelestra::Firebomb(*botAI) || !PlayerbotPve::AllowPveRunWaitingAction(*botAI, *this))
        return false;

    float radius = 5.0f;
    float targetDist = radius + 1.0f;

    GuidVector members = AI_VALUE(GuidVector, "group members");
    for (auto& member : members)
    {
        Unit* unit = botAI->GetUnit(member);
        if (!unit || bot->GetGUID() == member) { continue; }

        if (bot->GetExactDist2d(unit) < targetDist)
            return MoveAway(unit, targetDist);

    }
    return false;
}

Unit* NexTelestra::Select(PlayerbotAI& ai)
{
    auto* boss = CurrentTelestra(ai, true);
    auto* player = ai.GetBot();
    if (!boss || PlayerbotAI::IsHeal(player))
        return nullptr;
    auto* group = player->GetGroup();
    auto* context = ai.GetAiObjectContext();
    auto party = EncounterHelpers::ObserveCurrentMapParty(player, 5);
    if (!party || party->size() != group->GetMembersCount())
        return nullptr;

    // Read orders only. If a human leader and master disagree, leave the original assist path in control.
    ObjectGuid order;
    auto mark = RtiTargetValue::GetRtiIndex(context->GetValue<std::string>("rti")->Get());
    if (mark >= 0 && mark < 8)
        order = group->GetTargetIcon(mark);
    if (!order)
        order = group->GetTargetIcon(RtiTargetValue::skullIndex);
    if (order == boss->GetGUID())
        order = ObjectGuid::Empty;  // A pre-split skull cannot identify a clone.
    bool leaderSeen = false, masterSeen = !ai.GetMaster();
    std::array<ObjectGuid, 7> protectedMarks{};
    protectedMarks[0] = group->GetTargetIcon(RtiTargetValue::moonIndex);
    protectedMarks[1] = group->GetTargetIcon(RtiTargetValue::squareIndex);
    std::size_t next = 2;
    for (auto* member : *party)
    {
        if (!member->GetSession() || member->GetSession()->IsLoggingOut() ||
            member->GetSession()->GetSessionOrigin() == SessionOrigin::Unknown)
            return nullptr;
        bool leader = group->IsLeader(member->GetGUID()), master = member == ai.GetMaster();
        leaderSeen |= leader;
        masterSeen |= master;
        if ((leader || master) && member->GetSession()->GetSessionOrigin() == SessionOrigin::HumanClient &&
            member->IsAlive())
        {
            auto* victim = member->GetVictim();
            if (!victim)
                victim = member->GetSelectedUnit();
            if (victim && victim != boss && victim->IsAlive() && member->IsValidAttackTarget(victim))
            {
                if (order && order != victim->GetGUID())
                    return nullptr;
                order = victim->GetGUID();
            }
        }
        if (auto* peer = sPlayerbotsMgr.GetLifecycleAI(member))
        {
            auto icon = RtiTargetValue::GetRtiIndex(peer->GetAiObjectContext()->GetValue<std::string>("rti cc")->Get());
            if (icon >= 0 && icon < 8)
                protectedMarks[next++] = group->GetTargetIcon(icon);
        }
    }
    if (!leaderSeen || !masterSeen)
        return nullptr;

    // JustSummoned sets zone combat. Use live native threat, not a cached name or nearest spawn.
    auto const& threats = player->GetThreatMgr().GetThreatenedByMeList();
    if (threats.size() > 32)
        return nullptr;
    std::array<Clone, 3> clones{};
    std::size_t count = 0;
    for (auto const& [guid, ref] : threats)
    {
        auto* unit = ref ? ref->GetOwner() : nullptr;
        auto* clone = unit ? unit->ToCreature() : nullptr;
        auto* summon = clone ? clone->ToTempSummon() : nullptr;
        if (!summon || summon->GetSummonerGUID() != boss->GetGUID() || clone->GetGUID() != guid ||
            !clone->IsInWorld() || clone->IsDuringRemoveFromWorld() || clone->FindMap() != player->FindMap() ||
            !clone->InSamePhase(player) || !clone->IsAlive() || clone->IsInEvadeMode() ||
            clone->IsControlledByPlayer() || clone->GetCharmerGUID() || !player->IsInCombatWith(clone) ||
            !clone->isTargetableForAttack() || !player->IsValidAttackTarget(clone) ||
            !player->IsWithinLOSInMap(clone) || !player->IsWithinDistInMap(clone, 80.0f))
            continue;
        auto spell = clone->GetUInt32Value(UNIT_CREATED_BY_SPELL);
        if (!Priority(clone->GetEntry(), spell))
            continue;
        if (count == clones.size())
            return nullptr;
        bool held = clone->HasBreakableByDamageCrowdControlAura() || clone->HasFearAura() ||
                    clone->HasUnitState(UNIT_STATE_CONFUSED) ||
                    std::find(protectedMarks.begin(), protectedMarks.end(), guid) != protectedMarks.end();
        clones[count++] = {guid.GetRawValue(), summon->GetSummonerGUID().GetRawValue(), clone->GetEntry(), spell, held};
    }
    auto selected = Choose(std::span{clones}.first(count), boss->GetGUID().GetRawValue(), order.GetRawValue(),
                           !context->GetValue<GuidVector>("prioritized targets")->Get().empty());
    return selected ? player->FindMap()->GetCreature(ObjectGuid(selected)) : nullptr;
}

Unit* TelestraSplitTargetAction::GetTarget() { return NexTelestra::Select(*botAI); }
bool TelestraSplitTargetAction::isUseful()
{
    auto* target = GetTarget();
    return target && AI_VALUE(Unit*, "current target") != target;
}

bool TelestraSplitTargetAction::Execute(Event)
{
    auto* target = GetTarget();
    return target && AI_VALUE(Unit*, "current target") != target && Attack(target);
}

Unit* NexRift::Select(PlayerbotAI& ai)
{
    auto* player = ai.GetBot();
    auto* map = player ? player->FindMap() : nullptr;
    if (!map || map->GetId() != 576 || !map->GetInstanceId() || map->GetDifficulty() > 1 || !player->IsAlive() ||
        !player->IsInWorld() || player->IsBeingTeleported() || !player->IsInCombat() || !player->GetSession() ||
        player->GetSession()->GetSessionOrigin() != SessionOrigin::Headless || ai.GetSupportState().IsPaused() ||
        ai.GetSupportState().DueIntent() || PlayerbotAI::IsHeal(player) || !player->GetInstanceScript() ||
        player->GetInstanceScript()->GetBossState(1) != IN_PROGRESS)
        return nullptr;
    auto anchors = PlayerbotPve::ObservePveDungeonGoalAnchors(*map, 1, 2, player->GetPhaseMask());
    if (!anchors || anchors->size() != 1)
        return nullptr;
    auto* boss = map->GetCreature(ObjectGuid(anchors->front().Guid));
    if (!boss || !boss->IsAlive() || boss->IsInEvadeMode() || !player->IsInCombatWith(boss) ||
        !boss->HasAura(BUFF_RIFT_SHIELD) || boss->GetScriptName() != "boss_anomalus")
        return nullptr;
    std::list<Creature*> targets;
    player->GetCreatureListWithEntryInGrid(targets, 26918, 80.0f);
    Creature* selected = nullptr;
    for (auto* unit : targets)
    {
        auto* summon = unit ? unit->ToTempSummon() : nullptr;
        if (!summon ||
            !Matches(unit->GetEntry(), summon->GetSummonerGUID().GetRawValue(), boss->GetGUID().GetRawValue(),
                     boss->HasAura(BUFF_RIFT_SHIELD)) ||
            !unit->IsInWorld() || !unit->IsAlive() || !unit->InSamePhase(player) || !unit->isTargetableForAttack() ||
            !player->IsValidAttackTarget(unit) || !player->IsWithinLOSInMap(unit))
            continue;
        if (!selected || unit->GetGUID() < selected->GetGUID())
            selected = unit;
    }
    return selected;
}

Unit* ChaoticRiftTargetAction::GetTarget() { return NexRift::Select(*botAI); }
bool ChaoticRiftTargetAction::isUseful()
{
    auto* selected = GetTarget();
    return selected && AI_VALUE(Unit*, "current target") != selected;
}
bool ChaoticRiftTargetAction::Execute(Event)
{
    auto* selected = GetTarget();
    return selected && AI_VALUE(Unit*, "current target") != selected && Attack(selected);
}

Unit* OrmorokMultiplier::ReflectionSource() const
{
    // Paired Nexus/nexus.h and boss_ormorok.cpp. The same spawn casts 47981 in both modes.
    constexpr uint32 OrmorokEvent = 2;
    constexpr NativeEncounterThreatSource source{576, 26794, "instance_nexus", NativeThreatSourceKind::Spawn, 126663};
    if (!bot || !bot->IsInWorld() || bot->GetMapId() != source.Map)
        return nullptr;

    auto* instance = bot->GetInstanceScript();
    if (!instance || instance->GetBossState(OrmorokEvent) != IN_PROGRESS)
        return nullptr;

    auto* boss = FindNativeEncounterSource(bot, source);
    if (!boss || !boss->HasReflectSpellsAura() || !bot->IsInCombatWith(boss) || !AutomaticNexusActor(*botAI))
        return nullptr;

    return boss;
}

bool DodgeSpikesAction::isUseful()
{
    Unit* boss = FindThreatTarget(bot, "ormorok the tree-shaper");
    if (!boss) { return false; }

    return bot->GetExactDist2d(boss) > 0.5f;
}
bool DodgeSpikesAction::Execute(Event /*event*/)
{
    Unit* boss = FindThreatTarget(bot, "ormorok the tree-shaper");
    if (!boss) { return false; }

    return Move(bot->GetAngle(boss), bot->GetExactDist2d(boss) - 0.3f);
}

namespace
{
Creature* CurrentKeristrasza(PlayerbotAI& ai)
{
    auto* player = ai.GetBot();
    auto* map = player ? player->FindMap() : nullptr;
    if (!map || map->GetId() != 576 || !map->GetInstanceId() || map->GetDifficulty() > 1 || !player->IsInWorld() ||
        player->IsDuringRemoveFromWorld() || !player->IsAlive() || player->IsBeingTeleported() ||
        !player->IsInCombat() || player->GetCombatManager().HasPvPCombat() || !player->GetSession() ||
        player->GetSession()->GetSessionOrigin() != SessionOrigin::Headless ||
        sPlayerbotsMgr.GetLifecycleAI(player) != &ai || player->GetSession()->IsLoggingOut() ||
        player->GetCharmerGUID() || player->GetVehicle() || player->GetTransport() || player->m_mover != player ||
        player->HasUnitState(UNIT_STATE_LOST_CONTROL) || ai.GetSupportState().IsPaused() ||
        ai.GetSupportState().DueIntent() || PlayerbotAdmin::IsBlocked(player->GetGUID()) ||
        PlayerbotAdmin::IsHeld(player->GetGUID()) || PlayerbotAdmin::IsSaving(player->GetGUID()))
        return nullptr;
    auto const& intent = ai.GetSupportState().Intent();
    if (intent && intent->Origin != PlayerbotPve::ExecutionOrigin::Automatic)
        return nullptr;
    auto* instance = player->GetInstanceScript();
    if (!instance || instance->GetBossState(3) != IN_PROGRESS)
        return nullptr;
    auto sources = PlayerbotPve::ObservePveDungeonGoalAnchors(*map, 1, 7, player->GetPhaseMask());
    if (!sources || sources->size() != 1)
        return nullptr;
    auto* boss = map->GetCreature(ObjectGuid(sources->front().Guid));
    if (!boss || !boss->IsAlive() || boss->GetScriptName() != "boss_keristrasza" || boss->IsInEvadeMode() ||
        !NexCold::Active(boss->GetEntry(), boss->GetSpawnId(), player->IsInCombatWith(boss),
                         boss->HasAura(NexCold::Prison), boss->HasUnitFlag(UNIT_FLAG_NON_ATTACKABLE)))
        return nullptr;
    return boss;
}

unsigned ColdStacks(Player& member)
{
    auto* aura = member.GetAura(NexCold::Cold);
    return aura ? aura->GetStackAmount() : 0;
}

bool ReadyToJump(PlayerbotAI& ai, Creature& boss)
{
    auto* player = ai.GetBot();
    bool hold = ai.HasStrategy("stay", BOT_STATE_COMBAT) || ai.HasStrategy("stay", BOT_STATE_NON_COMBAT) ||
                ai.HasStrategy("guard", BOT_STATE_COMBAT) || ai.HasStrategy("guard", BOT_STATE_NON_COMBAT);
    return NexCold::Jump(ColdStacks(*player), player->HasAura(NexCold::Pulse, boss.GetGUID()),
                         player->IsRooted() || player->HasUnitState(UNIT_STATE_NOT_MOVE),
                         !player->IsStopped() || player->isMoving() || player->IsFalling(),
                         player->IsNonMeleeSpellCast(false), hold) &&
           ai.CanMove();
}

struct CrystalPlan
{
    Player* Target = nullptr;
    uint32 SpellId = 0;
};

bool PendingDispel(std::vector<Player*> const& party, Player* member)
{
    for (auto* peer : party)
    {
        auto* cast = peer->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        if (!cast || !peer->IsAlive() || cast->getState() != SPELL_STATE_PREPARING || !cast->GetSpellInfo() ||
            (cast->m_targets.GetUnitTarget() != member && cast->GetSpellInfo()->Id != 32375))
            continue;
        for (auto const& effect : cast->GetSpellInfo()->GetEffects())
            if (effect.Effect == SPELL_EFFECT_DISPEL && effect.MiscValue == DISPEL_MAGIC)
                return true;
    }
    return false;
}

// Uses the same native budget, spell rank and pending-cast gates as HoRWaveStrategy::Cleanse.
// A rooted dispeller may still cast. Never change a human's target, movement or queued order.
CrystalPlan SelectCrystal(PlayerbotAI& ai)
{
    auto* player = ai.GetBot();
    if (!player || (player->getClass() != CLASS_PRIEST && player->getClass() != CLASS_PALADIN) ||
        player->IsNonMeleeSpellCast(false))
        return {};
    auto* boss = CurrentKeristrasza(ai);
    if (!boss)
        return {};
    auto party = EncounterHelpers::ObserveCurrentMapParty(player, 5);
    if (!party || party->empty())
        return {};
    bool priest = player->getClass() == CLASS_PRIEST;
    uint32 id = ai.GetAiObjectContext()->GetValue<uint32>("spell id", priest ? "dispel magic" : "cleanse")->Get();
    auto const* info = id ? sSpellMgr->GetSpellInfo(id) : nullptr;
    if (!info || !info->GetFirstRankSpell() || info->GetFirstRankSpell()->Id != (priest ? 527u : 4987u) ||
        !info->RangeEntry || !player->HasActiveSpell(id) || !player->GetSpellHistory()->IsReady(info) ||
        player->GetSpellHistory()->HasGlobalCooldown(info) ||
        std::none_of(std::begin(info->Effects), std::end(info->Effects), [](auto const& effect)
                     { return effect.Effect == SPELL_EFFECT_DISPEL && effect.MiscValue == DISPEL_MAGIC; }) ||
        !PlayerbotPve::ForecastAvailableSupportBudget(*player, id))
        return {};
    bool heroic = player->GetMap()->IsHeroic();
    bool rescue = PlayerbotAI::IsHeal(player) && std::any_of(party->begin(), party->end(),
                                                             [player](auto* peer)
                                                             {
                                                                 return peer->IsAlive() && peer->GetHealthPct() <= 25 &&
                                                                        player->IsWithinDistInMap(peer, 40.0f) &&
                                                                        player->IsWithinLOSInMap(peer);
                                                             });
    CrystalPlan chosen;
    unsigned best = 0;
    for (auto* member : *party)
    {
        if (!member->IsAlive() || !member->IsInCombatWith(boss) || member->GetCharmerGUID() ||
            !member->HasUnitState(UNIT_STATE_ROOT) || !player->IsValidAssistTarget(member))
            continue;
        auto* aura = member->GetAura(heroic ? NexCold::Crystallize : NexCold::Chains, boss->GetGUID());
        if (!aura || !aura->GetEffect(EFFECT_1))
            continue;
        unsigned rank =
            NexCold::Priority(heroic, aura->GetId(), aura->GetDuration(), aura->GetSpellInfo()->Dispel == DISPEL_MAGIC,
                              PendingDispel(*party, member), rescue, boss->GetVictim() == member,
                              PlayerbotAI::IsHeal(member), ColdStacks(*member));
        if (!rank || rank < best || (rank == best && chosen.Target && chosen.Target->GetGUID() < member->GetGUID()))
            continue;
        auto range = PlayerbotPve::ObserveSupportSpellMaximumRange(*player, *member, *info);
        if (!range || !player->IsWithinDistInMap(member, *range) || !player->IsWithinLOSInMap(member) ||
            !PlayerbotPve::AllowPveRunWaitingSpell(ai, id, member) ||
            !PlayerbotPve::SupportExecutionPolicy::AllowSpell(ai, id, member))
            continue;
        chosen = {member, id};
        best = rank;
    }
    return chosen;
}
}  // namespace

bool NexCold::NeedsCleanse(PlayerbotAI& ai) { return SelectCrystal(ai).Target != nullptr; }
Unit* NexCrystalCleanseAction::GetTarget() { return SelectCrystal(*botAI).Target; }
uint32 NexCrystalCleanseAction::GetSupportSpellId() { return SelectCrystal(*botAI).SpellId; }
bool NexCrystalCleanseAction::isUseful() { return NexCold::NeedsCleanse(*botAI); }

bool NexCrystalCleanseAction::Execute(Event)
{
    if (!PlayerbotPve::SupportExecutionPolicy::AllowAction(*botAI, *this))
        return false;
    auto plan = SelectCrystal(*botAI);
    if (!plan.Target || !botAI->CanCastSpell(plan.SpellId, plan.Target))
        return false;
    auto selected = bot->GetTarget();
    bool cast = botAI->CastSpell(plan.SpellId, plan.Target);
    if (bot->GetTarget() == plan.Target->GetGUID() && selected != bot->GetTarget())
        bot->SetSelection(selected);
    return cast;
}

bool NexCold::CanFlank(PlayerbotAI& ai)
{
    auto* player = ai.GetBot();
    if (!player || !player->FindMap() || player->GetMapId() != 576 || PlayerbotAI::IsTank(player) ||
        PlayerbotAI::IsRangedDps(player) || player->IsRooted() || player->IsNonMeleeSpellCast(false) || !ai.CanMove() ||
        ai.HasStrategy("stay", BOT_STATE_COMBAT) || ai.HasStrategy("stay", BOT_STATE_NON_COMBAT) ||
        ai.HasStrategy("guard", BOT_STATE_COMBAT) || ai.HasStrategy("guard", BOT_STATE_NON_COMBAT))
        return false;
    auto* boss = CurrentKeristrasza(ai);
    return boss && boss->GetVictim() != player && player->GetVictim() == boss;
}

bool NexCold::NeedsJump(PlayerbotAI& ai)
{
    auto* player = ai.GetBot();
    if (!player || !player->FindMap() || player->GetMapId() != 576 || ColdStacks(*player) < 2)
        return false;
    auto* boss = CurrentKeristrasza(ai);
    return boss && ReadyToJump(ai, *boss);
}

bool IntenseColdJumpAction::Execute(Event)
{
    auto* boss = CurrentKeristrasza(*botAI);
    if (!boss || !ReadyToJump(*botAI, *boss) || !PlayerbotPve::SupportExecutionPolicy::AllowAction(*botAI, *this))
        return false;
    // Unit::UpdatePosition clears 48095 on real relocation. MoveJump computes its own arc;
    // do not add altitude to the endpoint, clear an aura or turn the boss across the party.
    float radius = bot->GetExactDist2d(boss);
    float speed = bot->GetSpeed(MOVE_RUN);
    if (!std::isfinite(radius) || radius < 1.0f || !std::isfinite(speed) || speed < 2.0f || speed > 9.0f)
        return false;
    auto x = bot->GetPositionX(), y = bot->GetPositionY(), z = bot->GetPositionZ();
    bool melee = boss->GetVictim() == bot || PlayerbotAI::IsMelee(bot) || PlayerbotAI::IsTank(bot);
    for (float delta : {-2.0f, 2.0f, -1.25f, 1.25f})
    {
        float landing = radius + delta;
        if (landing < 1.0f || (melee && landing > boss->GetMeleeRange(bot) - 0.25f) ||
            (!melee && landing < boss->GetMeleeRange(bot)))
            continue;
        float tx = x + delta * (x - boss->GetPositionX()) / radius;
        float ty = y + delta * (y - boss->GetPositionY()) / radius;
        auto* map = bot->GetMap();
        float tz = map->GetHeight(bot->GetPhaseMask(), tx, ty, z + 1.0f, true, 3.0f);
        std::array end{tx, ty, tz};
        if (!PlayerbotPve::InNexusChamber({x, y, z}) || !PlayerbotPve::InNexusChamber(end) || std::abs(tz - z) > 0.4f)
            continue;
        auto path = PlayerbotPve::ObservePveGroundPath(*bot, end);
        if (!path || path->Points.empty() || path->Length > std::abs(delta) + 0.2f ||
            std::hypot(path->Points.back()[0] - tx, path->Points.back()[1] - ty, path->Points.back()[2] - tz) > 0.25f ||
            !std::all_of(path->Points.begin(), path->Points.end(), PlayerbotPve::InNexusChamber))
            continue;
        // MotionMaster::MoveJump uses v^2/(2g). Check both halves of the elevated clearance.
        auto midpoint = std::array{(x + tx) / 2, (y + ty) / 2,
                                   (z + tz) / 2 + static_cast<float>(speed * speed / (2 * Movement::gravity))};
        auto clear = [&](float offset)
        {
            return map->isInLineOfSight(x, y, z + offset, midpoint[0], midpoint[1], midpoint[2] + offset,
                                        bot->GetPhaseMask(), LINEOFSIGHT_ALL_CHECKS, VMAP::ModelIgnoreFlags::Nothing) &&
                   map->isInLineOfSight(midpoint[0], midpoint[1], midpoint[2] + offset, tx, ty, tz + offset,
                                        bot->GetPhaseMask(), LINEOFSIGHT_ALL_CHECKS, VMAP::ModelIgnoreFlags::Nothing);
        };
        if (clear(0.25f) && clear(bot->GetCollisionHeight()) &&
            JumpTo(map->GetId(), tx, ty, tz, MovementPriority::MOVEMENT_COMBAT))
            return true;
    }
    return false;
}
