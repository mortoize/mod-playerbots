/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveGroundMovement.h"

#include <limits>
#include <map>
#include <mutex>

#include "Group.h"
#include "GroupRosterStore.h"
#include "Log.h"
#include "Map.h"
#include "MapMgr.h"
#include "MotionMaster.h"
#include "MoveSpline.h"
#include "MoveSplineInit.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotAccess.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "PveActorClaims.h"
#include "PveCorpseEntrance.h"
#include "PveCorpseReturn.h"
#include "PveGroundPath.h"
#include "PveGroundTaskWindow.h"
#include "PveMusterClearance.h"
#include "PveOnyxiaRoute.h"
#include "PveRaidMotion.h"
#include "PveReadinessRuntime.h"
#include "PveRunMapStore.h"
#include "SupportExecutionPolicy.h"
#include "WorldPacket.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
bool Alive(PveAuthorityWitness const& witness) { return witness && witness->load(std::memory_order_acquire); }

bool Current(Player& player, PveGroundMovementSource const& source)
{
    auto* ai = sPlayerbotsMgr.GetLifecycleAI(&player);
    auto* session = player.GetSession();
    bool const corpseReturn = source.Purpose == PveGroundMovementPurpose::CorpseReturn;
    bool const approach = source.Purpose == PveGroundMovementPurpose::RaidApproach;
    auto* raid =
        source.Purpose == PveGroundMovementPurpose::LivingRun && source.Map == 249 ? player.GetGroup() : nullptr;
    if (source.Map == 249 && source.Purpose == PveGroundMovementPurpose::LivingRun &&
        (!raid || !raid->isRaidGroup() || raid->isLFGGroup() || !source.GroupGuid ||
         source.GroupGuid != raid->GetGUID().GetRawValue() || !player.FindMap() ||
         player.FindMap()->GetDifficulty() != raid->GetRaidDifficulty()))
        return false;
    if (!corpseReturn && !approach && source.Purpose != PveGroundMovementPurpose::LivingRun)
        return false;
    if (!sPlayerbotAIConfig.Enabled || !sPlayerbotAIConfig.GroupSupportEnabled || !ai || !session ||
        !source.Actor.IsValid() || source.Actor.Human || !source.TaskId || !source.MapIncarnation || !source.Phase ||
        source.Deadline <= MonotonicNow() || !Alive(source.Authorization) || !Alive(source.ControlAuthority) ||
        !Alive(source.SpatialAuthority) ||
        !PveGroundWitnessCountAllowed(source.ContextAuthority.size(), raid != nullptr, source.Map, source.Instance,
                                      raid ? raid->GetMembersCount() : 0, raid ? raid->GetRaidDifficulty() : 0) ||
        !std::all_of(source.ContextAuthority.begin(), source.ContextAuthority.end(), Alive) || !player.IsInWorld() ||
        player.IsDuringRemoveFromWorld() || player.IsBeingTeleported() || session->IsLoggingOut() ||
        session->GetSessionOrigin() != SessionOrigin::Headless || player.IsInCombat() || player.GetTransport() ||
        player.GetVehicle() || player.GetCharmerGUID() || player.IsInFlight() || player.IsFlying() ||
        player.isSwimming() || player.GetMapId() != source.Map || player.GetInstanceId() != source.Instance ||
        player.GetPhaseMask() != source.Phase || player.HasUnitState(UNIT_STATE_NOT_MOVE) ||
        player.IsMovementPreventedByCasting() || PlayerbotAdmin::IsBlocked(player.GetGUID()) ||
        PlayerbotAdmin::IsHeld(player.GetGUID()) || PlayerbotAdmin::IsSaving(player.GetGUID()) ||
        !PlayerbotAccess::CanUse(&player))
        return false;
    if (corpseReturn)
    {
        auto const* group = player.GetGroup();
        auto const& corpse = player.GetCorpseLocation();
        if (player.IsAlive() || !player.HasPlayerFlag(PLAYER_FLAGS_GHOST) || !player.HasCorpse() || !group ||
            !source.DeathOrigin || !IsPveDeathOriginCurrent(*ai, *source.DeathOrigin) || !source.NativeDeathEpoch ||
            source.NativeDeathEpoch != source.DeathOrigin->NativeDeathEpoch || !source.GroupGuid ||
            source.GroupGuid != group->GetGUID().GetRawValue() || source.CorpseMap != corpse.GetMapId() ||
            source.CorpsePosition != std::array{corpse.GetPositionX(), corpse.GetPositionY(), corpse.GetPositionZ()} ||
            (ai->GetMaster() && !PlayerbotAccess::CanUse(ai->GetMaster())))
            return false;
    }
    else if (approach)
    {
        auto const& grant = source.RaidGrant;
        auto const* group = player.GetGroup();
        if (!grant || !grant->Current(MonotonicNow()) || grant->Deadline != source.Deadline || source.Instance ||
            !player.IsAlive() || player.HasPlayerFlag(PLAYER_FLAGS_GHOST) || ai->GetMaster() || !group ||
            !group->isRaidGroup() || group->isLFGGroup() || group->isBGGroup() || group->isBFGroup() ||
            group->GetGUID().GetRawValue() != source.GroupGuid || source.GroupGuid != grant->Source.Group ||
            group->GetRaidDifficulty() != grant->Source.Entrance.Difficulty ||
            source.Actor != grant->Source.Ticket.Actor || source.Map != grant->Source.Entrance.Map ||
            source.Phase != grant->Source.Phase || source.ControlAuthority != grant->Source.Control ||
            source.SpatialAuthority != grant->Source.Authority || !grant->Source.Step || grant->Source.AtTrigger ||
            source.Authorization != grant->Run || !SharedPveActorClaims()->Owns(grant->Owner, source.Actor.Guid))
            return false;
    }
    else if (!source.Instance || ai->GetMaster() || !player.IsAlive())
        return false;
    if ((source.SelfRecovery && !IsPveSelfCorpseReturnContextCurrent(*ai, source)) ||
        (source.RecoveryOwner.IsValid() && !IsPveOwnedCorpseReturnContextCurrent(*ai, source)))
        return false;
    SupportExecutionPolicy::Refresh(*ai);
    auto& state = ai->GetSupportState();
    return !state.IsPaused() && CapturePveActor(&player, ai) == source.Actor &&
           state.ControlEpoch() == source.ControlEpoch && state.SpatialEpoch() == source.SpatialEpoch &&
           state.CaptureControlAuthority() == source.ControlAuthority &&
           state.CapturePveAuthority() == source.SpatialAuthority;
}

struct Movement
{
    std::shared_ptr<PveGroundMovementTask> Task;
    PveGroundMovementSource Source;
    PveGroundPathObservation Path;
    std::uint32_t Spline = 0;
    Milliseconds Elapsed = 0;
    Milliseconds Budget = 0;
    float Speed = 0;
    Milliseconds NextRaidScan = 250;

    bool Owns(Player const& player) const { return player.movespline->GetId() == Spline; }

    void Cancel(Player& player)
    {
        // A native foreign command may already have launched another spline. Never clear a motion
        // slot or stop that replacement. No MotionMaster/Player/Map pointer is retained across ticks.
        if (Owns(player))
        {
            player.ClearUnitState(UNIT_STATE_ROAMING | UNIT_STATE_ROAMING_MOVE);
            if (!player.movespline->Finalized())
                player.StopMoving();
        }
        if (Task->Status == PveGroundMovementStatus::Moving)
            Task->Status = PveGroundMovementStatus::Cancelled;
    }

    bool Update(Player& player, std::uint32_t diff)
    {
        Elapsed += diff;
        if (Task->Source != Source || Task->Status != PveGroundMovementStatus::Moving || Elapsed >= Budget ||
            !Current(player, Source) || !Owns(player) || player.GetSpeed(MOVE_RUN) != Speed ||
            player.GetMotionMaster()->GetCurrentMovementGeneratorType() != IDLE_MOTION_TYPE)
        {
            Cancel(player);
            return false;
        }
        if (Source.Purpose == PveGroundMovementPurpose::RaidApproach && Elapsed >= NextRaidScan)
        {
            NextRaidScan = Elapsed + 250;
            if (ObservePveMusterClearance(player, Path.Destination) != Readiness::Ready)
            {
                Cancel(player);
                return false;
            }
        }
        if (!player.movespline->Finalized())
            return true;
        auto const& end = Path.Destination;
        Task->Status = player.movespline->Duration() > 0 &&
                               player.movespline->timePassed() >= player.movespline->Duration() &&
                               player.GetExactDist(end[0], end[1], end[2]) <= 1.0f
                           ? PveGroundMovementStatus::Arrived
                           : PveGroundMovementStatus::Failed;
        player.ClearUnitState(UNIT_STATE_ROAMING | UNIT_STATE_ROAMING_MOVE);
        return false;
    }
};

struct MapMovements
{
    std::uint64_t Incarnation = 0;
    std::uint64_t NextTaskId = 1;
    PveGroundTaskWindow Started;
    // Mutated only by this native map's owner callbacks. Cross-map access only copies the board.
    std::map<std::uint64_t, Movement> Actors;
};

struct Registry
{
    struct CorpseAckContinuation
    {
        PveControlFence Control;
        std::uint64_t DatabaseRevision = 0;
        Milliseconds OwnerPublishedAt = 0;
        Milliseconds AuthorizedAt = 0;
    };
    struct CorpseTransit
    {
        PveGroundMovementSource Source;
        PveCorpseEntrance Entrance;
        std::shared_ptr<PveAuthoritySource const> RetainedIssuer;
        bool CheckingContinuation = false;
        Milliseconds ContinuationRetryAt = 0;
        std::optional<CorpseAckContinuation> Continuation = std::nullopt;
    };
    std::mutex Mutex;
    std::uint64_t NextIncarnation = 1;
    std::atomic<std::size_t> Active{0};
    std::map<std::pair<std::uint32_t, std::uint32_t>, std::shared_ptr<MapMovements>> Maps;
    // Pointer-free map-to-native-ACK handoff. Protected by Mutex, unlike owner-map movement boards.
    std::map<std::pair<std::uint64_t, std::uint64_t>, CorpseTransit> CorpseTransits;

    std::shared_ptr<MapMovements> Find(Map& map, bool create = false)
    {
        std::lock_guard lock(Mutex);
        auto key = std::pair{map.GetId(), map.GetInstanceId()};
        auto found = Maps.find(key);
        if (found != Maps.end())
            return found->second;
        if (!create || Maps.size() >= 64 || NextIncarnation == std::numeric_limits<std::uint64_t>::max())
            return {};
        auto board = std::make_shared<MapMovements>();
        board->Incarnation = NextIncarnation++;
        Maps.emplace(key, board);
        return board;
    }
};

Registry& Movements()
{
    static Registry registry;
    return registry;
}
}  // namespace

std::uint64_t PveGroundMovementMapIncarnation(Map& map)
{
    auto board = Movements().Find(map, true);
    return board ? board->Incarnation : 0;
}

std::uint64_t NextPveGroundMovementTaskId(Map& map)
{
    auto board = Movements().Find(map);
    return board && board->NextTaskId != std::numeric_limits<std::uint64_t>::max() ? board->NextTaskId++ : 0;
}

bool IsPveGroundMovementSourceCurrent(PlayerbotAI& ai, PveGroundMovementSource const& source)
{
    auto* player = ai.GetBot();
    return player && Current(*player, source);
}

namespace
{
bool SameGroundCorridor(PveGroundPathObservation const& left, PveGroundPathObservation const& right)
{
    // Independent observations have different timestamps, but no point may change.
    return left.Actor == right.Actor && left.Map == right.Map && left.Instance == right.Instance &&
           left.Phase == right.Phase && left.Start == right.Start && left.Destination == right.Destination &&
           left.Length == right.Length && left.Points == right.Points;
}
}  // namespace

bool FollowsPveRegroupPath(Player& player, PveGroundMovementTask const& task, PveGroundPathObservation const& plan)
{
    auto* map = player.FindMap();
    if (!map || map->GetId() != 574 || map->GetDifficulty() != DUNGEON_DIFFICULTY_NORMAL ||
        task.Source.Purpose != PveGroundMovementPurpose::LivingRun || task.Status != PveGroundMovementStatus::Moving ||
        plan.Length <= 1 || plan.Length > 6 || !Current(player, task.Source))
        return false;
    auto board = Movements().Find(*map);
    if (!board || board->Incarnation != task.Source.MapIncarnation)
        return false;
    auto it = board->Actors.find(task.Source.Actor.Guid);
    if (it == board->Actors.end())
        return false;
    auto const& active = it->second;
    return active.Task.get() == &task && active.Source == task.Source && active.Elapsed < active.Budget &&
           active.Owns(player) && !player.movespline->Finalized() && player.GetSpeed(MOVE_RUN) == active.Speed &&
           player.GetMotionMaster()->GetCurrentMovementGeneratorType() == IDLE_MOTION_TYPE &&
           SameGroundCorridor(active.Path, plan);
}

bool StartPveGroundMovement(PlayerbotAI& ai, std::array<float, 3> const& destination,
                            std::shared_ptr<PveGroundMovementTask> const& task,
                            PveGroundPathObservation const* expected)
{
    auto* player = ai.GetBot();
    auto now = MonotonicNow();
    if (!player || !player->FindMap() || !task || task->Status != PveGroundMovementStatus::Pending ||
        task->Source.Deadline <= now || task->Source.Deadline - now > 10000 || !Current(*player, task->Source) ||
        !player->IsStopped() || !player->movespline->Finalized() || player->GetMotionMaster()->empty() ||
        player->GetMotionMaster()->GetCurrentMovementGeneratorType() != IDLE_MOTION_TYPE)
        return false;
    auto board = Movements().Find(*player->FindMap());
    if (!board || board->Incarnation != task->Source.MapIncarnation || board->Actors.size() >= 40 ||
        board->Actors.contains(task->Source.Actor.Guid) || task->Source.TaskId >= board->NextTaskId ||
        !board->Started.CanUse(task->Source.TaskId))
        return false;
    bool raid = task->Source.Purpose == PveGroundMovementPurpose::RaidApproach;
    if (raid && (task->Source.RaidGrant->Source.Step->Destination != destination ||
                 ObservePveMusterClearance(*player, destination) != Readiness::Ready))
        return false;
    auto path = raid ? ObservePveRaidGroundPath(*player, destination)
                : task->Source.Purpose == PveGroundMovementPurpose::CorpseReturn
                    ? ObservePveCorpseGroundPath(*player, destination)
                    : ObservePveGroundPath(*player, destination);
    if (!path || path->Length < 1.0f || (expected && !SameGroundCorridor(*path, *expected)) ||
        !Current(*player, task->Source))
        return false;
    ::Movement::PointsArray points;
    for (auto const& point : path->Points)
        points.emplace_back(point[0], point[1], point[2]);
    // Direct native spline launch retains every checked point, including two-point paths. No
    // Point/Escort generator re-path, forceDestination, smooth curve or movement-slot takeover.
    ::Movement::MoveSplineInit init(player);
    init.MovebyPath(points);
    init.SetWalk(false);
    if (!board->Started.Consume(task->Source.TaskId))
        return false;
    if (player->IsAlive() && player->getStandState() == UNIT_STAND_STATE_SIT)
    {
        player->SetStandState(UNIT_STAND_STATE_STAND);
        if (!Current(*player, task->Source))
        {
            task->Status = PveGroundMovementStatus::Cancelled;
            return false;
        }
    }
    auto duration = init.Launch();
    if (duration <= 0 || player->movespline->Finalized())
    {
        task->Status = PveGroundMovementStatus::Failed;
        return false;
    }
    player->AddUnitState(UNIT_STATE_ROAMING | UNIT_STATE_ROAMING_MOVE);
    task->Status = PveGroundMovementStatus::Moving;
    Movement movement{
        task, task->Source, std::move(*path), player->movespline->GetId(), 0, 0, player->GetSpeed(MOVE_RUN)};
    now = MonotonicNow();
    if (task->Source.Deadline <= now)
    {
        movement.Cancel(*player);
        return false;
    }
    movement.Budget = task->Source.Deadline - now;
    board->Actors.emplace(task->Source.Actor.Guid, std::move(movement));
    Movements().Active.fetch_add(1, std::memory_order_relaxed);
    return true;
}

bool HasPveRaidApproach(PlayerbotAI& ai)
{
    auto* player = ai.GetBot();
    if (!player || player->GetInstanceId() || !player->GetGroup() || !player->IsStopped() || player->IsInCombat() ||
        ai.GetMaster() || !player->IsAlive())
        return false;
    auto actor = CapturePveActor(player, &ai);
    auto grant = PveRaidMotionStore::Instance().Get(actor, MonotonicNow(), false);
    return grant && player->GetGroup()->GetGUID().GetRawValue() == grant->Source.Group &&
           SharedPveActorClaims()->Owns(grant->Owner, actor.Guid);
}

bool ExecutePveRaidApproach(PlayerbotAI& ai)
{
    auto* player = ai.GetBot();
    if (!HasPveRaidApproach(ai) || !player || !player->FindMap())
        return false;
    auto now = MonotonicNow();
    auto actor = CapturePveActor(player, &ai);
    auto grant = PveRaidMotionStore::Instance().Get(actor, now, true);
    if (!grant || !grant->Source.Step)
        return false;
    auto const& issued = grant->Source;
    auto snapshot = PveReadinessStore::Instance().Read(actor, issued.Ticket.Generation, now);
    if (!snapshot || snapshot->Ticket.Query != issued.Ticket.Query ||
        snapshot->Ticket.Sequence != issued.Ticket.Sequence || snapshot->Ticket.SampledAt != issued.Ticket.SampledAt ||
        snapshot->Authority != issued.Authority || snapshot->ControlAuthority != issued.Control ||
        snapshot->GroupGuid != issued.Group || snapshot->PhaseMask != issued.Phase)
        return false;
    // A changed target row, portal, source position or route requires a new map sample and world issue.
    auto fresh = ObservePveRaidApproach(*player, *snapshot);
    if (!fresh || fresh->Entrance != issued.Entrance || fresh->AtTrigger || !fresh->Step ||
        fresh->Step->Start != issued.Step->Start || fresh->Step->Destination != issued.Step->Destination ||
        fresh->Step->Points != issued.Step->Points)
        return false;
    auto task = std::make_shared<PveGroundMovementTask>();
    auto& source = task->Source;
    source.Actor = actor;
    source.ControlEpoch = snapshot->AiControlEpoch;
    source.SpatialEpoch = snapshot->AiSpatialEpoch;
    source.MapIncarnation = PveGroundMovementMapIncarnation(*player->FindMap());
    source.TaskId = NextPveGroundMovementTaskId(*player->FindMap());
    source.Map = issued.Entrance.Map;
    source.Phase = issued.Phase;
    source.Deadline = grant->Deadline;
    source.ControlAuthority = issued.Control;
    source.SpatialAuthority = issued.Authority;
    source.Authorization = grant->Run;
    source.GroupGuid = issued.Group;
    source.Purpose = PveGroundMovementPurpose::RaidApproach;
    source.RaidGrant = grant;
    return StartPveGroundMovement(ai, fresh->Step->Destination, task);
}

bool DispatchPveCorpseEntrance(PlayerbotAI& ai, PveCorpseEntrance const& entrance,
                               PveGroundMovementSource const& source,
                               std::shared_ptr<PveAuthoritySource const> retainedIssuer)
{
    auto* player = ai.GetBot();
    auto const now = MonotonicNow();
    if (!player || !player->FindMap() || source.Purpose != PveGroundMovementPurpose::CorpseReturn ||
        source.Deadline <= now || source.Deadline - now > 10000 || !Current(*player, source) ||
        player->HasPreventResurectionAura() || player->isResurrectRequested() || !player->IsStopped() ||
        !player->movespline->Finalized() || player->GetMotionMaster()->empty() ||
        player->GetMotionMaster()->GetCurrentMovementGeneratorType() != IDLE_MOTION_TYPE)
        return false;
    auto board = Movements().Find(*player->FindMap());
    if (!board || board->Incarnation != source.MapIncarnation || board->Actors.contains(source.Actor.Guid) ||
        source.TaskId >= board->NextTaskId || !board->Started.CanUse(source.TaskId) ||
        !IsAtPveCorpseEntrance(*player, entrance) || !IsPveCorpseDestinationCurrent(ai, *source.DeathOrigin) ||
        !Current(*player, source))
        return false;
    {
        auto& registry = Movements();
        std::lock_guard lock(registry.Mutex);
        auto key = std::pair{source.Actor.Guid, source.Actor.SessionEpoch};
        if (registry.CorpseTransits.contains(key) || registry.CorpseTransits.size() >= 256 ||
            !board->Started.Consume(source.TaskId))
            return false;
        registry.CorpseTransits.emplace(key, Registry::CorpseTransit{source, entrance, std::move(retainedIssuer)});
    }
    // Consume before calling the native handler: its hooks may reenter or reject admission.
    // Neither rejection nor a pending worldport gives permission to replay the same operation.
    WorldPacket packet(CMSG_AREATRIGGER, sizeof(std::uint32_t));
    packet << entrance.Trigger;
    auto const actor = source.Actor;
    player->GetSession()->HandleAreaTriggerOpcode(packet);
    if (!player->IsBeingTeleportedFar())
        RemovePveCorpseWorldportSession(actor.Guid, actor.SessionEpoch);
    return true;
}

void RemovePveCorpseWorldportSession(std::uint64_t guid, std::uint64_t sessionEpoch)
{
    auto& registry = Movements();
    std::lock_guard lock(registry.Mutex);
    registry.CorpseTransits.erase({guid, sessionEpoch});
}

void CompletePveCorpseWorldport(PlayerbotAI& ai)
{
    if (auto* player = ai.GetBot(); player && player->GetSession())
        RemovePveCorpseWorldportSession(player->GetGUID().GetRawValue(), player->GetSession()->GetSessionEpoch());
}

namespace
{
bool CurrentCorpseTransit(PlayerbotAI& ai, Registry::CorpseTransit const& transit)
{
    auto* player = ai.GetBot();
    if (!player)
        return false;
    auto const& destination = player->GetTeleportDest();
    auto const& exit = transit.Entrance.Exit;
    if (!player->IsBeingTeleportedFar() || destination.GetMapId() != transit.Entrance.CorpseMap ||
        std::array{destination.GetPositionX(), destination.GetPositionY(), destination.GetPositionZ()} !=
            std::array{exit[0], exit[1], exit[2]})
        return false;
    auto const& source = transit.Source;
    SupportExecutionPolicy::Refresh(ai);
    auto& state = ai.GetSupportState();
    auto* session = player->GetSession();
    if (!sPlayerbotAIConfig.Enabled || !sPlayerbotAIConfig.GroupSupportEnabled || !session ||
        session->GetSessionOrigin() != SessionOrigin::Headless || session->IsLoggingOut() || state.IsPaused() ||
        PlayerbotAdmin::IsBlocked(player->GetGUID()) || PlayerbotAdmin::IsHeld(player->GetGUID()) ||
        PlayerbotAdmin::IsSaving(player->GetGUID()) || !PlayerbotAccess::CanUse(player) ||
        (ai.GetMaster() && !PlayerbotAccess::CanUse(ai.GetMaster())) || CapturePveActor(player, &ai) != source.Actor ||
        state.ControlEpoch() != source.ControlEpoch || state.CaptureControlAuthority() != source.ControlAuthority ||
        !Alive(source.ControlAuthority) || !Alive(source.Authorization) ||
        !std::all_of(source.ContextAuthority.begin(), source.ContextAuthority.end(), Alive) || !source.DeathOrigin ||
        !IsPveCorpseTransitDestinationCurrent(ai, *source.DeathOrigin) ||
        (source.SelfRecovery && !IsPveSelfCorpseReturnContextCurrent(ai, source)) ||
        (source.RecoveryOwner.IsValid() && !IsPveOwnedCorpseReturnContextCurrent(ai, source)))
        return false;
    return true;
}

bool AuthorizeCorpseContinuation(PlayerbotAI& ai, Registry::CorpseTransit const& transit)
{
    auto const& source = transit.Source;
    if (!source.DeathOrigin || !source.NativeDeathEpoch ||
        source.NativeDeathEpoch != source.DeathOrigin->NativeDeathEpoch ||
        (source.SelfRecovery
             ? source.RecoveryOwner.IsValid() || source.RecoveryDatabaseRevision || source.ContextAuthority.size() != 1
             : !source.RecoveryOwner.IsValid() || !source.RecoveryDatabaseRevision))
        return false;
    // Keep an unclaimed actor unclaimed through native hooks. This grants no run ownership and
    // cannot adopt another controller's GUID claim, even when its AI/control was revoked.
    auto automatic = source.SelfRecovery ? BeginPveAutomaticUse(source.Actor.Guid) : PveActorClaims::AutomaticUse{};
    if (source.SelfRecovery && !automatic)
        return false;
    auto now = MonotonicNow();
    std::optional<PveOwnedRunFrame> owner;
    std::optional<GroupRosterSnapshot> roster;
    auto refreshContext = [&]
    {
        now = MonotonicNow();
        if (source.SelfRecovery)
        {
            roster = GroupRosterStore::Instance().Snapshot(source.GroupGuid, now);
            return roster && roster->Revision == source.SelfRecoveryRosterRevision &&
                   roster->Authority == source.ContextAuthority.front() && roster->PublishedAt > source.Deadline &&
                   std::any_of(roster->Members.begin(), roster->Members.end(),
                               [&](auto const& member)
                               {
                                   return member.Guid == source.Actor.Guid &&
                                          member.SessionEpoch == source.Actor.SessionEpoch &&
                                          member.Kind == RosterMemberKind::Bot;
                               });
        }
        owner = PveRunOwnershipStore::Instance().Read(source.GroupGuid, source.Actor, now);
        return owner && owner->Control == source.RecoveryOwner &&
               owner->DatabaseRevision >= source.RecoveryDatabaseRevision && owner->PublishedAt > source.Deadline;
    };
    if (!refreshContext())
        return false;  // A pre-expiry publication cannot authorize this new ACK decision.
    auto const key = std::pair{source.Actor.Guid, source.Actor.SessionEpoch};
    auto& registry = Movements();
    {
        std::lock_guard lock(registry.Mutex);
        auto found = registry.CorpseTransits.find(key);
        if (found == registry.CorpseTransits.end() || found->second.Source != source ||
            found->second.Entrance != transit.Entrance || found->second.CheckingContinuation ||
            now < found->second.ContinuationRetryAt)
            return false;
        found->second.CheckingContinuation = true;
        found->second.ContinuationRetryAt = now + 1000;
    }
    struct FinishAttempt
    {
        std::pair<std::uint64_t, std::uint64_t> Key;
        std::uint64_t Task = 0;
        std::uint64_t Incarnation = 0;
        ~FinishAttempt()
        {
            auto& registry = Movements();
            std::lock_guard lock(registry.Mutex);
            auto found = registry.CorpseTransits.find(Key);
            if (found != registry.CorpseTransits.end() && found->second.Source.TaskId == Task &&
                found->second.Source.MapIncarnation == Incarnation)
                found->second.CheckingContinuation = false;
        }
    } finish{key, source.TaskId, source.MapIncarnation};
    auto* player = ObjectAccessor::FindConnectedPlayer(ObjectGuid(source.Actor.Guid));
    if (!player || sPlayerbotsMgr.GetLifecycleAI(player) != &ai || player->IsGameMaster() ||
        CapturePveActor(player, &ai) != source.Actor ||
        sMapMgr->PlayerCannotEnter(source.DeathOrigin->Map, player, false) != Map::CAN_ENTER)
        return false;
    // Native admission hooks can invalidate or remove actors. Resolve the same lifecycle again,
    // then repeat every original ACK guard, including the exact original native instance.
    player = ObjectAccessor::FindConnectedPlayer(ObjectGuid(source.Actor.Guid));
    auto* currentAi = player ? sPlayerbotsMgr.GetLifecycleAI(player) : nullptr;
    if (!player || currentAi != &ai || player->IsGameMaster() || CapturePveActor(player, currentAi) != source.Actor ||
        !CurrentCorpseTransit(*currentAi, transit))
        return false;
    if (!refreshContext())
        return false;
    {
        std::lock_guard lock(registry.Mutex);
        auto found = registry.CorpseTransits.find(key);
        now = MonotonicNow();
        if (found == registry.CorpseTransits.end() || found->second.Source != source ||
            found->second.Entrance != transit.Entrance || (owner && !owner->IsCurrent(now)) ||
            (roster && (now < roster->PublishedAt || now - roster->PublishedAt > GroupRosterStore::MaximumAge ||
                        !Alive(roster->Authority))) ||
            !Alive(source.Authorization) || !Alive(source.ControlAuthority) ||
            !std::all_of(source.ContextAuthority.begin(), source.ContextAuthority.end(), Alive))
            return false;
        // Fresh native-admitted continuation of the same dispatched portal and immutable source.
        // Owned runs retain their exact DB fence; unclaimed actors retain the exact fresh roster
        // and automatic-use guard. The old movement deadline, task and portal are never replayed.
        found->second.Continuation = {owner ? owner->Control : PveControlFence{}, owner ? owner->DatabaseRevision : 0,
                                      owner ? owner->PublishedAt : roster->PublishedAt, now};
        found->second.ContinuationRetryAt = 0;
    }
    LOG_DEBUG("playerbots",
              "PvE corpse worldport continuation actor={} native_death={} task={} run_revision={} mode={}",
              source.Actor.Guid, source.NativeDeathEpoch, source.TaskId, owner ? owner->DatabaseRevision : 0,
              source.SelfRecovery ? "unclaimed" : "owned");
    return true;
}
}  // namespace

PveCorpseWorldportStatus CheckPveCorpseWorldport(PlayerbotAI& ai)
{
    auto* player = ai.GetBot();
    if (!player)
        return PveCorpseWorldportStatus::Unmanaged;
    std::optional<Registry::CorpseTransit> transit;
    {
        auto& registry = Movements();
        std::lock_guard lock(registry.Mutex);
        auto* session = player->GetSession();
        if (!session)
            return PveCorpseWorldportStatus::Blocked;
        auto found = registry.CorpseTransits.find({player->GetGUID().GetRawValue(), session->GetSessionEpoch()});
        if (found != registry.CorpseTransits.end())
            transit = found->second;
    }
    if (!transit)
        return PveCorpseWorldportStatus::Unmanaged;
    if (CapturePveActor(player, &ai) != transit->Source.Actor)
        return PveCorpseWorldportStatus::Blocked;
    auto const& destination = player->GetTeleportDest();
    auto const& exit = transit->Entrance.Exit;
    if (!player->IsBeingTeleportedFar() || destination.GetMapId() != transit->Entrance.CorpseMap ||
        std::array{destination.GetPositionX(), destination.GetPositionY(), destination.GetPositionZ()} !=
            std::array{exit[0], exit[1], exit[2]})
    {
        CompletePveCorpseWorldport(ai);  // A different native command owns its own teleport lifecycle.
        return PveCorpseWorldportStatus::Unmanaged;
    }
    if (!CurrentCorpseTransit(ai, *transit) ||
        (transit->Source.Deadline <= MonotonicNow() && !AuthorizeCorpseContinuation(ai, *transit)))
        return PveCorpseWorldportStatus::Blocked;
    return PveCorpseWorldportStatus::Ready;
}

void UpdatePveGroundMovement(Player& player, std::uint32_t diff)
{
    if (!Movements().Active.load(std::memory_order_relaxed))
        return;
    auto* map = player.FindMap();
    auto board = map ? Movements().Find(*map) : nullptr;
    if (!board)
        return;
    auto found = board->Actors.find(player.GetGUID().GetRawValue());
    if (found != board->Actors.end() && !found->second.Update(player, diff))
    {
        board->Actors.erase(found);
        Movements().Active.fetch_sub(1, std::memory_order_relaxed);
    }
}

void PrunePveGroundMovements(Map& map)
{
    if (!Movements().Active.load(std::memory_order_relaxed))
        return;
    auto board = Movements().Find(map);
    if (!board)
        return;
    // At most40 owned tasks. Resolve current native references on this map only; departed actors
    // retire their value record without touching their new map or borrowing a replacement GUID.
    for (auto it = board->Actors.begin(); it != board->Actors.end();)
    {
        Player* player = nullptr;
        for (auto const& reference : map.GetPlayers())
            if (auto* candidate = reference.GetSource(); candidate && candidate->GetGUID().GetRawValue() == it->first)
            {
                player = candidate;
                break;
            }
        if (player && it->second.Update(*player, 0))
        {
            ++it;
            continue;
        }
        if (it->second.Task->Status == PveGroundMovementStatus::Moving)
            it->second.Task->Status = PveGroundMovementStatus::Cancelled;
        it = board->Actors.erase(it);
        Movements().Active.fetch_sub(1, std::memory_order_relaxed);
    }
}

void DestroyPveGroundMovements(Map& map)
{
    auto& registry = Movements();
    std::shared_ptr<MapMovements> board;
    {
        std::lock_guard lock(registry.Mutex);
        auto found = registry.Maps.find({map.GetId(), map.GetInstanceId()});
        if (found == registry.Maps.end())
            return;
        board = std::move(found->second);
        registry.Maps.erase(found);
    }
    registry.Active.fetch_sub(board->Actors.size(), std::memory_order_relaxed);
    for (auto const& reference : map.GetPlayers())
        if (auto* player = reference.GetSource())
            if (auto found = board->Actors.find(player->GetGUID().GetRawValue()); found != board->Actors.end())
                found->second.Cancel(*player);
    for (auto& [guid, movement] : board->Actors)
        if (movement.Task->Status == PveGroundMovementStatus::Moving)
            movement.Task->Status = PveGroundMovementStatus::Cancelled;
}
}  // namespace PlayerbotPve
