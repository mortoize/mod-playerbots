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
#include "Group.h"
#include "GroupRosterStore.h"
#include "HoRWavePolicy.h"
#include "InstanceScript.h"
#include "LFG.h"
#include "NativeMapParty.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "Playerbots.h"
#include "PveInterruptAssignments.h"
#include "PveReadinessRuntime.h"
#include "PveRunActionGuard.h"
#include "PveRunMapStore.h"
#include "RtiTargetValue.h"
#include "Spell.h"
#include "SpellHistory.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "SupportExecutionPolicy.h"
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

// Original ACTION_WAVE_ENGAGE puts each activated creature in zone combat.
// Resolve only native current threat references, never nearby idle spawns.
// This observation remains local to the current map and decision.
std::optional<Wave> Observe(PlayerbotAI& ai)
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
    if (!instance || !HoRWave::Active(instance->GetData(HoRWave::WaveNumber)))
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

    auto const& sources = bot->GetThreatMgr().GetThreatenedByMeList();
    if (sources.size() > 64)
        return std::nullopt;
    for (auto const& [id, reference] : sources)
    {
        auto* enemy = map->GetCreature(id);
        if (!enemy || !reference || reference->GetOwner() != enemy)
            continue;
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
    if ((wave.Protected.empty() && wave.Enemies.empty()) || !wave.Roster.Authority->load(std::memory_order_acquire))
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
    if (wave.Assigned != Role::Damage || PlayerbotAI::IsTank(bot) || PlayerbotAI::IsHeal(bot) ||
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
        auto* victim = enemy->GetVictim();
        bool healer =
            victim && std::any_of(wave.Party.begin(), wave.Party.end(), [&](auto* player)
                                  { return player == victim && Assignment(*player, wave.Roster) == Role::Healer; });
        auto rank = HoRWave::FocusRank(enemy->GetEntry(), Interrupt(*enemy).Rank, healer);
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
    Kick,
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
            // SpellDifficulty rows 2157, 2134, 2161 and 2162.
            periodic |=
                member->HasAura(heroic ? 72319 : 72318, source) || member->HasAura(heroic ? 72121 : 72120, source) ||
                member->HasAura(heroic ? 72330 : 72329, source) || member->HasAura(heroic ? 72334 : 72333, source);
        }
        float health = member->GetHealthPct();
        auto rank = HoRWave::HealRank(health, attacked, periodic, HealPending(*member, wave));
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

Plan SelectResponse(PlayerbotAI& ai, Response response)
{
    auto wave = Observe(ai);
    if (!wave || ai.GetBot()->IsNonMeleeSpellCast(false))
        return {};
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
        : Action(ai, response == Response::Heal ? "hor wave heal" : "hor wave interrupt"), _response(response)
    {
    }

    Unit* GetTarget() override { return SelectResponse(*botAI, _response).Target; }
    uint32 GetSupportSpellId() override { return SelectResponse(*botAI, _response).SpellId; }
    bool isUseful() override { return GetTarget() != nullptr; }
    bool isPossible() override
    {
        auto plan = SelectResponse(*botAI, _response);
        return plan.Target && (_response == Response::Heal || Coordinate(*botAI, plan, false));
    }
    bool Execute(Event) override
    {
        auto plan = SelectResponse(*botAI, _response);
        if (!plan.Target || !botAI->CanCastSpell(plan.SpellId, plan.Target))
            return false;
        auto selected = bot->GetTarget();
        bool cast =
            _response == Response::Heal ? botAI->CastSpell(plan.SpellId, plan.Target) : Coordinate(*botAI, plan, true);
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

class WaveMultiplier : public Multiplier
{
public:
    WaveMultiplier(PlayerbotAI* ai) : Multiplier(ai, "hor wave") {}
    float GetValue(Action* action) override
    {
        if (!action)
            return 1.0f;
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
        exclusions.insert(wave->Protected.begin(), wave->Protected.end());
}

void WotlkDungeonHoRStrategy::InitMultipliers(std::vector<Multiplier*>& multipliers)
{
    multipliers.push_back(new WaveMultiplier(botAI));
}

void WotlkDungeonHoRStrategy::InitTriggers(std::vector<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("hor wave heal", {NextAction("hor wave heal", ACTION_RAID + 3)}));
    triggers.push_back(new TriggerNode("hor wave interrupt", {NextAction("hor wave interrupt", ACTION_RAID + 2)}));
    triggers.push_back(new TriggerNode("hor wave focus", {NextAction("hor wave focus", ACTION_MOVE + 1)}));
}

WotlkDungeonHoRActionContext::WotlkDungeonHoRActionContext()
{
    creators["hor wave heal"] = [](PlayerbotAI* ai) -> Action* { return new WaveSpellAction(ai, Response::Heal); };
    creators["hor wave interrupt"] = [](PlayerbotAI* ai) -> Action* { return new WaveSpellAction(ai, Response::Kick); };
    creators["hor wave focus"] = [](PlayerbotAI* ai) -> Action* { return new FocusAction(ai); };
}

WotlkDungeonHoRTriggerContext::WotlkDungeonHoRTriggerContext()
{
    creators["hor wave heal"] = [](PlayerbotAI* ai) -> Trigger*
    { return new WaveTrigger(ai, "hor wave heal", Response::Heal); };
    creators["hor wave interrupt"] = [](PlayerbotAI* ai) -> Trigger*
    { return new WaveTrigger(ai, "hor wave interrupt", Response::Kick); };
    creators["hor wave focus"] = [](PlayerbotAI* ai) -> Trigger*
    { return new WaveTrigger(ai, "hor wave focus", Response::Focus); };
}
