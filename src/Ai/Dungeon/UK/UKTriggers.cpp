/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "UKTriggers.h"

#include <cmath>

#include "CellImpl.h"
#include "Group.h"
#include "GroupRosterStore.h"
#include "InstanceScript.h"
#include "LFG.h"
#include "NativeMapParty.h"
#include "ObjectAccessor.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "Playerbots.h"
#include "PveDungeonGoals.h"
#include "PveEntranceMuster.h"
#include "PveReadinessRuntime.h"
#include "PveRunActionGuard.h"
#include "PveRunMapStore.h"
#include "Spell.h"
#include "SpellAuras.h"
#include "SpellHistory.h"
#include "TemporarySummon.h"
#include "ThreatHelpers.h"
#include "UKDrake.h"
#include "UKDrakeHall.h"
#include "UKDuoMinions.h"
#include "WorldSession.h"

Unit* FindUtgardeKeepThreatTarget(Player* bot, uint32 entry)
{
    auto* map = bot ? bot->FindMap() : nullptr;
    if (!map || map->GetId() != 574 || !map->GetInstanceId() || !bot->IsInWorld() || !bot->IsAlive() ||
        bot->IsBeingTeleported() || !bot->GetGroup())
        return nullptr;
    for (auto const& goal : PlayerbotPve::FindPveDungeonEncounterGoals(574, 1))
        if (std::any_of(goal.Anchors.begin(), goal.Anchors.end(),
                        [entry](auto const& anchor) { return anchor.Entry == entry; }))
        {
            auto anchors = PlayerbotPve::ObservePveDungeonGoalAnchors(*map, 1, goal.Id, bot->GetPhaseMask());
            if (!anchors)
                return nullptr;
            for (auto const& anchor : *anchors)
                if (anchor.Source.Entry == entry && anchor.Alive && anchor.Targetable)
                {
                    ObjectGuid guid(anchor.Guid);
                    auto const& threatened = bot->GetThreatMgr().GetThreatenedByMeList();
                    auto found = threatened.find(guid);
                    auto* creature = map->GetCreature(guid);
                    return found != threatened.end() && creature && found->second->GetOwner() == creature ? creature
                                                                                                          : nullptr;
                }
            return nullptr;
        }
    return nullptr;
}

namespace
{
enum class UkPartyRole : uint8
{
    Unknown,
    Damage,
    Tank,
    Healer
};

UkPartyRole UkAssignedRole(Player* player, PlayerbotPve::GroupRosterSnapshot const* roster)
{
    if (roster)
    {
        auto* session = player->GetSession();
        auto member = std::find_if(roster->Members.begin(), roster->Members.end(),
                                   [&](auto const& entry) { return entry.Guid == player->GetGUID().GetRawValue(); });
        if (!session || member == roster->Members.end() || member->SessionEpoch != session->GetSessionEpoch() ||
            !roster->Authority || !roster->Authority->load(std::memory_order_acquire))
            return UkPartyRole::Unknown;

        if (member->Flags & MEMBER_FLAG_MAINTANK)
            return UkPartyRole::Tank;

        auto roles = member->Roles & (lfg::PLAYER_ROLE_TANK | lfg::PLAYER_ROLE_HEALER | lfg::PLAYER_ROLE_DAMAGE);
        if (roles == lfg::PLAYER_ROLE_HEALER)
            return UkPartyRole::Healer;
        if (roles == lfg::PLAYER_ROLE_TANK)
            return UkPartyRole::Tank;
        if (roles == lfg::PLAYER_ROLE_DAMAGE)
            return UkPartyRole::Damage;
        if (roles)
            return UkPartyRole::Unknown;
    }

    // Ordinary parties without a published assignment still have their active class strategies.
    return PlayerbotAI::IsHeal(player)   ? UkPartyRole::Healer
           : PlayerbotAI::IsTank(player) ? UkPartyRole::Tank
                                         : UkPartyRole::Damage;
}
}  // namespace

Unit* FindUtgardeKeepFrostTomb(Player* bot)
{
    // The aura caster is the actual summoned tomb; a nearby creature with entry23965 is insufficient.
    auto* boss = FindUtgardeKeepThreatTarget(bot, 23953);
    auto* group = bot ? bot->GetGroup() : nullptr;
    auto* map = bot ? bot->FindMap() : nullptr;
    auto party = EncounterHelpers::ObserveCurrentMapParty(bot, 5);
    if (!party || !bot->IsAlive() || !map || map->GetId() != 574 || !map->GetInstanceId())
        return nullptr;
    if (!boss)
    {
        // A rescuer may be fighting adds without its own boss threat reference. Require an
        // ongoing native encounter and an actual engaged member of this same bounded party.
        // A prisoner-owned tomb can also outlive the exact completed native boss.
        auto* native = map->ToInstanceMap();
        auto* instance = native ? native->GetInstanceScript() : nullptr;
        auto content = instance ? PlayerbotPve::CapturePveContent(*instance) : std::nullopt;
        auto* profile = PlayerbotPve::FindPveContentProfile(574);
        if (!content || !profile || content->Values.size() != profile->Selectors.size())
            return nullptr;
        auto selector = std::find_if(profile->Selectors.begin(), profile->Selectors.end(),
                                     [](auto const& value) { return value.Symbol == "DATA_KELESETH"; });
        if (selector == profile->Selectors.end())
            return nullptr;
        auto const state = content->Values[std::distance(profile->Selectors.begin(), selector)];
        if (state == IN_PROGRESS)
        {
            for (auto* member : *party)
            {
                if (!member || member == bot || member->GetGroup() != group || !member->IsInWorld() ||
                    !member->IsAlive() || !member->IsInCombat() || member->FindMap() != map ||
                    !member->InSamePhase(bot) || member->IsBeingTeleported())
                    continue;
                auto* engaged = FindUtgardeKeepThreatTarget(member, 23953);
                if (engaged && engaged->IsEngaged() && engaged->InSamePhase(bot) &&
                    member->GetExactDist(engaged) <= 100.0f && bot->GetExactDist(engaged) <= 100.0f)
                {
                    boss = engaged;
                    break;
                }
            }
        }
        else if (state == DONE)
        {
            auto anchors = PlayerbotPve::ObservePveDungeonGoalAnchors(*map, 1, 1, bot->GetPhaseMask());
            if (!anchors || anchors->size() != 1 || anchors->front().Alive)
                return nullptr;
            boss = map->GetCreature(ObjectGuid(anchors->front().Guid));
        }
        if (!boss)
            return nullptr;
    }
    auto roster = PlayerbotPve::GroupRosterStore::Instance().Snapshot(group->GetGUID().GetRawValue(),
                                                                      PlayerbotPve::MonotonicNow());
    Unit* selected = nullptr;
    auto selectedPriority = UkPartyRole::Unknown;
    for (auto* member : *party)
    {
        if (!member || member->GetGroup() != group || !member->IsInWorld() || !member->IsAlive() ||
            member->FindMap() != map || !member->InSamePhase(bot) || member->IsBeingTeleported() ||
            member->GetExactDist(boss) > 100.0f)
            continue;
        auto* aura = member->GetAura(SPELL_FROST_TOMB);
        auto* tomb = aura ? bot->GetMap()->GetCreature(aura->GetCasterGUID()) : nullptr;
        auto* summon = tomb ? tomb->ToTempSummon() : nullptr;
        if (!summon || summon->GetEntry() != NPC_FROST_TOMB || !summon->IsInWorld() || !summon->IsAlive() ||
            !summon->InSamePhase(bot) || summon->GetSummonerGUID() != member->GetGUID() ||
            !summon->isTargetableForAttack() || !bot->IsValidAttackTarget(summon))
            continue;
        auto priority = UkAssignedRole(member, roster ? &*roster : nullptr);
        if (!selected || priority > selectedPriority ||
            (priority == selectedPriority && summon->GetGUID() < selected->GetGUID()))
        {
            selected = summon;
            selectedPriority = priority;
        }
    }
    return selected;
}

Unit* SelectUtgardeKeepRescueTarget(PlayerbotAI* ai)
{
    auto* bot = ai ? ai->GetBot() : nullptr;
    auto* group = bot ? bot->GetGroup() : nullptr;
    if (!group || !bot->GetSession() || bot->GetSession()->GetSessionOrigin() != SessionOrigin::Headless ||
        !bot->IsInWorld() || !bot->IsAlive() || bot->IsBeingTeleported() || bot->IsDuringRemoveFromWorld() ||
        bot->GetMapId() != 574 || !bot->GetInstanceId() || bot->GetCharmerGUID() || bot->GetVehicle() ||
        bot->HasAura(SPELL_FROST_TOMB) || PlayerbotAI::IsTank(bot) || PlayerbotAI::IsHeal(bot) ||
        ai->GetSupportState().IsPaused() || PlayerbotAdmin::IsBlocked(bot->GetGUID()) ||
        PlayerbotAdmin::IsHeld(bot->GetGUID()) || PlayerbotAdmin::IsSaving(bot->GetGUID()))
        return nullptr;

    auto roster = PlayerbotPve::GroupRosterStore::Instance().Snapshot(group->GetGUID().GetRawValue(),
                                                                      PlayerbotPve::MonotonicNow());
    if (UkAssignedRole(bot, roster ? &*roster : nullptr) != UkPartyRole::Damage)
        return nullptr;

    auto* tomb = FindUtgardeKeepFrostTomb(bot);
    if (!tomb)
        return nullptr;

    // AttackMyTargetAction and AttackRtiTargetAction publish explicit focus orders here.
    // Leave the order intact, including while its target is in a different phase.
    auto priorities = ai->GetAiObjectContext()->GetValue<GuidVector>("prioritized targets")->Get();
    for (auto guid : priorities)
        if (guid && guid != tomb->GetGUID())
            if (auto* focus = ObjectAccessor::GetUnit(*bot, guid); focus && focus->IsAlive())
                return nullptr;

    return tomb;
}

namespace
{
// Paired utgarde_keep.h selectors. Only the original DB spawns can receive a damage assignment.
// The summoned ghosts (27389/27390) are separate actors even when they inherit a boss AI.
constexpr uint32 UkPairState = 1;
constexpr uint32 UkDalronnGuid = 5;
constexpr uint32 UkSkarvaldGuid = 6;
constexpr float PairHealthGap = 12.0f;

bool UkPairSurvival(Player* player)
{
    return player->GetHealthPct() <= std::max(15.0f, static_cast<float>(sPlayerbotAIConfig.CriticalHealth)) ||
           player->HasUnitState(UNIT_STATE_STUNNED | UNIT_STATE_FLEEING | UNIT_STATE_CONFUSED) ||
           player->GetVehicle() || player->GetCharmerGUID() || player->HasAura(SPELL_FROST_TOMB);
}

bool UkPairEngaged(Player* observer, Creature* boss, std::span<Player* const> party)
{
    if (!boss->IsAlive() || !boss->IsInCombat() || !boss->isTargetableForAttack() ||
        !observer->IsValidAttackTarget(boss) || observer->GetExactDist(boss) > 100.0f)
        return false;

    for (auto* member : party)
    {
        if (!member->IsAlive() || !member->IsInCombatWith(boss) || !boss->IsEngagedBy(member))
            continue;

        auto const& sources = member->GetThreatMgr().GetThreatenedByMeList();
        auto source = sources.find(boss->GetGUID());
        if (source != sources.end() && source->second && source->second->GetOwner() == boss)
            return true;
    }
    return false;
}

Unit* UkPairOrder(PlayerbotAI* ai)
{
    auto* context = ai->GetAiObjectContext();
    for (auto guid : context->GetValue<GuidVector>("prioritized targets")->Get())
        if (guid)
            if (auto* ordered = ObjectAccessor::GetUnit(*ai->GetBot(), guid); ordered && ordered->IsAlive())
                return ordered;

    return context->GetValue<Unit*>("rti target")->Get();
}

bool AllowUkRoleResponse(PlayerbotAI* ai, UkPartyRole role)
{
    auto* bot = ai ? ai->GetBot() : nullptr;
    auto* map = bot ? bot->FindMap() : nullptr;
    if (!map || map->GetId() != 574 || !map->GetInstanceId() || !bot->GetGroup() || !bot->GetSession() ||
        bot->GetSession()->GetSessionOrigin() != SessionOrigin::Headless || !bot->IsInWorld() || !bot->IsAlive() ||
        !bot->IsInCombat() || bot->IsBeingTeleported() || bot->IsDuringRemoveFromWorld() || UkPairSurvival(bot) ||
        bot->GetTransport() || PlayerbotAI::IsHeal(bot) || (role == UkPartyRole::Damage && PlayerbotAI::IsTank(bot)) ||
        ai->GetSupportState().IsPaused() || PlayerbotAdmin::IsBlocked(bot->GetGUID()) ||
        PlayerbotAdmin::IsHeld(bot->GetGUID()) || PlayerbotAdmin::IsSaving(bot->GetGUID()))
        return false;
    auto now = PlayerbotPve::MonotonicNow();
    auto group = bot->GetGroup()->GetGUID().GetRawValue();
    auto roster = PlayerbotPve::GroupRosterStore::Instance().Snapshot(group, now);
    if (!roster || UkAssignedRole(bot, &*roster) != role || !EncounterHelpers::ObserveCurrentMapParty(bot, 5) ||
        UkPairOrder(ai))
        return false;
    if (!PlayerbotPve::HasPveAutomaticRunHold(*ai))
        return true;
    auto actor = PlayerbotPve::CapturePveActor(bot, ai);
    auto owner = PlayerbotPve::PveRunOwnershipStore::Instance().Read(group, actor, now);
    auto expected = role == UkPartyRole::Tank ? PlayerbotPve::Role::Tank : PlayerbotPve::Role::Damage;
    return owner && owner->ProfileId == map->GetId() && owner->Instance == map->GetInstanceId() &&
           owner->Difficulty == map->GetDifficulty() && PlayerbotPve::IsPveRunWaiting(*ai) &&
           std::any_of(owner->Members.begin(), owner->Members.end(),
                       [&](auto const& member) { return member.Actor == actor && member.AssignedRole == expected; });
}

}  // namespace

bool AllowUkDrakeResponse(PlayerbotAI* ai) { return AllowUkRoleResponse(ai, UkPartyRole::Damage); }

uint32 UkSkeletonTauntSpell(Player* bot)
{
    if (!bot)
        return 0;
    switch (bot->getClass())
    {
        case CLASS_WARRIOR:
            return 355;  // Taunt
        case CLASS_DEATH_KNIGHT:
            return 56222;  // Dark Command
        case CLASS_PALADIN:
            return 62124;  // Hand of Reckoning
        case CLASS_DRUID:
            return bot->GetShapeshiftForm() == FORM_BEAR || bot->GetShapeshiftForm() == FORM_DIREBEAR ? 6795 : 0;
        default:
            return 0;
    }
}

namespace
{
// EffectTaunt compares the native threat victim, which can differ from
// Attack() until the next threat update. Do not spend a cooldown while
// that selection still belongs to the tank or another party member.
bool UkPickupVictim(Creature& enemy, Player* victim)
{
    return victim && enemy.GetVictim() == victim && enemy.GetThreatMgr().GetLastVictim() == victim &&
           !enemy.HasAuraType(SPELL_AURA_MOD_TAUNT) && !enemy.IsCrowdControlled() &&
           !enemy.HasBreakableByDamageCrowdControlAura();
}

// Current heroic duo only. Retain the original summon owner after the
// first death. A ghost can summon but never becomes an attack target.
Unit* SelectDalronnMinion(PlayerbotAI* ai, SpellInfo const* taunt)
{
    auto* bot = ai->GetBot();
    auto* map = bot->GetMap();
    auto* instance = bot->GetInstanceScript();
    if (!instance || map->GetDifficulty() != DUNGEON_DIFFICULTY_HEROIC || instance->GetData(UkPairState) != IN_PROGRESS)
        return nullptr;
    auto* dalronn = map->GetCreature(instance->GetGuidData(UkDalronnGuid));
    auto* skarvald = map->GetCreature(instance->GetGuidData(UkSkarvaldGuid));
    auto party = EncounterHelpers::ObserveCurrentMapParty(bot, 5);
    auto roster = PlayerbotPve::GroupRosterStore::Instance().Snapshot(bot->GetGroup()->GetGUID().GetRawValue(),
                                                                      PlayerbotPve::MonotonicNow());
    if (!party || !roster || !dalronn || !skarvald || dalronn->GetSpawnId() != 126024 ||
        skarvald->GetSpawnId() != 126023 || dalronn->GetEntry() != 24201 || skarvald->GetEntry() != 24200 ||
        dalronn->GetScriptName() != "boss_dalronn_the_controller" || !dalronn->InSamePhase(bot) ||
        !skarvald->InSamePhase(bot) || dalronn->IsDuringRemoveFromWorld() || skarvald->IsDuringRemoveFromWorld() ||
        (!dalronn->IsAlive() && !skarvald->IsAlive()) || (dalronn->IsAlive() && !UkPairEngaged(bot, dalronn, *party)) ||
        (skarvald->IsAlive() && !UkPairEngaged(bot, skarvald, *party)))
        return nullptr;
    auto* ghost = map->GetCreature(instance->GetGuidData(7));
    if (ghost && (dalronn->IsAlive() || ghost->GetEntry() != 27389 || !ghost->IsAlive() || !ghost->ToTempSummon() ||
                  ghost->ToTempSummon()->GetSummonerGUID() != dalronn->GetGUID() || !ghost->InSamePhase(bot) ||
                  ghost->GetScriptName() != "boss_dalronn_the_controller"))
        return nullptr;

    auto wave = [&](Creature* add)
    {
        auto* summon = add ? add->ToTempSummon() : nullptr;
        return summon && summon->GetSummonType() == TEMPSUMMON_TIMED_DESPAWN && summon->GetTimer() &&
               summon->GetTimer() <= 120000 && !add->GetSpawnId() && !add->GetOwnerGUID() &&
               !add->HasUnitTypeMask(UNIT_MASK_GUARDIAN) &&
               UkDuo::IsDalronnWave(add->GetEntry(), add->GetUInt32Value(UNIT_CREATED_BY_SPELL),
                                    summon->GetSummonerGUID().GetRawValue(), dalronn->GetGUID().GetRawValue(),
                                    ghost ? ghost->GetGUID().GetRawValue() : 0);
    };

    // Reserve at most one free damage bot for rescue. Never take another
    // actor off an add, human focus or an explicit order to force this split.
    if (!taunt)
    {
        for (auto* peer : *party)
        {
            if (peer == bot || !peer->GetSession() ||
                peer->GetSession()->GetSessionOrigin() != SessionOrigin::Headless ||
                UkAssignedRole(peer, &*roster) != UkPartyRole::Damage)
                continue;
            auto* other = sPlayerbotsMgr.GetLifecycleAI(peer);
            if (!other || !AllowUkRoleResponse(other, UkPartyRole::Damage))
                continue;
            auto* focus = peer->GetVictim();
            if (focus && focus->IsAlive() && focus != dalronn && focus != skarvald)
            {
                if (wave(focus->ToCreature()))
                    return nullptr;
                continue;
            }
            if (peer->GetGUID() < bot->GetGUID())
                return nullptr;
        }
    }

    Creature* chosen = nullptr;
    UkDuo::MinionPriority best;
    for (auto* victim : *party)
    {
        if (!victim->IsAlive() || !victim->IsInCombat())
            continue;
        auto role = UkAssignedRole(victim, &*roster);
        if (role != UkPartyRole::Healer && role != UkPartyRole::Damage)
            continue;
        auto const& sources = victim->GetThreatMgr().GetThreatenedByMeList();
        if (sources.size() > 64)
            return nullptr;
        for (auto const& [guid, source] : sources)
        {
            auto* add = map->GetCreature(guid);
            if (!wave(add) || !source || source->GetOwner() != add || !add->IsAlive() || !add->IsInWorld() ||
                add->IsDuringRemoveFromWorld() || !add->IsAIEnabled || !add->AI() || add->IsInEvadeMode() ||
                add->IsControlledByPlayer() || add->GetCharmerGUID() ||
                (taunt ? !UkPickupVictim(*add, victim) : add->GetVictim() != victim) || !add->IsEngagedBy(victim) ||
                !add->IsInCombatWith(victim) || !add->InSamePhase(bot) || !add->isTargetableForAttack() ||
                !bot->IsValidAttackTarget(add) || add->IsCrowdControlled() ||
                add->HasBreakableByDamageCrowdControlAura() ||
                !bot->IsWithinDistInMap(add, taunt ? taunt->GetMaxRange(false) : 30.0f) ||
                !bot->IsWithinLOSInMap(add) || (taunt && !PlayerbotPve::AllowPveRunWaitingSpell(*ai, taunt->Id, add)))
                continue;
            bool covered = !taunt && std::any_of(party->begin(), party->end(),
                                                 [&](auto* member)
                                                 {
                                                     return member != bot && member->IsAlive() &&
                                                            UkAssignedRole(member, &*roster) == UkPartyRole::Damage &&
                                                            member->GetVictim() == add;
                                                 });
            UkDuo::MinionPriority priority{guid.GetRawValue(), role == UkPartyRole::Healer, covered};
            if (priority.PreferTo(best))
            {
                chosen = add;
                best = priority;
            }
        }
    }
    return best.AlreadyCovered ? nullptr : chosen;
}
}  // namespace

// db_world 24082 SmartAI Throw/Debilitating Strike and utgarde_keep.cpp
// 24083 Flame Breath. Read the actual victim's native encounter threat
// reference: the tank need not have tagged a newly assisting NPC yet.
Unit* SelectUkDrakePickup(PlayerbotAI* ai)
{
    auto* bot = ai ? ai->GetBot() : nullptr;
    auto spell = UkSkeletonTauntSpell(bot);
    if (!spell || !bot->HasActiveSpell(spell) || !AllowUkRoleResponse(ai, UkPartyRole::Tank) ||
        bot->IsNonMeleeSpellCast(false) || ai->GetSupportState().Intent() || ai->GetSupportState().DueIntent())
        return nullptr;
    // Original Spell.dbc 355/56222/62124/6795. Both immediate Attack Me
    // and the taunt aura must be usable. No area substitute or threat edit.
    auto const* info = sSpellMgr->GetSpellInfo(spell);
    if (!info || !info->Effects[0].IsEffect(SPELL_EFFECT_ATTACK_ME) ||
        info->Effects[1].ApplyAuraName != SPELL_AURA_MOD_TAUNT || info->IsTargetingArea() ||
        !bot->GetSpellHistory()->IsReady(info) || bot->GetSpellHistory()->HasGlobalCooldown(info))
        return nullptr;
    auto party = EncounterHelpers::ObserveCurrentMapParty(bot, 5);
    auto roster = PlayerbotPve::GroupRosterStore::Instance().Snapshot(bot->GetGroup()->GetGUID().GetRawValue(),
                                                                      PlayerbotPve::MonotonicNow());
    if (!party || !roster || roster->Members.size() > 5 || UkAssignedRole(bot, &*roster) != UkPartyRole::Tank)
        return nullptr;
    Creature* chosen = nullptr;
    UkDrakeHall::Pickup best;
    for (auto* victim : *party)
    {
        if (victim == bot || !victim->IsAlive())
            continue;
        auto role = UkAssignedRole(victim, &*roster);
        if (role == UkPartyRole::Tank)
            return nullptr;  // No automatic swaps between competing assignments.
        if (!victim->IsInCombat() || (role != UkPartyRole::Damage && role != UkPartyRole::Healer))
            continue;
        auto const& sources = victim->GetThreatMgr().GetThreatenedByMeList();
        if (sources.size() > 64)
            return nullptr;
        for (auto const& [guid, reference] : sources)
        {
            auto* enemy = bot->GetMap()->GetCreature(guid);
            if (!enemy || !reference || reference->GetOwner() != enemy || !UkPickupVictim(*enemy, victim) ||
                !UkDrakeHall::OriginalSource(enemy->GetEntry(), enemy->GetSpawnId()))
                continue;
            bool drake = enemy->GetEntry() == 24083;
            if ((drake ? enemy->GetScriptName() != "npc_enslaved_proto_drake" : enemy->GetAIName() != "SmartAI") ||
                !enemy->IsAIEnabled || !enemy->AI() || enemy->IsDuringRemoveFromWorld() || enemy->IsInEvadeMode() ||
                enemy->IsEvadingAttacks() || enemy->GetCharmerOrOwnerGUID() || enemy->IsControlledByPlayer() ||
                enemy->GetTransport() || enemy->GetVehicle() || !enemy->IsEngagedBy(victim) ||
                !enemy->IsInCombatWith(victim) || !enemy->InSamePhase(bot) || !bot->IsValidAttackTarget(enemy) ||
                !bot->IsWithinDistInMap(enemy, info->GetMaxRange(false)) || !bot->IsWithinLOSInMap(enemy) ||
                FindNativeThreatTarget(victim, {574, enemy->GetEntry(), "instance_utgarde_keep",
                                                NativeThreatSourceKind::Spawn, enemy->GetSpawnId()}) != enemy ||
                static_cast<Unit&>(*enemy).IsImmunedToSpell(info, bot) ||
                enemy->IsImmunedToSpellEffect(info, EFFECT_0, bot) ||
                enemy->IsImmunedToSpellEffect(info, EFFECT_1, bot) ||
                !PlayerbotPve::AllowPveRunWaitingSpell(*ai, spell, enemy))
                continue;
            UkDrakeHall::Pickup priority{guid.GetRawValue(), role == UkPartyRole::Healer, drake};
            if (priority.PreferTo(best))
            {
                chosen = enemy;
                best = priority;
            }
        }
    }
    return roster->Authority && roster->Authority->load(std::memory_order_acquire) ? chosen : nullptr;
}

namespace
{
Creature* UkRescueHandler(PlayerbotAI* ai)
{
    using namespace PlayerbotPve;
    auto* player = ai ? ai->GetBot() : nullptr;
    if (!player || player->getClass() != CLASS_MAGE || !player->IsInCombat() || !IsPveRunWaiting(*ai) ||
        !AllowUkDrakeResponse(ai))
        return nullptr;
    // CurrentPveDrakeFocus revalidates the full run, group, tank authority and threat.
    auto* drake = CurrentPveDrakeFocus(*ai);
    if (!drake || drake->GetEntry() != 24083 || drake->ToCreature()->GetSpawnId() != 125953)
        return nullptr;
    auto party = EncounterHelpers::ObserveCurrentMapParty(player, 5);
    auto roster = GroupRosterStore::Instance().Snapshot(player->GetGroup()->GetGUID().GetRawValue(), MonotonicNow());
    if (!party || party->size() != 5 || !roster)
        return nullptr;
    for (uint8 icon = 0; icon < 8; ++icon)
        if (player->GetGroup()->GetTargetIcon(icon))
            return nullptr;
    Player* healer = nullptr;
    std::array<Player*, 3> mages{};
    unsigned count = 0;
    for (auto* member : *party)
    {
        auto* peer = sPlayerbotsMgr.GetLifecycleAI(member);
        if (!peer || UkPairOrder(peer))
            return nullptr;
        auto role = UkAssignedRole(member, &*roster);
        if (role == UkPartyRole::Healer && !healer)
            healer = member;
        else if (role == UkPartyRole::Damage && member->getClass() == CLASS_MAGE && count < 3)
            mages[count++] = member;
        else if (role != UkPartyRole::Tank || member != drake->GetVictim())
            return nullptr;
    }
    if (!healer || count != 3)
        return nullptr;
    auto* source =
        FindNativeThreatTarget(healer, {574, 24082, "instance_utgarde_keep", NativeThreatSourceKind::Spawn, 1971381});
    auto* handler = source ? source->ToCreature() : nullptr;
    if (!handler || handler->GetAIName() != "SmartAI" || !UkPickupVictim(*handler, healer) || !handler->IsAlive() ||
        handler->IsInEvadeMode() || handler->IsEvadingAttacks() || handler->GetCharmerOrOwnerGUID() ||
        !handler->IsInCombatWith(healer) || handler->GetHealth() != handler->GetMaxHealth() ||
        handler->HasAuraType(SPELL_AURA_PERIODIC_DAMAGE) || handler->HasAuraType(SPELL_AURA_PERIODIC_DAMAGE_PERCENT) ||
        handler->HasAuraType(SPELL_AURA_PERIODIC_LEECH) || !handler->getAttackers().empty() ||
        PreservePvePolymorph(*player, *handler))
        return nullptr;
    auto const* info = sSpellMgr->GetSpellInfo(12826);
    if (!info || !info->CheckTargetCreatureType(handler))
        return nullptr;
    std::array<UkDrakeHall::RescueCaster, 3> candidates{};
    for (unsigned i = 0; i < 3; ++i)
    {
        auto* mage = mages[i];
        auto* peer = sPlayerbotsMgr.GetLifecycleAI(mage);
        auto const& active = mage->GetSingleCastAuras();
        bool free = active.size() <= 32 && std::none_of(active.begin(), active.end(),
                                                        [](auto* aura)
                                                        {
                                                            auto const* applied = aura ? aura->GetSpellInfo() : nullptr;
                                                            return !applied || !applied->GetFirstRankSpell() ||
                                                                   applied->GetFirstRankSpell()->Id == 118;
                                                        });
        candidates[i] = {mage->GetGUID().GetRawValue(),
                         free && peer && !mage->isMoving() && !mage->IsNonMeleeSpellCast(false) &&
                             mage->HasActiveSpell(12826) && mage->GetSpellHistory()->IsReady(info) &&
                             !mage->GetSpellHistory()->HasGlobalCooldown(info) && mage->IsWithinLOSInMap(handler) &&
                             mage->IsWithinDistInMap(handler, info->GetMaxRange(false)) &&
                             !static_cast<Unit&>(*handler).IsImmunedToSpell(info, mage) && AllowUkDrakeResponse(peer) &&
                             CurrentPveDrakeFocus(*peer) == drake && AllowPveRunWaitingSpell(*peer, 12826, handler) &&
                             peer->CanCastSpell(12826, handler)};
    }
    return UkDrakeHall::ChooseRescueCaster(candidates) == player->GetGUID().GetRawValue() ? handler : nullptr;
}
}  // namespace

bool UkDrakeReturnTrigger::IsActive()
{
    return botAI->GetBot()->getClass() == CLASS_WARRIOR && AllowUkRoleResponse(botAI, UkPartyRole::Tank) &&
           PlayerbotPve::UkDrakeReturnPoint(*botAI, false).has_value();
}

bool UkDrakeReturnAction::isUseful()
{
    return AllowUkRoleResponse(botAI, UkPartyRole::Tank) && PlayerbotPve::UkDrakeReturnPoint(*botAI, false).has_value();
}

bool UkDrakeReturnAction::Execute(Event)
{
    if (!AllowUkRoleResponse(botAI, UkPartyRole::Tank))
        return false;
    auto point = PlayerbotPve::UkDrakeReturnPoint(*botAI, true);
    return point && MoveTo(574, (*point)[0], (*point)[1], (*point)[2], false, false, true, true,
                           MovementPriority::MOVEMENT_COMBAT);
}

bool UkHandlerRescueTrigger::IsActive() { return UkRescueHandler(botAI) != nullptr; }
Unit* UkHandlerRescueAction::GetTarget() { return UkRescueHandler(botAI); }
bool UkHandlerRescueAction::isUseful() { return GetTarget() != nullptr; }
bool UkHandlerRescueAction::isPossible() { return GetTarget() != nullptr; }
bool UkHandlerRescueAction::Execute(Event)
{
    auto* target = GetTarget();
    return target && botAI->CastSpell(12826, target);
}

bool UkDrakeLooseTrigger::IsActive() { return SelectUkDrakePickup(botAI) != nullptr; }

Unit* SelectUkSkeletonPickup(PlayerbotAI* ai)
{
    auto* bot = ai ? ai->GetBot() : nullptr;
    auto spell = UkSkeletonTauntSpell(bot);
    if (!spell || !bot->HasActiveSpell(spell) || !AllowUkRoleResponse(ai, UkPartyRole::Tank) ||
        bot->IsNonMeleeSpellCast(false) || bot->GetSpellHistory()->HasCooldown(spell))
        return nullptr;
    auto* map = bot->GetMap();
    auto* instance = bot->GetInstanceScript();
    auto const* info = sSpellMgr->GetSpellInfo(spell);
    if (instance && instance->GetData(UkPairState) == IN_PROGRESS && info && info->HasEffect(SPELL_EFFECT_ATTACK_ME) &&
        info->HasAura(SPELL_AURA_MOD_TAUNT))
        return SelectDalronnMinion(ai, info);
    auto* boss = FindUtgardeKeepThreatTarget(bot, 23953);
    if (!instance || instance->GetBossState(0) != IN_PROGRESS || !boss || !boss->IsInCombatWith(bot) || !info ||
        !info->HasEffect(SPELL_EFFECT_ATTACK_ME) || !info->HasAura(SPELL_AURA_MOD_TAUNT))
        return nullptr;
    auto party = EncounterHelpers::ObserveCurrentMapParty(bot, 5);
    auto roster = PlayerbotPve::GroupRosterStore::Instance().Snapshot(bot->GetGroup()->GetGUID().GetRawValue(),
                                                                      PlayerbotPve::MonotonicNow());
    if (!party || !roster)
        return nullptr;

    // Paired boss_keleseth.cpp summons five 23970s once. DamageTaken fakes death, then
    // EVENT_RESURRECT clears feign but EVENT_RESURRECT_2 restores attackability later.
    // Read both live flags on every decision, including after subsequent knockdowns.
    Unit* chosen = nullptr;
    auto priority = UkPartyRole::Unknown;
    for (auto* victim : *party)
    {
        if (victim == bot || !victim->IsAlive() || !victim->IsInCombat())
            continue;
        auto role = UkAssignedRole(victim, &*roster);
        if (role != UkPartyRole::Healer && role != UkPartyRole::Damage)
            continue;
        auto const& sources = victim->GetThreatMgr().GetThreatenedByMeList();
        if (sources.size() > 64)
            return nullptr;
        for (auto const& [guid, source] : sources)
        {
            auto* add = map->GetCreature(guid);
            if (!add || add->GetEntry() != 23970 || !source || source->GetOwner() != add || !add->ToTempSummon() ||
                add->ToTempSummon()->GetSummonerGUID() != boss->GetGUID() || !add->IsAIEnabled || !add->AI() ||
                add->GetScriptName() != "npc_vrykul_skeleton" || add->IsDuringRemoveFromWorld() ||
                add->IsInEvadeMode() || add->IsControlledByPlayer() || add->GetCharmerGUID() ||
                !UkPickupVictim(*add, victim) || !add->IsEngagedBy(victim) || !add->IsInCombatWith(victim) ||
                !add->IsAlive() || !add->InSamePhase(bot) || add->HasUnitFlag2(UNIT_FLAG2_FEIGN_DEATH) ||
                add->HasUnitFlag(UNIT_FLAG_NON_ATTACKABLE) || !add->isTargetableForAttack() ||
                !bot->IsValidAttackTarget(add) || !bot->IsWithinDistInMap(add, info->GetMaxRange(false)) ||
                !bot->IsWithinLOSInMap(add) || !PlayerbotPve::AllowPveRunWaitingSpell(*ai, spell, add))
                continue;
            if (!chosen || role > priority || (role == priority && guid < chosen->GetGUID()))
            {
                chosen = add;
                priority = role;
            }
        }
    }
    return chosen;
}

bool UkSkeletonLooseTrigger::IsActive() { return SelectUkSkeletonPickup(botAI) != nullptr; }

Unit* SelectUtgardeKeepPairTarget(PlayerbotAI* ai)
{
    auto* bot = ai ? ai->GetBot() : nullptr;
    auto* map = bot ? bot->FindMap() : nullptr;
    if (!map || map->GetId() != 574 || !map->GetInstanceId() || !bot->GetGroup() || !bot->GetSession() ||
        bot->GetSession()->GetSessionOrigin() != SessionOrigin::Headless || !bot->IsInWorld() || !bot->IsAlive() ||
        bot->IsBeingTeleported() || bot->IsDuringRemoveFromWorld() || UkPairSurvival(bot) || PlayerbotAI::IsHeal(bot) ||
        PlayerbotAI::IsTank(bot) || ai->GetSupportState().IsPaused() || PlayerbotAdmin::IsBlocked(bot->GetGUID()) ||
        PlayerbotAdmin::IsHeld(bot->GetGUID()) || PlayerbotAdmin::IsSaving(bot->GetGUID()))
        return nullptr;

    auto* native = map->ToInstanceMap();
    auto* instance = native ? native->GetInstanceScript() : nullptr;
    if (!instance || instance->GetData(UkPairState) != IN_PROGRESS)
        return nullptr;

    auto const now = PlayerbotPve::MonotonicNow();
    auto group = bot->GetGroup()->GetGUID().GetRawValue();
    auto roster = PlayerbotPve::GroupRosterStore::Instance().Snapshot(group, now);
    auto party = EncounterHelpers::ObserveCurrentMapParty(bot, 5);
    if (!party || !roster || UkAssignedRole(bot, &*roster) != UkPartyRole::Damage || UkPairOrder(ai))
        return nullptr;

    if (PlayerbotPve::HasPveAutomaticRunHold(*ai))
    {
        auto actor = PlayerbotPve::CapturePveActor(bot, ai);
        auto owner = PlayerbotPve::PveRunOwnershipStore::Instance().Read(group, actor, now);
        if (!owner || owner->ProfileId != map->GetId() || owner->Instance != map->GetInstanceId() ||
            owner->Difficulty != map->GetDifficulty() || !PlayerbotPve::IsPveRunWaiting(*ai) ||
            std::none_of(owner->Members.begin(), owner->Members.end(), [&](auto const& member)
                         { return member.Actor == actor && member.AssignedRole == PlayerbotPve::Role::Damage; }))
            return nullptr;
    }

    auto anchors = PlayerbotPve::ObservePveDungeonGoalAnchors(*map, 1, 2, bot->GetPhaseMask());
    if (!anchors || anchors->size() != 2)
        return nullptr;

    auto original = [&](uint32 entry, uint32 key) -> Creature*
    {
        auto guid = instance->GetGuidData(key);
        for (auto const& anchor : *anchors)
            if (anchor.Source.Entry == entry && anchor.Guid == guid.GetRawValue())
                return map->GetCreature(guid);

        return nullptr;
    };
    auto* skarvald = original(24200, UkSkarvaldGuid);
    auto* dalronn = original(24201, UkDalronnGuid);
    if (!skarvald || !dalronn)
        return nullptr;

    // Do not divert a player handling a live add. A first-death ghost can be abandoned immediately.
    if (auto* victim = bot->GetVictim(); victim && victim->IsAlive() && victim != skarvald && victim != dalronn &&
                                         victim->GetGUID() != instance->GetGuidData(7) &&
                                         victim->GetGUID() != instance->GetGuidData(8))
    {
        // Keep DpsAssist suppressed while this exact rescue is still needed.
        // Never change a live unrelated add assignment or retain stale threat.
        if (victim->GetEntry() == 28878 && map->GetDifficulty() == DUNGEON_DIFFICULTY_HEROIC &&
            AllowUkRoleResponse(ai, UkPartyRole::Damage) && SelectDalronnMinion(ai, nullptr) == victim)
            return victim;
        return nullptr;
    }

    if (map->GetDifficulty() == DUNGEON_DIFFICULTY_HEROIC && AllowUkRoleResponse(ai, UkPartyRole::Damage))
        if (auto* minion = SelectDalronnMinion(ai, nullptr))
            return minion;

    bool const skarvaldActive = UkPairEngaged(bot, skarvald, *party);
    bool const dalronnActive = UkPairEngaged(bot, dalronn, *party);
    if (!skarvald->IsAlive())
        return dalronnActive ? dalronn : nullptr;
    if (!dalronn->IsAlive())
        return skarvaldActive ? skarvald : nullptr;
    if (!skarvaldActive || !dalronnActive)
        return nullptr;

    // Correct a large health lead together. Near parity use stable slots instead of chasing each hit.
    float const gap = skarvald->GetHealthPct() - dalronn->GetHealthPct();
    if (gap > PairHealthGap)
        return skarvald;
    if (gap < -PairHealthGap)
        return dalronn;

    std::size_t fixedSkarvald = 0, fixedDalronn = 0, available = 0, slot = 0;
    for (auto* member : *party)
    {
        if (!member->IsAlive() || UkAssignedRole(member, &*roster) != UkPartyRole::Damage || UkPairSurvival(member))
            continue;

        auto* peer = member->GetSession()->GetSessionOrigin() == SessionOrigin::Headless
                         ? sPlayerbotsMgr.GetLifecycleAI(member)
                         : nullptr;
        auto* order = peer ? UkPairOrder(peer) : nullptr;
        if (!peer || order || peer->GetSupportState().IsPaused() || PlayerbotAI::IsTank(member) ||
            PlayerbotAI::IsHeal(member))
        {
            auto* committed = order ? order : member->GetVictim();
            fixedSkarvald += committed == skarvald;
            fixedDalronn += committed == dalronn;
            continue;
        }

        ++available;
        slot += member->GetGUID() < bot->GetGUID();
    }
    if (!available)
        return nullptr;

    // Odd free slot favors Dalronn, leaving room for tank damage on Skarvald.
    auto const skarvaldSlots = (available + fixedSkarvald + fixedDalronn) / 2;
    return slot + fixedSkarvald < skarvaldSlots ? skarvald : dalronn;
}

std::optional<uint32> IngvarRoarCastRemaining(Player* bot)
{
    auto* boss = FindUtgardeKeepThreatTarget(bot, 23954);
    auto* spell = boss ? boss->GetCurrentSpell(CURRENT_GENERIC_SPELL) : nullptr;
    if (!spell || spell->getState() != SPELL_STATE_PREPARING || spell->GetCastTimeRemaining() <= 0)
        return std::nullopt;
    auto id = spell->GetSpellInfo()->Id;
    if (id != SPELL_STAGGERING_ROAR_N && id != SPELL_STAGGERING_ROAR_H && id != SPELL_DREADFUL_ROAR_N &&
        id != SPELL_DREADFUL_ROAR_H)
        return std::nullopt;
    return static_cast<uint32>(spell->GetCastTimeRemaining());
}

std::optional<uint32> IngvarSmashCastRemaining(Player* bot)
{
    auto* boss = FindUtgardeKeepThreatTarget(bot, 23954);
    auto* spell = boss ? boss->GetCurrentSpell(CURRENT_GENERIC_SPELL) : nullptr;
    if (!spell || spell->getState() != SPELL_STATE_PREPARING || spell->GetCastTimeRemaining() <= 0)
        return std::nullopt;
    auto id = spell->GetSpellInfo()->Id;
    if (id != SPELL_SMASH_N && id != SPELL_SMASH_H && id != SPELL_DARK_SMASH_N && id != SPELL_DARK_SMASH_H)
        return std::nullopt;
    return static_cast<uint32>(spell->GetCastTimeRemaining());
}

namespace
{
Unit* CurrentIngvarTankTarget(PlayerbotAI* ai)
{
    auto* bot = ai ? ai->GetBot() : nullptr;
    auto* boss = FindUtgardeKeepThreatTarget(bot, 23954);
    auto* current = ai ? ai->GetAiObjectContext()->GetValue<Unit*>("current target") : nullptr;
    return boss && current && current->Get() == boss && PlayerbotAI::IsTank(bot) && bot->IsWithinMeleeRange(boss)
               ? boss
               : nullptr;
}
}  // namespace

bool NeedsIngvarTankDodge(PlayerbotAI* ai)
{
    auto* boss = CurrentIngvarTankTarget(ai);
    return boss && IngvarSmashCastRemaining(ai->GetBot()) && boss->HasInArc(static_cast<float>(M_PI), ai->GetBot());
}

bool NeedsIngvarTankReturn(PlayerbotAI* ai)
{
    auto* boss = CurrentIngvarTankTarget(ai);
    // A native roar after smash does not prevent returning. An active normal/heroic smash does.
    return boss && !IngvarSmashCastRemaining(ai->GetBot()) && !boss->HasInArc(static_cast<float>(M_PI), ai->GetBot());
}

bool NeedsIngvarCastStop(Player* bot)
{
    auto incoming = IngvarRoarCastRemaining(bot);
    if (!incoming)
        return false;
    for (auto kind : {CURRENT_GENERIC_SPELL, CURRENT_CHANNELED_SPELL})
        if (auto* spell = bot->GetCurrentSpell(kind))
            if ((spell->getState() == SPELL_STATE_PREPARING || spell->getState() == SPELL_STATE_CASTING) &&
                spell->GetCastTimeRemaining() > 0 &&
                std::int64_t(spell->GetCastTimeRemaining()) + IngvarCastStopMargin >= *incoming)
                return true;
    return false;
}

bool KelesethFrostTombTrigger::IsActive() { return SelectUtgardeKeepRescueTarget(botAI) != nullptr; }

bool DalronnDpsTrigger::IsActive() { return SelectUtgardeKeepPairTarget(botAI) != nullptr; }

namespace
{
// Paired UtgardeKeep/boss_ingvar_the_plunderer.cpp: ThrowGUID is a moving, boss-owned
// 23997. db_world creature_template_addon 23997/31835 applies the periodic aura.
// Inspect only loaded cells, and use the actual damage pulse radius rather than its summon point.
struct IngvarAxeVisitor
{
    Player* Bot;
    Unit* Boss;
    unsigned Visited = 0;
    bool Unknown = false;
    std::optional<IngvarEscape> Escape = std::nullopt;

    void Visit(CreatureMapType& objects)
    {
        for (auto it = objects.begin(); it != objects.end() && !Unknown; ++it)
        {
            if (++Visited > 128)
            {
                Unknown = true;
                return;
            }
            auto* axe = it->GetSource();
            if (!axe || axe->GetEntry() != 23997 || !axe->IsInWorld() || axe->IsDuringRemoveFromWorld() ||
                !axe->IsAlive() || axe->FindMap() != Bot->FindMap() || !axe->InSamePhase(Bot) || !axe->ToTempSummon() ||
                axe->ToTempSummon()->GetSummonerGUID() != Boss->GetGUID())
                continue;
            bool heroic = Bot->GetMap()->GetDifficulty() == DUNGEON_DIFFICULTY_HEROIC;
            auto* aura = axe->GetAura(heroic ? 59719 : 42750, axe->GetGUID());
            auto* pulse =
                aura ? sSpellMgr->GetSpellInfo(aura->GetSpellInfo()->Effects[EFFECT_0].TriggerSpell) : nullptr;
            if (!pulse || pulse->Id != (heroic ? 59720u : 42751u) ||
                !pulse->Effects[EFFECT_0].IsEffect(SPELL_EFFECT_SCHOOL_DAMAGE))
                continue;
            float radius = pulse->Effects[EFFECT_0].CalcRadius(axe);
            float distance = axe->GetExactDist2d(Bot->GetPosition());
            if (!std::isfinite(radius) || radius <= 0.0f || radius > 10.0f || !std::isfinite(distance) ||
                distance > radius + 1.0f || std::abs(axe->GetPositionZ() - Bot->GetPositionZ()) > radius)
                continue;
            if (Escape)
            {
                Unknown = true;  // A single native throw is active at a time.
                return;
            }
            float angle = distance > 0.1f ? axe->GetAngle(Bot) : Boss->GetAngle(Bot);
            Escape = IngvarEscape{angle, radius + 3.0f - distance};
        }
    }

    template <class Ignored>
    void Visit(GridRefMgr<Ignored>&)
    {
    }
};
}  // namespace

std::optional<IngvarEscape> ObserveIngvarEscape(Player* bot)
{
    auto* boss = FindUtgardeKeepThreatTarget(bot, 23954);
    if (!boss || bot->IsDuringRemoveFromWorld() || bot->GetCharmerGUID() || bot->GetVehicle() || bot->GetTransport() ||
        boss->HasUnitFlag2(UNIT_FLAG2_FEIGN_DEATH))
        return std::nullopt;
    // The existing tank move crosses the boss while its facing is locked. Other roles
    // step beyond the damaging cone without approaching the boss or changing targets.
    // Dark Smash also has a separate raid-wide effect which a frontal dodge cannot prevent.
    if (!PlayerbotAI::IsTank(bot) && IngvarSmashCastRemaining(bot) && boss->HasInArc(static_cast<float>(M_PI), bot))
    {
        auto* spell = boss->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        auto const& effect = spell->GetSpellInfo()->Effects[EFFECT_0];
        float radius = effect.CalcRadius(boss);
        float distance = boss->GetExactDist2d(bot->GetPosition());
        if (effect.IsEffect(SPELL_EFFECT_SCHOOL_DAMAGE) && std::isfinite(radius) && radius > 0.0f && radius <= 15.0f &&
            std::isfinite(distance) && distance <= radius + 1.0f)
        {
            // At melee distance crossing the locked source is shorter than backing out.
            if (bot->IsWithinMeleeRange(boss) && distance < radius * 0.5f)
                return IngvarEscape{bot->GetAngle(boss), distance + 2.0f};
            return IngvarEscape{boss->GetAngle(bot), radius + 3.0f - distance};
        }
    }
    // Phase two changes the display on the same living NPC. The throw removes its main hand.
    if (boss->GetDisplayId() != 26351 || boss->GetUInt32Value(UNIT_VIRTUAL_ITEM_SLOT_ID) != 0)
        return std::nullopt;
    IngvarAxeVisitor visitor{bot, boss};
    Cell::VisitObjects(bot, visitor, 12.0f);
    return visitor.Unknown ? std::nullopt : visitor.Escape;
}

bool IngvarEscapeTrigger::IsActive() { return ObserveIngvarEscape(bot).has_value(); }

bool IngvarDreadfulRoarTrigger::IsActive() { return NeedsIngvarCastStop(bot); }

bool IngvarSmashTankTrigger::IsActive() { return NeedsIngvarTankDodge(botAI); }

bool IngvarSmashTankReturnTrigger::IsActive() { return NeedsIngvarTankReturn(botAI); }

bool NotBehindIngvarTrigger::IsActive()
{
    auto* boss = FindUtgardeKeepThreatTarget(bot, 23954);
    // SetBehindTargetAction operates on the current melee target. Never move a ranged/healing bot
    // towards an unrelated target merely because Ingvar appears somewhere on its threat list.
    return boss && !PlayerbotAI::IsTank(bot) && AI_VALUE(Unit*, "current target") == boss &&
           bot->IsWithinMeleeRange(boss) && boss->HasInArc(static_cast<float>(M_PI), bot);
}
