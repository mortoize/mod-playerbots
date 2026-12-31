/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "GroupSupportMgr.h"

#include <limits>
#include <set>

#include "AutomaticDefensiveSupport.h"
#include "AutomaticFrenzyHeroism.h"
#include "AutomaticHealingChannel.h"
#include "AutomaticInnervateSupport.h"
#include "AutomaticManaSupport.h"
#include "AutomaticPowerInfusion.h"
#include "AutomaticRebirth.h"
#include "AutomaticTankExternal.h"
#include "AutomaticThreatSupport.h"
#include "AutomaticVigilance.h"
#include "ChannelCoveragePolicy.h"
#include "Creature.h"
#include "EncounterCastObserver.h"
#include "Group.h"
#include "GroupRosterStore.h"
#include "HeroismCoveragePolicy.h"
#include "Map.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotMgr.h"
#include "PveEntranceMuster.h"
#include "PveGroundMovement.h"
#include "PveInterruptAssignments.h"
#include "PveRunMapRuntime.h"
#include "Spell.h"
#include "SpellHistory.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "SupportEffectObserver.h"
#include "SupportExecutionPolicy.h"

namespace PlayerbotPve
{
namespace
{
using MapKey = std::pair<std::uint32_t, std::uint32_t>;
using MemberSignature =
    std::tuple<std::uint64_t, std::uint8_t, std::uint8_t, std::uint64_t, std::uint64_t, std::uint64_t>;
constexpr Milliseconds GroupUpdateInterval = 250;

struct GroupState
{
    GroupContextKey Context;
    std::uint64_t LeaderGuid = 0;
    std::vector<MemberSignature> Members;
    bool InCombat = false;
    bool Exhausted = false;
    AutomaticTankExternalPlanner Externals;
    AutomaticThreatSupportPlanner ThreatOpeners;
    AutomaticDefensiveSupportPlanner Defensives;
    AutomaticManaSupportPlanner ManaSupport;
    AutomaticRebirthPlanner Rebirth;
    AutomaticPowerInfusion Infusion;
    AutomaticHealingChannel HealingChannels;
    AutomaticInnervateSupportPlanner InnervateSupport;
    std::shared_ptr<SupportReservations> Reservations = std::make_shared<SupportReservations>();
};

struct MapState
{
    std::uint64_t Incarnation = 0;
    Milliseconds NextUpdate = 0;
    std::uint64_t NextRevision = 1;
    std::uint64_t NextTaskId = 1;
    std::map<std::uint64_t, GroupState> Groups;
    std::shared_ptr<SupportEffectObserver> Observer = std::make_shared<SupportEffectObserver>();
    EncounterCastSignals EnemyCasts;
};

void RefreshDue(PlayerbotAI& ai, std::shared_ptr<SupportReservations> const& reservations, Milliseconds now)
{
    auto& state = ai.GetSupportState();
    if (state.IsPaused())
    {
        state.SetDueIntent({});
        return;
    }
    auto const* task = reservations->Due(state.Identity(), state.ControlEpoch(), now);
    if (!task)
    {
        state.SetDueIntent({});
        return;
    }
    auto const& previous = state.DueIntent();
    if (previous && previous->Token == task->Token)
        return;
    auto intent = std::make_shared<ExecutionIntent>();
    intent->Origin = ExecutionOrigin::AssignedTask;
    intent->Actor = state.Identity();
    intent->ActorControlEpoch = state.ControlEpoch();
    intent->Token = task->Token;
    state.SetDueIntent(std::move(intent));
}
}  // namespace

struct GroupSupportMgr::Impl
{
    std::mutex Mutex;
    std::map<MapKey, std::shared_ptr<MapState>> Maps;
    std::uint64_t NextIncarnation = 1;

    SupportAssignment Schedule(GroupSupportMgr& owner, PlayerbotAI& ai, SupportRequest const& request,
                               SharedExecutionIntent authority, bool healingDemand, std::uint64_t automaticEnemy = 0);

    std::shared_ptr<MapState> Get(Map* map, bool create = true)
    {
        std::lock_guard lock(Mutex);
        if (!create)
        {
            auto found = Maps.find({map->GetId(), map->GetInstanceId()});
            return found == Maps.end() ? nullptr : found->second;
        }
        auto& state = Maps[{map->GetId(), map->GetInstanceId()}];
        if (!state && NextIncarnation != std::numeric_limits<std::uint64_t>::max())
        {
            state = std::make_shared<MapState>();
            state->Incarnation = NextIncarnation++;
            state->EnemyCasts.SetContext({map->GetId(), map->GetInstanceId(), state->Incarnation});
        }
        return state;
    }
};

GroupSupportMgr::GroupSupportMgr() : _impl(std::make_unique<Impl>()) {}
GroupSupportMgr::~GroupSupportMgr() = default;

GroupSupportMgr& GroupSupportMgr::Instance()
{
    static GroupSupportMgr instance;
    return instance;
}

void GroupSupportMgr::UpdateMap(Map* map)
{
    if (!map)
        return;
    if (!sPlayerbotAIConfig.GroupSupportEnabled)
        DestroyPveEntranceMuster(*map);
    PrunePveGroundMovements(*map);
    auto state = _impl->Get(map, sPlayerbotAIConfig.GroupSupportEnabled);
    if (!state)
        return;
    if (!sPlayerbotAIConfig.GroupSupportEnabled && state->Groups.empty())
        return;
    Milliseconds const now = MonotonicNow();
    if (now < state->NextUpdate)
        return;
    state->NextUpdate = now + GroupUpdateInterval;
    if (sPlayerbotAIConfig.GroupSupportEnabled)
    {
        UpdatePveRunMapReadiness(map, now);
        UpdatePveEntranceMuster(*map);
    }
    else
        DestroyPveEntranceMuster(*map);
    if (sPlayerbotAIConfig.GroupSupportEnabled)
        RefreshEncounterCasts(*map, state->EnemyCasts, now);
    else
        state->EnemyCasts.Clear();
    state->Observer->Update(map);
    auto enemyCasts = state->EnemyCasts.Snapshot(now);

    std::map<std::uint64_t, std::vector<Player*>> localGroups;
    std::map<std::uint64_t, BotIdentity> localIdentities;
    std::map<std::uint64_t, std::uint64_t> controlEpochs;
    for (auto const& reference : map->GetPlayers())
    {
        Player* player = reference.GetSource();
        if (!player || !player->GetSession())
            continue;
        PlayerbotAI* ai = sPlayerbotsMgr.GetLifecycleAI(player);
        Group* group = player->GetGroup();
        if (!sPlayerbotAIConfig.GroupSupportEnabled || !group)
        {
            if (ai)
                ai->GetSupportState().Unbind();
            continue;
        }
        if (ai)
        {
            SupportExecutionPolicy::Refresh(*ai);
            controlEpochs.emplace(player->GetGUID().GetRawValue(), ai->GetSupportState().ControlEpoch());
        }
        localGroups[group->GetGUID().GetRawValue()].push_back(player);
        localIdentities.emplace(player->GetGUID().GetRawValue(),
                                BotIdentity{player->GetGUID().GetRawValue(), player->GetSession()->GetSessionEpoch(),
                                            ai ? ai->GetInstanceEpoch() : 0});
    }
    std::set<std::uint64_t> active;
    for (auto const& [guid, players] : localGroups)
    {
        if (std::none_of(players.begin(), players.end(),
                         [](Player* player) { return sPlayerbotsMgr.GetLifecycleAI(player) != nullptr; }))
            continue;
        Group* group = players.front()->GetGroup();
        if (!group || group->GetGUID().GetRawValue() != guid)
            continue;
        auto roster = GroupRosterStore::Instance().Snapshot(guid, now);
        if (!roster)
        {
            for (Player* player : players)
                if (auto* ai = sPlayerbotsMgr.GetLifecycleAI(player))
                    ai->GetSupportState().Unbind();
            continue;
        }
        active.insert(guid);
        auto& current = state->Groups[guid];
        if (current.Exhausted || state->NextRevision == std::numeric_limits<std::uint64_t>::max())
        {
            current.Exhausted = true;
            current.Reservations->SetContext({});
            for (Player* player : players)
                if (auto* ai = sPlayerbotsMgr.GetLifecycleAI(player))
                    ai->GetSupportState().Unbind();
            continue;
        }
        if (!current.Context.IsValid())
            current.Context = {guid, map->GetId(),         map->GetInstanceId(), state->Incarnation, 1, 1,
                               1,    state->NextRevision++};
        std::vector<MemberSignature> members;
        for (auto const& member : roster->Members)
        {
            auto identity = localIdentities.find(member.Guid);
            members.emplace_back(member.Guid, member.Subgroup, member.Flags,
                                 identity != localIdentities.end() ? identity->second.SessionEpoch : 0,
                                 identity != localIdentities.end() ? identity->second.AiEpoch : 0,
                                 controlEpochs.count(member.Guid) ? controlEpochs.at(member.Guid) : 0);
        }
        std::sort(members.begin(), members.end());
        bool const inCombat =
            std::any_of(players.begin(), players.end(), [](Player* player) { return player->IsInCombat(); });
        auto const leader = roster->LeaderGuid;
        bool const rosterChanged =
            current.Members != members || current.Context.WorldRosterRevision != roster->Revision;
        bool const leaderChanged = current.LeaderGuid != leader;
        bool const pullEnded = current.InCombat && !inCombat;
        bool const changed = rosterChanged || leaderChanged || pullEnded;
        if (changed)
        {
            auto const maximum = std::numeric_limits<std::uint64_t>::max();
            if (current.Context.RosterRevision == maximum || current.Context.ControlEpoch == maximum ||
                current.Context.PullEpoch == maximum || state->NextRevision == maximum)
            {
                current.Exhausted = true;
                current.Reservations->SetContext({});
                continue;
            }
            if (rosterChanged)
                ++current.Context.RosterRevision;
            current.Context.PlanRevision = state->NextRevision++;
            if (leaderChanged)
                ++current.Context.ControlEpoch;
            if (pullEnded)
                ++current.Context.PullEpoch;
            current.Members = std::move(members);
            current.LeaderGuid = leader;
            current.Context.WorldRosterRevision = roster->Revision;
            current.Reservations->SetContext(current.Context);
        }
        current.InCombat = inCombat;
        current.Reservations->Expire(now);
        if (current.Reservations->Size())
            ReconcileLiveChannels(players, *roster, *current.Reservations, now);
        for (Player* player : players)
        {
            PlayerbotAI* ai = sPlayerbotsMgr.GetLifecycleAI(player);
            if (!ai)
                continue;
            auto nativeMember =
                std::find_if(roster->Members.begin(), roster->Members.end(),
                             [&](auto const& member)
                             {
                                 return member.Guid == player->GetGUID().GetRawValue() &&
                                        member.SessionEpoch == ai->GetSupportState().Identity().SessionEpoch;
                             });
            if (nativeMember == roster->Members.end())
            {
                ai->GetSupportState().Unbind();
                continue;
            }
            ai->GetSupportState().Bind(current.Reservations);
            RefreshDue(*ai, current.Reservations, now);
        }
        current.ThreatOpeners.Update(players, *roster, *current.Reservations, now);
        current.Defensives.Update(players, *roster, *current.Reservations, enemyCasts, now);
        current.Externals.Update(players, *roster, *current.Reservations, now);
        current.Rebirth.Update(players, *roster, *current.Reservations, now);
        current.ManaSupport.Update(players, *roster, *current.Reservations, now);
        current.InnervateSupport.Update(players, *roster, *current.Reservations, now);
        current.HealingChannels.Update(players, *roster, *current.Reservations, now,
                                       [&](PlayerbotAI& ai, SupportRequest const& request)
                                       { return _impl->Schedule(*this, ai, request, {}, true).Decision.Allowed; });
        AssignFrenzyHeroism(players, *roster, *current.Reservations, now,
                            [&](PlayerbotAI& ai, SupportRequest const& request, std::uint64_t enemy)
                            { return _impl->Schedule(*this, ai, request, {}, false, enemy).Decision.Allowed; });
        current.Infusion.Update(players, *roster, *current.Reservations, now,
                                [&](PlayerbotAI& ai, SupportRequest const& request)
                                { return _impl->Schedule(*this, ai, request, {}, true).Decision.Allowed; });
        AssignRaidVigilance(players, *roster, *current.Reservations, now,
                            [&](PlayerbotAI& ai, SupportRequest const& request, std::uint64_t enemy)
                            { return _impl->Schedule(*this, ai, request, {}, false, enemy).Decision.Allowed; });
    }
    std::erase_if(state->Groups,
                  [&](auto& entry)
                  {
                      if (active.count(entry.first))
                          return false;
                      entry.second.Reservations->SetContext({});
                      return true;
                  });
}

std::shared_ptr<SupportReservations> GroupSupportMgr::Bind(PlayerbotAI& ai)
{
    Player* bot = ai.GetBot();
    if (!sPlayerbotAIConfig.GroupSupportEnabled || !bot || !bot->IsInWorld() || !bot->GetMap() || !bot->GetGroup())
        return {};
    SupportExecutionPolicy::Refresh(ai);
    auto state = _impl->Get(bot->GetMap());
    if (!state)
        return {};
    auto found = state->Groups.find(bot->GetGroup()->GetGUID().GetRawValue());
    if (found == state->Groups.end() || !found->second.Reservations->Context().IsValid())
        return {};
    auto roster = GroupRosterStore::Instance().Snapshot(bot->GetGroup()->GetGUID().GetRawValue(), MonotonicNow());
    if (!roster || roster->Revision != found->second.Context.WorldRosterRevision ||
        std::none_of(roster->Members.begin(), roster->Members.end(),
                     [&](auto const& member)
                     {
                         return member.Guid == bot->GetGUID().GetRawValue() &&
                                member.SessionEpoch == ai.GetSupportState().Identity().SessionEpoch;
                     }))
        return {};
    auto reservations = found->second.Reservations;
    ai.GetSupportState().Bind(reservations);
    RefreshDue(ai, reservations, MonotonicNow());
    return reservations;
}

std::shared_ptr<SupportEffectObserver> GroupSupportMgr::Observer(Map* map)
{
    if (!map)
        return {};
    auto state = _impl->Get(map, false);
    return state ? state->Observer : nullptr;
}

void GroupSupportMgr::EnemyCast(Spell* spell, EnemyCastLifecycle lifecycle)
{
    auto* source = spell && spell->GetCaster() ? spell->GetCaster()->ToCreature() : nullptr;
    // A native slot can reuse the same address for a later cast of the same spell.
    if (source && source->GetMap() && !spell->IsTriggered() && spell->GetSpellInfo() &&
        (lifecycle == EnemyCastLifecycle::Cancelled ||
         (lifecycle == EnemyCastLifecycle::Prepared && source->GetCurrentSpell(spell->GetCurrentContainer()) == spell)))
    {
        auto slot = spell->GetCurrentContainer();
        if ((slot == CURRENT_GENERIC_SPELL || slot == CURRENT_CHANNELED_SPELL) &&
            InterruptibleCreatureSpell(*spell->GetSpellInfo(), slot == CURRENT_CHANNELED_SPELL))
            if (auto observer = Observer(source->GetMap()))
                observer->Interrupts().Retire(source->GetGUID().GetRawValue(), static_cast<std::uint8_t>(slot));
    }

    if (!sPlayerbotAIConfig.GroupSupportEnabled || !source || source->GetMapId() != 631 ||
        !FindIccMitigationCast(source->GetEntry()) || !source->GetMap())
        return;
    auto state = _impl->Get(source->GetMap(), lifecycle == EnemyCastLifecycle::Prepared);
    if (state)
        ObserveEncounterCast(*source->GetMap(), state->EnemyCasts, state->Incarnation, *spell, lifecycle,
                             MonotonicNow());
}

void GroupSupportMgr::EnemySourceDied(Unit* source)
{
    if (!source || !source->IsCreature() || !source->GetMap())
        return;
    auto state = _impl->Get(source->GetMap(), false);
    if (state)
        state->EnemyCasts.RevokeSource(source->GetGUID().GetRawValue());
}

bool GroupSupportMgr::IsTriggerCurrent(Map* map, SupportTrigger const& trigger)
{
    if (!trigger.IsCurrent())
        return false;
    if (!trigger.Authority)
        return true;
    auto state = map ? _impl->Get(map, false) : nullptr;
    if (!state)
        return false;
    if (!trigger.SourceExecutedAt)
        return std::any_of(state->Groups.begin(), state->Groups.end(),
                           [&](auto const& group) { return group.second.Externals.MatchesReaper(*map, trigger); });

    auto now = MonotonicNow();
    RefreshEncounterCasts(*map, state->EnemyCasts, now);
    auto observed = state->EnemyCasts.Snapshot(now);
    return std::any_of(observed.begin(), observed.end(),
                       [&](auto const& signal)
                       {
                           return signal.Trigger.SourceGuid == trigger.SourceGuid &&
                                  signal.Trigger.Occurrence == trigger.Occurrence &&
                                  signal.Trigger.Authority == trigger.Authority &&
                                  signal.Trigger.SourceExecutedAt == trigger.SourceExecutedAt;
                       });
}

SupportAssignment GroupSupportMgr::Schedule(PlayerbotAI& ai, SupportRequest const& request,
                                            std::shared_ptr<ExecutionIntent const> authority)
{
    return _impl->Schedule(*this, ai, request, std::move(authority), false);
}

SupportAssignment GroupSupportMgr::Impl::Schedule(GroupSupportMgr& owner, PlayerbotAI& ai,
                                                  SupportRequest const& request, SharedExecutionIntent authority,
                                                  bool healingDemand, std::uint64_t automaticEnemy)
{
    auto reject = [](SupportReason reason) { return SupportAssignment{SupportDecision::Reject(reason), {}}; };
    auto* actor = ai.GetBot();
    if (!sPlayerbotAIConfig.GroupSupportEnabled || ai.GetSupportState().IsPaused() || !actor || !actor->GetSession() ||
        actor->GetSession()->GetSessionOrigin() != SessionOrigin::Headless)
        return reject(SupportReason::Disabled);
    if (authority)
    {
        if (authority->Origin != ExecutionOrigin::AuthorizedManual)
            return reject(SupportReason::StaleControl);
        SupportExecutionScope scope(ai.GetSupportState(), authority);
        if (!SupportExecutionPolicy::CheckScope(ai).Allowed)
            return reject(SupportReason::StaleControl);
    }
    auto reservations = owner.Bind(ai);
    if (!reservations)
        return reject(SupportReason::StaleContext);
    Player* bot = ai.GetBot();
    auto now = MonotonicNow();
    auto const* definition = FindSupportAbility(request.Family);
    auto spellId = KnownSupportSpell(*bot, request.Family);
    SpellInfo const* info = spellId ? sSpellMgr->GetSpellInfo(spellId) : nullptr;
    auto cooldown = ForecastSupportCooldown(*bot, spellId);
    auto budget = ForecastAvailableSupportBudget(*bot, spellId);
    if (!definition || !info || !cooldown || !budget || !bot->IsAlive())
        return reject(SupportReason::NativeUnavailable);
    if (!request.CastWindow.IsValid() || !request.EffectWindow.IsValid() || request.CastWindow.End <= now ||
        request.EffectWindow.End <= request.CastWindow.End || request.Recipients.size() > 25 ||
        !request.Trigger.CanStart())
        return reject(SupportReason::UnknownState);
    if (!owner.IsTriggerCurrent(bot->GetMap(), request.Trigger))
        return reject(SupportReason::StaleContext);
    auto remaining = ObserveSupportCooldown(*bot, *info);
    if (!remaining || (*remaining && *remaining >= request.CastWindow.End - now))
        return reject(SupportReason::NativeUnavailable);
    Unit* target = ObjectAccessor::GetUnit(*bot, ObjectGuid(request.TargetGuid));
    if (!target || target->GetMap() != bot->GetMap() || !bot->InSamePhase(target))
        return reject(SupportReason::WrongTarget);
    bool const enemy = definition->Mode == AbilityMode::EnemyAura || definition->Mode == AbilityMode::Pet;
    bool const self = definition->Personal || definition->Mode == AbilityMode::SelfAura ||
                      definition->Mode == AbilityMode::Area || definition->Mode == AbilityMode::Channel ||
                      definition->Mode == AbilityMode::Totem || definition->Mode == AbilityMode::SelfResurrection;
    if ((self && target != bot) || (enemy && (!bot->IsValidAttackTarget(target) || !bot->IsInCombatWith(target))) ||
        (!enemy && !self && !bot->IsFriendlyTo(target)))
        return reject(SupportReason::WrongTarget);
    auto roster = GroupRosterStore::Instance().Snapshot(reservations->Context().GroupGuid, now);
    auto isMember = [&](Unit* unit)
    {
        auto* player = unit ? unit->ToPlayer() : nullptr;
        return roster && player && player->GetSession() &&
               std::any_of(roster->Members.begin(), roster->Members.end(),
                           [&](auto const& member)
                           {
                               return member.Guid == player->GetGUID().GetRawValue() &&
                                      member.SessionEpoch == player->GetSession()->GetSessionEpoch();
                           });
    };
    if ((!enemy && !isMember(target)) ||
        (definition->Mode == AbilityMode::Resurrection &&
         (!target->IsPlayer() || !IsRebirthCorpse(*target->ToPlayer()))) ||
        (definition->Mode != AbilityMode::Resurrection && !target->IsAlive()))
        return reject(SupportReason::WrongTarget);
    for (auto guid : request.Recipients)
    {
        Unit* recipient = ObjectAccessor::GetUnit(*bot, ObjectGuid(guid));
        if (!recipient || recipient->GetMap() != bot->GetMap() || !bot->InSamePhase(recipient) ||
            !bot->IsFriendlyTo(recipient) || !isMember(recipient))
            return reject(SupportReason::UnknownState);
    }
    auto state = Get(bot->GetMap(), false);
    if (!state || state->NextTaskId == std::numeric_limits<std::uint64_t>::max())
        return reject(SupportReason::NoCapacity);
    SupportTask task;
    task.Token = {reservations->Context(),
                  ai.GetSupportState().Identity(),
                  state->NextTaskId++,
                  1,
                  ai.GetSupportState().ControlEpoch(),
                  ai.GetSupportState().SpatialEpoch()};
    task.Family = request.Family;
    task.TargetGuid = request.TargetGuid;
    if (auto* player = target->ToPlayer(); player && player->GetSession())
        task.TargetSessionEpoch = player->GetSession()->GetSessionEpoch();
    task.TargetNeedsEffect = !self && definition->Mode != AbilityMode::Pet;
    if (definition->Personal ||
        (definition->Mode == AbilityMode::SelfAura && request.Family != AbilityFamily::DivineGuardian))
        task.TargetNeedsEffect = true;
    task.Recipients = request.Recipients;
    task.CastWindow = request.CastWindow;
    task.EffectWindow = request.EffectWindow;
    task.CoverageWindow = request.CoverageWindow;
    task.AssignmentAuthority = std::move(authority);
    task.Trigger = request.Trigger;
    task.OpenerEnemyGuid = request.OpenerEnemyGuid;
    task.Claims.push_back({{task.Token.Actor.Guid, ResourceKind::SpellCooldown, definition->CanonicalSpell, 0},
                           {task.CastWindow.Begin, task.CastWindow.End + std::max<std::uint32_t>(1, *cooldown)}});
    if (budget->CastOccupancy)
        task.Claims.push_back({{task.Token.Actor.Guid, ResourceKind::Channel, 1, 0},
                               {task.CastWindow.Begin, task.CastWindow.End + budget->CastOccupancy}});
    if (budget->GlobalCooldown)
        task.Claims.push_back({{task.Token.Actor.Guid, ResourceKind::Channel, 2, 0},
                               {task.CastWindow.Begin, task.CastWindow.End + budget->GlobalCooldown}});
    if ((definition->Mana && definition->Mode == AbilityMode::FriendlyAura) ||
        definition->Mode == AbilityMode::Resurrection || request.Family == AbilityFamily::PowerInfusion)
        task.Claims.push_back(
            {{0, ResourceKind::TargetAura, definition->CanonicalSpell, task.TargetGuid}, task.EffectWindow});
    // Replacing a totem is instantaneous, but a requested pulse/coverage task
    // needs its native slot to remain available until that effect can finish.
    auto const slotEnd = request.CoverageWindow.IsValid()            ? request.CoverageWindow.End
                         : request.Family == AbilityFamily::ManaTide ? task.CastWindow.End + budget->SummonDuration
                                                                     : task.CastWindow.End;
    for (std::uint8_t index = 0; index < budget->TotemSlotCount; ++index)
        task.Claims.push_back({{task.Token.Actor.Guid, ResourceKind::TotemSlot, budget->TotemSlots[index], 0},
                               {task.CastWindow.Begin, slotEnd}});
    if (budget->ExclusivePet)
        task.Claims.push_back(
            {{task.Token.Actor.Guid, ResourceKind::Pet, 1, 0},
             {task.CastWindow.Begin, std::max(task.EffectWindow.End, task.CastWindow.End + budget->SummonDuration)}});
    if (IsSharedChannel(request.Family))
    {
        auto order = ChannelOrder(task.Token.Context.GroupGuid, request.Family, bot->GetSubGroup(), task.CastWindow,
                                  budget->CastOccupancy);
        if (!order || !budget->ChannelDuration || !info->IsChanneled() || !roster ||
            SupportChannelFamily(spellId) != task.Family ||
            roster->Revision != task.Token.Context.WorldRosterRevision ||
            !CanScheduleChannel(*bot, *roster, *order, task.Recipients, now))
            return reject(SupportReason::NativeUnavailable);
        task.Claims.push_back(*order);
    }
    if (request.Family == AbilityFamily::Heroism)
    {
        if (!roster || roster->Revision != task.Token.Context.WorldRosterRevision ||
            !CanDeliverHeroism(*bot, spellId, *roster, task.Recipients))
            return reject(SupportReason::NativeUnavailable);
        if (automaticEnemy)
        {
            task.Claims.push_back(
                {{task.Token.Actor.Guid, ResourceKind::TargetAura, 72737, automaticEnemy}, task.CastWindow});
            if (!RecheckFrenzyHeroism(ai, task, *roster, *reservations, now))
                return reject(SupportReason::NativeUnavailable);
        }
        task.Claims.push_back(HeroismOrder(task.Token.Context.GroupGuid, task.CastWindow, now));
    }
    task.RequiredEvidence = EVIDENCE_CAST_EXECUTED;
    if (definition->Mode == AbilityMode::ThreatTransfer)
        task.RequiredEvidence |= EVIDENCE_THREAT_PROC;
    else if (definition->Mode == AbilityMode::Resurrection)
    {
        task.RequiredEvidence |= EVIDENCE_REZ_OFFER | EVIDENCE_ALIVE;
        task.RecipientEvidence = EVIDENCE_REZ_OFFER | EVIDENCE_ALIVE;
    }
    else if (request.Family == AbilityFamily::ManaTide)
    {
        task.RequiredEvidence |= EVIDENCE_SUMMON | EVIDENCE_RECIPIENTS | EVIDENCE_ELIGIBLE_COVERAGE;
        task.MinimumPulses = 4;
        task.RecipientEvidence = EVIDENCE_RECIPIENTS | EVIDENCE_ELIGIBLE_COVERAGE;
    }
    else if (!definition->AuraIds.empty())
    {
        task.RequiredEvidence |= EVIDENCE_AURA;
        task.RecipientEvidence = EVIDENCE_AURA;
    }
    else if (definition->Mana)
    {
        task.RequiredEvidence |= EVIDENCE_ELIGIBLE_COVERAGE;
        task.RecipientEvidence = EVIDENCE_ELIGIBLE_COVERAGE;
    }
    else
        task.RequiredEvidence |= EVIDENCE_NATIVE_EFFECT;
    if (request.Family == AbilityFamily::DivineGuardian)
        task.RequiredEvidence |= EVIDENCE_REDIRECT_CANCELLED;
    if (definition->Mode == AbilityMode::Channel)
    {
        auto const effectEvidence = definition->Mana ? EVIDENCE_ELIGIBLE_COVERAGE : EVIDENCE_NATIVE_EFFECT;
        task.RequiredEvidence |= EVIDENCE_CHANNEL | EVIDENCE_CHANNEL_FINISHED | EVIDENCE_RECIPIENTS | effectEvidence;
        task.MinimumPulses = 1;
        task.RecipientEvidence = EVIDENCE_RECIPIENTS | effectEvidence;
    }
    if (request.Family == AbilityFamily::Vigilance)
    {
        task.Claims.push_back({{0, ResourceKind::TargetAura, 50720, task.TargetGuid}, task.EffectWindow});
        if (automaticEnemy)
        {
            // Only the private planner can bind a redirect to this tank and current enemy.
            task.Claims.push_back(
                {{task.Token.Actor.Guid, ResourceKind::TargetAura, 59665, automaticEnemy}, task.EffectWindow});
            if (!RecheckRaidVigilance(ai, task, *reservations, now))
                return reject(SupportReason::NativeUnavailable);
        }
    }
    if (healingDemand && task.Family == AbilityFamily::PowerInfusion)
    {
        if (!AutomaticInfusionStillNeeded(ai, task, *reservations, now))
            return reject(SupportReason::NativeUnavailable);
        // Only the private planner reserves a single group-wide infusion window.
        task.Claims.push_back({{0, ResourceKind::TargetAura, 10060, task.Token.Context.GroupGuid}, task.EffectWindow});
    }
    else if (healingDemand)
    {
        if (!roster || !HealingChannelStillNeeded(*bot, *roster, task, *reservations, now))
            return reject(SupportReason::NativeUnavailable);
        // Only this private path requires distinct heal hits or named eligible mana pulses.
        task.MinimumRecipients = 2;
    }
    auto decision = reservations->Reserve(task, now);
    if (decision.Allowed)
        RefreshDue(ai, reservations, now);
    return {decision, decision.Allowed ? task.Token : TaskToken{}};
}

void GroupSupportMgr::DestroyMap(Map* map)
{
    if (!map)
        return;
    DestroyPveEntranceMuster(*map);
    DestroyPveGroundMovements(*map);
    std::lock_guard lock(_impl->Mutex);
    auto found = _impl->Maps.find({map->GetId(), map->GetInstanceId()});
    if (found == _impl->Maps.end())
        return;
    if (!found->second)
    {
        _impl->Maps.erase(found);
        return;
    }
    for (auto& [guid, group] : found->second->Groups)
        group.Reservations->SetContext({});
    found->second->Observer->Clear();
    found->second->EnemyCasts.Clear();
    _impl->Maps.erase(found);
}
}  // namespace PlayerbotPve
