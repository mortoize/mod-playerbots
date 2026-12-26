/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveRdfHandoff.h"

#include <algorithm>
#include <limits>
#include <set>

#include "Group.h"
#include "GroupMgr.h"
#include "GroupRosterRuntime.h"
#include "GroupRosterStore.h"
#include "LFGMgr.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAccess.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "PveContent.h"
#include "PveContentCatalog.h"
#include "PveRunController.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
PveActorIdentity Actor(PveLeaseParticipant const& member)
{
    return {member.Guid, member.SessionEpoch, member.AiEpoch, false};
}

std::uint8_t NativeRole(PveMemberRole role)
{
    switch (role)
    {
        case PveMemberRole::Tank:
            return lfg::PLAYER_ROLE_TANK;
        case PveMemberRole::Healer:
            return lfg::PLAYER_ROLE_HEALER;
        case PveMemberRole::Damage:
            return lfg::PLAYER_ROLE_DAMAGE;
        default:
            return lfg::PLAYER_ROLE_NONE;
    }
}

bool SameDestination(PveNativeLfgDestination const& left, PveNativeLfgDestination const& right)
{
    return left.Id == right.Id && left.Map == right.Map && left.Difficulty == right.Difficulty;
}

bool DestinationInPlan(PveRunProposal const& proposal, PveNativeLfgDestination const& destination)
{
    return proposal.Random && !proposal.Raid && destination.Id && destination.Map &&
           std::any_of(proposal.Random->Category.Slots.begin(), proposal.Random->Category.Slots.end(),
                       [&](auto const& slot)
                       {
                           return slot.DungeonId == destination.Id && slot.MapId == destination.Map &&
                                  slot.Difficulty == destination.Difficulty;
                       });
}

bool ExactCohort(PveRunProposal const& proposal, PveNativeLfgSnapshot const& value, std::uint64_t group,
                 bool allowFinished = false)
{
    auto ownedState = [allowFinished](auto state)
    { return state == lfg::LFG_STATE_DUNGEON || (allowFinished && state == lfg::LFG_STATE_FINISHED_DUNGEON); };
    if (proposal.Reservation.Participants.size() != 5 || value.GroupGuid != group || value.Members.size() != 5 ||
        value.LeaderGuid != proposal.LeaderGuid || !value.NativeLfgGroup || !value.BackendLfgGroup ||
        !ownedState(value.PlayerState) || !ownedState(value.GroupState))
        return false;
    std::set<std::uint64_t> expected;
    for (auto const& member : proposal.Reservation.Participants)
        expected.insert(member.Guid);
    return expected.size() == 5 && std::set<std::uint64_t>(value.Members.begin(), value.Members.end()) == expected;
}
}  // namespace

std::optional<PveRdfHandoff> ObserveOwnedPveRdfHandoff(PveRunProposal const& proposal, PveId const& operation,
                                                       std::uint32_t nativeProposal, std::uint64_t group)
{
    if (!proposal.Random || proposal.Raid || !operation.IsValid() || !nativeProposal || !group ||
        !proposal.Reservation.Run.Control.IsValid() || proposal.Actors.size() != 5)
        return std::nullopt;
    PveRdfHandoff handoff;
    handoff.Control = proposal.Reservation.Run.Control;
    handoff.Operation = operation;
    handoff.Group = group;
    handoff.Proposal = nativeProposal;
    for (auto const& member : proposal.Reservation.Participants)
    {
        if (member.ControllerGuid || !SharedPveActorClaims()->Owns(handoff.Control, member.Guid))
            return std::nullopt;
        auto current = CapturePveNativeLfgState(Actor(member));
        auto status = ReadPveLfgProposalStatus(Actor(member), nativeProposal, MonotonicNow());
        if (!current || !status || !ExactCohort(proposal, *current, group) || !current->Destination ||
            !DestinationInPlan(proposal, *current->Destination) || current->ControlEpoch != member.ControlEpoch ||
            status->GroupGuid != group || status->SameGroupMembers != 5 || !status->Answered || !status->Accepted ||
            status->State != lfg::LFG_PROPOSAL_SUCCESS || status->ControlEpoch != member.ControlEpoch ||
            (status->Role & ~lfg::PLAYER_ROLE_LEADER) != NativeRole(member.Role))
            return std::nullopt;
        if (handoff.Answers.empty())
            handoff.Destination = *current->Destination;
        else if (!SameDestination(handoff.Destination, *current->Destination))
            return std::nullopt;
        handoff.Answers.push_back(std::move(*status));
    }
    ObjectGuid guid(group);
    auto* native = guid.IsGroup() ? sGroupMgr->GetGroupByGUID(guid.GetCounter()) : nullptr;
    if (!native || !PublishWorldGroupRoster(native, MonotonicNow()))
        return std::nullopt;
    auto roster = GroupRosterStore::Instance().Snapshot(group, MonotonicNow());
    if (!roster || !roster->Authority || roster->Members.size() != 5)
        return std::nullopt;
    handoff.RosterRevision = roster->Revision;
    handoff.GroupAuthority = roster->Authority;
    handoff.ObservedAt = MonotonicNow();
    return handoff;
}

std::shared_ptr<PveWritePermit> ValidateOwnedPveRdfTransit(PveRunProposal const& proposal, PveRdfHandoff const& handoff,
                                                           PveAuthorityWitness const& run)
{
    auto now = MonotonicNow();
    constexpr Milliseconds maximumTransit = 30000;
    if (handoff.Control != proposal.Reservation.Run.Control || !handoff.Operation.IsValid() || !handoff.Proposal ||
        !handoff.Group || handoff.Answers.size() != 5 || !handoff.ObservedAt || now < handoff.ObservedAt ||
        now - handoff.ObservedAt > maximumTransit || !DestinationInPlan(proposal, handoff.Destination) || !run ||
        !proposal.Policy || proposal.Actors.size() != 5 || !handoff.GroupAuthority ||
        !handoff.GroupAuthority->load(std::memory_order_acquire))
        return {};
    ObjectGuid guid(handoff.Group);
    auto* native = guid.IsGroup() ? sGroupMgr->GetGroupByGUID(guid.GetCounter()) : nullptr;
    if (!native || !PublishWorldGroupRoster(native, MonotonicNow()))
        return {};
    auto roster = GroupRosterStore::Instance().Snapshot(handoff.Group, MonotonicNow());
    if (!roster || roster->Revision != handoff.RosterRevision || roster->Authority != handoff.GroupAuthority)
        return {};
    std::vector<PveAuthorityWitness> witnesses{run, proposal.Policy, handoff.GroupAuthority};
    std::set<std::uint64_t> unique;
    for (auto const& member : proposal.Reservation.Participants)
    {
        auto before = std::find_if(proposal.Actors.begin(), proposal.Actors.end(),
                                   [&](auto const& value) { return value.Ticket.Actor == Actor(member); });
        auto answer = std::find_if(handoff.Answers.begin(), handoff.Answers.end(),
                                   [&](auto const& value) { return value.Actor == Actor(member); });
        auto source = ReadPveLfgProposalStatus(Actor(member), handoff.Proposal, MonotonicNow());
        auto current = CapturePveNativeLfgState(Actor(member));
        auto* player = ObjectAccessor::FindConnectedPlayer(ObjectGuid(member.Guid));
        auto* ai = player ? sPlayerbotsMgr.GetLifecycleAI(player) : nullptr;
        if (member.ControllerGuid || !unique.insert(member.Guid).second || before == proposal.Actors.end() ||
            answer == handoff.Answers.end() || !source || source->Generation != answer->Generation ||
            source->GroupGuid != handoff.Group || source->Id != handoff.Proposal || source->SameGroupMembers != 5 ||
            !source->Answered || !source->Accepted || source->State != lfg::LFG_PROPOSAL_SUCCESS ||
            source->ControlEpoch != member.ControlEpoch ||
            (source->Role & ~lfg::PLAYER_ROLE_LEADER) != NativeRole(member.Role) ||
            answer->GroupGuid != source->GroupGuid || answer->Id != source->Id ||
            answer->ControlEpoch != source->ControlEpoch || answer->SameGroupMembers != 5 || !answer->Answered ||
            !answer->Accepted || answer->State != lfg::LFG_PROPOSAL_SUCCESS || answer->Role != source->Role ||
            !before->ControlAuthority || !before->ControlAuthority->load(std::memory_order_acquire) ||
            !SharedPveActorClaims()->Owns(handoff.Control, member.Guid) || !current ||
            !ExactCohort(proposal, *current, handoff.Group) || !current->Destination ||
            !SameDestination(*current->Destination, handoff.Destination) ||
            current->ControlEpoch != member.ControlEpoch || !player || !ai || ai->GetMaster() ||
            player->GetSession()->IsLoggingOut() || !PlayerbotAccess::CanUse(player) ||
            PlayerbotAdmin::IsBlocked(player->GetGUID()) || PlayerbotAdmin::IsHeld(player->GetGUID()) ||
            PlayerbotAdmin::IsSaving(player->GetGUID()) || ai->GetSupportState().IsPaused() ||
            (current->Roles & ~lfg::PLAYER_ROLE_LEADER) != NativeRole(member.Role))
            return {};
        if (current->Teleporting &&
            (!player->IsBeingTeleportedFar() || player->GetTeleportDest().GetMapId() != handoff.Destination.Map))
            return {};
        // A failed native teleport can leave an actor at its exact old map/instance. That is not arrival
        // and grants no retry permission here; a new leased/durable native teleport operation is required.
        if (!current->Teleporting && current->Map != handoff.Destination.Map &&
            (current->Map != before->MapId || current->Instance != before->InstanceId))
            return {};
        witnesses.push_back(before->ControlAuthority);
    }
    return PveWritePermit::ForWitnesses(std::move(witnesses));
}

std::optional<PveRdfArrival> ObserveOwnedPveRdfArrival(PveRunProposal const& proposal, PveRdfHandoff const& handoff,
                                                       PveAuthorityWitness const& run,
                                                       PveDestinationResolution const* resolution)
{
    auto permit = ValidateOwnedPveRdfTransit(proposal, handoff, run);
    if (!permit || !permit->IsValid())
        return std::nullopt;
    if (resolution && (resolution->Dungeon != handoff.Destination.Id || resolution->Map != handoff.Destination.Map ||
                       resolution->Difficulty != handoff.Destination.Difficulty || !resolution->ProfileVersion))
        return std::nullopt;
    auto queryFor = [resolution](PveReadinessSnapshot const& before)
    {
        auto query = before.Ticket.Query;
        if (resolution)
        {
            query.ProfileId = resolution->Map;
            query.ProfileVersion = resolution->ProfileVersion;
        }
        return query;
    };
    PveRdfArrival arrival;
    arrival.Control = handoff.Control;
    arrival.Group = handoff.Group;
    arrival.Destination = handoff.Destination;
    arrival.GroupAuthority = handoff.GroupAuthority;
    std::vector<std::uint64_t> members;
    auto& store = PveReadinessStore::Instance();
    // Demand every actor in the same pass; one missing sample must not serialize five sampling intervals.
    for (auto const& before : proposal.Actors)
        store.Request(before.Ticket.Actor, queryFor(before), MonotonicNow());
    for (auto const& member : proposal.Reservation.Participants)
    {
        auto before = std::find_if(proposal.Actors.begin(), proposal.Actors.end(),
                                   [&](auto const& value) { return value.Ticket.Actor == Actor(member); });
        if (before == proposal.Actors.end())
            return std::nullopt;
        auto current = CapturePveNativeLfgState(Actor(member));
        if (!current || !current->Instance || (arrival.Instance && current->Instance != arrival.Instance))
            return std::nullopt;
        PveNativeLfgArrivalExpectation expected{Actor(member), handoff.Group, handoff.Destination, current->Instance};
        if (!MatchesPveNativeLfgArrival(*current, expected, MonotonicNow()))
            return std::nullopt;
        auto query = queryFor(*before);
        auto generation = store.Request(Actor(member), query, MonotonicNow());
        auto fresh = store.Read(Actor(member), generation, MonotonicNow());
        if (!fresh || fresh->Ticket.Query != query || fresh->GroupGuid != handoff.Group ||
            fresh->Ticket.SampledAt < handoff.ObservedAt || fresh->Ticket.Generation == before->Ticket.Generation ||
            fresh->MapId != handoff.Destination.Map || fresh->InstanceId != current->Instance ||
            fresh->Difficulty != handoff.Destination.Difficulty || fresh->AiControlEpoch != member.ControlEpoch ||
            fresh->AiSpatialEpoch != current->SpatialEpoch || fresh->ControllerGuid || !fresh->Authority ||
            !fresh->Authority->load(std::memory_order_acquire) || fresh->ControlAuthority != before->ControlAuthority)
            return std::nullopt;
        arrival.Instance = current->Instance;
        members.push_back(member.Guid);
        arrival.Actors.push_back(std::move(*fresh));
    }
    auto binding =
        CapturePveNativeBindings(handoff.Destination.Map, handoff.Destination.Difficulty, proposal.LeaderGuid, members);
    auto original = std::find_if(proposal.FormationBindings.begin(), proposal.FormationBindings.end(),
                                 [&](auto const& value) { return value.Map == handoff.Destination.Map; });
    if (!binding || original == proposal.FormationBindings.end() || binding->DestinationInstance != arrival.Instance ||
        binding->Members.size() != 5 || binding->Leader != proposal.LeaderGuid ||
        binding->RequestedDifficulty != handoff.Destination.Difficulty ||
        (original->DestinationInstance && original->DestinationInstance != arrival.Instance))
        return std::nullopt;
    for (auto const& member : proposal.Reservation.Participants)
    {
        auto initial = std::find_if(original->Members.begin(), original->Members.end(),
                                    [&](auto const& value) { return value.Guid == member.Guid; });
        auto fresh = std::find_if(binding->Members.begin(), binding->Members.end(),
                                  [&](auto const& value) { return value.Guid == member.Guid; });
        if (initial == original->Members.end() || fresh == binding->Members.end() ||
            initial->SessionEpoch != member.SessionEpoch || fresh->SessionEpoch != member.SessionEpoch ||
            fresh->Instance != arrival.Instance ||
            (initial->Instance && (initial->Instance != fresh->Instance || initial->Permanent != fresh->Permanent ||
                                   initial->Extended != fresh->Extended || initial->ResetAt != fresh->ResetAt)))
            return std::nullopt;
    }
    arrival.Binding = std::move(*binding);
    auto currentPermit = ValidateOwnedPveRdfTransit(proposal, handoff, run);
    if (!currentPermit || !currentPermit->IsValid() || !permit->IsValid())
        return std::nullopt;
    std::vector<PveAuthorityWitness> witnesses{run, proposal.Policy, handoff.GroupAuthority};
    for (auto const& actor : arrival.Actors)
    {
        witnesses.push_back(actor.Authority);
        witnesses.push_back(actor.ControlAuthority);
    }
    arrival.ObservationPermit = PveWritePermit::ForWitnesses(std::move(witnesses));
    if (!arrival.ObservationPermit || !arrival.ObservationPermit->IsValid())
        return std::nullopt;
    return arrival;
}
std::optional<PveDestinationResolution> ResolveOwnedPveRdfDestination(PveRunProposal const& proposal,
                                                                      PveRdfHandoff const& handoff,
                                                                      PveAuthorityWitness const& run)
{
    auto permit = ValidateOwnedPveRdfTransit(proposal, handoff, run);
    if (handoff.Destination.Difficulty > 1)
        return std::nullopt;
    auto const* profile = FindPveContentProfile(handoff.Destination.Map);
    if (!permit || !permit->IsValid() || !IsPveContentCoreCurrent() || !profile || profile->Raid || !profile->Version ||
        !(profile->DifficultyMask & (1u << handoff.Destination.Difficulty)) ||
        handoff.Destination.Map > std::numeric_limits<std::uint16_t>::max())
        return std::nullopt;
    auto slot = std::find_if(proposal.Random->Category.Slots.begin(), proposal.Random->Category.Slots.end(),
                             [&](auto const& value) { return value.DungeonId == handoff.Destination.Id; });
    if (slot == proposal.Random->Category.Slots.end() || slot->ProfileVersion != profile->Version)
        return std::nullopt;
    return PveDestinationResolution{handoff.Destination.Id, static_cast<std::uint16_t>(handoff.Destination.Map),
                                    handoff.Destination.Difficulty, std::string(profile->Code), profile->Version};
}

std::shared_ptr<PveWritePermit> ValidateOwnedPveRdfInstanceOwnership(PveRunProposal const& proposal,
                                                                     PveRdfArrival const& arrival,
                                                                     PveAuthorityWitness const& run)
{
    if (arrival.Control != proposal.Reservation.Run.Control || !arrival.Instance || !arrival.Group ||
        arrival.Actors.size() != 5 || !arrival.GroupAuthority ||
        !arrival.GroupAuthority->load(std::memory_order_acquire) || !DestinationInPlan(proposal, arrival.Destination) ||
        !run || !proposal.Policy)
        return {};
    ObjectGuid guid(arrival.Group);
    auto* native = guid.IsGroup() ? sGroupMgr->GetGroupByGUID(guid.GetCounter()) : nullptr;
    if (!native || !PublishWorldGroupRoster(native, MonotonicNow()))
        return {};
    auto roster = GroupRosterStore::Instance().Snapshot(arrival.Group, MonotonicNow());
    if (!roster || roster->Authority != arrival.GroupAuthority)
        return {};
    std::vector<PveAuthorityWitness> witnesses{run, proposal.Policy, arrival.GroupAuthority};
    std::vector<std::uint64_t> members;
    for (auto const& member : proposal.Reservation.Participants)
    {
        auto captured = std::find_if(arrival.Actors.begin(), arrival.Actors.end(),
                                     [&](auto const& value) { return value.Ticket.Actor == Actor(member); });
        auto initial = std::find_if(proposal.Actors.begin(), proposal.Actors.end(),
                                    [&](auto const& value) { return value.Ticket.Actor == Actor(member); });
        auto current = CapturePveNativeLfgState(Actor(member));
        auto* player = ObjectAccessor::FindConnectedPlayer(ObjectGuid(member.Guid));
        auto* ai = player ? sPlayerbotsMgr.GetLifecycleAI(player) : nullptr;
        if (member.ControllerGuid || initial == proposal.Actors.end() || captured == arrival.Actors.end() ||
            !captured->ControlAuthority || captured->ControlAuthority != initial->ControlAuthority ||
            !captured->ControlAuthority->load(std::memory_order_acquire) ||
            !SharedPveActorClaims()->Owns(arrival.Control, member.Guid) || !current ||
            !ExactCohort(proposal, *current, arrival.Group, true) || !current->Destination ||
            !SameDestination(*current->Destination, arrival.Destination) ||
            current->ControlEpoch != member.ControlEpoch ||
            (current->Roles & ~lfg::PLAYER_ROLE_LEADER) != NativeRole(member.Role) || !player || !ai ||
            ai->GetMaster() || player->GetSession()->IsLoggingOut() || !PlayerbotAccess::CanUse(player) ||
            ai->GetSupportState().IsPaused() || PlayerbotAdmin::IsBlocked(player->GetGUID()) ||
            PlayerbotAdmin::IsHeld(player->GetGUID()) || PlayerbotAdmin::IsSaving(player->GetGUID()))
            return {};
        // Location/readiness is checked separately before every gameplay action. A corpse run or an
        // equipment/resource change does not itself transfer ownership of this exact native instance.
        witnesses.push_back(captured->ControlAuthority);
        members.push_back(member.Guid);
    }
    auto binding =
        CapturePveNativeBindings(arrival.Destination.Map, arrival.Destination.Difficulty, proposal.LeaderGuid, members);
    if (!binding || binding->DestinationInstance != arrival.Instance || binding->Members.size() != 5 ||
        std::any_of(binding->Members.begin(), binding->Members.end(),
                    [&](auto const& member) { return member.Instance != arrival.Instance; }))
        return {};
    return PveWritePermit::ForWitnesses(std::move(witnesses));
}

}  // namespace PlayerbotPve
