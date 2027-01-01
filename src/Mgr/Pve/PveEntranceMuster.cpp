/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveEntranceMuster.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <map>
#include <mutex>
#include <set>

#include "Creature.h"
#include "Group.h"
#include "InstanceScript.h"
#include "Log.h"
#include "Map.h"
#include "MoveSpline.h"
#include "NativeMapParty.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotMgr.h"
#include "PveActorClaims.h"
#include "PveContent.h"
#include "PveGroundMovement.h"
#include "PveGroundPath.h"
#include "PveMusterClearance.h"
#include "PveNexusSpheres.h"
#include "PveOnyxiaRoute.h"
#include "PveRaidMotion.h"
#include "PveReadinessRuntime.h"
#include "PveRouteApproach.h"
#include "PveRunActionGuard.h"
#include "PveRunMapRuntime.h"
#include "PveUkForgeAssistance.h"
#include "PveUkForgeChasePair.h"
#include "PveUkForgePatrol.h"
#include "PveUkGallery.h"
#include "ThreatManager.h"
#include "UKDrakeHall.h"

namespace PlayerbotPve
{
std::optional<PveEntranceMusterObservation> ObservePveEntranceMuster(Map& map, PveStagedRunFrame const& frame)
{
    auto now = MonotonicNow();
    // Only the native UK entry recovery volume is described here. This does not activate a
    // Declared dungeon route or establish encounter/gear/pull readiness.
    if (!frame.IsCurrent(now) || frame.ProfileId != 574 || frame.ProfileVersion != 1 || !frame.Entrance ||
        map.GetId() != frame.ProfileId || map.GetInstanceId() != frame.Instance ||
        map.GetDifficulty() != frame.Difficulty)
        return std::nullopt;
    auto* native = map.ToInstanceMap();
    auto* instance = native ? native->GetInstanceScript() : nullptr;
    auto content = instance ? CapturePveContent(*instance) : std::nullopt;
    if (!content || content->ProfileId != frame.ProfileId || content->ProfileVersion != frame.ProfileVersion ||
        instance->IsEncounterInProgress())
        return std::nullopt;
    auto readiness = ObservePveRunMapReadiness(map, frame, now);
    if (!readiness || readiness->Cohesion != Readiness::Ready)
        return std::nullopt;
    auto const& entrance = frame.Entrance->Position;
    std::array<float, 3> center{entrance[0], entrance[1], entrance[2]};
    PveEntranceMusterObservation result;
    result.Source = frame;
    for (auto const& member : frame.Members)
    {
        Player* player = nullptr;
        for (auto const& reference : map.GetPlayers())
            if (auto* candidate = reference.GetSource();
                candidate && candidate->GetGUID().GetRawValue() == member.Actor.Ticket.Actor.Guid)
            {
                player = candidate;
                break;
            }
        if (!player || !player->IsAlive() || player->IsInCombat() || player->IsInFlight() || player->IsFlying() ||
            player->isSwimming() || player->GetVehicle() || player->GetTransport() || player->GetCharmerGUID() ||
            player->GetExactDist(center[0], center[1], center[2]) > 12.0f ||
            std::abs(player->GetPositionZ() - center[2]) > 3.0f ||
            ObservePveMusterClearance(*player, center) != Readiness::Ready)
            return std::nullopt;
        if (player->GetExactDist(center[0], center[1], center[2]) <= 3.0f)
            continue;
        auto path = ObservePveGroundPath(*player, center);
        if (!path ||
            std::any_of(
                path->Points.begin(), path->Points.end(), [&](auto const& point)
                { return std::hypot(point[0] - center[0], point[1] - center[1], point[2] - center[2]) > 12.0f; }))
            return std::nullopt;
        result.Members.push_back({member.Actor.Ticket.Actor, std::move(*path)});
    }
    result.SampledAt = MonotonicNow();
    return frame.IsCurrent(result.SampledAt) ? std::optional{std::move(result)} : std::nullopt;
}
}  // namespace PlayerbotPve

namespace PlayerbotPve
{
namespace
{
struct MusterTask
{
    PveStagedRunFrame Source;
    PveAuthoritySource Grant;
    std::shared_ptr<PveGroundMovementTask> Movement;
    std::array<float, 3> Destination{};
    Milliseconds RefreshedAt = 0;
    std::uint16_t RouteGoal = 0;
    bool OpeningPull = false;
    std::uint32_t PullSpell = 0;
    bool DispatchingThrow = false;
    std::uint64_t ReversePatrol = 0;
    std::uint64_t ForgeTarget = 0;
    std::optional<PveUkDrakeSpread> Spread;
    std::optional<PveEntranceMusterMember> Regroup;
    std::uint64_t HallBlocker = 0;
    std::optional<std::array<float, 3>> BlockedDestination;
    PveAuthorityWitness OpeningRosterAuthority;
};

std::optional<PveEntranceMusterObservation> DrakeSpreadObservation(PveStagedRunFrame const& frame,
                                                                   PveUkDrakeContact const& contact)
{
    if (!contact.Spread || contact.Throw || !contact.RosterAuthority ||
        !contact.RosterAuthority->load(std::memory_order_acquire))
        return std::nullopt;
    PveEntranceMusterObservation result;
    result.Source = frame;
    result.RouteGoal = 1;
    result.SampledAt = contact.SampledAt;
    result.OpeningRosterAuthority = contact.RosterAuthority;
    result.Members.push_back(contact.Spread->Move);
    return result;
}

struct RouteProgress
{
    PveStagedRunFrame Source;
    std::optional<std::array<float, 3>> Destination;
    std::uint16_t Goal = 0;
    bool ResumedClearedOpening = false;
    Milliseconds BlockedSince = 0;
    Milliseconds LastForgeStep = 0;
    std::uint64_t ForgeTarget = 0;
    std::uint64_t HallBlocker = 0;
    PveLaterForgeWatch LaterForge{};
    PveForgeRegroupProbe RegroupProbe{};
    Milliseconds SightProbe = 0;
    std::optional<PveRouteApproachDiagnostic> Stop;
    Milliseconds LastRouteReport = 0;
    PveUkDrakeWatch Gallery{};
    PveUkDrakeWatch Drake{};
    PveUkDrakeWatch WarderWatch{};
    Milliseconds LastWarderDiagnostic = 0;
    Milliseconds LastDrakeDiagnostic = 0;
    std::optional<PveForgeContactEstimate> Forge = std::nullopt;
};

std::optional<PveForgeContactEstimate> ObserveForgeContact(Map& map, PveStagedRunFrame const& frame,
                                                           std::uint64_t blocker, PveRouteCapture const& capture)
{
    if (!blocker || frame.Members.size() != 5)
        return std::nullopt;
    auto* caller = map.GetCreature(ObjectGuid(blocker));
    if (!caller)
        return std::nullopt;
    std::array<Player*, 5> players{};
    Player* tank = nullptr;
    auto phase = caller->GetPhaseMask();
    std::size_t visited = 0;
    for (auto const& ref : map.GetPlayers())
    {
        if (++visited > 128)
            return std::nullopt;
        auto* player = ref.GetSource();
        if (!player || !player->GetGroup() || player->GetGroup()->GetGUID().GetRawValue() != frame.Group)
            continue;
        auto member = std::find_if(frame.Members.begin(), frame.Members.end(), [&](auto const& value)
                                   { return value.Actor.Ticket.Actor.Guid == player->GetGUID().GetRawValue(); });
        if (member == frame.Members.end())
            return std::nullopt;
        players[member - frame.Members.begin()] = player;
        phase &= player->GetPhaseMask();
        if (member->Role == Role::Tank)
            tank = player;
    }
    if (!tank || !phase)
        return std::nullopt;
    auto assistance = ObservePveUkForgeInitialAssistance(*caller, *tank, phase);
    if (!assistance)
        return std::nullopt;
    auto party = ObservePveUkForgePartyProximity(*tank, phase);
    if (!party || party->Group != frame.Group)
        return std::nullopt;
    auto now = MonotonicNow();
    auto sampled = std::min(assistance->SampledAt, party->SampledAt);
    if (!frame.IsCurrent(now) || now < sampled || now - sampled > PveUkForgeProximityInput::MaximumAgeMs)
        return std::nullopt;
    std::set<std::uint32_t> spawns{assistance->Caller.Spawn};
    for (auto const& helper : assistance->CurrentEligible)
        spawns.insert(helper.Spawn);
    for (auto const& direct : party->CurrentCandidates)
        spawns.insert(direct.Spawn);
    PveForgeContactEstimate estimate;
    estimate.SampledAt = sampled;
    estimate.Blocker = blocker;
    estimate.DelayMs = assistance->DelayMs;
    estimate.PeriodMs = assistance->PeriodMs;
    estimate.Bodies = party->Recipients.size();
    estimate.Direct = party->CurrentCandidates.size();
    estimate.Helpers = assistance->CurrentEligible.size();
    // Only extrapolate the current linear leg against stationary body positions. A missing
    // future leg is not evidence that the route is safe.
    auto const& sources = party->Recipients.front().OriginalForge;
    estimate.FirstPatrolAlive =
        std::any_of(sources.begin(), sources.end(), [](auto const& member) { return member.Source.Spawn == 125906; });
    for (std::size_t i = 0; i < sources.size(); ++i)
    {
        auto const& source = sources[i].Source;
        if (source.Entry != 24080)
            continue;
        auto* patrol = map.GetCreature(ObjectGuid(source.Guid));
        if (!patrol || patrol->GetSpawnId() != source.Spawn)
            return std::nullopt;
        auto leg = ObservePveUkForgePatrolLeg(*patrol);
        if (!leg)
        {
            if (!PveForgeWeaponsmithAtRest(source.Spawn, patrol->IsStopped(),
                                           patrol->movespline && patrol->movespline->Finalized()))
                return std::nullopt;
            continue;
        }
        ++estimate.MovingPatrols;
        auto horizon = leg->back().ArrivalMs;
        for (auto const& body : party->Recipients)
        {
            auto const& enemy = body.OriginalForge[i];
            if (!enemy.Aggressive)
                continue;
            PveUkForgePatrolPoint fixed{body.RecipientPosition, 0, horizon};
            auto proximity = ForecastPveUkForgePatrolContact(*leg, std::span{&fixed, 1}, horizon,
                                                             enemy.NativeAggroRadius + enemy.CombatDistance);
            if (!proximity)
                return std::nullopt;
            if (proximity->FirstContactMs)
            {
                spawns.insert(source.Spawn);
                if (!estimate.FirstPatrolContactMs || *proximity->FirstContactMs < *estimate.FirstPatrolContactMs)
                    estimate.FirstPatrolContactMs = proximity->FirstContactMs;
            }
        }
    }
    // Original exit workers can be outside each other's initial assistance radius.
    // Charge both only for a native chase intersection and a closed reverse helper set.
    if (!estimate.Helpers && estimate.PeriodMs && !estimate.Direct && !estimate.FirstPatrolContactMs &&
        spawns.size() == 1 && assistance->Caller.Spawn == 125902 && caller->IsStopped() && tank->IsStopped() &&
        frame.Difficulty == DUNGEON_DIFFICULTY_NORMAL)
    {
        auto second =
            std::find_if(sources.begin(), sources.end(), [](auto const& row) { return row.Source.Spawn == 125901; });
        auto* worker = second == sources.end() ? nullptr : map.GetCreature(ObjectGuid(second->Source.Guid));
        if (worker && worker->IsStopped() && worker->CanAssistTo(caller, tank))
        {
            auto path = ObservePveForgeChase(*caller, assistance->RecipientPosition);
            auto reverse = ObservePveUkForgeInitialAssistance(*worker, *tank, phase);
            if (path && reverse && PveForgeChasePair(*assistance, *reverse, *path))
            {
                spawns.insert(reverse->Caller.Spawn);
                estimate.WorkerHelper = reverse->Caller.Guid;
            }
        }
    }
    estimate.Spawns.assign(spawns.begin(), spawns.end());
    if (estimate.Helpers == 1 && estimate.Spawns.size() == 2 && !estimate.Direct && !estimate.FirstPatrolContactMs)
    {
        auto const& helper = assistance->CurrentEligible.front();
        auto* worker = map.GetCreature(ObjectGuid(helper.Guid));
        if (worker && worker->GetEntry() == 24078 && worker->GetSpawnId() == helper.Spawn && worker->IsStopped())
            if (auto reverse = ObservePveUkForgeInitialAssistance(*worker, *tank, phase))
            {
                std::vector<std::uint32_t> others;
                for (auto const& other : reverse->CurrentEligible)
                    others.push_back(other.Spawn);
                if (IsPveForgeWorkerPair(caller->GetSpawnId(), helper.Spawn, estimate.Spawns, others))
                    estimate.WorkerHelper = helper.Guid;
            }
    }
    std::vector<Creature*> targets;
    for (auto const& source : sources)
        if (spawns.contains(source.Source.Spawn))
        {
            auto* target = map.GetCreature(ObjectGuid(source.Source.Guid));
            if (!target || target->GetSpawnId() != source.Source.Spawn)
                return std::nullopt;
            targets.push_back(target);
        }
    if (targets.size() != spawns.size())
        return std::nullopt;
    // Fixed comparison horizon, independent of the still unknown time to kill.
    estimate.TankWindow = ObservePveUkForgeTankWindow(targets, *tank, phase, 35000);
    if (!capture.Report || capture.Report->Publication != frame.Publication ||
        capture.Members.size() != players.size() || std::find(players.begin(), players.end(), nullptr) != players.end())
        return estimate;
    auto first = std::find(targets.begin(), targets.end(), caller);
    if (first == targets.end())
        return std::nullopt;
    std::rotate(targets.begin(), first, first + 1);
    estimate.Damage = ObservePveUkForgeDamage(targets, players, capture.Members, phase);
    if (!estimate.Damage)
        return estimate;
    auto horizon = estimate.Damage->HorizonMs;
    for (auto const& respawn : party->Recipients.front().Respawns)
        if (!IsPveNativeRespawnPending(respawn, MonotonicNow()) ||
            respawn.RespawnAtSeconds - respawn.NativeNowSeconds <=
                2 + (horizon + PveUkOpeningPartyEstimate{}.ApproachAllowanceMs + 999) / 1000)
            return estimate;
    auto const& report = *capture.Report;
    estimate.LimitingAuraSpell = report.LimitingAuraSpell;
    estimate.LimitingAuraActor = report.LimitingAuraActor;
    estimate.AuraLifetimeMs = report.PartyAuraLifetimeMs;
    // ObservePveUkForgeTankWindow admits only the original workers, smiths and the current
    // ordered master. The paired npc_dragonflayer_forge_master inherits melee-only UpdateAI.
    // These sources share the first drake pair's physical/fire-only aura exclusions.
    if (frame.ProfileId == 574 && frame.ProfileVersion == 1 && frame.Difficulty == DUNGEON_DIFFICULTY_NORMAL &&
        estimate.TankWindow && estimate.TankWindow->Nominal && report.PartyAuraLifetimeMs)
    {
        auto const& window = report.NormalForgeOrFirstDrakeWindow;
        estimate.LimitingAuraSpell = window.Spell;
        estimate.LimitingAuraActor = window.Actor;
        estimate.AuraLifetimeMs = window.LifetimeMs;
    }
    estimate.Healing = ForecastPveUkForgeHealing(report, frame, MonotonicNow(), horizon);
    if (!estimate.Healing)
        return estimate;
    auto const& heal = *estimate.Healing;
    // Include coincident damage before crediting a heal at the same timestamp.
    auto prefix = heal.Casts ? std::min(horizon, heal.FirstHealAtMs) : horizon;
    auto full = ObservePveUkForgeTankWindow(targets, *tank, phase, horizon);
    auto initial = prefix == horizon ? full : ObservePveUkForgeTankWindow(targets, *tank, phase, prefix);
    now = MonotonicNow();
    if (!full || !initial || !full->Nominal || !initial->Nominal || !frame.IsCurrent(now) || now < report.SampledAt ||
        now < sampled)
        return estimate;
    auto total = [](PveUkForgeNominalStages const& stages)
    { return stages.PhysicalStage + stages.FireStageWithCritical; };
    estimate.Budget =
        EvaluatePveForgeBudget(tank->GetHealth(), tank->GetMaxHealth(), total(*initial->Nominal), total(*full->Nominal),
                               heal.PotentialHealingMinimum, estimate.Damage->State, horizon, estimate.AuraLifetimeMs,
                               now - std::min(report.SampledAt, sampled));
    return estimate;
}

// A combat transition may invalidate the out-of-combat readiness sample.
// Preserve only the owner and control witnesses for this brief movement veto.
struct ForgePullOwner
{
    PveActorIdentity Actor;
    PveControlFence Owner;
    std::uint64_t Group;
    std::uint64_t ControlEpoch;
    PveAuthorityWitness Control;
    PveAuthorityWitness Run;
    PveAuthorityWitness Policy;
    PveAuthorityWitness Roster;
};

struct DrakeFocusOrder
{
    UkDrakeHall::FocusWindow Window;
    PveOwnedRunFrame Owner;
    PveActorIdentity Tank;
    PveAuthorityWitness Roster;
    UkDrakeHall::KnockReturn Return{};
};

struct MusterBoard
{
    PveForgePullWindow Pull;
    std::optional<DrakeFocusOrder> Focus;
    std::optional<ForgePullOwner> PullSource;
    std::uint64_t Incarnation = 0;
    std::map<std::uint64_t, std::shared_ptr<MusterTask>> Actors;
    // One rejected source at most. No path, task or positive result.
    std::optional<std::pair<PveStagedRunFrame, Milliseconds>> FailedDrake;
    std::map<PveId, RouteProgress> Routes;
};

struct MusterRegistry
{
    std::mutex Mutex;
    std::atomic<std::size_t> Actors{0};
    std::map<std::pair<std::uint32_t, std::uint32_t>, std::shared_ptr<MusterBoard>> Maps;

    std::shared_ptr<MusterBoard> Find(Map& map, bool create = false)
    {
        std::lock_guard lock(Mutex);
        auto key = std::pair{map.GetId(), map.GetInstanceId()};
        auto found = Maps.find(key);
        if (found != Maps.end())
            return found->second;
        if (!create || Maps.size() >= 64 || !map.GetInstanceId())
            return {};
        auto incarnation = PveGroundMovementMapIncarnation(map);
        if (!incarnation)
            return {};
        auto board = std::make_shared<MusterBoard>();
        board->Incarnation = incarnation;
        Maps.emplace(key, board);
        return board;
    }
};

MusterRegistry& MusterPlans()
{
    static MusterRegistry registry;
    return registry;
}

void Cancel(MusterTask& task)
{
    task.Grant.Revoke();
    if (task.Movement->Status == PveGroundMovementStatus::Pending)
        task.Movement->Status = PveGroundMovementStatus::Cancelled;
}

bool AtNativeEntry(Map& map, PveStagedRunFrame const& frame)
{
    auto now = MonotonicNow();
    if (!frame.IsCurrent(now) || !frame.Entrance || frame.ProfileId != 574 || frame.ProfileVersion != 1 ||
        map.GetId() != frame.ProfileId || map.GetInstanceId() != frame.Instance ||
        map.GetDifficulty() != frame.Difficulty)
        return false;
    auto readiness = ObservePveRunMapReadiness(map, frame, now);
    if (!readiness || readiness->Cohesion != Readiness::Ready)
        return false;
    auto const& entry = frame.Entrance->Position;
    for (auto const& member : frame.Members)
    {
        Player* found = nullptr;
        for (auto const& reference : map.GetPlayers())
            if (auto* player = reference.GetSource();
                player && player->GetGUID().GetRawValue() == member.Actor.Ticket.Actor.Guid)
                found = player;
        if (!found || !found->IsAlive() || found->IsInCombat() || found->IsInFlight() || found->IsFlying() ||
            found->GetTransport() || found->GetVehicle() || found->GetCharmerGUID() ||
            found->GetExactDist(entry[0], entry[1], entry[2]) > 3.0f)
            return false;
    }
    // Position receipt only. Each forward step still needs the separate full native route clearance.
    return frame.IsCurrent(MonotonicNow());
}

std::shared_ptr<MusterTask> Due(PlayerbotAI& ai, bool route = false, bool opening = false, bool moving = false)
{
    if (!MusterPlans().Actors.load(std::memory_order_relaxed))
        return {};
    auto* player = ai.GetBot();
    auto* map = player ? player->FindMap() : nullptr;
    auto board = map ? MusterPlans().Find(*map) : nullptr;
    if (!board || !player->GetGroup())
        return {};
    auto found = board->Actors.find(player->GetGUID().GetRawValue());
    if (found == board->Actors.end())
        return {};
    auto task = found->second;
    if (bool(task->RouteGoal) != route || task->OpeningPull != opening ||
        (opening &&
         (!task->OpeningRosterAuthority || !task->OpeningRosterAuthority->load(std::memory_order_acquire))) ||
        (route && !sPlayerbotAIConfig.AutonomousPveEnabled))
        return {};
    auto now = MonotonicNow();
    auto frame = PveRunMapStore::Instance().Read(player->GetGroup()->GetGUID().GetRawValue(), map->GetId(),
                                                 map->GetInstanceId(), now);
    if (!IsPveGroundMovementSourceCurrent(ai, task->Movement->Source) || !frame ||
        !HasSamePveStagedRunSource(task->Source, *frame) || task->RefreshedAt > now || now - task->RefreshedAt > 500 ||
        task->Movement->Status != (moving ? PveGroundMovementStatus::Moving : PveGroundMovementStatus::Pending) ||
        task->Movement->Source.MapIncarnation != board->Incarnation || task->Movement->Source.Deadline <= now ||
        !task->Movement->Source.Authorization || !task->Movement->Source.Authorization->load(std::memory_order_acquire))
        return {};
    return task;
}
}  // namespace

std::optional<PveRouteProgressDiagnostic> ReadPveRouteProgressDiagnostic(Map& map, PveId const& run,
                                                                         std::uint64_t actor)
{
    auto board = MusterPlans().Find(map);
    if (!board)
        return std::nullopt;
    auto route = board->Routes.find(run);
    if (route == board->Routes.end())
        return std::nullopt;
    PveRouteProgressDiagnostic result;
    result.Goal = route->second.Goal;
    if (route->second.Source.IsCurrent(MonotonicNow()))
        result.Stop = route->second.Stop;
    auto now = MonotonicNow();
    auto const& forge = route->second.Forge;
    if (forge && route->second.Source.IsCurrent(now) && now >= forge->SampledAt &&
        now - forge->SampledAt <= PveUkForgeProximityInput::MaximumAgeMs)
        result.Forge = forge;
    result.ResumedClearedOpening = route->second.ResumedClearedOpening;
    result.Destination = route->second.Destination;
    auto task = board->Actors.find(actor);
    if (task != board->Actors.end() && task->second->Source.Control.Run == run)
    {
        auto const& value = *task->second;
        result.TaskStatus = value.Movement->Status;
        result.TaskGoal = value.RouteGoal;
        result.TaskId = value.Movement->Source.TaskId;
        result.TaskDeadline = value.Movement->Source.Deadline;
        result.TaskRefreshedAt = value.RefreshedAt;
        result.TaskOpeningPull = value.OpeningPull;
        result.TaskAuthorized = value.Movement->Source.Authorization &&
                                value.Movement->Source.Authorization->load(std::memory_order_acquire);
    }
    return result;
}

void UpdatePveEntranceMuster(Map& map)
{
    auto now = MonotonicNow();
    auto frames = PveRunMapStore::Instance().ReadMap(map.GetId(), map.GetInstanceId(), now);
    auto board = MusterPlans().Find(map, !frames.empty());
    if (!board)
        return;
    if (board->FailedDrake &&
        !PveUkRetryPending(now, board->FailedDrake->second, !frames.empty(), !board->Actors.empty()))
        board->FailedDrake.reset();
    if (board->Focus)
    {
        auto const& order = *board->Focus;
        auto const& window = order.Window;
        auto* enemy = map.GetCreature(ObjectGuid(window.Guid));
        // A missile can precede engagement. Dead, evading or disengaged targets never
        // carry a preference into a later attempt with the same DB spawn.
        if (!enemy ||
            (!window.Current(now, enemy->GetGUID().GetRawValue(), enemy->GetEntry(), enemy->GetSpawnId()) &&
             !window.Returning(now, enemy->GetGUID().GetRawValue(), enemy->GetEntry(), enemy->GetSpawnId(),
                               order.Return)) ||
            !enemy->IsAlive() || enemy->IsInEvadeMode() || (!enemy->IsInCombat() && now - window.Started > 3000) ||
            !order.Roster || !order.Roster->load(std::memory_order_acquire))
            board->Focus.reset();
    }
    std::set<std::uint64_t> retained;
    for (auto it = board->Routes.begin(); it != board->Routes.end();)
        if (!sPlayerbotAIConfig.AutonomousPveEnabled || !it->second.Source.RunAuthority ||
            !it->second.Source.RunAuthority->load(std::memory_order_acquire) || !it->second.Source.Policy ||
            !it->second.Source.Policy->load(std::memory_order_acquire) || !it->second.Source.GroupAuthority ||
            !it->second.Source.GroupAuthority->load(std::memory_order_acquire))
            it = board->Routes.erase(it);
        else
            ++it;
    for (auto const& frame : frames)
    {
        auto route = board->Routes.find(frame.Control.Run);
        if (route != board->Routes.end() && !HasSamePveStagedRunSource(route->second.Source, frame))
        {
            board->Routes.erase(route);
            route = board->Routes.end();
        }
        if (board->FailedDrake &&
            PveUkRetryPending(now, board->FailedDrake->second,
                              HasSamePveStagedRunSource(board->FailedDrake->first, frame), !board->Actors.empty()))
            continue;
        auto rememberFailure = [&](PveRouteCapture const& sample)
        {
            if (!board->Actors.empty() || !sample.Drake || !sample.Drake->Pull || sample.Drake->Throw ||
                sample.Drake->Spread || sample.Drake->Source.Spawn != 125953 || frame.ProfileId != 574 ||
                frame.Difficulty != DUNGEON_DIFFICULTY_NORMAL)
                return;
            auto const& pull = *sample.Drake->Pull;
            if (pull.Focus.size() == 2 && pull.Focus[0] == 125953 && pull.Focus[1] == 1971381 && pull.Knocks == 3 &&
                (pull.Admission == "drake-return-lanes" || pull.Admission == "drake-spread-unavailable"))
                board->FailedDrake.emplace(frame, now);
        };
        std::optional<PveEntranceMusterObservation> observation;
        std::optional<PveUkDrakeSpread> spread;
        std::uint64_t reversePatrol = 0;
        std::uint64_t forgeTarget = 0;
        if (route == board->Routes.end())
        {
            observation = ObservePveEntranceMuster(map, frame);
            if (sPlayerbotAIConfig.AutonomousPveEnabled && board->Routes.size() < 64)
            {
                if (AtNativeEntry(map, frame))
                    route = board->Routes.emplace(frame.Control.Run, RouteProgress{frame, std::nullopt, 0}).first;
                else
                {
                    PveRouteApproachDiagnostic stop;
                    PveRouteCapture capture;
                    auto forward = ObservePveRouteApproach(map, frame, std::nullopt, &stop, &capture);
                    if (!forward && !observation)
                        rememberFailure(capture);
                    bool clear = forward && !forward->OpeningPull &&
                                 (forward->RouteGoal == 1 || forward->RouteGoal == 2 || forward->RouteGoal == 3 ||
                                  IsNexusSphereRoute(forward->RouteGoal) || IsOnyxiaRouteGoal(forward->RouteGoal) ||
                                  forward->RouteGoal == PveForgeRegroupGoal || IsPveForgeGoal(forward->RouteGoal));
                    bool watch = !forward && frame.Difficulty == DUNGEON_DIFFICULTY_NORMAL && capture.Report &&
                                 (CanResumePveForgeWatch(*capture.Report, stop.Goal, stop.Reason, stop.Blocker) ||
                                  (capture.GalleryThrow && capture.GalleryTarget) ||
                                  (capture.Drake && (capture.Drake->Throw || capture.Drake->Spread)));
                    // Never restore a target, pending destination, task, timer or permission
                    // from the previous party frame. Observe the new obstruction from scratch.
                    if (clear || watch || (frame.ProfileId == 249 && capture.Warder))
                        route =
                            board->Routes.emplace(frame.Control.Run, RouteProgress{frame, std::nullopt, 0, true}).first;
                }
            }
        }
        if (route != board->Routes.end())
        {
            auto& progress = route->second;
            progress.Stop.reset();
            PveRouteApproachDiagnostic stop;
            PveRouteCapture capture;
            // Do not cancel a short repair step simply because its owner is now moving.
            // Retain only the launched corridor and keep all new commands on hold until arrival.
            auto regroupMove = std::find_if(board->Actors.begin(), board->Actors.end(),
                                            [&](auto const& entry)
                                            {
                                                auto const& task = entry.second;
                                                return task->Regroup &&
                                                       task->Movement->Status == PveGroundMovementStatus::Moving &&
                                                       HasSamePveStagedRunSource(task->Source, frame);
                                            });
            if (regroupMove != board->Actors.end())
            {
                auto const& task = regroupMove->second;
                if (task->Movement->Source.Deadline > MonotonicNow() &&
                    CanContinuePveForgeRegroup(map, frame, *task->Regroup, *task->Movement))
                    retained.insert(regroupMove->first);
                continue;
            }
            PveUkDrakeSpread const* moving = nullptr;
            for (auto const& [guid, task] : board->Actors)
                if (task->Spread && task->Movement->Status == PveGroundMovementStatus::Moving &&
                    HasSamePveStagedRunSource(task->Source, frame))
                    moving = &*task->Spread;
            observation = ObservePveRouteApproach(map, frame, progress.Destination, &stop, &capture, moving);
            if (moving)
            {
                progress.Drake = {};
                auto guid = moving->Move.Actor.Guid;
                auto active = board->Actors.find(guid);
                if (active != board->Actors.end() && capture.Drake && capture.Drake->Spread && active->second->Spread &&
                    &*active->second->Spread == moving &&
                    active->second->OpeningRosterAuthority == capture.Drake->RosterAuthority &&
                    active->second->Movement->Source.Deadline > MonotonicNow())
                    retained.insert(guid);
                // In-flight observation can only retain or revoke the exact spline.
                // Never convert it to another pending movement or a combat task.
                continue;
            }
            bool const retry = !observation && progress.Destination && !progress.ForgeTarget &&
                               frame.ProfileId == 574 && frame.Difficulty == DUNGEON_DIFFICULTY_NORMAL &&
                               (IsPveForgeGoal(progress.Goal) || progress.Goal == 1) && board->Actors.empty();
            // Re-evaluate without the old destination. Lost sight permits only
            // a single-member regroup. A ground path failure has a separate idle gate.
            bool const lostSight = retry && capture.Report && capture.Report->Cohesion == Readiness::NotReady &&
                                   (capture.Report->OrderedPacks.Goal == progress.Goal ||
                                    ((progress.Goal == 6 || progress.Goal == 1) &&
                                     capture.Report->OrderedPacks.State == PveObjectiveState::Satisfied &&
                                     capture.Report->Encounter.Goal == 1)) &&
                                   stop.Reason == "cohort-or-native-goal";
            if (lostSight ||
                progress.RegroupProbe.Due(MonotonicNow(), progress.Goal, stop.Actor, stop.Blocker, stop.Reason, retry))
            {
                auto regroup = ObservePveRouteApproach(map, frame);
                if (regroup && regroup->RouteGoal == PveForgeRegroupGoal && !regroup->OpeningPull &&
                    !regroup->PullSpell && regroup->Members.size() == 1 &&
                    (lostSight || regroup->Members.front().Actor.Guid == stop.Actor))
                {
                    progress.Goal = 0;
                    progress.Destination.reset();
                    progress.RegroupProbe = {};
                    observation = std::move(regroup);
                }
                // A short remaining spline to a shared stair waypoint can become
                // invalid after some actors arrive. Require a fully observed new
                // step for the same party, including clearance for stationary actors.
                else if (retry && !lostSight && progress.Goal == 1 && stop.Reason == "ground-path" &&
                         !stop.Blocker && regroup && regroup->RouteGoal == 1 && !regroup->OpeningPull &&
                         !regroup->PullSpell && !regroup->Members.empty() &&
                         regroup->Members.front().Path.Destination != *progress.Destination &&
                         std::all_of(regroup->Members.begin(), regroup->Members.end(),
                                     [](auto const& member) { return member.Path.Length <= 10.0f; }))
                {
                    LOG_DEBUG("playerbots", "PvE UK hall replanned idle stair instance={} actor={} ground={}",
                              map.GetInstanceId(), stop.Actor, stop.Ground.Reason);
                    progress.Destination.reset();
                    progress.RegroupProbe = {};
                    progress.Stop.reset();
                    observation = std::move(regroup);
                }
            }
            if (observation && progress.Goal && observation->RouteGoal != progress.Goal)
            {
                progress.Destination.reset();
                progress.Goal = 0;
                observation = ObservePveRouteApproach(map, frame, std::nullopt, &stop, &capture);
            }
            if (observation && progress.Destination && observation->Members.empty())
            {
                // All five physically reached this step. Pending-task expiry alone cannot advance it.
                progress.Destination.reset();
                progress.Goal = 0;
                observation = ObservePveRouteApproach(map, frame, std::nullopt, &stop, &capture);
            }
            if (observation && observation->RouteGoal != PveForgeRegroupGoal && !progress.Destination &&
                !observation->Members.empty())
            {
                progress.Destination = observation->Members.front().Path.Destination;
                progress.Goal = observation->RouteGoal;
            }
            auto blocked = !observation && IsPveForgeGoal(stop.Goal) && stop.Blocker &&
                           (stop.Reason == "native-aggro-clearance" || stop.Reason == "first-patrol-stage");
            auto current = MonotonicNow();
            if (!capture.Report || capture.Report->OpeningPack.State != PveObjectiveState::Satisfied ||
                capture.Report->OrderedPacks.State != PveObjectiveState::Pending ||
                !IsPveForgeGoal(capture.Report->OrderedPacks.Goal) || capture.Report->OrderedPacks.InProgress ||
                std::any_of(frame.Members.begin(), frame.Members.end(),
                            [](auto const& member) { return member.Actor.InCombat || !member.Actor.Alive; }))
            {
                progress.ForgeTarget = 0;
                progress.BlockedSince = 0;
                blocked = false;
            }
            // A wandering patrol may leave LOS while the party is stationary. Drop the
            // old identity after its last step expires and plan anew from the live route.
            if (progress.ForgeTarget && (current < progress.LastForgeStep || current - progress.LastForgeStep > 5000))
            {
                progress.ForgeTarget = 0;
                progress.BlockedSince = 0;
            }
            if (!blocked && !progress.ForgeTarget)
                progress.BlockedSince = 0;
            else if (!progress.BlockedSince)
                progress.BlockedSince = current;
            auto candidate = progress.ForgeTarget ? progress.ForgeTarget : blocked ? stop.Blocker : 0;
            progress.Forge = candidate ? ObserveForgeContact(map, frame, candidate, capture) : std::nullopt;
            // Keep the party still while the patrol separates. Once the tank commits, never
            // substitute another target or send the other four along its previous group path.
            if (progress.ForgeTarget)
                observation.reset();
            if (progress.Forge && current >= progress.BlockedSince && current - progress.BlockedSince >= 6000)
            {
                std::optional<std::array<float, 3>> fixed;
                for (auto const& [guid, task] : board->Actors)
                    if (task->ForgeTarget == candidate && HasSamePveStagedRunSource(task->Source, frame) &&
                        (task->Movement->Status == PveGroundMovementStatus::Moving ||
                         task->Movement->Status == PveGroundMovementStatus::Pending))
                        fixed = task->Destination;
                if (auto step = ObservePveForgeStep(map, frame, candidate, fixed, *progress.Forge, capture))
                {
                    progress.Destination.reset();
                    progress.Goal = 0;
                    progress.ForgeTarget = forgeTarget = candidate;
                    progress.LastForgeStep = current;
                    observation = std::move(step);
                }
            }
            // World120: an unobserved later leg of 125906 entered the 125907/125900 fight.
            // If another patrol blocks this step, try a separate throw from rest. Keep the
            // original destination and never turn this alternative into a walking target.
            if (blocked && !observation && !progress.ForgeTarget && progress.Forge && board->Actors.empty() &&
                stop.Goal == 4 && progress.Forge->FirstPatrolAlive && current >= progress.BlockedSince &&
                current - progress.BlockedSince >= 6000 && capture.Report &&
                CanResumePveForgeWatch(*capture.Report, stop.Goal, stop.Reason, stop.Blocker))
            {
                auto [it, end] = map.GetCreatureBySpawnIdStore().equal_range(125906);
                if (it != end && std::next(it) == end && it->second && it->second->IsAlive() &&
                    it->second->GetEntry() == 24080 && it->second->GetGUID().GetRawValue() != candidate)
                {
                    auto const front = it->second->GetGUID().GetRawValue();
                    auto estimate = ObserveForgeContact(map, frame, front, capture);
                    auto step = estimate ? ObservePveForgeStep(map, frame, front, std::nullopt, *estimate, capture)
                                         : std::nullopt;
                    if (step && step->RouteGoal == stop.Goal && step->OpeningPull && step->PullSpell == PveHeroicThrow &&
                        step->Members.size() == 1 && step->Members.front().Path.Length == 0)
                    {
                        forgeTarget = front;
                        progress.Forge = std::move(estimate);
                        observation = std::move(step);
                    }
                }
            }
            // A stationary master behind a forge may block the direct corridor.
            // Reposition only when the normal contact checks specifically failed sight.
            if (blocked && !observation && !progress.ForgeTarget && progress.Forge && board->Actors.empty() &&
                IsPveForgeGoal(stop.Goal) &&
                (progress.Forge->Step == "tank-los" || progress.Forge->Step == "support") &&
                (!progress.SightProbe || current < progress.SightProbe || current - progress.SightProbe >= 3000))
            {
                progress.SightProbe = current;
                auto* enemy = map.GetCreature(ObjectGuid(candidate));
                Player* lead = nullptr;
                for (auto const& ref : map.GetPlayers())
                    if (auto* p = ref.GetSource())
                        for (auto const& m : frame.Members)
                            if (m.Role == Role::Tank && m.Actor.Ticket.Actor.Guid == p->GetGUID().GetRawValue())
                                lead = p;
                auto goals = FindPveOrderedPackGoals(frame.ProfileId, frame.ProfileVersion);
                auto goal =
                    std::find_if(goals.begin(), goals.end(), [&](auto const& row) { return row.Id == stop.Goal; });
                bool worker = enemy && enemy->GetEntry() == 24078 && enemy->GetSpawnId() >= 125894 &&
                              enemy->GetSpawnId() <= 125902;
                if (lead && lead->IsStopped() && enemy && enemy->IsStopped() && goal != goals.end() &&
                    (worker || (stop.Goal >= 5 && enemy->GetEntry() == goal->Anchor.Entry &&
                                enemy->GetSpawnId() == goal->Anchor.Spawn)))
                {
                    std::array origin{lead->GetPositionX(), lead->GetPositionY(), lead->GetPositionZ()};
                    std::array target{enemy->GetPositionX(), enemy->GetPositionY(), enemy->GetPositionZ()};
                    for (unsigned i = 0; i < (worker ? 5u : 14u) && frame.IsCurrent(MonotonicNow()); ++i)
                    {
                        auto point = worker ? PveForgeWorkerExit(origin, target, goal->Home, i)
                                            : PveForgeSightPoint(origin, target, i);
                        if (!point)
                            continue;
                        auto& q = *point;
                        q[2] = map.GetHeight(lead->GetPhaseMask(), q[0], q[1], origin[2] + 2.0f, true, 4.0f);
                        if (!std::isfinite(q[2]) || std::abs(q[2] - origin[2]) > 1.0f ||
                            (!worker && !map.isInLineOfSight(q[0], q[1], q[2] + lead->GetCollisionHeight(), target[0],
                                                             target[1], target[2] + enemy->GetCollisionHeight(),
                                                             lead->GetPhaseMask() & enemy->GetPhaseMask(),
                                                             LINEOFSIGHT_ALL_CHECKS, VMAP::ModelIgnoreFlags::Nothing)))
                            continue;
                        auto step = ObservePveRouteApproach(map, frame, q);
                        if (!step || step->RouteGoal != stop.Goal || step->OpeningPull || step->PullSpell ||
                            step->Members.empty() ||
                            std::any_of(step->Members.begin(), step->Members.end(),
                                        [](auto const& m) { return m.Path.Length > 12; }))
                            continue;
                        progress.Destination = q;
                        progress.Goal = stop.Goal;
                        progress.BlockedSince = 0;
                        observation = std::move(step);
                        break;
                    }
                }
            }
            // A failed path toward forge two or three need not require the first NPC in grid traversal
            // order to be killed. A verified throw at the ordered master can leave the entire group in place.
            auto alternate =
                blocked && !progress.ForgeTarget && !observation && capture.Report
                    ? PveLaterForgeAlternative(*capture.Report, stop.Goal, stop.Reason, stop.Blocker, current)
                    : 0;
            if (!alternate && blocked && !progress.ForgeTarget && !observation && capture.Report &&
                frame.Difficulty == DUNGEON_DIFFICULTY_NORMAL && stop.Goal == 4 && board->Actors.empty() &&
                CanResumePveForgeWatch(*capture.Report, stop.Goal, stop.Reason, stop.Blocker) && progress.Forge &&
                progress.Forge->Blocker == stop.Blocker && progress.Forge->SecondaryBlocker &&
                !progress.Forge->FirstPatrolAlive && progress.Forge->Step == "periodic-assistance")
            {
                auto* patrol = map.GetCreature(ObjectGuid(stop.Blocker));
                auto* worker = map.GetCreature(ObjectGuid(progress.Forge->SecondaryBlocker));
                if (patrol && worker && patrol->GetEntry() == 24080 && worker->GetEntry() == 24078 &&
                    worker->IsStopped() && patrol->IsAlive() && !patrol->IsInCombat() && !patrol->IsEngaged() &&
                    PveFirstForgeWorkerProbe(stop.Goal, progress.Forge->Step, patrol->GetSpawnId(),
                                             worker->GetSpawnId(), patrol->IsStopped(),
                                             {patrol->GetPositionX(), patrol->GetPositionY(), patrol->GetPositionZ()},
                                             {worker->GetPositionX(), worker->GetPositionY(), worker->GetPositionZ()}))
                    alternate = worker->GetGUID().GetRawValue();
            }
            bool watching = false;
            if (alternate)
            {
                auto estimate = ObserveForgeContact(map, frame, alternate, capture);
                auto step = estimate ? ObservePveForgeStep(map, frame, alternate, std::nullopt, *estimate, capture)
                                     : std::nullopt;
                if (step &&
                    (stop.Goal != 4 ||
                     PveFirstForgeWorkerIsolated(estimate->FirstPatrolAlive, estimate->Helpers, estimate->WorkerHelper,
                                                 estimate->Spawns)) &&
                    step->RouteGoal == stop.Goal && step->OpeningPull && step->PullSpell == PveHeroicThrow &&
                    step->Members.size() == 1 && step->Members.front().Path.Length == 0.0f)
                {
                    watching = true;
                    if (progress.LaterForge.Observe(stop.Blocker, alternate, estimate->WorkerHelper,
                                                    step->OpeningRosterAuthority, current))
                    {
                        // Only the task owns this throw. Do not retain it as a walking target on the next tick.
                        if (stop.Goal == 4)
                            reversePatrol = stop.Blocker;
                        forgeTarget = alternate;
                        progress.Forge = std::move(estimate);
                        observation = std::move(step);
                    }
                }
            }
            if (!watching)
                progress.LaterForge = {};
            // No movement into the pack. Preserve the obstructed group destination
            // independently of the tank's stationary throw destination.
            if (map.GetId() == 249 && capture.Warder && !observation &&
                (!progress.LastWarderDiagnostic || current < progress.LastWarderDiagnostic ||
                 current - progress.LastWarderDiagnostic >= 5000))
            {
                progress.LastWarderDiagnostic = current;
                auto const& decision = *capture.Warder;
                LOG_DEBUG("playerbots",
                          "PvE Onyxia warder instance={} size={} goal={} blocker={} hold={} actor={} target={} atMs={} "
                          "remaining={} reserved={} conflict={}",
                          map.GetInstanceId(), frame.Members.size(), stop.Goal, stop.Blocker,
                          OnyxiaWarder::HoldName(decision.Reason), decision.Actor, decision.Target, decision.AtMs,
                          decision.PrimaryRemaining, decision.Safety.ReservedFamily, decision.Safety.ConflictActor);
            }
            auto warderCandidate = !observation && !progress.Destination && capture.Warder && capture.WarderThrow
                                       ? capture.Warder->Target
                                       : 0;
            if (progress.WarderWatch.Observe(warderCandidate, current) && warderCandidate)
            {
                observation = std::move(capture.WarderThrow);
                forgeTarget = warderCandidate;
            }
            auto blocker = capture.Drake ? capture.Drake->Blocker : 0;
            // Report failed admission even if no valid damage window or
            // wall evidence exists. Sample conditional focus only at the same diagnostic cadence.
            if (map.GetId() == 574 && stop.Goal == 1 && !observation && !moving &&
                (!progress.LastDrakeDiagnostic || current < progress.LastDrakeDiagnostic ||
                 current - progress.LastDrakeDiagnostic >= 5000))
            {
                progress.LastDrakeDiagnostic = current;
                auto const* hall = capture.Drake ? &*capture.Drake : nullptr;
                auto const* pull = hall && hall->Pull ? &*hall->Pull : nullptr;
                if (pull && pull->Damage && pull->Stages.size() == 2 && pull->Focus.size() == 2 &&
                    pull->Stages.front().Guid == blocker && pull->Stages.front().Source.Spawn == pull->Focus.front() &&
                    pull->Stages.back().Source.Spawn == pull->Focus.back() && capture.Report &&
                    capture.Report->OpeningPackSource && frame.IsCurrent(MonotonicNow()))
                {
                    auto* first = map.GetCreature(ObjectGuid(pull->Stages.front().Guid));
                    auto* second = map.GetCreature(ObjectGuid(pull->Stages.back().Guid));
                    Player* tank = nullptr;
                    for (auto const& ref : map.GetPlayers())
                        if (auto* p = ref.GetSource(); p && p->GetGUID().GetRawValue() == hall->Tank.Guid)
                            tank = p;
                    if (first && second && tank && first->GetSpawnId() == pull->Focus.front() &&
                        second->GetSpawnId() == pull->Focus.back())
                    {
                        auto phase = capture.Report->OpeningPackSource->Phase;
                        auto exposure = ObservePveUkFocusExposure(*first, *second, *tank, phase, *pull->Damage);
                        if (exposure)
                            LOG_DEBUG("playerbots",
                                      "PvE UK conditional focus instance={} first={} second={} firstMs={} ms={} "
                                      "firstPressure={} secondPressure={} total={} weighted={} rendTicks={} knocks={}",
                                      map.GetInstanceId(), first->GetSpawnId(), second->GetSpawnId(), exposure->FirstMs,
                                      exposure->HorizonMs, exposure->First, exposure->Second,
                                      exposure->First + exposure->Second, exposure->Weighted.value_or(-1.0),
                                      exposure->RendTicks, exposure->Knocks);
                    }
                }
                LOG_DEBUG("playerbots",
                          "PvE UK hall instance={} blocker={} entry={} spawn={} route={} observation={} forecast={} "
                          "admission={} ms={} knocks={} wall={} lanes={} actor={} ground={}",
                          map.GetInstanceId(), hall ? blocker : stop.Blocker, hall ? hall->Source.Entry : 0,
                          hall ? hall->Source.Spawn : 0, stop.Reason, hall ? hall->Reason : "no-contact",
                          pull ? pull->Reason : "none", pull ? pull->Admission : "not-assessed",
                          pull && pull->Damage ? pull->Damage->HorizonMs : 0, pull ? pull->Knocks : 0,
                          pull ? pull->Wall.Reason : "not-probed", pull ? pull->Wall.Lanes : 0, stop.Actor,
                          stop.Ground.Reason);
            }
            if (!observation)
                rememberFailure(capture);
            if (progress.HallBlocker != blocker)
                progress.Drake = {};
            progress.HallBlocker = blocker;
            auto drake = !observation && capture.Drake && capture.Drake->Throw ? capture.Drake->ThrowTarget() : 0;
            if (progress.Drake.Observe(drake, current))
            {
                observation = std::move(capture.Drake->Throw);
                forgeTarget = drake;
            }
            // The rejected group step never becomes an attack. Only a separate
            // stationary tank observation, stable across ticks, can propose one.
            auto gallery = frame.ProfileId == 574 && !observation && !progress.Destination && capture.GalleryThrow &&
                                   stop.Goal == 2 && stop.Reason == "duo-blocked" &&
                                   capture.GalleryTarget == stop.Blocker
                               ? capture.GalleryTarget
                               : 0;
            if (progress.Gallery.Observe(gallery, current))
            {
                observation = std::move(capture.GalleryThrow);
                forgeTarget = gallery;
            }
            if (!observation && capture.Drake && capture.Drake->Spread)
            {
                observation = DrakeSpreadObservation(frame, *capture.Drake);
                if (!observation)
                    continue;
                spread = capture.Drake->Spread;
                forgeTarget = spread->Blocker;
            }
            if (!observation && progress.BlockedSince && current >= progress.BlockedSince &&
                current - progress.BlockedSince >= 15000 &&
                (!progress.LastRouteReport || current < progress.LastRouteReport ||
                 current - progress.LastRouteReport >= 30000))
            {
                progress.LastRouteReport = current;
                LOG_DEBUG("playerbots",
                          "PvE forge waiting map={} instance={} goal={} actor={} obstacle={} step={} supporter={} "
                          "secondary={} waitMs={} auraSpell={} auraActor={} auraMs={}",
                          map.GetId(), map.GetInstanceId(), stop.Goal, stop.Actor, stop.Blocker,
                          progress.Forge ? progress.Forge->Step : std::string_view{"unobserved"},
                          progress.Forge ? progress.Forge->SupportBlocker : 0,
                          progress.Forge ? progress.Forge->SecondaryBlocker : 0, current - progress.BlockedSince,
                          progress.Forge ? progress.Forge->LimitingAuraSpell : 0,
                          progress.Forge ? progress.Forge->LimitingAuraActor : 0,
                          progress.Forge ? progress.Forge->AuraLifetimeMs.value_or(0) : 0);
            }
            if (!observation)
                progress.Stop = stop;
            progress.Source = frame;
            // A blocked approach holds its place. It must not oscillate back to the entrance.
        }
        std::optional<std::array<float, 3>> contactDestination;
        for (auto const& [guid, task] : board->Actors)
            if (task->OpeningPull && !task->ForgeTarget && HasSamePveStagedRunSource(task->Source, frame) &&
                (task->Movement->Status == PveGroundMovementStatus::Moving ||
                 task->Movement->Status == PveGroundMovementStatus::Pending))
                contactDestination = task->Destination;
        auto contact = ObservePveOpeningContact(map, frame, contactDestination);
        if (!contact && contactDestination)
            contact = ObservePveOpeningContact(map, frame);
        if (contact)
        {
            forgeTarget = 0;
            reversePatrol = 0;
            spread.reset();
            observation = std::move(contact);
        }
        if (!observation ||
            (observation->OpeningPull && (!observation->OpeningRosterAuthority ||
                                          !observation->OpeningRosterAuthority->load(std::memory_order_acquire))))
            continue;
        for (auto const& member : frame.Members)
        {
            auto guid = member.Actor.Ticket.Actor.Guid;
            auto existing = board->Actors.find(guid);
            auto demand = std::find_if(observation->Members.begin(), observation->Members.end(),
                                       [&](auto const& value) { return value.Actor == member.Actor.Ticket.Actor; });
            if (existing != board->Actors.end() && HasSamePveStagedRunSource(existing->second->Source, frame) &&
                existing->second->RouteGoal == observation->RouteGoal &&
                existing->second->OpeningPull == observation->OpeningPull &&
                existing->second->ReversePatrol == reversePatrol &&
                existing->second->ForgeTarget == forgeTarget && existing->second->PullSpell == observation->PullSpell &&
                existing->second->OpeningRosterAuthority == observation->OpeningRosterAuthority &&
                (!spread || (existing->second->Spread && demand != observation->Members.end() &&
                             existing->second->Destination == spread->Move.Path.Destination &&
                             existing->second->Spread->Source == spread->Source &&
                             existing->second->Spread->Helper == spread->Helper &&
                             existing->second->Spread->HandlerPosition == spread->HandlerPosition &&
                             existing->second->Spread->Tank == spread->Tank)) &&
                existing->second->Movement->Source.Deadline > MonotonicNow())
            {
                auto status = existing->second->Movement->Status;
                if (status == PveGroundMovementStatus::Moving ||
                    (status == PveGroundMovementStatus::Pending && demand != observation->Members.end()))
                {
                    existing->second->RefreshedAt = MonotonicNow();
                    retained.insert(guid);
                    continue;
                }
            }
            if (existing != board->Actors.end())
            {
                Cancel(*existing->second);
                board->Actors.erase(existing);
                MusterPlans().Actors.fetch_sub(1, std::memory_order_relaxed);
            }
            if (demand == observation->Members.end() || board->Actors.size() >= 40)
                continue;
            auto serial = NextPveGroundMovementTaskId(map);
            now = MonotonicNow();
            if (!serial || frame.LeaseDeadline <= now || !frame.IsCurrent(now))
                continue;
            auto task = std::make_shared<MusterTask>();
            task->Source = frame;
            task->RouteGoal = observation->RouteGoal;
            task->OpeningPull = observation->OpeningPull;
            task->Spread = spread;
            task->ReversePatrol = reversePatrol;
            task->ForgeTarget = forgeTarget;
            if (forgeTarget && observation->RouteGoal == 1 && route != board->Routes.end())
            {
                task->BlockedDestination = route->second.Destination;
                task->HallBlocker = route->second.HallBlocker;
            }
            task->PullSpell = observation->PullSpell;
            task->OpeningRosterAuthority = observation->OpeningRosterAuthority;
            task->RefreshedAt = now;
            task->Destination = demand->Path.Destination;
            if (task->RouteGoal == PveForgeRegroupGoal)
                task->Regroup = *demand;
            task->Movement = std::make_shared<PveGroundMovementTask>();
            auto& source = task->Movement->Source;
            source.Actor = member.Actor.Ticket.Actor;
            source.ControlEpoch = member.Actor.AiControlEpoch;
            source.SpatialEpoch = member.Actor.AiSpatialEpoch;
            source.ControlAuthority = member.Actor.ControlAuthority;
            source.SpatialAuthority = member.Actor.Authority;
            source.MapIncarnation = board->Incarnation;
            source.TaskId = serial;
            source.Map = frame.ProfileId;
            if (frame.ProfileId == 249)
                source.GroupGuid = frame.Group;
            source.Instance = frame.Instance;
            source.Phase = member.Actor.PhaseMask;
            source.Deadline = std::min(frame.LeaseDeadline, now + 5000);
            source.Authorization = task->Grant.Capture();
            source.ContextAuthority = {frame.RunAuthority, frame.Policy, frame.GroupAuthority};
            // Raid sources retain exactly three group and two per-member witnesses.
            // Due(), the recaptured proposal and dispatch all verify the separate
            // opening roster witness. A stationary throw cannot launch a spline.
            if ((task->OpeningPull || task->Spread) && !IsOnyxiaRouteGoal(task->RouteGoal))
                source.ContextAuthority.push_back(task->OpeningRosterAuthority);
            for (auto const& participant : frame.Members)
            {
                source.ContextAuthority.push_back(participant.Actor.Authority);
                source.ContextAuthority.push_back(participant.Actor.ControlAuthority);
            }
            board->Actors.emplace(guid, task);
            MusterPlans().Actors.fetch_add(1, std::memory_order_relaxed);
            retained.insert(guid);
        }
    }
    for (auto it = board->Actors.begin(); it != board->Actors.end();)
        if (!retained.contains(it->first))
        {
            Cancel(*it->second);
            it = board->Actors.erase(it);
            MusterPlans().Actors.fetch_sub(1, std::memory_order_relaxed);
        }
        else
            ++it;
    PrunePveGroundMovements(map);  // Revoke only our original splines while still on their native map.
}

bool HasPveEntranceMusterTask(PlayerbotAI& ai)
{
    return ai.GetBot() && !ai.GetBot()->GetInstanceId() ? HasPveRaidApproach(ai) : bool(Due(ai));
}

namespace
{
bool ExecuteMuster(PlayerbotAI& ai, bool route, bool opening = false)
{
    auto task = Due(ai, route, opening);
    auto* player = ai.GetBot();
    if (!task || !player || !player->FindMap())
        return false;
    auto frame = PveRunMapStore::Instance().Read(task->Source.Group, task->Source.ProfileId, task->Source.Instance,
                                                 MonotonicNow());
    std::optional<UkDrakeHall::FocusWindow> focus;
    auto forge = [&]() -> std::optional<PveEntranceMusterObservation>
    {
        auto& map = *player->FindMap();
        PveRouteCapture capture;
        if (IsOnyxiaRouteGoal(task->RouteGoal))
        {
            PveRouteApproachDiagnostic stop;
            if (ObservePveRouteApproach(map, *frame, std::nullopt, &stop, &capture) || !capture.Warder ||
                capture.Warder->Target != task->ForgeTarget ||
                capture.Warder->Actor != player->GetGUID().GetRawValue() || !capture.WarderThrow)
                return std::nullopt;
            return std::move(capture.WarderThrow);
        }
        if (task->Source.ProfileId == 574 && task->RouteGoal == 2)
        {
            PveRouteApproachDiagnostic stop;
            if (ObservePveRouteApproach(map, *frame, std::nullopt, &stop, &capture) || stop.Goal != 2 ||
                stop.Reason != "duo-blocked" || stop.Blocker != task->ForgeTarget ||
                capture.GalleryTarget != task->ForgeTarget || !capture.GalleryThrow)
                return std::nullopt;
            return std::move(capture.GalleryThrow);
        }
        if (task->RouteGoal == 1)
        {
            PveRouteApproachDiagnostic stop;
            if (ObservePveRouteApproach(map, *frame, task->BlockedDestination, &stop, &capture) || !capture.Drake ||
                capture.Drake->Blocker != task->HallBlocker || capture.Drake->ThrowTarget() != task->ForgeTarget)
                return std::nullopt;
            if (task->Spread)
            {
                auto const& fresh = capture.Drake->Spread;
                if (!fresh || fresh->Source != task->Spread->Source || fresh->Tank != task->Spread->Tank ||
                    fresh->Helper != task->Spread->Helper || fresh->HandlerPosition != task->Spread->HandlerPosition ||
                    fresh->Move.Actor != task->Spread->Move.Actor || fresh->Move.Path.Destination != task->Destination)
                    return std::nullopt;
                // Keep the actual launch corridor, never a previous planning sample.
                task->Spread = fresh;
                return DrakeSpreadObservation(*frame, *capture.Drake);
            }
            // Use the actual execution-time forecast, never the older route proposal.
            if (capture.Drake->Throw && capture.Drake->Pull)
            {
                auto const& pull = *capture.Drake->Pull;
                if (pull.Focus.size() == 2 && pull.Stages.size() == 2 && pull.Damage &&
                    pull.Damage->State == Readiness::Ready && pull.Damage->DefeatAtMs.size() == 2 &&
                    pull.Damage->DefeatAtMs.back() == pull.Damage->HorizonMs && pull.Damage->DefeatAtMs.front() > 0 &&
                    pull.Damage->DefeatAtMs.front() < pull.Damage->HorizonMs)
                {
                    auto const& first = pull.Stages.front();
                    auto const& second = pull.Stages.back();
                    if (first.Guid == task->ForgeTarget && second.Guid && first.Guid != second.Guid &&
                        first.Source.Spawn == pull.Focus.front() && second.Source.Spawn == pull.Focus.back() &&
                        first.Source.Entry != second.Source.Entry &&
                        UkDrakeHall::OriginalSource(first.Source.Entry, first.Source.Spawn) &&
                        UkDrakeHall::OriginalSource(second.Source.Entry, second.Source.Spawn))
                        focus = UkDrakeHall::FocusWindow{first.Guid, first.Source.Entry,     first.Source.Spawn,
                                                         0,          pull.Damage->HorizonMs, second.Guid};
                }
            }
            return std::move(capture.Drake->Throw);
        }
        capture.Report =
            ObservePveRunMapReadiness(map, *frame, MonotonicNow(), nullptr, std::nullopt, &capture.Members);
        auto estimate = ObserveForgeContact(map, *frame, task->ForgeTarget, capture);
        if (task->ReversePatrol)
        {
            // The six-second observation cannot authorize a different pack at dispatch.
            auto* patrol = map.GetCreature(ObjectGuid(task->ReversePatrol));
            auto* worker = map.GetCreature(ObjectGuid(task->ForgeTarget));
            if (!estimate || !patrol || !worker || patrol->GetEntry() != 24080 || worker->GetEntry() != 24078 ||
                !patrol->IsAlive() || patrol->IsInCombat() || patrol->IsEngaged() || !worker->IsStopped() ||
                !PveFirstForgeWorkerPair(patrol->GetSpawnId(), worker->GetSpawnId(), patrol->IsStopped(),
                                         {patrol->GetPositionX(), patrol->GetPositionY(), patrol->GetPositionZ()},
                                         {worker->GetPositionX(), worker->GetPositionY(), worker->GetPositionZ()}) ||
                !PveFirstForgeWorkerIsolated(estimate->FirstPatrolAlive, estimate->Helpers, estimate->WorkerHelper,
                                             estimate->Spawns))
                return std::nullopt;
        }
        return estimate ? ObservePveForgeStep(map, *frame, task->ForgeTarget, task->Destination, *estimate, capture)
                        : std::nullopt;
    };
    auto observation = !frame              ? std::nullopt
                       : task->ForgeTarget ? forge()
                       : opening           ? ObservePveOpeningContact(*player->FindMap(), *frame, task->Destination)
                       : task->RouteGoal == PveForgeRegroupGoal ? ObservePveRouteApproach(*player->FindMap(), *frame)
                       : route ? ObservePveRouteApproach(*player->FindMap(), *frame, task->Destination)
                               : ObservePveEntranceMuster(*player->FindMap(), *frame);
    if (!observation || observation->RouteGoal != task->RouteGoal || observation->OpeningPull != task->OpeningPull ||
        observation->OpeningRosterAuthority != task->OpeningRosterAuthority ||
        observation->PullSpell != task->PullSpell || !HasSamePveStagedRunSource(task->Source, observation->Source) ||
        std::none_of(
            observation->Members.begin(), observation->Members.end(), [&](auto const& member)
            { return member.Actor == task->Movement->Source.Actor && member.Path.Destination == task->Destination; }))
    {
        Cancel(*task);
        return false;
    }
    if (opening)
    {
        std::size_t stopped = 0;
        for (auto const& reference : player->GetMap()->GetPlayers())
            if (auto* participant = reference.GetSource())
                if (std::any_of(frame->Members.begin(), frame->Members.end(), [&](auto const& member)
                                { return member.Actor.Ticket.Actor.Guid == participant->GetGUID().GetRawValue(); }))
                {
                    if (!participant->IsStopped() || !participant->IsStandState() ||
                        participant->IsNonMeleeSpellCast(false) || participant->GetTradeData())
                        return false;
                    ++stopped;
                }
        auto required = IsOnyxiaRouteGoal(task->RouteGoal) ? (frame->Difficulty ? 25u : 10u) : 5u;
        if (stopped != required || frame->Members.size() != required)
            return false;
    }
    if (task->PullSpell)
    {
        // Same pull choice as WarriorPullStrategy. Use the bot's normal cast path and
        // consume the single pending authorization, including if native cast checks fail.
        auto* target = player->FindMap()->GetCreature(ObjectGuid(task->ForgeTarget));
        if (task->DispatchingThrow)
            return false;
        struct DispatchScope
        {
            explicit DispatchScope(MusterTask& task) : Task(task) { Task.DispatchingThrow = true; }
            ~DispatchScope() { Task.DispatchingThrow = false; }
            MusterTask& Task;
        } scope(*task);
        bool permitted = opening && task->PullSpell == PveHeroicThrow && target && IsPveForgeThrowDispatch(ai, *target);
        bool ready = permitted && ai.CanCastSpell(task->PullSpell, target);
        bool cast = ready && frame->IsCurrent(MonotonicNow()) &&
                    IsPveGroundMovementSourceCurrent(ai, task->Movement->Source) &&
                    ai.CastSpell(task->PullSpell, target);
        if (cast && task->Source.ProfileId == 574 && task->RouteGoal == 1)
            if (auto board = MusterPlans().Find(*player->FindMap()))
            {
                board->Focus.reset();
                if (focus && board->Incarnation == task->Movement->Source.MapIncarnation)
                {
                    focus->Started = MonotonicNow();
                    auto owner = PveRunOwnershipStore::Instance().Read(frame->Group, task->Movement->Source.Actor,
                                                                       focus->Started);
                    if (owner && owner->Control == frame->Control && owner->Instance == frame->Instance &&
                        owner->RunAuthority == frame->RunAuthority && owner->Policy == frame->Policy &&
                        owner->GroupAuthority == frame->GroupAuthority)
                        board->Focus = DrakeFocusOrder{*focus, std::move(*owner), task->Movement->Source.Actor,
                                                       task->OpeningRosterAuthority};
                }
            }
        bool const keeper = cast && task->RouteGoal == 1 && target && target->GetEntry() == 24082 &&
                            PveUkExitKeeper(target->GetSpawnId());
        if (cast && task->Source.ProfileId == 574 && (IsPveForgeGoal(task->RouteGoal) || task->RouteGoal == 2 || keeper))
            if (auto board = MusterPlans().Find(*player->FindMap()))
            {
                board->Pull = {task->Movement->Source.Actor.Guid, task->ForgeTarget, MonotonicNow(), keeper};
                auto const& source = task->Movement->Source;
                board->PullSource = ForgePullOwner{source.Actor,        frame->Control,          frame->Group,
                                                   source.ControlEpoch, source.ControlAuthority, frame->RunAuthority,
                                                   frame->Policy,       frame->GroupAuthority};
            }
        if (!cast)
            LOG_DEBUG("playerbots", "PvE route ranged contact rejected actor={} target={} dispatch={} ready={}",
                      task->Movement->Source.Actor.Guid, task->ForgeTarget, permitted, ready);
        Cancel(*task);
        if (cast)
            LOG_DEBUG("playerbots", "PvE route ranged contact actor={} target={} spell={} reversePatrol={}",
                      task->Movement->Source.Actor.Guid, task->ForgeTarget, task->PullSpell, task->ReversePatrol);
        return cast;
    }
    bool started = StartPveGroundMovement(ai, task->Destination, task->Movement,
                                          task->Regroup ? &task->Regroup->Path : nullptr);
    if (started && route)
        LOG_DEBUG("playerbots", "PvE {} actor={} goal={} task={} map={} instance={}",
                  opening ? "opening contact" : "route approach", task->Movement->Source.Actor.Guid, task->RouteGoal,
                  task->Movement->Source.TaskId, task->Source.ProfileId, task->Source.Instance);
    return started;
}

}  // namespace

static Unit* CurrentDrakeTarget(PlayerbotAI& ai, bool returning)
{
    auto* player = ai.GetBot();
    auto* map = player ? player->FindMap() : nullptr;
    if (!map || map->GetId() != 574 || !map->GetInstanceId() || map->GetDifficulty() != DUNGEON_DIFFICULTY_NORMAL ||
        !sPlayerbotAIConfig.AutonomousPveEnabled || player->getClass() != (returning ? CLASS_WARRIOR : CLASS_MAGE) ||
        !player->GetGroup() || !player->IsAlive() || !IsPveRunWaiting(ai) || ai.GetSupportState().Intent() ||
        ai.GetSupportState().DueIntent())
        return nullptr;
    auto board = MusterPlans().Find(*map);
    if (!board || !board->Focus || board->Incarnation != PveGroundMovementMapIncarnation(*map))
        return nullptr;
    auto const& order = *board->Focus;
    auto const& original = order.Owner;
    auto actor = CapturePveActor(player, &ai);
    auto now = MonotonicNow();
    auto owner = PveRunOwnershipStore::Instance().Read(player->GetGroup()->GetGUID().GetRawValue(), actor, now);
    if (!owner || owner->ProfileId != 574 || owner->Instance != map->GetInstanceId() ||
        owner->Difficulty != map->GetDifficulty() || owner->Members.size() != 5 || owner->Group != original.Group ||
        owner->Control != original.Control || owner->RunAuthority != original.RunAuthority ||
        owner->Policy != original.Policy || owner->GroupAuthority != original.GroupAuthority ||
        (owner->State != PveRunState::Staging && owner->State != PveRunState::Running) || !order.Roster ||
        !order.Roster->load(std::memory_order_acquire) ||
        !std::is_permutation(owner->Members.begin(), owner->Members.end(), original.Members.begin(),
                             original.Members.end()))
        return nullptr;
    auto party = EncounterHelpers::ObserveCurrentMapParty(player, 5);
    if (!party || party->size() != 5)
        return nullptr;
    Player* tank = nullptr;
    for (auto const& expected : owner->Members)
    {
        auto match = std::find_if(party->begin(), party->end(),
                                  [&](auto* p) { return p->GetGUID().GetRawValue() == expected.Actor.Guid; });
        auto* member = match == party->end() ? nullptr : *match;
        auto* peer = member ? sPlayerbotsMgr.GetLifecycleAI(member) : nullptr;
        if (!peer || peer->GetMaster() || CapturePveActor(member, peer) != expected.Actor || !member->IsAlive() ||
            peer->GetSupportState().IsPaused() || member->GetSubGroup() != expected.Subgroup ||
            peer->GetSupportState().ControlEpoch() != expected.ControlEpoch ||
            peer->GetSupportState().CaptureControlAuthority() != expected.ControlAuthority ||
            !SharedPveActorClaims()->Owns(owner->Control, expected.Actor.Guid) ||
            (expected.Actor == actor && expected.AssignedRole != (returning ? Role::Tank : Role::Damage)))
            return nullptr;
        if (expected.Actor == order.Tank && expected.AssignedRole == Role::Tank)
            tank = member;
    }
    auto* enemy = map->GetCreature(ObjectGuid(order.Window.Guid));
    if (!tank || !enemy || (returning && player != tank) ||
        (!order.Window.Current(now, enemy->GetGUID().GetRawValue(), enemy->GetEntry(), enemy->GetSpawnId()) &&
         !(returning && order.Window.Returning(now, enemy->GetGUID().GetRawValue(), enemy->GetEntry(),
                                               enemy->GetSpawnId(), order.Return))) ||
        !enemy->IsAlive() || !enemy->IsInWorld() || enemy->IsDuringRemoveFromWorld() || enemy->FindMap() != map ||
        !enemy->InSamePhase(player) || !enemy->IsEngagedBy(tank) || !enemy->IsInCombatWith(tank) ||
        enemy->IsCrowdControlled() || enemy->HasBreakableByDamageCrowdControlAura() || enemy->IsInEvadeMode() ||
        enemy->HasAuraType(SPELL_AURA_MOD_TAUNT) || enemy->GetCharmerOrOwnerGUID() || enemy->IsControlledByPlayer() ||
        !enemy->isTargetableForAttack(true, player) || !player->IsValidAttackTarget(enemy) ||
        !player->IsWithinLOSInMap(enemy))
        return nullptr;
    auto const& ledger = enemy->GetThreatMgr();
    return UkDrakeHall::FocusThreat(enemy->GetVictim() == tank, ledger.GetLastVictim() == tank, ledger.GetThreat(tank),
                                    returning ? 0.0f : ledger.GetThreat(player))
               ? enemy
               : nullptr;
}

Unit* CurrentPveDrakeFocus(PlayerbotAI& ai) { return CurrentDrakeTarget(ai, false); }

void ObserveUkDrakeKnock(Unit& source)
{
    auto* creature = source.ToCreature();
    if (!creature || source.GetMapId() != 574 || source.GetEntry() != 24083 || creature->GetSpawnId() != 125953 ||
        !source.IsInWorld())
        return;
    auto board = MusterPlans().Find(*source.GetMap());
    if (!board || !board->Focus || board->Focus->Window.Guid != source.GetGUID().GetRawValue())
        return;
    auto& order = *board->Focus;
    order.Return = {};
    auto* tank = source.GetVictim() ? source.GetVictim()->ToPlayer() : nullptr;
    auto* ai = tank ? sPlayerbotsMgr.GetLifecycleAI(tank) : nullptr;
    if (!ai || !order.Window.Handler || CurrentDrakeTarget(*ai, true) != creature || !source.IsWithinMeleeRange(tank) ||
        tank->IsFalling() || tank->isMoving() || tank->HasUnitState(UNIT_STATE_ROOT) || tank->GetVehicle() ||
        tank->GetTransport())
        return;
    float dx = tank->GetPositionX() - source.GetPositionX(), dy = tank->GetPositionY() - source.GetPositionY();
    auto length = std::hypot(dx, dy);
    if (length >= 0.25f && length < 10)
        order.Return = {{tank->GetPositionX(), tank->GetPositionY(), tank->GetPositionZ()},
                        dx / length,
                        dy / length,
                        MonotonicNow()};
}

std::optional<std::array<float, 3>> UkDrakeReturnPoint(PlayerbotAI& ai, bool consume)
{
    auto* tank = ai.GetBot();
    if (!tank || tank->getClass() != CLASS_WARRIOR || !tank->IsInWorld() || tank->GetMapId() != 574 ||
        !tank->IsInCombat() || tank->isMoving() || tank->IsFalling() || tank->Unit::IsFalling() || !tank->movespline ||
        !tank->movespline->Finalized() || tank->IsCrowdControlled() || tank->HasUnitState(UNIT_STATE_ROOT) ||
        tank->GetTransport() || tank->GetVehicle() || tank->IsNonMeleeSpellCast(false))
        return std::nullopt;
    auto board = MusterPlans().Find(*tank->GetMap());
    if (!board || !board->Focus)
        return std::nullopt;
    auto& order = *board->Focus;
    auto& point = order.Return;
    auto now = MonotonicNow();
    if (!point.CastAt || now <= point.CastAt || now - point.CastAt >= 6000 ||
        !point.InLane({tank->GetPositionX(), tank->GetPositionY(), tank->GetPositionZ()}, 2.0f))
        return std::nullopt;
    auto* enemy = CurrentDrakeTarget(ai, true);
    auto* handler = tank->GetMap()->GetCreature(ObjectGuid(order.Window.Handler));
    if (!enemy || !handler || handler->GetEntry() != 24082 || handler->GetSpawnId() != 1971381 ||
        (handler->IsAlive() && (!handler->IsInCombat() || handler->IsInEvadeMode())) ||
        (tank->GetVictim() && tank->GetVictim() != enemy))
        return std::nullopt;
    auto path = ObservePveGroundPath(*tank, point.Launch);
    if (!path || path->Points.empty() || !point.Timely(now, path->Length, tank->GetSpeed(MOVE_RUN)) ||
        !std::all_of(path->Points.begin(), path->Points.end(), [&](auto const& p) { return point.InLane(p, -0.5f); }) ||
        !ClearUkDrakeReturn(*tank, *path, order.Owner, order.Window.Guid, order.Window.Handler) ||
        !point.Timely(MonotonicNow(), path->Length, tank->GetSpeed(MOVE_RUN)))
        return std::nullopt;
    auto destination = point.Launch;
    if (consume)
        point = {};
    return destination;
}

bool HoldPveForgeChase(PlayerbotAI& ai, Unit const* target)
{
    auto* player = ai.GetBot();
    auto* map = player ? player->FindMap() : nullptr;
    if (!map || map->GetId() != 574 || !player->GetGroup() || !target || !target->IsCreature() ||
        target->FindMap() != map || !target->IsAlive() || !target->IsInCombat() || !player->InSamePhase(target) ||
        !sPlayerbotAIConfig.AutonomousPveEnabled || ai.GetMaster())
        return false;
    auto board = MusterPlans().Find(*map);
    if (!board || !board->PullSource || board->Pull.Tank != player->GetGUID().GetRawValue() ||
        board->Pull.Enemy != target->GetGUID().GetRawValue())
        return false;
    auto now = MonotonicNow();
    auto* victim = target->GetVictim();
    auto const& source = *board->PullSource;
    auto alive = [](PveAuthorityWitness const& w) { return w && w->load(std::memory_order_acquire); };
    auto& state = ai.GetSupportState();
    if (!alive(source.Control) || !alive(source.Run) || !alive(source.Policy) || !alive(source.Roster) ||
        source.Group != player->GetGroup()->GetGUID().GetRawValue() || source.Actor != CapturePveActor(player, &ai) ||
        state.IsPaused() || state.ControlEpoch() != source.ControlEpoch ||
        state.CaptureControlAuthority() != source.Control ||
        !SharedPveActorClaims()->Owns(source.Owner, source.Actor.Guid))
    {
        board->PullSource.reset();
        return false;
    }
    // A native threat entry can precede victim selection by one AI update.
    // Never use a missing victim alone as evidence that the pull landed.
    if (!victim && !target->IsInCombatWith(player))
        return false;
    if (!board->Pull.Waiting(now, source.Actor.Guid, target->GetGUID().GetRawValue(),
                             victim ? victim->GetGUID().GetRawValue() : 0, player->IsWithinMeleeRange(target)))
    {
        board->PullSource.reset();
        return false;
    }
    return true;
}

bool IsPveForgeThrowDispatch(PlayerbotAI& ai, Unit const& target)
{
    auto task = Due(ai, true, true);
    auto* player = ai.GetBot();
    if (!task || !player || !HasPveWarriorTankSkill(*player))
        return false;
    if (task && task->Source.ProfileId == 249)
    {
        auto const* unit = target.ToCreature();
        return task->DispatchingThrow && task->PullSpell == PveHeroicThrow && task->OpeningPull &&
               task->Source.Difficulty <= 1 && task->Source.Members.size() == (task->Source.Difficulty ? 25u : 10u) &&
               unit && unit->GetEntry() == 12129 && unit->GetSpawnId() >= 12550 && unit->GetSpawnId() <= 12553 &&
               task->RouteGoal == FirstOnyxiaRouteGoal + unit->GetSpawnId() - 12550 &&
               task->ForgeTarget == unit->GetGUID().GetRawValue() && player && player->GetMapId() == 249 &&
               player->GetInstanceId() == task->Source.Instance && player->IsAlive() && !player->IsInCombat() &&
               player->IsStopped() && player->getClass() == CLASS_WARRIOR && player->HasActiveSpell(PveHeroicThrow) &&
               player->GetShapeshiftForm() == FORM_DEFENSIVESTANCE && unit->IsInWorld() && unit->IsAlive() &&
               !unit->IsInCombat() && !unit->IsEngaged() && player->FindMap() == unit->FindMap() &&
               player->InSamePhase(unit) && task->OpeningRosterAuthority &&
               task->OpeningRosterAuthority->load(std::memory_order_acquire);
    }
    return task && task->DispatchingThrow && task->PullSpell == PveHeroicThrow &&
           (IsPveForgeGoal(task->RouteGoal) ||
            (task->RouteGoal == 2 && target.ToCreature() &&
             IsPveUkGalleryGhoul(target.GetEntry(), target.ToCreature()->GetSpawnId())) ||
            (task->RouteGoal == 1 &&
             (target.GetEntry() == 24083 ||
              (target.ToCreature() && (IsPveUkFirstFloorGuard(target.GetEntry(), target.ToCreature()->GetSpawnId()) ||
                                       IsPveUkHandler(target.GetEntry(), target.ToCreature()->GetSpawnId()))) ||
              (target.GetEntry() == 23953 && target.ToCreature() && target.ToCreature()->GetSpawnId() == 126025)))) &&
           task->ForgeTarget == target.GetGUID().GetRawValue() && task->Source.ProfileId == 574 &&
           task->Source.Difficulty == DUNGEON_DIFFICULTY_NORMAL && player && player->IsAlive() &&
           !player->IsInCombat() && player->IsStopped() && player->getClass() == CLASS_WARRIOR &&
           player->HasActiveSpell(PveHeroicThrow) && target.IsCreature() && target.IsInWorld() && target.IsAlive() &&
           !target.IsInCombat() && player->FindMap() == target.FindMap() && player->InSamePhase(&target) &&
           task->OpeningRosterAuthority && task->OpeningRosterAuthority->load(std::memory_order_acquire);
}

bool ExecutePveEntranceMuster(PlayerbotAI& ai)
{
    return ai.GetBot() && !ai.GetBot()->GetInstanceId() ? ExecutePveRaidApproach(ai) : ExecuteMuster(ai, false);
}
bool HasPveRouteApproachTask(PlayerbotAI& ai) { return bool(Due(ai, true)); }
bool ExecutePveRouteApproach(PlayerbotAI& ai) { return ExecuteMuster(ai, true); }
bool HasPveOpeningContactTask(PlayerbotAI& ai) { return bool(Due(ai, true, true)); }
bool IsPveOpeningContactMoving(PlayerbotAI& ai) { return bool(Due(ai, true, true, true)); }
bool ExecutePveOpeningContact(PlayerbotAI& ai) { return ExecuteMuster(ai, true, true); }

void DestroyPveEntranceMuster(Map& map)
{
    auto& registry = MusterPlans();
    std::shared_ptr<MusterBoard> board;
    {
        std::lock_guard lock(registry.Mutex);
        auto found = registry.Maps.find({map.GetId(), map.GetInstanceId()});
        if (found == registry.Maps.end())
            return;
        board = std::move(found->second);
        registry.Maps.erase(found);
    }
    registry.Actors.fetch_sub(board->Actors.size(), std::memory_order_relaxed);
    for (auto& [guid, task] : board->Actors)
        Cancel(*task);
}
}  // namespace PlayerbotPve
