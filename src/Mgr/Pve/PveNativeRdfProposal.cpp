/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <algorithm>
#include <set>

#include "Group.h"
#include "GroupMgr.h"
#include "LFGMgr.h"
#include "ObjectAccessor.h"
#include "Opcodes.h"
#include "Player.h"
#include "PveNativeCleanupPersistence.h"
#include "PveNativeLfgState.h"
#include "PveNativeRunBridge.h"
#include "WorldPacket.h"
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

bool SameAnswerBinding(PveLfgProposalReceipt const& current, PveLfgProposalReceipt const& recorded)
{
    return current.Actor == recorded.Actor && current.Id == recorded.Id && current.GroupGuid == recorded.GroupGuid &&
           current.ControlEpoch == recorded.ControlEpoch && current.SpatialEpoch == recorded.SpatialEpoch &&
           current.RosterRevision == recorded.RosterRevision && current.DungeonEntry == recorded.DungeonEntry &&
           current.Role == recorded.Role && current.SameGroupMembers == 5 && recorded.SameGroupMembers == 5;
}

std::optional<std::vector<PveLfgProposalReceipt>> Sources(PveRunProposal const& proposal, std::uint64_t group,
                                                          std::span<PveLfgProposalReceipt const> committed)
{
    if (!proposal.Random || proposal.Raid || !group || proposal.Reservation.Participants.size() != 5 ||
        committed.size() > 4 || !ValidPveFormationBaseline(proposal))
        return std::nullopt;
    std::set<std::uint64_t> expected;
    for (auto const& member : proposal.Reservation.Participants)
        if (member.ControllerGuid || !expected.insert(member.Guid).second ||
            !SharedPveActorClaims()->Owns(proposal.Reservation.Run.Control, member.Guid))
            return std::nullopt;
    std::set<std::uint64_t> known;
    std::uint32_t id = 0;
    for (auto const& answer : committed)
    {
        if (!answer.Actor.IsValid() || answer.Actor.Human || !answer.Id || !answer.Generation || !answer.Answered ||
            !answer.Accepted || !expected.contains(answer.Actor.Guid) || !known.insert(answer.Actor.Guid).second ||
            (id && id != answer.Id))
            return std::nullopt;
        id = answer.Id;
    }
    std::vector<PveLfgProposalReceipt> result;
    for (auto const& member : proposal.Reservation.Participants)
    {
        auto current = CapturePveNativeLfgState(Actor(member));
        auto source = id ? ReadPveLfgProposalStatus(Actor(member), id, MonotonicNow())
                         : ReadLatestPveLfgProposal(Actor(member), MonotonicNow());
        if (!current || !source || current->GroupGuid != group || current->LeaderGuid != proposal.LeaderGuid ||
            current->NativeLfgGroup || current->BackendLfgGroup || current->Members.size() != 5 ||
            std::set<std::uint64_t>(current->Members.begin(), current->Members.end()) != expected ||
            current->PlayerState != lfg::LFG_STATE_PROPOSAL || current->GroupState != lfg::LFG_STATE_PROPOSAL ||
            current->Teleporting || source->GroupGuid != group || source->SameGroupMembers != 5 ||
            source->State != lfg::LFG_PROPOSAL_INITIATING || (id && id != source->Id) ||
            source->ControlEpoch != member.ControlEpoch || current->ControlEpoch != member.ControlEpoch ||
            source->SpatialEpoch != current->SpatialEpoch || source->RosterRevision != current->RosterRevision ||
            (source->Role & ~lfg::PLAYER_ROLE_LEADER) != NativeRole(member.Role))
            return std::nullopt;
        id = source->Id;
        auto recorded = std::find_if(committed.begin(), committed.end(),
                                     [&](auto const& value) { return value.Actor == Actor(member); });
        if (source->Answered)
        {
            if (!source->Accepted || recorded == committed.end() || source->Generation < recorded->Generation ||
                !SameAnswerBinding(*source, *recorded))
                return std::nullopt;
        }
        else if (known.contains(member.Guid))
            return std::nullopt;
        result.push_back(*source);
    }
    return result;
}
}  // namespace

std::optional<PveRdfOperation> PveNativeRunBridge::PlanRdfProposal(PveRunProposal const& proposal, std::uint64_t group,
                                                                   std::span<PveLfgProposalReceipt const> committed,
                                                                   std::uint64_t now)
{
    if (!now)
        return std::nullopt;
    auto sources = Sources(proposal, group, committed);
    if (!sources)
        return std::nullopt;
    auto pending = std::find_if(sources->begin(), sources->end(), [](auto const& source) { return !source.Answered; });
    if (pending == sources->end())
        return std::nullopt;
    PveRdfOperation operation;
    operation.Kind = PveRdfOperationKind::AnswerProposal;
    operation.Actor = pending->Actor.Guid;
    operation.Role = static_cast<std::uint8_t>(pending->Role & ~lfg::PLAYER_ROLE_LEADER);
    operation.PlannedAt = now;
    operation.ProposalSource = *pending;
    operation.CommittedAnswers.assign(committed.begin(), committed.end());
    return operation;
}

PveRdfNativeResult PveNativeRunBridge::ApplyRdfProposalOperation(PveRunProposal const& proposal,
                                                                 PveRdfOperation const& operation, std::uint64_t group,
                                                                 PveAuthorityWitness const& run, std::uint64_t now)
{
    if (!operation.ProposalSource || operation.ProposalSource->Actor.Guid != operation.Actor ||
        operation.Kind != PveRdfOperationKind::AnswerProposal)
        return {};
    auto permit = ValidateRdf(proposal, group, run, now, true);
    auto sources = Sources(proposal, group, operation.CommittedAnswers);
    if (!permit || !permit->IsValid() || !sources ||
        !IsCurrentPveLfgProposal(*operation.ProposalSource, MonotonicNow()))
        return {};
    auto own = std::find_if(sources->begin(), sources->end(),
                            [&](auto const& source) { return source.Actor == operation.ProposalSource->Actor; });
    if (own == sources->end() || own->Answered || own->Generation != operation.ProposalSource->Generation ||
        !SameAnswerBinding(*own, *operation.ProposalSource))
        return {};
    auto* player = ObjectAccessor::FindConnectedPlayer(ObjectGuid(operation.Actor));
    if (!player || !player->GetSession())
        return {};
    bool last =
        std::count_if(sources->begin(), sources->end(), [](auto const& source) { return !source.Answered; }) == 1;
    WorldPacket packet(CMSG_LFG_PROPOSAL_RESULT);
    packet << own->Id << true;
    player->GetSession()->HandleLfgProposalResultOpcode(packet);
    if (!ObservePveLfgProposalAnswer(*own, true, MonotonicNow()))
        return {};
    PveRdfNativeResult result;
    result.ProposalAnswer = ReadPveLfgProposalStatus(own->Actor, own->Id, MonotonicNow());
    if (!result.ProposalAnswer || !result.ProposalAnswer->Answered || !result.ProposalAnswer->Accepted)
        return {};
    if (last)
    {
        result.Handoff = ObserveOwnedPveRdfHandoff(proposal, operation.Id, own->Id, group);
        if (!result.Handoff)
            return {};
    }
    result.Acknowledged = true;
    return result;
}

std::shared_ptr<PveWritePermit> PveNativeRunBridge::ValidateRdfTransit(PveRunProposal const& proposal,
                                                                       PveRdfHandoff const& handoff,
                                                                       PveAuthorityWitness const& run)
{
    return ValidateOwnedPveRdfTransit(proposal, handoff, run);
}

std::optional<PveRdfCompletionObservation> PveNativeRunBridge::ObserveRdfCompletion(PveRunProposal const& proposal,
                                                                                    PveRdfArrival const& arrival,
                                                                                    PveRunRecord const& current,
                                                                                    PveAuthorityWitness const& run)
{
    return ObserveOwnedPveRdfCompletion(proposal, arrival, current, run);
}

std::optional<bool> PveNativeRunBridge::ObserveRdfGameplayActive(PveRdfArrival const& arrival)
{
    if (!arrival.Control.IsValid() || !arrival.GroupAuthority ||
        !arrival.GroupAuthority->load(std::memory_order_acquire))
        return std::nullopt;
    ObjectGuid guid(arrival.Group);
    auto* group = guid.IsGroup() ? sGroupMgr->GetGroupByGUID(guid.GetCounter()) : nullptr;
    if (!group || !group->isLFGGroup())
        return std::nullopt;
    // The caller independently revalidated the complete owned cohort. World state cannot
    // change between these owner-thread calls. This fact never grants independent authority.
    auto state = sLFGMgr->GetState(guid);
    if (state == lfg::LFG_STATE_DUNGEON)
        return true;
    if (state == lfg::LFG_STATE_FINISHED_DUNGEON)
        return false;
    return std::nullopt;
}

std::optional<PveNativeEntrance> PveNativeRunBridge::ObserveRdfEntrance(PveNativeLfgDestination const& destination)
{
    return CapturePveNativeEntrance(destination);
}

std::optional<PveRdfArrival> PveNativeRunBridge::ObserveRdfArrival(PveRunProposal const& proposal,
                                                                   PveRdfHandoff const& handoff,
                                                                   PveAuthorityWitness const& run,
                                                                   PveDestinationResolution const* resolution)
{
    return ObserveOwnedPveRdfArrival(proposal, handoff, run, resolution);
}
std::optional<PveDestinationResolution> PveNativeRunBridge::ResolveRdfDestination(PveRunProposal const& proposal,
                                                                                  PveRdfHandoff const& handoff,
                                                                                  PveAuthorityWitness const& run)
{
    return ResolveOwnedPveRdfDestination(proposal, handoff, run);
}

std::shared_ptr<PveWritePermit> PveNativeRunBridge::ValidateRdfInstanceOwnership(PveRunProposal const& proposal,
                                                                                 PveRdfArrival const& arrival,
                                                                                 PveAuthorityWitness const& run)
{
    return ValidateOwnedPveRdfInstanceOwnership(proposal, arrival, run);
}
std::optional<PveRdfReturnOperation> PveNativeRunBridge::PlanRdfReturn(PveRunProposal const& proposal,
                                                                       PveRdfArrival const& arrival,
                                                                       PveRunRecord const& current,
                                                                       PveAuthorityWitness const& run,
                                                                       std::span<PveActorIdentity const> returned)
{
    return PlanOwnedPveRdfReturn(proposal, arrival, current, run, returned);
}

PveRdfReturnDispatch PveNativeRunBridge::DispatchRdfReturn(PveRunProposal const& proposal, PveRdfArrival const& arrival,
                                                           PveRunRecord const& current,
                                                           PveRdfReturnOperation const& operation)
{
    return DispatchOwnedPveRdfReturn(proposal, arrival, current, operation);
}

std::optional<bool> PveNativeRunBridge::ObserveRdfReturn(PveRunProposal const& proposal, PveRdfArrival const& arrival,
                                                         PveRunRecord const& current,
                                                         PveRdfReturnOperation const& operation)
{
    return ObserveOwnedPveRdfReturn(proposal, arrival, current, operation);
}
bool PveNativeRunBridge::CanCleanupRdf(PveRunProposal const& proposal, PveRdfArrival const& arrival,
                                       PveRunRecord const& current, PveAuthorityWitness const& run,
                                       std::span<PveActorIdentity const> returned)
{
    return ObserveCleanupDatabaseBefore(proposal, arrival, current, run, returned).has_value();
}

std::optional<PveNativeGroupPersistenceSnapshot> PveNativeRunBridge::ObserveCleanupDatabaseBefore(
    PveRunProposal const& proposal, PveRdfArrival const& arrival, PveRunRecord const& current,
    PveAuthorityWitness const& run, std::span<PveActorIdentity const> returned)
{
    if (!CanCleanupOwnedPveRdfGroup(proposal, arrival, current, run, returned))
        return std::nullopt;
    auto owner = PveRunOwnershipStore::Instance().Read(current.GroupGuid, returned.front(), MonotonicNow());
    if (!owner || owner->Control != current.Control || owner->DatabaseRevision != current.Revision)
        return std::nullopt;
    return Persistence().Before(*owner, proposal.LeaderGuid, arrival.Destination.Id);
}

bool PveNativeRunBridge::CleanupRdf(PveRunProposal const& proposal, PveRdfArrival const& arrival,
                                    PveRunRecord const& current, PveAuthorityWitness const& run,
                                    std::span<PveActorIdentity const> returned, PveId const& operation)
{
    if (!operation.IsValid() || !CanCleanupRdf(proposal, arrival, current, run, returned))
        return false;
    if (!CleanupOwnedPveRdfGroup(proposal, arrival, current, run, returned))
        return false;
    // This original native call was entered. Never return a pre-call rejection or replay it.
    Persistence().Dispatched(current.Control, current.GroupGuid, operation);
    return true;
}
}  // namespace PlayerbotPve
