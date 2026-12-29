/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveRdfCompletion.h"

#include <algorithm>
#include <vector>

#include "LFGMgr.h"
#include "PveDungeonGoals.h"
#include "PveRunController.h"

namespace PlayerbotPve
{
namespace
{
std::uint8_t NativeRole(Role role)
{
    switch (role)
    {
        case Role::Tank:
            return lfg::PLAYER_ROLE_TANK;
        case Role::Healer:
            return lfg::PLAYER_ROLE_HEALER;
        case Role::Damage:
            return lfg::PLAYER_ROLE_DAMAGE;
        default:
            return lfg::PLAYER_ROLE_NONE;
    }
}

bool Fresh(Milliseconds sampled, Milliseconds observed)
{
    return sampled && sampled <= observed && observed - sampled <= PveReadinessStore::MaximumAge;
}
}  // namespace

std::size_t PveRdfCompletionObservation::NotificationCount() const
{
    return std::count_if(Notifications.begin(), Notifications.end(),
                         [](auto const& notification) { return notification.has_value(); });
}

bool PveRdfCompletionObservation::IsConsistent(Milliseconds now) const
{
    if (!Owner.IsCurrent(now) || Owner.Members.size() != 5 || !Leader ||
        !std::any_of(Owner.Members.begin(), Owner.Members.end(),
                     [&](auto const& member) { return member.Actor.Guid == Leader; }) ||
        !Fresh(ObservedAt, now) || Destination.Map != Owner.ProfileId || Destination.Difficulty != Owner.Difficulty ||
        !Destination.Id ||
        Category != (Owner.Difficulty ? lfg::RANDOM_DUNGEON_HEROIC_WOTLK : lfg::RANDOM_DUNGEON_NORMAL_WOTLK) ||
        !ObservationPermit || !ObservationPermit->IsValid())
        return false;
    auto sourceMember = std::find_if(Owner.Members.begin(), Owner.Members.end(),
                                     [&](auto const& member) { return member.Actor == ContentSource.Ticket.Actor; });
    if (sourceMember == Owner.Members.end() || !ContentSource.Ticket.Generation || !ContentSource.Ticket.Sequence ||
        ContentSource.Ticket.SampledAt > ObservedAt || !Fresh(ContentSource.Ticket.SampledAt, now) ||
        !ContentSource.Ticket.Query.IsValid() || ContentSource.Ticket.Query.ProfileId != Owner.ProfileId ||
        ContentSource.Ticket.Query.ProfileVersion != Owner.ProfileVersion || ContentSource.GroupGuid != Owner.Group ||
        ContentSource.MapId != Owner.ProfileId || ContentSource.InstanceId != Owner.Instance ||
        ContentSource.Difficulty != Owner.Difficulty || ContentSource.Subgroup != sourceMember->Subgroup ||
        !ContentSource.PhaseMask || ContentSource.ControllerGuid || ContentSource.Paused ||
        ContentSource.AiControlEpoch != sourceMember->ControlEpoch || !ContentSource.AiSpatialEpoch ||
        ContentSource.ControlAuthority != sourceMember->ControlAuthority || !ContentSource.Authority ||
        !ContentSource.Authority->load(std::memory_order_acquire) || !ContentSource.Content ||
        ContentSource.Content->ProfileId != Owner.ProfileId ||
        ContentSource.Content->ProfileVersion != Owner.ProfileVersion ||
        SelectPveDungeonEncounterGoal(*ContentSource.Content, Owner.Difficulty).State != PveObjectiveState::Satisfied)
        return false;
    std::vector<std::uint64_t> expected;
    for (auto const& member : Owner.Members)
        expected.push_back(member.Actor.Guid);
    std::sort(expected.begin(), expected.end());
    for (std::size_t index = 0; index < Owner.Members.size(); ++index)
    {
        auto const& member = Owner.Members[index];
        auto const& state = Native[index];
        auto const& notification = Notifications[index];
        if (state.Actor != member.Actor || state.ObservedAt > ObservedAt || !Fresh(state.ObservedAt, now) ||
            state.ControlEpoch != member.ControlEpoch || state.GroupGuid != Owner.Group || state.LeaderGuid != Leader ||
            state.Members != expected || !state.Destination || state.Destination->Id != Destination.Id ||
            state.Destination->Map != Destination.Map || state.Destination->Difficulty != Destination.Difficulty ||
            state.GroupDifficulty != Owner.Difficulty || state.PlayerState != lfg::LFG_STATE_FINISHED_DUNGEON ||
            state.GroupState != lfg::LFG_STATE_FINISHED_DUNGEON || !MatchesPveNativeLfgOwnedGroup(state, true) ||
            !MatchesPveNativeLfgOwnedRole(state, NativeRole(member.AssignedRole)))
            return false;
        if (!notification)
            continue;
        if (notification->Control != Owner.Control || !notification->DatabaseRevision ||
            notification->DatabaseRevision > Owner.DatabaseRevision || notification->Group != Owner.Group ||
            notification->ProfileId != Owner.ProfileId || notification->ProfileVersion != Owner.ProfileVersion ||
            notification->Instance != Owner.Instance || notification->Difficulty != Owner.Difficulty ||
            notification->Member != member || !notification->SpatialEpoch || !notification->ObservedAt ||
            notification->ObservedAt > ObservedAt || notification->RunAuthority != Owner.RunAuthority ||
            notification->Policy != Owner.Policy || notification->GroupAuthority != Owner.GroupAuthority ||
            !notification->Notification.IsConsistent() ||
            (notification->Notification.RandomEntry & 0x00ffffffu) != Category ||
            (notification->Notification.DungeonEntry & 0x00ffffffu) != Destination.Id)
            return false;
    }
    return ObservationPermit->IsValid();
}

std::optional<PveRdfCompletionObservation> ObserveOwnedPveRdfCompletion(PveRunProposal const& proposal,
                                                                        PveRdfArrival const& arrival,
                                                                        PveRunRecord const& current,
                                                                        PveAuthorityWitness const& run)
{
    bool active = current.State == PveRunState::Staging || current.State == PveRunState::Running ||
                  current.State == PveRunState::Recovering;
    if (!active || !proposal.Random || proposal.Raid || proposal.Reservation.Participants.size() != 5 ||
        current.Control != arrival.Control || current.GroupGuid != arrival.Group ||
        current.Map != arrival.Destination.Map || current.Instance != arrival.Instance ||
        current.Difficulty != arrival.Destination.Difficulty || current.Mode != PveControlMode::Autonomous ||
        current.HumanControlSeen || sLFGMgr->GetState(ObjectGuid(arrival.Group)) != lfg::LFG_STATE_FINISHED_DUNGEON)
        return std::nullopt;
    auto permit = ValidateOwnedPveRdfInstanceOwnership(proposal, arrival, run);
    if (!permit || !permit->IsValid())
        return std::nullopt;
    auto const& first = proposal.Reservation.Participants.front();
    auto recovery = PveRunOwnershipStore::Instance().ReadRecovery(
        arrival.Group, {first.Guid, first.SessionEpoch, first.AiEpoch, false}, MonotonicNow());
    if (!recovery || recovery->Owner.Control != current.Control ||
        recovery->Owner.DatabaseRevision != current.Revision || recovery->Owner.Group != current.GroupGuid ||
        recovery->Owner.ProfileId != current.Map || recovery->Owner.ProfileVersion != current.ProfileVersion ||
        recovery->Owner.Instance != current.Instance || recovery->Owner.Difficulty != current.Difficulty ||
        recovery->Owner.RunAuthority != run || recovery->Owner.Policy != proposal.Policy ||
        recovery->Owner.GroupAuthority != arrival.GroupAuthority)
        return std::nullopt;
    auto source = std::find_if(recovery->Members.begin(), recovery->Members.end(),
                               [&](auto const& member)
                               {
                                   return member.MapId == current.Map && member.InstanceId == current.Instance &&
                                          member.Difficulty == current.Difficulty && member.Content &&
                                          SelectPveDungeonEncounterGoal(*member.Content, current.Difficulty).State ==
                                              PveObjectiveState::Satisfied;
                               });
    if (source == recovery->Members.end())
        return std::nullopt;
    PveRdfCompletionObservation result;
    result.Owner = recovery->Owner;
    result.Destination = arrival.Destination;
    result.Leader = proposal.LeaderGuid;
    result.Category = proposal.Random->Category.CategoryId;
    result.ContentSource = *source;
    result.ObservationPermit = std::move(permit);
    for (std::size_t index = 0; index < result.Owner.Members.size(); ++index)
    {
        auto const& member = result.Owner.Members[index];
        auto state = CapturePveNativeLfgState(member.Actor);
        auto notification = PveLfgRewardStore::Instance().Read(result.Owner, member.Actor, MonotonicNow());
        if (!state)
            return std::nullopt;
        result.Native[index] = std::move(*state);
        result.Notifications[index] = std::move(notification);
    }
    result.ObservedAt = MonotonicNow();
    if (!result.IsConsistent(result.ObservedAt))
        return std::nullopt;
    return result;
}
}  // namespace PlayerbotPve
