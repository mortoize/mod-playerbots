/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_RUN_CONTROLLER_FIXTURE_H
#define PLAYERBOTS_PVE_RUN_CONTROLLER_FIXTURE_H

#include "PveRunController.h"

namespace PlayerbotPve::Testing
{
inline PveId Id(std::uint8_t value)
{
    PveId result;
    result.Bytes.back() = value;
    return result;
}

inline PveRunProposal Proposal(PveReserveRequest request)
{
    PveRunProposal proposal;
    proposal.Reservation = std::move(request);
    proposal.ProfileId = 574;
    proposal.LeaderGuid = proposal.Reservation.Participants.front().Guid;
    proposal.CreateOperation = Id(220);
    proposal.Policy = std::make_shared<std::atomic<bool>>(true);
    proposal.Composition.State = Readiness::Ready;
    for (auto const& member : proposal.Reservation.Participants)
    {
        PveReadinessSnapshot snapshot;
        snapshot.Ticket = {{member.Guid, member.SessionEpoch, member.AiEpoch, false}, {574, 1, {}, {}}, 1, 1, 1000};
        snapshot.AiControlEpoch = member.ControlEpoch;
        snapshot.AiSpatialEpoch = 1;
        snapshot.Authority = std::make_shared<std::atomic<bool>>(true);
        proposal.Actors.push_back(snapshot);
        auto role = member.Role == PveMemberRole::Tank     ? Role::Tank
                    : member.Role == PveMemberRole::Healer ? Role::Healer
                                                           : Role::Damage;
        auto slot = static_cast<std::uint16_t>(proposal.Roles.size() + 1);
        proposal.Roles.push_back({slot, role, {}, member.Subgroup});
        proposal.Composition.Assignments.push_back({slot, member.Guid, 0, role, false});
    }
    return proposal;
}

inline PveRunProposal Proposal()
{
    PveReserveRequest request;
    request.Run.Control = {42, Id(1), Id(99), 1, 1};
    request.Run.Profile = "utgarde-keep-normal";
    request.Run.ProfileVersion = 1;
    request.Run.Map = 574;
    request.Event.Operation = Id(11);
    request.Event.Step = "reserve";
    for (std::uint64_t guid = 1; guid <= 5; ++guid)
    {
        PveLeaseParticipant member;
        member.Guid = guid;
        member.SessionEpoch = member.AiEpoch = member.ControlEpoch = 1;
        member.Role = guid == 1 ? PveMemberRole::Tank : guid == 2 ? PveMemberRole::Healer : PveMemberRole::Damage;
        request.Participants.push_back(member);
    }
    return Proposal(std::move(request));
}

inline PveRunProposal RandomProposal(PveReserveRequest request)
{
    auto proposal = Proposal(std::move(request));
    proposal.ProfileId = 261;
    proposal.Reservation.Run.Map = 0;
    proposal.Reservation.Run.Profile = "rdf-random-normal";
    proposal.Random = PveRdfPlan{{261, 0, {{136, 574, 1, 0, Readiness::Ready}, {137, 576, 1, 0, Readiness::Ready}}},
                                 {{574, 1, 0, Readiness::Ready}, {576, 1, 0, Readiness::Ready}}};
    for (auto& sample : proposal.Actors)
        sample.Ticket.Query.ProfileId = proposal.ProfileId;
    for (auto map : {574u, 576u})
    {
        PveNativeBindingSnapshot binding;
        binding.Map = map;
        binding.Leader = proposal.LeaderGuid;
        for (auto const& member : proposal.Reservation.Participants)
            binding.Members.push_back({member.Guid, member.SessionEpoch});
        proposal.FormationBindings.push_back(std::move(binding));
    }
    proposal.Reservation.Event.Detail = PveNativeBindingFingerprint(proposal.FormationBindings).value();
    proposal.GroupOperations = PlanPveGroupAssembly(proposal);
    std::uint8_t id = 100;
    for (auto& operation : proposal.GroupOperations)
        operation.Id = Id(id++);
    return proposal;
}

class PveRunNativeProbe : public PveRunNativeApi
{
public:
    bool Allowed = true;
    bool NativeUnknown = false;
    bool Observed = true;
    std::uint32_t Validations = 0;
    std::uint32_t Creations = 0;
    std::uint32_t AdmissionChecks = 0;
    std::optional<bool> AdmissionReady;
    std::uint64_t Group = 555;
    std::function<void()> OnCreate;
    std::function<void(PveGroupOperation const&)> OnOperation;
    std::vector<PveRdfOperation> RdfApplied;
    std::function<void(PveRdfOperation const&)> OnRdfOperation;
    std::function<void()> OnRdfPlan;
    bool RdfAllowed = true;
    std::vector<PveGroupOperation> Applied;
    std::set<PveId> ObservedOperations;

    std::shared_ptr<PveWritePermit> ValidateRdf(PveRunProposal const& proposal, std::uint64_t group,
                                                PveAuthorityWitness const& run, std::uint64_t now, bool) override
    {
        return RdfAllowed ? Validate(proposal, group, run, now) : nullptr;
    }
    std::optional<PveRdfOperation> PlanRdfOperation(PveRunProposal const& proposal, std::uint64_t, bool, bool,
                                                    std::uint64_t now) override
    {
        if (OnRdfPlan)
            OnRdfPlan();
        PveRdfOperation operation;
        operation.Actor = proposal.LeaderGuid;
        operation.PlannedAt = now;
        if (RdfApplied.empty())
            operation.Kind = PveRdfOperationKind::JoinQueue;
        else if (RdfApplied.size() < 5)
        {
            operation.Kind = PveRdfOperationKind::AnswerRole;
            operation.Actor = proposal.Reservation.Participants[RdfApplied.size()].Guid;
        }
        else
            operation.Kind = PveRdfOperationKind::ConfirmQueue;
        return operation;
    }
    PveRdfNativeResult ApplyRdfOperation(PveRunProposal const&, PveRdfOperation const& operation, std::uint64_t,
                                         PveAuthorityWitness const&, std::uint64_t) override
    {
        RdfApplied.push_back(operation);
        if (OnRdfOperation)
            OnRdfOperation(operation);
        return {!NativeUnknown, RdfApplied.size() >= 5};
    }

    std::optional<bool> CanTravel(PveRunProposal const&, std::uint64_t, PveAuthorityWitness const&,
                                  std::uint64_t) override
    {
        ++AdmissionChecks;
        return AdmissionReady;
    }

    std::shared_ptr<PveWritePermit> Validate(PveRunProposal const& proposal, std::uint64_t,
                                             PveAuthorityWitness const& run, std::uint64_t) override
    {
        ++Validations;
        if (!Allowed)
            return {};
        std::vector<PveAuthorityWitness> witnesses{run, proposal.Policy};
        for (auto const& actor : proposal.Actors)
            witnesses.push_back(actor.Authority);
        return PveWritePermit::ForWitnesses(std::move(witnesses));
    }

    std::optional<std::uint64_t> CreateGroup(PveRunProposal const&) override
    {
        ++Creations;
        if (OnCreate)
            OnCreate();
        return NativeUnknown ? std::nullopt : std::optional(Group);
    }

    bool ObserveGroup(PveRunProposal const&, std::uint64_t value) override { return Observed && value == Group; }
    std::optional<std::uint64_t> ApplyGroupOperation(PveRunProposal const& proposal, PveGroupOperation const& operation,
                                                     std::uint64_t) override
    {
        Applied.push_back(operation);
        if (OnOperation)
            OnOperation(operation);
        auto result = operation.Kind == PveGroupOperationKind::CreateGroup ? CreateGroup(proposal)
                      : NativeUnknown                                      ? std::nullopt
                                                                           : std::optional(Group);
        if (result)
            ObservedOperations.insert(operation.Id);
        return result;
    }
    bool ObserveGroupOperation(PveRunProposal const& proposal, PveGroupOperation const& operation,
                               std::uint64_t value) override
    {
        return operation.Kind == PveGroupOperationKind::CreateGroup
                   ? ObserveGroup(proposal, value)
                   : Observed && value == Group && ObservedOperations.contains(operation.Id);
    }
};
}  // namespace PlayerbotPve::Testing

#endif
