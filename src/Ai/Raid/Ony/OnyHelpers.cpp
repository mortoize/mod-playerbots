/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "OnyHelpers.h"

#include <array>
#include <mutex>
#include <shared_mutex>
#include <unordered_map>

#include "EncounterHelpers.h"
#include "EncounterTank.h"
#include "Group.h"
#include "InstanceScript.h"
#include "NativeMapParty.h"
#include "ObjectAccessor.h"
#include "PlayerbotAdminMgr.h"
#include "Playerbots.h"
#include "PveRunActionGuard.h"
#include "Spell.h"
#include "SpellHistory.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "SupportExecutionPolicy.h"
#include "TemporarySummon.h"
#include "ThreatHelpers.h"
#include "ThreatManager.h"
#include "WorldSession.h"

namespace OnyxiaHelpers
{

namespace
{

struct HoldState
{
    ObjectGuid onyxia;
    uint32 startedMs = 0;
    bool expired = false;
};

std::shared_mutex holdStateMutex;
std::unordered_map<uint32, HoldState> holdStates;

bool IsHoldExpired(Player* bot, Unit* onyxia)
{
    if (onyxia->IsFlying())
        return false;

    std::shared_lock lock(holdStateMutex);
    auto const it = holdStates.find(bot->GetInstanceId());
    return it != holdStates.end() && it->second.onyxia == onyxia->GetGUID() && it->second.expired;
}

bool IsHoldTimeUp(Player* bot, Unit* onyxia)
{
    uint32 const instanceId = bot->GetInstanceId();
    if (onyxia->IsFlying())
    {
        ResetHoldState(instanceId);
        return false;
    }

    uint32 const now = getMSTime();
    {
        std::shared_lock lock(holdStateMutex);
        auto const it = holdStates.find(instanceId);
        if (it != holdStates.end() && it->second.onyxia == onyxia->GetGUID())
        {
            if (it->second.expired)
                return true;

            if (getMSTimeDiff(it->second.startedMs, now) < HOLD_LIMIT_MS)
                return false;
        }
    }

    std::unique_lock lock(holdStateMutex);
    HoldState& state = holdStates[instanceId];
    if (state.onyxia != onyxia->GetGUID())
    {
        state = { onyxia->GetGUID(), now, false };
        return false;
    }

    state.expired = state.expired || getMSTimeDiff(state.startedMs, now) >= HOLD_LIMIT_MS;
    return state.expired;
}

constexpr std::array<CurrentSpellTypes, 3> ATTACK_SPELL_TYPES = { CURRENT_AUTOREPEAT_SPELL, CURRENT_CHANNELED_SPELL,
                                                                  CURRENT_GENERIC_SPELL };

bool IsSpellAimedAt(Player* bot, CurrentSpellTypes type, Unit const& target)
{
    Spell* spell = bot->GetCurrentSpell(type);
    return spell && spell->m_targets.GetUnitTargetGUID() == target.GetGUID();
}

}

bool IsOnyxia(Unit* unit)
{
    return unit && (unit->GetEntry() == Id(OnyNpcs::NPC_ONYXIA) || unit->GetEntry() == Id(OnyNpcs::NPC_ONYXIA_40));
}

Unit* FindOnyxia(Player* bot)
{
    if (!bot || !bot->IsInWorld() || bot->GetMapId() != ONYXIAS_LAIR_MAP_ID)
        return nullptr;
    auto* instance = bot->GetInstanceScript();
    // instance_onyxias_lair.cpp registers DATA_ONYXIA=0. Paired creature.sql: spawnMask 3.
    auto* source =
        FindNativeThreatTarget(bot, {249, 10184, "instance_onyxias_lair", NativeThreatSourceKind::InstanceGuid, 0});
    auto* boss = source ? source->ToCreature() : nullptr;
    if (boss && instance && instance->GetBossState(0) == IN_PROGRESS && boss->GetSpawnId() == 47572 &&
        boss->GetScriptName() == "boss_onyxia" && boss->IsAIEnabled && boss->AI() && !boss->IsInEvadeMode() &&
        !boss->IsDuringRemoveFromWorld() && !boss->GetCharmerOrOwnerGUID() && boss->IsInCombatWith(bot))
        return boss;

    // Preserve the separate legacy 40-player threat lookup. It never authorizes WotLK assignments.
    for (auto const& [guid, ref] : bot->GetThreatMgr().GetThreatenedByMeList())
        if (auto* legacy = ref ? ref->GetOwner() : nullptr;
            legacy && legacy->GetEntry() == Id(OnyNpcs::NPC_ONYXIA_40) && legacy->IsInWorld() &&
            legacy->FindMap() == bot->FindMap() && legacy->InSamePhase(bot))
            return legacy;
    return nullptr;
}

namespace
{
Stage BossStage(Unit* boss)
{
    auto* creature = boss ? boss->ToCreature() : nullptr;
    if (!creature || creature->GetEntry() != Id(OnyNpcs::NPC_ONYXIA))
        return Stage::Unknown;
    return ClassifyStage(creature->IsFlying(), creature->HasReactState(REACT_PASSIVE),
                         creature->HasReactState(REACT_AGGRESSIVE), creature->GetHealthPct());
}

bool CanAssign(PlayerbotAI* ai, bool guardPickup = false)
{
    auto* bot = ai ? ai->GetBot() : nullptr;
    if (!bot || !bot->IsInWorld() || !bot->IsAlive() || !bot->IsInCombat() || bot->GetMapId() != 249 ||
        !bot->GetGroup() || !bot->GetSession() || bot->GetSession()->GetSessionOrigin() != SessionOrigin::Headless ||
        bot->IsBeingTeleported() || bot->IsDuringRemoveFromWorld() || bot->GetVehicle() || bot->GetCharmerGUID() ||
        bot->HasUnitState(UNIT_STATE_STUNNED | UNIT_STATE_FLEEING | UNIT_STATE_CONFUSED) ||
        ai->GetSupportState().IsPaused() || PlayerbotAdmin::IsBlocked(bot->GetGUID()) ||
        PlayerbotAdmin::IsHeld(bot->GetGUID()) || PlayerbotAdmin::IsSaving(bot->GetGUID()) ||
        (PlayerbotPve::HasPveAutomaticRunHold(*ai) && (!guardPickup || !PlayerbotPve::IsPveRunWaiting(*ai))))
        return false;
    auto* context = ai->GetAiObjectContext();
    for (auto guid : context->GetValue<GuidVector>("prioritized targets")->Get())
        if (guid)
            if (auto* order = ObjectAccessor::GetUnit(*bot, guid); order && order->IsAlive())
                return false;
    return !context->GetValue<Unit*>("rti target")->Get();
}
}  // namespace

Observation ObserveBoss(Player* bot)
{
    auto* boss = FindOnyxia(bot);
    auto stage = BossStage(boss);
    return stage == Stage::Unknown ? Observation{} : Observation{boss->GetGUID().GetRawValue(), stage};
}

Player* CurrentFireballTarget(Player* bot)
{
    auto* boss = FindOnyxia(bot);
    if (!boss || !boss->HasUnitState(UNIT_STATE_CASTING) || !bot->GetGroup())
        return nullptr;
    auto* spell = boss->GetCurrentSpell(CURRENT_GENERIC_SPELL);
    if (!spell || spell->GetCaster() != boss || !spell->GetSpellInfo() ||
        !LiveFireball(spell->GetSpellInfo()->Id, bot->GetMap()->GetDifficulty(),
                      spell->getState() == SPELL_STATE_PREPARING))
        return nullptr;

    auto* target = ObjectAccessor::GetPlayer(*bot, spell->m_targets.GetUnitTargetGUID());
    if (!target || !target->IsAlive() || !target->IsInWorld() || target->IsDuringRemoveFromWorld() ||
        target->IsBeingTeleported() || target->GetGroup() != bot->GetGroup() || !target->InSamePhase(bot))
        return nullptr;
    if (boss->GetEntry() == Id(OnyNpcs::NPC_ONYXIA_40))
        return target == bot ? target : nullptr;
    if (BossStage(boss) != Stage::Flight || !bot->GetGroup()->isRaidGroup() ||
        (target != bot && !InSplash(bot->GetExactDist(target))))
        return nullptr;
    return target;
}

std::optional<BreathRefuge> CurrentBreathDestination(Player* bot)
{
    auto* boss = FindOnyxia(bot);
    if (!boss || !boss->HasUnitState(UNIT_STATE_CASTING))
        return std::nullopt;
    auto* cast = boss->GetCurrentSpell(CURRENT_GENERIC_SPELL);
    if (!cast || cast->GetCaster() != boss || !cast->GetSpellInfo())
        return std::nullopt;
    return BreathDestination(cast->GetSpellInfo()->Id, cast->getState() == SPELL_STATE_PREPARING, bot->GetPositionX(),
                             bot->GetPositionY());
}

static Unit* SelectEncounterTarget(PlayerbotAI* ai, bool guardPickup)
{
    if (!CanAssign(ai, guardPickup))
        return nullptr;
    auto* bot = ai->GetBot();
    auto* boss = FindOnyxia(bot);
    if (guardPickup && (!boss || boss->GetEntry() != Id(OnyNpcs::NPC_ONYXIA)))
        return nullptr;
    if (boss && boss->GetEntry() == Id(OnyNpcs::NPC_ONYXIA_40) && boss->IsFlying() && !PlayerbotAI::IsHeal(bot))
    {
        // Keep the separate classic encounter's old whelp focus without importing its
        // possible-target list into the 10/25 mechanic.
        auto* context = ai->GetAiObjectContext();
        auto* current = context->GetValue<Unit*>("current target")->Get();
        if (current && current->GetEntry() == 11262 && current->IsAlive())
            return current;
        auto targets = context->GetValue<GuidVector>("possible targets")->Get();
        for (auto guid : targets)
            if (auto* add = ai->GetCreature(guid);
                add && add->GetEntry() == 11262 && add->IsInWorld() && add->IsAlive())
                return add;
        return nullptr;
    }
    auto stage = BossStage(boss);
    if (stage == Stage::Unknown || stage == Stage::Opening || PlayerbotAI::IsHeal(bot))
        return nullptr;
    auto tanks = EncounterHelpers::CurrentNativeTankSource(bot);
    if (!tanks || tanks->Main.IsEmpty() || tanks->Members.size() > (bot->GetMap()->GetDifficulty() ? 25u : 10u))
        return nullptr;
    auto role = tanks->Main == bot->GetGUID()  ? Assignment::MainTank
                : tanks->AssistIndex(bot) >= 0 ? Assignment::OffTank
                : PlayerbotAI::IsRanged(bot)   ? Assignment::Ranged
                                               : Assignment::Melee;
    if (role == Assignment::MainTank && stage != Stage::Flight)
        return boss;

    // JustEngagedWith also spawns a remote entrance guard: only enemies actually attacking a
    // local group member qualify. Never acquire a neutral/idle creature from possible targets.
    auto* current = ai->GetAiObjectContext()->GetValue<Unit*>("current target")->Get();
    Creature* guard = nullptr;
    Creature* whelp = nullptr;
    bool looseGuard = false;
    bool looseWhelp = false;
    auto better = [&](Creature* candidate, Creature* previous, bool loose, bool previousLoose)
    {
        if (previous && loose != previousLoose)
            return loose;
        if (!previous || candidate == current)
            return true;
        if (previous == current)
            return false;
        auto distance = bot->GetExactDist(candidate);
        auto other = bot->GetExactDist(previous);
        return distance < other || (distance == other && candidate->GetGUID() < previous->GetGUID());
    };
    for (auto const& member : tanks->Members)
    {
        auto* victim = member.Actor;
        if (!victim->IsAlive() || !victim->IsInCombat())
            continue;
        bool covered = victim->GetGUID() == tanks->Main || PlayerbotAI::IsTank(victim);
        if (role == Assignment::Ranged && covered)
            continue;
        auto const& sources = victim->GetThreatMgr().GetThreatenedByMeList();
        if (sources.size() > 128)
            return nullptr;
        for (auto const& [guid, reference] : sources)
        {
            auto* add = bot->GetMap()->GetCreature(guid);
            if (!add || (add->GetEntry() != 36561 && add->GetEntry() != 11262) || !reference ||
                reference->GetOwner() != add || !add->IsInWorld() || !add->IsAlive() || add->GetVictim() != victim ||
                !add->IsEngagedBy(victim) || !add->IsInCombatWith(victim) || !add->ToTempSummon() ||
                add->ToTempSummon()->GetSummonerGUID() != boss->GetGUID() || !add->IsAIEnabled || !add->AI() ||
                add->IsInEvadeMode() || add->IsDuringRemoveFromWorld() || !add->InSamePhase(bot) ||
                add->GetCharmerGUID() || add->IsControlledByPlayer() || !add->isTargetableForAttack() ||
                !bot->IsValidAttackTarget(add) || !bot->IsWithinDistInMap(add, 40.0f) || !bot->IsWithinLOSInMap(add))
                continue;
            if (add->GetEntry() == 36561 && add->GetScriptName() == "npc_onyxian_lair_guard" &&
                better(add, guard, !covered, looseGuard))
            {
                guard = add;
                looseGuard = !covered;
            }
            // Paired db_world/2026_09_27_07.sql binds this script after the base SQL.
            if (add->GetEntry() == 11262 && add->GetScriptName() == "npc_onyxian_whelp" &&
                better(add, whelp, !covered, looseWhelp))
            {
                whelp = add;
                looseWhelp = !covered;
            }
        }
    }
    auto state = [](Creature* add, bool loose)
    { return !add ? AddState::Absent : (loose ? AddState::Loose : AddState::Tanked); };
    auto objective = ChooseObjective(stage, role, state(guard, looseGuard), state(whelp, looseWhelp));
    return objective == Objective::Guard ? guard : (objective == Objective::Whelp ? whelp : nullptr);
}

Unit* SelectCombatTarget(PlayerbotAI* ai) { return SelectEncounterTarget(ai, false); }

Unit* SelectGuardPickup(PlayerbotAI* ai)
{
    auto* bot = ai ? ai->GetBot() : nullptr;
    if (!bot || !bot->IsInWorld() || bot->GetMapId() != 249 || !bot->GetInstanceId() ||
        bot->GetMap()->GetDifficulty() > RAID_DIFFICULTY_25MAN_NORMAL || !bot->GetGroup() ||
        !bot->GetGroup()->isRaidGroup() || !bot->GetSession() || bot->GetSession()->IsLoggingOut() ||
        !ai->HasStrategy("onyxia", BOT_STATE_COMBAT) || !EncounterHelpers::IsFreeEncounterTank(bot) ||
        bot->IsNonMeleeSpellCast(false) || bot->IsCrowdControlled() || bot->GetCharmGUID() ||
        !ai->GetAiObjectContext()->GetValue<GuidVector>("prioritized targets")->Get().empty())
        return nullptr;

    // Reuse the encounter's exact active boss, summon GUID, script name,
    // map/phase, LOS, attackability and live party threat-source checks.
    auto* guard = SelectEncounterTarget(ai, true);
    if (!guard || guard->GetEntry() != 36561 || guard->HasBreakableByDamageCrowdControlAura() ||
        !guard->IsInCombatWith(bot) || guard->GetThreatMgr().GetFixateTarget())
        return nullptr;
    auto* victim = guard->GetVictim() ? guard->GetVictim()->ToPlayer() : nullptr;
    auto* boss = FindOnyxia(bot);
    auto team = EncounterHelpers::CurrentNativeTankSource(bot);
    if (!team || !victim || !boss || victim == bot || !victim->IsAlive() || victim->GetGroup() != bot->GetGroup())
        return nullptr;
    bool hasMain = false;
    bool pending = guard->HasAuraType(SPELL_AURA_MOD_TAUNT);
    for (auto const& row : team->Members)
    {
        auto* member = row.Actor;
        if (!member->IsAlive())
            continue;
        if (member->GetGUID() == team->Main && member->IsInCombat() && PlayerbotAI::IsTank(member))
            hasMain = true;
        auto* cast = member->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        if (!cast || cast->GetCaster() != member || !cast->GetSpellInfo())
            continue;
        auto* info = cast->GetSpellInfo();
        auto const guid = cast->m_targets.GetUnitTargetGUID();
        if (GuardClaimedByCast(cast->getState() != SPELL_STATE_FINISHED, info->HasEffect(SPELL_EFFECT_ATTACK_ME),
                               guid == guard->GetGUID(), info->Id == 31789, guid == victim->GetGUID()))
            pending = true;
    }
    auto id = EncounterHelpers::EncounterTauntSpell(*bot);
    auto const* info = id ? sSpellMgr->GetSpellInfo(id) : nullptr;
    bool available = info && info->HasEffect(SPELL_EFFECT_ATTACK_ME) && bot->HasActiveSpell(id) &&
                     bot->GetSpellHistory()->IsReady(info) && !bot->GetSpellHistory()->HasGlobalCooldown(info) &&
                     bot->IsWithinDistInMap(guard, info->GetMaxRange(false)) && !guard->IsImmunedToSpell(info, bot) &&
                     PlayerbotPve::ForecastAvailableSupportBudget(*bot, id).has_value();
    if (!GuardMayTaunt({BossStage(boss), static_cast<unsigned>(bot->GetMap()->GetDifficulty()),
                        static_cast<unsigned>(team->Members.size()), team->AssistIndex(bot),
                        hasMain && team->ExplicitMain, boss->GetVictim() == bot || team->Main == bot->GetGUID(),
                        victim->GetGUID() == team->Main || PlayerbotAI::IsTank(victim),
                        guard->GetThreatMgr().GetLastVictim() == victim, pending, available}))
        return nullptr;
    if (PlayerbotPve::HasPveAutomaticRunHold(*ai) &&
        !PlayerbotPve::IsOwnedOnyxiaGuardCombat(*ai, *guard, team->Main.GetRawValue(), victim->GetGUID().GetRawValue()))
        return nullptr;
    return PlayerbotPve::SupportExecutionPolicy::AllowSpell(*ai, id, guard) ? guard : nullptr;
}

Unit* SelectDisarmTarget(PlayerbotAI* ai)
{
    auto* bot = ai ? ai->GetBot() : nullptr;
    if (!bot || bot->getClass() != CLASS_WARRIOR || !bot->HasActiveSpell(676) || bot->IsNonMeleeSpellCast(false) ||
        bot->GetSpellHistory()->HasCooldown(676))
        return nullptr;
    auto* guard = SelectCombatTarget(ai);
    if (!guard || guard->GetEntry() != 36561 || guard->HasUnitFlag(UNIT_FLAG_DISARMED) ||
        !bot->IsWithinMeleeRange(guard))
        return nullptr;
    // npc_onyxian_lair_guard delays Ignite Weapon while disarmed. Its UpdateAI removes 68959.
    for (auto id : {68959u, 68964u})
        if (IgniteWeapon(id, bot->GetMap()->GetDifficulty()) && guard->HasAura(id, guard->GetGUID()))
            return guard;
    return nullptr;
}

bool IsAttackingOnyxia(Player* bot, Unit const& onyxia)
{
    for (CurrentSpellTypes const type : ATTACK_SPELL_TYPES)
    {
        if (IsSpellAimedAt(bot, type, onyxia))
            return true;
    }

    return bot->GetVictim() == &onyxia && !PlayerbotAI::IsHeal(bot);
}

bool StopAttackingOnyxia(Player* bot, Unit const& onyxia)
{
    bool isStopped = false;
    if (bot->GetVictim() == &onyxia && !PlayerbotAI::IsHeal(bot))
    {
        bot->AttackStop();
        isStopped = true;
    }

    for (CurrentSpellTypes const type : ATTACK_SPELL_TYPES)
    {
        if (IsSpellAimedAt(bot, type, onyxia))
        {
            bot->InterruptSpell(type);
            isStopped = true;
        }
    }

    return isStopped;
}

bool MustHoldPhaseThreeThreat(Player* bot, Unit* onyxia, float requiredLead)
{
    if (!IsOnyxia(onyxia) || onyxia->GetHealthPct() > ONYXIA_PHASE_THREE_HEALTH_PCT || FindOnyxia(bot) != onyxia)
        return false;

    if (IsHoldExpired(bot, onyxia))
        return false;

    Player* mainTank = EncounterHelpers::GetGroupMainTank(bot);
    if (!mainTank || mainTank == bot || mainTank->GetMap() != onyxia->GetMap())
        return false;

    ThreatManager const& threatMgr = onyxia->GetThreatMgr();
    if (threatMgr.GetThreat(mainTank) - threatMgr.GetThreat(bot) >= requiredLead)
        return false;

    return !IsHoldTimeUp(bot, onyxia);
}

bool ResetHoldState(uint32 instanceId)
{
    {
        std::shared_lock lock(holdStateMutex);
        if (!holdStates.contains(instanceId))
            return false;
    }

    std::unique_lock lock(holdStateMutex);
    return holdStates.erase(instanceId) > 0;
}

}
