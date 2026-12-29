/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveRdfReturn.h"

#include <algorithm>
#include <bit>
#include <cmath>

#include "DBCStores.h"
#include "Group.h"
#include "GroupMgr.h"
#include "LFGMgr.h"
#include "MapMgr.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotMgr.h"
#include "PveNativeLfgState.h"
#include "PveNativeRunBridge.h"
#include "PveReadinessRuntime.h"
#include "TC9Sidecar.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
bool Alive(PveAuthorityWitness const& witness) { return witness && witness->load(std::memory_order_acquire); }

PveActorIdentity Actor(PveLeaseParticipant const& member)
{
    return {member.Guid, member.SessionEpoch, member.AiEpoch, false};
}

std::optional<PveRdfReturnPoint> Point(Player const& player)
{
    auto const& entry = player.GetEntryPoint();
    PveRdfReturnPoint result;
    result.Map = entry.GetMapId();
    result.Position = {entry.GetPositionX(), entry.GetPositionY(), entry.GetPositionZ(), entry.GetOrientation()};
    if (result.Map == MAPID_INVALID)
    {
        result.Kind = PveRdfReturnPointKind::NativeHomebind;
        result.Map = player.m_homebindMapId;
        result.Position = {player.m_homebindX, player.m_homebindY, player.m_homebindZ, player.GetOrientation()};
    }
    auto const* map = sMapStore.LookupEntry(result.Map);
    if (!result.IsValid() || !map || map->Instanceable() ||
        !MapMgr::IsValidMapCoord(result.Map, result.Position[0], result.Position[1], result.Position[2],
                                 result.Position[3]))
        return std::nullopt;
    return result;
}

bool Quiet(Player& player)
{
    // Match native teleport blockers without calling GetCharm(), which may clear a stale GUID.
    auto charm = player.GetCharmGUID();
    return player.IsInWorld() && !player.IsDuringRemoveFromWorld() && !player.IsBeingTeleported() && player.IsAlive() &&
           !player.IsInCombat() && !player.IsFalling() && !player.HasUnitState(UNIT_STATE_JUMPING) &&
           !player.IsMirrorTimerActive(FATIGUE_TIMER) && !player.GetVehicle() &&
           (!charm || !ObjectAccessor::GetUnit(player, charm)) && !player.GetCharmerGUID() && !player.GetTransport() &&
           !player.IsInFlight();
}

bool Current(PveRunProposal const& proposal, PveRdfArrival const& arrival, PveRunRecord const& current,
             PveAuthorityWitness const& run)
{
    return proposal.Random && !proposal.Raid && proposal.Reservation.Participants.size() == 5 &&
           current.State == PveRunState::Returning && current.Mode == PveControlMode::Autonomous &&
           !current.HumanControlSeen && current.Control == arrival.Control && current.GroupGuid == arrival.Group &&
           current.Map == arrival.Destination.Map && current.Instance == arrival.Instance &&
           current.Difficulty == arrival.Destination.Difficulty && Alive(run) && Alive(proposal.Policy) &&
           Alive(arrival.GroupAuthority);
}

bool MatchesOperation(PveRunProposal const& proposal, PveRdfArrival const& arrival, PveRunRecord const& current,
                      PveRdfReturnOperation const& operation)
{
    if (!operation.IsValid() || !Current(proposal, arrival, current, operation.RunAuthority) ||
        operation.Control != current.Control || operation.DatabaseRevision >= current.Revision ||
        operation.Group != current.GroupGuid || operation.SourceMap != current.Map ||
        operation.SourceInstance != current.Instance || operation.Policy != proposal.Policy ||
        operation.GroupAuthority != arrival.GroupAuthority)
        return false;
    auto member = std::find_if(arrival.Actors.begin(), arrival.Actors.end(),
                               [&](auto const& value) { return value.Ticket.Actor == operation.Actor; });
    auto permit = ValidateOwnedPveRdfInstanceOwnership(proposal, arrival, operation.RunAuthority);
    return member != arrival.Actors.end() && member->AiControlEpoch == operation.ControlEpoch &&
           member->ControlAuthority == operation.ControlAuthority && permit && permit->IsValid();
}
}  // namespace

bool PveRdfReturnPoint::IsValid() const
{
    return (Kind == PveRdfReturnPointKind::SavedEntry || Kind == PveRdfReturnPointKind::NativeHomebind) &&
           Map != std::numeric_limits<std::uint32_t>::max() &&
           std::all_of(Position.begin(), Position.end(), [](auto value) { return std::isfinite(value); });
}

bool PveRdfReturnOperation::IsValid() const
{
    return Id.IsValid() && Control.IsValid() && DatabaseRevision &&
           DatabaseRevision != std::numeric_limits<std::uint64_t>::max() && Actor.IsValid() && !Actor.Human && Group &&
           SourceMap && SourceInstance && ControlEpoch && SpatialEpoch && PlannedAt && Point.IsValid() &&
           Point.Map != SourceMap && Alive(RunAuthority) && Alive(Policy) && Alive(GroupAuthority) &&
           Alive(ControlAuthority);
}

std::string PveRdfReturnOperation::Describe() const
{
    std::string result = "return-v1;actor=" + std::to_string(Actor.Guid) +
                         ";session=" + std::to_string(Actor.SessionEpoch) + ";ai=" + std::to_string(Actor.AiEpoch) +
                         ";control=" + std::to_string(ControlEpoch) + ";spatial=" + std::to_string(SpatialEpoch) +
                         ";source=" + std::to_string(SourceMap) + ":" + std::to_string(SourceInstance) +
                         ";kind=" + std::to_string(static_cast<unsigned>(Point.Kind)) +
                         ";map=" + std::to_string(Point.Map) + ";sampled=" + std::to_string(PlannedAt);
    for (auto value : Point.Position)
        result += ";f32=" + std::to_string(std::bit_cast<std::uint32_t>(value));
    return result;
}

std::optional<PveRdfReturnOperation> PlanOwnedPveRdfReturn(PveRunProposal const& proposal, PveRdfArrival const& arrival,
                                                           PveRunRecord const& current, PveAuthorityWitness const& run,
                                                           std::span<PveActorIdentity const> returned)
{
    if (!Current(proposal, arrival, current, run) || returned.size() >= 5)
        return std::nullopt;
    auto permit = ValidateOwnedPveRdfInstanceOwnership(proposal, arrival, run);
    if (!permit || !permit->IsValid())
        return std::nullopt;
    std::vector<PveActorIdentity> seen;
    for (auto const& actor : returned)
    {
        if (std::find(seen.begin(), seen.end(), actor) != seen.end() ||
            std::none_of(proposal.Reservation.Participants.begin(), proposal.Reservation.Participants.end(),
                         [&](auto const& member) { return Actor(member) == actor; }))
            return std::nullopt;
        seen.push_back(actor);
    }
    std::optional<PveRdfReturnOperation> result;
    unsigned priority = 4;
    for (auto const& member : proposal.Reservation.Participants)
    {
        auto actor = Actor(member);
        auto state = CapturePveNativeLfgState(actor);
        auto* player = ObjectAccessor::FindConnectedPlayer(ObjectGuid(actor.Guid));
        if (!state || !player || state->PlayerState != lfg::LFG_STATE_FINISHED_DUNGEON ||
            state->GroupState != lfg::LFG_STATE_FINISHED_DUNGEON)
            return std::nullopt;
        if (std::find(returned.begin(), returned.end(), actor) != returned.end())
        {
            if (!state->InWorld || state->Teleporting || state->Map == current.Map)
                return std::nullopt;
            continue;
        }
        // Keep a living tank/healer inside until all unreturned actors can leave safely.
        if (state->Map != current.Map || state->Instance != current.Instance || !Quiet(*player))
            return std::nullopt;
        auto point = Point(*player);
        if (!point || point->Map == current.Map)
            return std::nullopt;
        auto source = std::find_if(arrival.Actors.begin(), arrival.Actors.end(),
                                   [&](auto const& value) { return value.Ticket.Actor == actor; });
        if (source == arrival.Actors.end())
            return std::nullopt;
        unsigned rank = member.Role == PveMemberRole::Damage ? 0 : member.Role == PveMemberRole::Tank ? 1 : 2;
        if (rank >= priority)
            continue;
        priority = rank;
        PveRdfReturnOperation operation;
        operation.Control = current.Control;
        operation.DatabaseRevision = current.Revision;
        operation.Actor = actor;
        operation.Group = current.GroupGuid;
        operation.SourceMap = current.Map;
        operation.SourceInstance = current.Instance;
        operation.ControlEpoch = member.ControlEpoch;
        operation.SpatialEpoch = state->SpatialEpoch;
        operation.PlannedAt = MonotonicNow();
        operation.Point = *point;
        operation.RunAuthority = run;
        operation.Policy = proposal.Policy;
        operation.GroupAuthority = arrival.GroupAuthority;
        operation.ControlAuthority = source->ControlAuthority;
        result = std::move(operation);
    }
    return result;
}

PveRdfReturnDispatch DispatchOwnedPveRdfReturn(PveRunProposal const& proposal, PveRdfArrival const& arrival,
                                               PveRunRecord const& current, PveRdfReturnOperation const& operation)
{
    if (!MatchesOperation(proposal, arrival, current, operation))
        return PveRdfReturnDispatch::Unknown;
    auto state = CapturePveNativeLfgState(operation.Actor);
    auto* player = ObjectAccessor::FindConnectedPlayer(ObjectGuid(operation.Actor.Guid));
    auto point = player ? Point(*player) : std::nullopt;
    if (!player || !state || !point || *point != operation.Point || state->SpatialEpoch != operation.SpatialEpoch ||
        state->Map != operation.SourceMap || state->Instance != operation.SourceInstance ||
        state->PlayerState != lfg::LFG_STATE_FINISHED_DUNGEON || state->GroupState != lfg::LFG_STATE_FINISHED_DUNGEON)
        return PveRdfReturnDispatch::Unknown;
    auto owner = PveRunOwnershipStore::Instance().Read(current.GroupGuid, operation.Actor, MonotonicNow());
    if (!owner || owner->Control != current.Control || owner->DatabaseRevision != current.Revision)
        return PveRdfReturnDispatch::Unknown;
    auto fresh = PlanOwnedPveRdfReturn(proposal, arrival, current, operation.RunAuthority, owner->ReturnedActors);
    if (!fresh)
        return PveRdfReturnDispatch::BlockedBeforeCall;
    if (fresh->Actor != operation.Actor || fresh->Point != operation.Point ||
        fresh->SpatialEpoch != operation.SpatialEpoch || fresh->ControlAuthority != operation.ControlAuthority)
        return PveRdfReturnDispatch::Unknown;
    // TeleportToEntryPoint consumes its saved point before trying TeleportTo. Never replay this call.
    sLFGMgr->TeleportPlayer(player, true);
    return PveRdfReturnDispatch::NativeCallEntered;
}

std::optional<bool> ObserveOwnedPveRdfReturn(PveRunProposal const& proposal, PveRdfArrival const& arrival,
                                             PveRunRecord const& current, PveRdfReturnOperation const& operation)
{
    if (!MatchesOperation(proposal, arrival, current, operation))
        return std::nullopt;
    auto* player = ObjectAccessor::FindConnectedPlayer(ObjectGuid(operation.Actor.Guid));
    auto state = CapturePveNativeLfgState(operation.Actor);
    if (!player || !state || state->ControlEpoch != operation.ControlEpoch ||
        state->PlayerState != lfg::LFG_STATE_FINISHED_DUNGEON || state->GroupState != lfg::LFG_STATE_FINISHED_DUNGEON)
        return std::nullopt;
    if (state->Teleporting || !state->InWorld)
        return false;
    auto const& point = operation.Point;
    if (state->Map != point.Map || state->Instance || !state->SpatialEpoch)
        return std::nullopt;
    auto const& p = point.Position;
    double dx = double(player->GetPositionX()) - p[0], dy = double(player->GetPositionY()) - p[1],
           dz = double(player->GetPositionZ()) - p[2];
    return dx * dx + dy * dy + dz * dz <= 1.0;
}
bool CanCleanupOwnedPveRdfGroup(PveRunProposal const& proposal, PveRdfArrival const& arrival,
                                PveRunRecord const& current, PveAuthorityWitness const& run,
                                std::span<PveActorIdentity const> returned)
{
    if (!Current(proposal, arrival, current, run) || returned.size() != 5 || sToCloud9Sidecar->ClusterModeEnabled())
        return false;
    auto permit = ValidateOwnedPveRdfInstanceOwnership(proposal, arrival, run);
    auto owner = PveRunOwnershipStore::Instance().Read(current.GroupGuid, returned.front(), MonotonicNow());
    if (!permit || !permit->IsValid() || !owner || owner->Control != current.Control ||
        owner->DatabaseRevision != current.Revision || owner->State != PveRunState::Returning ||
        owner->ReturnedActors.size() != 5 ||
        !std::is_permutation(owner->ReturnedActors.begin(), owner->ReturnedActors.end(), returned.begin(),
                             returned.end()))
        return false;
    for (auto const& member : proposal.Reservation.Participants)
    {
        auto actor = Actor(member);
        auto state = CapturePveNativeLfgState(actor);
        auto* player = ObjectAccessor::FindConnectedPlayer(ObjectGuid(actor.Guid));
        if (std::count(returned.begin(), returned.end(), actor) != 1 || !state || !player || !state->InWorld ||
            state->Teleporting || state->InCombat || state->Map == current.Map || state->Instance ||
            state->PlayerState != lfg::LFG_STATE_FINISHED_DUNGEON ||
            state->GroupState != lfg::LFG_STATE_FINISHED_DUNGEON || player->GetGroupInvite())
            return false;
    }
    return permit->IsValid();
}

bool CleanupOwnedPveRdfGroup(PveRunProposal const& proposal, PveRdfArrival const& arrival, PveRunRecord const& current,
                             PveAuthorityWitness const& run, std::span<PveActorIdentity const> returned)
{
    if (!CanCleanupOwnedPveRdfGroup(proposal, arrival, current, run, returned))
        return false;  // Proves the native call was not entered; a later fresh check may proceed.
    auto* group = sGroupMgr->GetGroupByGUID(ObjectGuid(current.GroupGuid).GetCounter());
    if (!group || group->GetGUID().GetRawValue() != current.GroupGuid)
        return false;
    group->Disband();  // Deletes the original group; no pointer/witness from it authorizes the release.
    return true;
}
}  // namespace PlayerbotPve
