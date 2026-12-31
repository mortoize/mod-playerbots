/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "NexActions.h"

#include <algorithm>
#include <cmath>

#include "Creature.h"
#include "Group.h"
#include "InstanceScript.h"
#include "Map.h"
#include "MovementTypedefs.h"
#include "NativeMapParty.h"
#include "NexKeristrasza.h"
#include "NexRift.h"
#include "NexTriggers.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "Playerbots.h"
#include "PveDungeonGoals.h"
#include "PveGroundPath.h"
#include "PveNexusSpheres.h"
#include "PveRunActionGuard.h"
#include "Spell.h"
#include "SpellAuras.h"
#include "SpellHistory.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "SupportExecutionPolicy.h"
#include "TemporarySummon.h"
#include "ThreatHelpers.h"
#include "WorldSession.h"

bool MoveFromWhirlwindAction::Execute(Event /*event*/)
{
    Unit* boss = nullptr;
    uint8 faction = bot->GetTeamId();
    float targetDist = 10.0f; // Whirlwind has a range of 8, adding a safety buffer

    switch (bot->GetMap()->GetDifficulty())
    {
        case DUNGEON_DIFFICULTY_NORMAL:
            if (faction == TEAM_ALLIANCE)
                boss = FindThreatTarget(bot, "horde commander");

            else // TEAM_HORDE
                boss = FindThreatTarget(bot, "alliance commander");

            break;
        case DUNGEON_DIFFICULTY_HEROIC:
            if (faction == TEAM_ALLIANCE)
                boss = FindThreatTarget(bot, "commander kolurg");

            else // TEAM_HORDE
                boss = FindThreatTarget(bot, "commander stoutbeard");

            break;
        default:
            break;
    }

    if (!boss)
        return false;

    float bossDistance = bot->GetExactDist2d(boss->GetPosition());

    // Check if the bot is already at a safe distance
    if (bossDistance > targetDist)
        return false;

    return MoveAway(boss, targetDist - bossDistance);
}

bool FirebombSpreadAction::Execute(Event /*event*/)
{
    if (!FindThreatTarget(bot, "grand magus telestra")) { return false; }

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

bool TelestraSplitTargetAction::isUseful() { return !PlayerbotAI::IsHeal(bot); }
bool TelestraSplitTargetAction::Execute(Event /*event*/)
{
    GuidVector attackers = AI_VALUE(GuidVector, "attackers");
    Unit* splitTargets[3] = {nullptr, nullptr, nullptr};

    for (auto& attacker : attackers)
    {
        Unit* unit = botAI->GetUnit(attacker);
        if (!unit) { continue; }

        switch (unit->GetEntry())
        {
            // Focus arcane clone first
            case NPC_ARCANE_MAGUS:
                splitTargets[0] = unit;
                break;
            // Then the frost clone
            case NPC_FROST_MAGUS:
                splitTargets[1] = unit;
                break;
            // Fire clone last
            case NPC_FIRE_MAGUS:
                splitTargets[2] = unit;
                break;
        }
    }

    for (Unit* target : splitTargets)
    {
        // Attack the first valid split target in the priority list
        if (target)
        {
            if (AI_VALUE(Unit*, "current target") != target)
                return Attack(target);

            // Don't continue loop here, the target exists so we don't
            // want to move down the prio list. We just don't need to send attack
            // command again, just return false and exit the loop that way
            return false;
        }
    }

    return false;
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
