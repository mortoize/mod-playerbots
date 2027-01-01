/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveRunController.h"

#include <limits>
#include <set>

#include "DBCEnums.h"
#include "InstanceScript.h"
#include "LFG.h"
#include "Log.h"
#include "PveObjectiveProgress.h"
#include "PveRaidMotion.h"
#include "PveRosterConstraints.h"
#include "PveRunCleanupContext.h"
#include "PveRunMapStore.h"

namespace PlayerbotPve
{
namespace
{
Role AssignedRole(PveMemberRole role)
{
    switch (role)
    {
        case PveMemberRole::Tank:
            return Role::Tank;
        case PveMemberRole::Healer:
            return Role::Healer;
        case PveMemberRole::Damage:
            return Role::Damage;
        case PveMemberRole::Vehicle:
            return Role::Vehicle;
        case PveMemberRole::Controller:
            return Role::Controller;
    }
    return Role::Unknown;
}

char const* IntentStep(PveGroupOperationKind kind)
{
    switch (kind)
    {
        case PveGroupOperationKind::CreateGroup:
            return "create-group";
        case PveGroupOperationKind::ConvertToRaid:
            return "convert-raid";
        case PveGroupOperationKind::JoinMember:
            return "join-member";
        case PveGroupOperationKind::ConfigureMember:
            return "configure-member";
    }
    return "invalid";
}

char const* AckStep(PveGroupOperationKind kind)
{
    switch (kind)
    {
        case PveGroupOperationKind::CreateGroup:
            return "group-created";
        case PveGroupOperationKind::ConvertToRaid:
            return "raid-converted";
        case PveGroupOperationKind::JoinMember:
            return "member-joined";
        case PveGroupOperationKind::ConfigureMember:
            return "member-configured";
    }
    return "invalid";
}
}  // namespace

bool ValidPveFormationBaseline(PveRunProposal const& proposal)
{
    auto const& run = proposal.Reservation.Run;
    std::set<std::uint32_t> targets;
    if (proposal.Random)
    {
        auto const& random = *proposal.Random;
        if (proposal.Raid || run.Map || run.Instance || run.Difficulty != random.Category.Difficulty ||
            proposal.ProfileId != random.Category.CategoryId ||
            EvaluatePveRandomCoverage(random.Category, random.Coverage) != Readiness::Ready)
            return false;
        // Native random MakeNewGroup may unbind progress before entry. A new autonomous random run
        // must never offer an existing save for that path, even when every member shares the same save.
        // Fixed-destination runs can still deliberately preserve their compatible captured binding.
        for (auto const& binding : proposal.FormationBindings)
            if (binding.DestinationInstance || std::any_of(binding.Members.begin(), binding.Members.end(),
                                                           [](auto const& member) { return member.Instance != 0; }))
                return false;
        for (auto const& slot : random.Category.Slots)
            targets.insert(slot.MapId);
    }
    else
        targets.insert(run.Map);

    if (targets.size() != proposal.FormationBindings.size())
        return false;
    for (auto const& expected : proposal.FormationBindings)
        if (!targets.erase(expected.Map) || expected.RequestedDifficulty != run.Difficulty ||
            expected.Leader != proposal.LeaderGuid ||
            expected.Members.size() != proposal.Reservation.Participants.size())
            return false;

    auto fingerprint = PveNativeBindingFingerprint(proposal.FormationBindings);
    if (!fingerprint || proposal.Reservation.Event.Detail != *fingerprint)
        return false;

    std::vector<std::pair<std::uint64_t, std::uint64_t>> participants;
    std::vector<std::pair<std::uint64_t, std::uint64_t>> bindings;
    for (auto const& member : proposal.Reservation.Participants)
        participants.emplace_back(member.Guid, member.SessionEpoch);

    for (auto const& member : proposal.FormationBindings.front().Members)
        bindings.emplace_back(member.Guid, member.SessionEpoch);

    std::sort(participants.begin(), participants.end());
    std::sort(bindings.begin(), bindings.end());
    return participants == bindings;
}

bool ValidPveRunDifficulty(bool raid, std::size_t members, std::uint8_t difficulty)
{
    if (!raid)
        return members == 5 && (difficulty == DUNGEON_DIFFICULTY_NORMAL || difficulty == DUNGEON_DIFFICULTY_HEROIC);
    switch (difficulty)
    {
        case RAID_DIFFICULTY_10MAN_NORMAL:
        case RAID_DIFFICULTY_10MAN_HEROIC:
            return members == 10;
        case RAID_DIFFICULTY_25MAN_NORMAL:
        case RAID_DIFFICULTY_25MAN_HEROIC:
            return members == 25;
        default:
            return false;
    }
}

std::vector<PveGroupOperation> PlanPveGroupAssembly(PveRunProposal const& proposal)
{
    auto members = proposal.Reservation.Participants;
    std::sort(members.begin(), members.end(),
              [](auto const& left, auto const& right) { return left.Guid < right.Guid; });
    std::vector<PveGroupOperation> operations;
    if (proposal.Raid)
        operations.push_back({{}, PveGroupOperationKind::ConvertToRaid, proposal.LeaderGuid});
    operations.push_back({{}, PveGroupOperationKind::ConfigureMember, proposal.LeaderGuid});
    for (auto const& member : members)
        if (member.Guid != proposal.LeaderGuid)
        {
            operations.push_back({{}, PveGroupOperationKind::JoinMember, member.Guid});
            operations.push_back({{}, PveGroupOperationKind::ConfigureMember, member.Guid});
        }
    return operations;
}

struct PveRunController::Entry
{
    PveRunProposal Proposal;
    PveAdmissionProgress Progress;
    PveAuthoritySource Authority;
    PveAuthoritySource CleanupAuthority;
    PveLeaseWindow Lease;
    std::optional<PveWriteResult> WriteResult;
    std::optional<std::vector<PveLeaseCandidate>> Candidates;
    std::uint64_t WriteTicket = 0;
    std::uint64_t SentAt = 0;
    std::uint64_t NextAdmissionCheck = 0;
    std::uint64_t SourceRefreshDeadline = 0;
    bool ReadFinished = false;
    bool Renew = false;
    PveGroupOperation Operation;
    std::size_t NextOperation = 0;
    PveRaidApproachBudget Approach;
    std::optional<PveRaidTransit> RaidTransit;
    std::optional<PveRaidStage> PendingRaidStage;
    std::optional<PveRaidStage> RaidStage;
    PveRaidCompletionTracker RaidCompletion;
    std::optional<PveRaidReturn> RaidReturn;
    Milliseconds RaidPlanDeadline = 0;
    std::uint32_t ObservedRaidInstance = 0;
    bool RdfActive = false;
    bool RdfJoined = false;
    bool RdfDispatched = false;
    bool QueueObserved = false;
    bool QueueConfirmed = false;
    std::vector<PveLfgProposalReceipt> RdfCommittedAnswers;
    std::optional<PveLfgProposalReceipt> RdfNativeAnswer;
    std::optional<PveRdfHandoff> RdfHandoff;
    std::optional<PveDestinationResolution> RdfDestination;
    std::optional<PveRdfArrival> RdfArrival;
    std::optional<PveRdfCompletionObservation> RdfCompletion;
    std::optional<PveRdfReturnOperation> RdfReturn;
    std::vector<PveActorIdentity> RdfReturned;
    Milliseconds RdfExitDeadline = 0;
    PveId GroupCleanupOperation;
    bool GroupCleanupDispatched = false;
    std::optional<PveNativeGroupPersistenceSnapshot> GroupCleanupBefore;
    PveRdfOperation RdfOperation;
    std::set<PveId> OperationIds;
};

namespace
{
char const* RdfStep(PveRdfOperationKind kind, bool ack)
{
    switch (kind)
    {
        case PveRdfOperationKind::JoinQueue:
            return ack ? "rdf-join-observed" : "rdf-join";
        case PveRdfOperationKind::AnswerRole:
            return ack ? "rdf-role-observed" : "rdf-role";
        case PveRdfOperationKind::ConfirmQueue:
            return ack ? "rdf-queue-observed" : "rdf-queue";
        case PveRdfOperationKind::AnswerProposal:
            return ack ? "rdf-proposal-observed" : "rdf-proposal";
    }
    return "invalid";
}
}  // namespace

PveRunController::PveRunController(PveRunRepository& repository, PveRunNativeApi& native, std::uint32_t realm,
                                   PveId boot, PveRunLimits limits, std::shared_ptr<PveActorClaims> claims,
                                   std::function<PveId()> operationIds)
    : _repository(repository),
      _native(native),
      _writes(repository),
      _realm(realm),
      _boot(boot),
      _limits(limits),
      _claims(claims ? std::move(claims) : std::make_shared<PveActorClaims>()),
      _mapStore(SharedPveRunMapStore()),
      _ownershipStore(SharedPveRunOwnershipStore()),
      _operationIds(std::move(operationIds))
{
}

PveRunController::~PveRunController() { Stop(); }

bool PveRunController::Valid(PveRunProposal const& proposal)
{
    if ((proposal.Random || !proposal.FormationBindings.empty()) && !ValidPveFormationBaseline(proposal))
        return false;

    auto const& request = proposal.Reservation;
    auto const& run = request.Run;
    auto count = request.Participants.size();
    if (!run.Control.IsValid() || run.Revision || run.EventSequence || run.GroupGuid || run.Instance ||
        run.HumanControlSeen || run.Mode != PveControlMode::Autonomous || !proposal.ProfileId || !proposal.LeaderGuid ||
        !proposal.Policy || !proposal.Policy->load(std::memory_order_acquire) || !request.Event.Operation.IsValid() ||
        !proposal.CreateOperation.IsValid() || proposal.CreateOperation == request.Event.Operation ||
        !ValidPveRunDifficulty(proposal.Raid, count, run.Difficulty) || proposal.Actors.size() != count ||
        proposal.Roles.size() != count || proposal.Composition.Assignments.size() != count ||
        proposal.Composition.State != Readiness::Ready)
        return false;
    std::map<std::uint64_t, PveLeaseParticipant const*> members;
    std::set<std::uint16_t> slots;
    std::size_t tanks = 0;
    std::size_t healers = 0;
    std::array<std::size_t, 5> subgroups{};
    for (auto const& member : request.Participants)
    {
        tanks += member.Role == PveMemberRole::Tank;
        healers += member.Role == PveMemberRole::Healer;
        if (!member.Guid || !member.SessionEpoch || !member.AiEpoch || !member.ControlEpoch || member.Generation ||
            member.ControllerGuid || member.ExpiredOwnershipReconciled || member.Subgroup >= (proposal.Raid ? 5 : 1) ||
            !members.emplace(member.Guid, &member).second)
            return false;
        if (++subgroups[member.Subgroup] > 5)
            return false;
    }
    if (!ValidPveBaseRoleCounts(proposal.Raid, count, tanks, healers))
        return false;
    if (!members.contains(proposal.LeaderGuid))
        return false;
    std::set<std::uint64_t> observed;
    for (auto const& sample : proposal.Actors)
    {
        auto const& ticket = sample.Ticket;
        auto found = members.find(ticket.Actor.Guid);
        if (found == members.end() || ticket.Actor.Human || !ticket.Actor.IsValid() || !ticket.Generation ||
            !ticket.Sequence || !ticket.SampledAt || ticket.Actor.SessionEpoch != found->second->SessionEpoch ||
            ticket.Actor.AiEpoch != found->second->AiEpoch || ticket.Query.ProfileId != proposal.ProfileId ||
            ticket.Query.ProfileVersion != run.ProfileVersion || !observed.insert(ticket.Actor.Guid).second ||
            sample.AiControlEpoch != found->second->ControlEpoch || !sample.AiSpatialEpoch || sample.ControllerGuid ||
            sample.GroupGuid || !sample.Authority || !sample.Authority->load(std::memory_order_acquire) ||
            !sample.ControlAuthority || !sample.ControlAuthority->load(std::memory_order_acquire))
            return false;
    }
    std::set<std::uint64_t> assigned;
    for (auto const& assignment : proposal.Composition.Assignments)
    {
        auto member = members.find(assignment.Guid);
        auto requirement = std::find_if(proposal.Roles.begin(), proposal.Roles.end(),
                                        [&](auto const& value) { return value.Slot == assignment.Slot; });
        if (member == members.end() || !assignment.Slot || assignment.NeedsActivation ||
            !assigned.insert(assignment.Guid).second || !slots.insert(assignment.Slot).second ||
            requirement == proposal.Roles.end() || requirement->AssignedRole != assignment.AssignedRole ||
            AssignedRole(member->second->Role) != assignment.AssignedRole ||
            (requirement->Subgroup && *requirement->Subgroup != member->second->Subgroup))
            return false;
    }
    if (!proposal.GroupOperations.empty())
    {
        auto expected = PlanPveGroupAssembly(proposal);
        if (expected.size() != proposal.GroupOperations.size())
            return false;
        std::set<PveId> ids{request.Event.Operation, proposal.CreateOperation};
        for (std::size_t index = 0; index < expected.size(); ++index)
        {
            auto const& operation = proposal.GroupOperations[index];
            if (!operation.Id.IsValid() || !ids.insert(operation.Id).second || operation.Kind != expected[index].Kind ||
                operation.Actor != expected[index].Actor)
                return false;
        }
    }
    return true;
}

bool PveRunController::Submit(PveRunProposal proposal, std::size_t eligiblePool, std::uint64_t now)
{
    if (_stopped || !now || now < _now || !_realm || !_boot.IsValid() || !Valid(proposal) ||
        proposal.Reservation.Run.Control.Realm != _realm || proposal.Reservation.Run.Control.Boot != _boot ||
        _runs.contains(proposal.Reservation.Run.Control.Run) || _runs.size() >= PveWriteQueue::MaximumPending ||
        !_limits.PoolPercent || _limits.PoolPercent > 100)
        return false;
    if (proposal.Random && (!_operationIds || proposal.GroupOperations.empty()))
        return false;
    auto count = proposal.Reservation.Participants.size();
    auto budget = eligiblePool / 100 * _limits.PoolPercent + eligiblePool % 100 * _limits.PoolPercent / 100;
    if (_actors.size() > budget || count > budget - _actors.size())
        return false;
    auto sameKind = std::count_if(_runs.begin(), _runs.end(),
                                  [&](auto const& value) { return value.second->Proposal.Raid == proposal.Raid; });
    if (static_cast<std::size_t>(sameKind) >= (proposal.Raid ? _limits.Raids : _limits.Dungeons))
        return false;
    for (auto const& member : proposal.Reservation.Participants)
        if (_actors.contains(member.Guid))
            return false;
    auto entry = std::make_shared<Entry>();
    entry->Proposal = std::move(proposal);
    entry->Progress.Run = entry->Proposal.Reservation.Run;
    entry->OperationIds.insert(entry->Proposal.Reservation.Event.Operation);
    entry->OperationIds.insert(entry->Proposal.CreateOperation);
    for (auto const& operation : entry->Proposal.GroupOperations)
        entry->OperationIds.insert(operation.Id);
    auto permit = _native.Validate(entry->Proposal, 0, entry->Authority.Capture(), now);
    if (!permit || !permit->IsValid())
        return false;
    std::vector<std::uint64_t> guids;
    for (auto const& member : entry->Proposal.Reservation.Participants)
        guids.push_back(member.Guid);
    std::vector<PveClaimedControl> controls;
    for (auto const& actor : entry->Proposal.Actors)
        controls.push_back({actor.Ticket.Actor.Guid, actor.Ticket.Actor.SessionEpoch, actor.Ticket.Actor.AiEpoch,
                            actor.AiControlEpoch, actor.ControlAuthority});
    if (!_claims->Acquire(entry->Progress.Run.Control, guids, controls))
        return false;
    auto id = entry->Progress.Run.Control.Run;
    try
    {
        _runs.emplace(id, entry);
        for (auto guid : guids)
            _actors.emplace(guid, id);
    }
    catch (...)
    {
        Drop(id);
        _claims->Release(entry->Progress.Run.Control);
        throw;
    }
    if (!_repository.ReadCandidates(_realm, std::move(guids),
                                    [entry](auto candidates)
                                    {
                                        entry->Candidates = std::move(candidates);
                                        entry->ReadFinished = true;
                                    }))
    {
        Drop(id);
        return false;
    }
    return true;
}

void PveRunController::Quarantine(Entry& entry)
{
    if (entry.Progress.Phase != PveAdmissionPhase::Quarantined)
    {
        auto const& operation = entry.RdfOperation;
        auto const age = operation.PlannedAt && _now >= operation.PlannedAt ? _now - operation.PlannedAt : 0;
        LOG_WARN("playerbots",
                 "PvE quarantine phase={} revision={} confirmed={} group={} map={} instance={} lastRdf={} "
                 "plannedAt={} ageMs={} dispatchAttempted={} queueObserved={} answers={}",
                 unsigned(entry.Progress.Phase), entry.Progress.Run.Revision, entry.Progress.ConfirmedOperations,
                 entry.Progress.NativeGroup, entry.Progress.Run.Map, entry.Progress.Run.Instance,
                 operation.PlannedAt ? RdfStep(operation.Kind, false) : "none", operation.PlannedAt, age,
                 entry.RdfDispatched, entry.QueueObserved, entry.RdfCommittedAnswers.size());
    }
    entry.Authority.Revoke();
    entry.CleanupAuthority.Revoke();
    _mapStore->Remove(entry.Progress.Run.Control);
    _ownershipStore->Remove(entry.Progress.Run.Control);
    entry.Lease.Quarantine();
    entry.Progress.Phase = PveAdmissionPhase::Quarantined;
}

void PveRunController::Drop(PveId const& run)
{
    auto found = _runs.find(run);
    if (found == _runs.end())
        return;
    _native.Retire(found->second->Progress.Run.Control);
    found->second->Authority.Revoke();
    found->second->CleanupAuthority.Revoke();
    _mapStore->Remove(found->second->Progress.Run.Control);
    _ownershipStore->Remove(found->second->Progress.Run.Control);
    _claims->Release(found->second->Progress.Run.Control);
    for (auto const& member : found->second->Proposal.Reservation.Participants)
        if (auto owner = _actors.find(member.Guid); owner != _actors.end() && owner->second == run)
            _actors.erase(owner);
    _runs.erase(found);
}

bool PveRunController::SubmitWrite(std::shared_ptr<Entry> const& entry, PveWriteRequest request,
                                   std::shared_ptr<PveWritePermit> permit)
{
    std::weak_ptr<Entry> weak = entry;
    auto ticket = _writes.Submit(
        std::move(request), std::move(permit),
        [this, weak](auto const& fence)
        {
            auto current = weak.lock();
            if (_stopped || !current || current->Progress.Run.Control != fence ||
                current->Progress.Phase == PveAdmissionPhase::Quarantined)
                return false;
            auto proof = Permit(*current);
            return proof && proof->IsValid();
        },
        [entry](auto const& result) { entry->WriteResult = result; });
    if (!ticket)
        return false;
    entry->WriteTicket = *ticket;
    entry->SentAt = _now;
    return true;
}

void PveRunController::ObserveWrite(std::shared_ptr<Entry> const& entry)
{
    auto result = std::move(*entry->WriteResult);
    entry->WriteResult.reset();
    if (result.Status != PveWriteStatus::Committed)
    {
        LOG_WARN("playerbots",
                 "PvE write unresolved group={} phase={} revision={} ticket={} attempts={} waitMs={} status={} "
                 "databaseOutcome={}",
                 entry->Progress.NativeGroup, unsigned(entry->Progress.Phase), entry->Progress.Run.Revision,
                 result.Ticket, unsigned(result.Attempts), _now >= entry->SentAt ? _now - entry->SentAt : 0,
                 unsigned(result.Status), result.Database ? static_cast<int>(result.Database->Outcome) : -1);
        bool definite = !result.Database || result.Database->Outcome == TransactionOutcome::NotCommitted;
        if (entry->Progress.Phase == PveAdmissionPhase::Reserving && definite &&
            result.Status != PveWriteStatus::ReconcileRequired)
            Drop(entry->Progress.Run.Control.Run);
        else
            Quarantine(*entry);
        return;
    }
    auto& run = entry->Progress.Run;
    if (entry->Renew)
    {
        entry->Renew = false;
        if (!entry->Lease.Acknowledge(run.Control, entry->SentAt, _now))
            Quarantine(*entry);
        return;
    }
    switch (entry->Progress.Phase)
    {
        case PveAdmissionPhase::Reserving:
            entry->Progress.DatabaseMayOwn = true;
            run.Revision = run.EventSequence = 1;
            run.LeaseCount = static_cast<std::uint8_t>(entry->Proposal.Reservation.Participants.size());
            for (auto& member : entry->Proposal.Reservation.Participants)
                ++member.Generation;
            if (!entry->Lease.Acknowledge(run.Control, entry->SentAt, _now))
                return Quarantine(*entry);
            entry->Progress.Phase = PveAdmissionPhase::Reserved;
            break;
        case PveAdmissionPhase::WritingIntent:
            ++run.Revision;
            ++run.EventSequence;
            run.State = PveRunState::Assembling;
            entry->Progress.Phase = PveAdmissionPhase::CreatingGroup;
            break;
        case PveAdmissionPhase::WritingRaidIntent:
            if (!entry->RaidTransit || !entry->RaidTransit->Operation.IsValid())
                return Quarantine(*entry);
            ++run.Revision;
            ++run.EventSequence;
            run.State = PveRunState::Entering;
            entry->Progress.Phase = PveAdmissionPhase::DispatchingRaidPortal;
            break;
        case PveAdmissionPhase::WritingRaidAck:
            if (!entry->RaidTransit || !entry->RaidTransit->Acknowledge(entry->ObservedRaidInstance))
                return Quarantine(*entry);
            ++run.Revision;
            ++run.EventSequence;
            ++entry->Progress.ConfirmedOperations;
            entry->Progress.Phase = PveAdmissionPhase::AtRaidEntrance;
            break;
        case PveAdmissionPhase::WritingRaidArrival:
            if (!entry->RaidTransit || entry->RaidTransit->Next() || !entry->RaidTransit->Instance)
                return Quarantine(*entry);
            ++run.Revision;
            ++run.EventSequence;
            run.Instance = entry->RaidTransit->Instance;
            run.State = PveRunState::Staging;
            if (!entry->PendingRaidStage || !entry->PendingRaidStage->Enter(entry->RaidTransit, run))
                return Quarantine(*entry);
            entry->RaidStage = std::move(entry->PendingRaidStage);
            entry->PendingRaidStage.reset();
            entry->Progress.Phase = PveAdmissionPhase::RaidStaged;
            break;
        case PveAdmissionPhase::WritingRdfIntent:
            ++run.Revision;
            ++run.EventSequence;
            if (entry->RdfOperation.Kind == PveRdfOperationKind::ConfirmQueue ||
                entry->RdfOperation.Kind == PveRdfOperationKind::AnswerProposal)
                run.State = PveRunState::Queued;
            entry->Progress.Phase = PveAdmissionPhase::DispatchingRdf;
            break;
        case PveAdmissionPhase::WritingRdfAck:
            ++run.Revision;
            ++run.EventSequence;
            ++entry->Progress.ConfirmedOperations;
            entry->RdfJoined = true;
            if (entry->RdfOperation.Kind == PveRdfOperationKind::ConfirmQueue)
                entry->QueueConfirmed = true;
            if (entry->RdfOperation.Kind == PveRdfOperationKind::AnswerProposal)
            {
                if (!entry->RdfNativeAnswer ||
                    std::any_of(entry->RdfCommittedAnswers.begin(), entry->RdfCommittedAnswers.end(),
                                [&](auto const& value) { return value.Actor == entry->RdfNativeAnswer->Actor; }))
                    return Quarantine(*entry);
                // This history advances only after the corresponding native ACK's DB commit.
                entry->RdfCommittedAnswers.push_back(*entry->RdfNativeAnswer);
                entry->RdfNativeAnswer.reset();
                entry->Progress.Phase =
                    entry->RdfHandoff ? PveAdmissionPhase::ResolvingRdfDestination : PveAdmissionPhase::Queued;
            }
            else
                entry->Progress.Phase =
                    entry->QueueConfirmed ? PveAdmissionPhase::Queued : PveAdmissionPhase::WaitingRdf;
            break;
        case PveAdmissionPhase::WritingRdfDestination:
            if (!entry->RdfDestination)
                return Quarantine(*entry);
            ++run.Revision;
            ++run.EventSequence;
            run.Profile = entry->RdfDestination->Profile;
            run.ProfileVersion = entry->RdfDestination->ProfileVersion;
            run.Map = entry->RdfDestination->Map;
            run.Difficulty = entry->RdfDestination->Difficulty;
            run.State = PveRunState::Entering;
            entry->Progress.Phase = PveAdmissionPhase::AwaitingRdfArrival;
            break;
        case PveAdmissionPhase::WritingRdfArrival:
            if (!entry->RdfArrival)
                return Quarantine(*entry);
            ++run.Revision;
            ++run.EventSequence;
            run.Instance = entry->RdfArrival->Instance;
            run.State = PveRunState::Staging;
            entry->Progress.Phase = PveAdmissionPhase::RdfStaged;
            break;
        case PveAdmissionPhase::WritingRaidCompletion:
            if (!entry->RaidStage || !entry->RaidCompletion.PendingAt() || !entry->RaidStage->Matches(run) ||
                run.State == PveRunState::Completed)
                return Quarantine(*entry);
            ++run.Revision;
            ++run.EventSequence;
            run.State = PveRunState::Completed;
            entry->Progress.Phase = PveAdmissionPhase::RaidCompleted;
            entry->RaidPlanDeadline = std::max(_now, MonotonicNow()) + 1900000;
            break;
        case PveAdmissionPhase::WritingRaidReturn:
            if (!entry->RaidReturn || !entry->RaidStage || run.State != PveRunState::Completed)
                return Quarantine(*entry);
            ++run.Revision;
            ++run.EventSequence;
            run.State = PveRunState::Returning;
            entry->Progress.Phase = PveAdmissionPhase::RaidReturning;
            break;
        case PveAdmissionPhase::WritingRaidExitIntent:
            if (!entry->RaidReturn || !entry->RaidReturn->Operation.IsValid() || entry->RaidReturn->Dispatched)
                return Quarantine(*entry);
            ++run.Revision;
            ++run.EventSequence;
            entry->RaidReturn->ActorDeadline = std::max(_now, MonotonicNow()) + 45000;
            entry->Progress.Phase = PveAdmissionPhase::DispatchingRaidExit;
            break;
        case PveAdmissionPhase::WritingRaidExitAck:
            if (!entry->RaidReturn || !entry->RaidReturn->Acknowledge(entry->RaidReturn->Operation))
                return Quarantine(*entry);
            ++run.Revision;
            ++run.EventSequence;
            entry->Progress.Phase = PveAdmissionPhase::RaidReturning;
            break;
        case PveAdmissionPhase::WritingRaidCleanupIntent:
            if (!entry->RaidReturn || entry->RaidReturn->Confirmed != run.LeaseCount ||
                !entry->GroupCleanupOperation.IsValid() || !entry->GroupCleanupBefore)
                return Quarantine(*entry);
            ++run.Revision;
            ++run.EventSequence;
            entry->Progress.Phase = PveAdmissionPhase::DispatchingRaidCleanup;
            break;
        case PveAdmissionPhase::WritingRdfCompletion:
            if (!entry->RdfCompletion)
                return Quarantine(*entry);
            ++run.Revision;
            ++run.EventSequence;
            run.State = PveRunState::Completed;
            entry->Progress.Phase = PveAdmissionPhase::RdfCompleted;
            break;
        case PveAdmissionPhase::WritingRdfReturn:
            ++run.Revision;
            ++run.EventSequence;
            run.State = PveRunState::Returning;
            entry->Progress.Phase = PveAdmissionPhase::RdfReturning;
            break;
        case PveAdmissionPhase::WritingRdfExitIntent:
            if (!entry->RdfReturn)
                return Quarantine(*entry);
            ++run.Revision;
            ++run.EventSequence;
            entry->RdfExitDeadline = std::max(_now, MonotonicNow()) + 60000;
            entry->Progress.Phase = PveAdmissionPhase::DispatchingRdfExit;
            break;
        case PveAdmissionPhase::WritingRdfExitAck:
            if (!entry->RdfReturn)
                return Quarantine(*entry);
            ++run.Revision;
            ++run.EventSequence;
            ++entry->Progress.ConfirmedOperations;
            entry->RdfReturned.push_back(entry->RdfReturn->Actor);
            entry->RdfReturn.reset();
            entry->Progress.Phase = PveAdmissionPhase::RdfReturning;
            break;
        case PveAdmissionPhase::WritingRdfCleanupIntent:
            if (!entry->GroupCleanupOperation.IsValid() || entry->RdfReturned.size() != 5)
                return Quarantine(*entry);
            ++run.Revision;
            ++run.EventSequence;
            entry->RdfExitDeadline = std::max(_now, MonotonicNow()) + 60000;
            entry->Progress.Phase = PveAdmissionPhase::DispatchingRdfCleanup;
            break;
        case PveAdmissionPhase::WritingNativeAck:
            ++run.Revision;
            ++run.EventSequence;
            run.GroupGuid = entry->Progress.NativeGroup;
            entry->Progress.Phase = PveAdmissionPhase::GroupCreated;
            ++entry->Progress.ConfirmedOperations;
            break;
        default:
            Quarantine(*entry);
            break;
    }
}

std::shared_ptr<PveWritePermit> PveRaidCompletionTracker::Observe(PveRaidStage const& stage, PveRunRecord const& run,
                                                                  PveOwnedRunFrame const& owner,
                                                                  PveStagedRunFrame const& frame, Milliseconds now)
{
    auto const* profile = FindPveContentProfile(run.Map);
    auto const* objectives = FindPveObjectiveSet(run.Map);
    if (!profile || !objectives || !profile->Raid || profile->Code != run.Profile ||
        profile->Version != run.ProfileVersion || objectives->ProfileVersion != profile->Version ||
        !stage.Matches(run) || !stage.Accepts(stage.Arrival) || owner.State != run.State ||
        owner.Control != run.Control || owner.DatabaseRevision != run.Revision || owner.Group != stage.Group ||
        owner.GroupAuthority != stage.GroupAuthority || owner.ProfileId != run.Map ||
        owner.ProfileVersion != run.ProfileVersion || owner.Instance != run.Instance ||
        owner.Difficulty != run.Difficulty || !MatchesPveRaidMapOwner(owner, frame, now))
        return {};
    if (_pendingAt && (_control != run.Control || _group != run.GroupGuid || _instance != run.Instance ||
                       _map != run.Map || _difficulty != run.Difficulty || _groupAuthority != owner.GroupAuthority))
        return {};

    // Use InstanceScript observations captured by each actor's map owner. Never query a map from here.
    std::vector<PveAuthorityWitness> witnesses{owner.RunAuthority, owner.Policy, owner.GroupAuthority};
    if (frame.Members.empty())
        return {};
    auto const& first = frame.Members.front().Actor.Content;
    if (!first || first->ProfileId != run.Map || first->ProfileVersion != run.ProfileVersion)
        return {};
    auto goal = SelectPveRaidGoal(*first, run.Difficulty);
    if (goal.State == PveObjectiveState::Unknown || goal.InProgress ||
        (_pendingAt && goal.State != PveObjectiveState::Satisfied))
        return {};
    for (auto const& member : frame.Members)
    {
        auto const& actor = member.Actor;
        auto const& ticket = actor.Ticket;
        auto const& binds = stage.Arrival.Members;
        auto saved = std::find_if(binds.begin(), binds.end(),
                                  [&](auto const& value) { return value.Guid == ticket.Actor.Guid; });
        if (saved == binds.end() || saved->SessionEpoch != ticket.Actor.SessionEpoch || actor.InCombat ||
            !actor.Content || actor.Content->ProfileId != run.Map ||
            actor.Content->ProfileVersion != run.ProfileVersion ||
            actor.Content->Values.size() != profile->Selectors.size())
            return {};
        for (auto const& rule : objectives->Rules)
            if (!rule.Optional && (rule.DifficultyMask & (1u << run.Difficulty)) &&
                actor.Content->Values[rule.Selector] != first->Values[rule.Selector])
                return {};
        if (_pendingAt && (!saved->Permanent || ticket.SampledAt <= _pendingAt))
            return {};
        witnesses.push_back(actor.ControlAuthority);
        witnesses.push_back(actor.Authority);
    }
    auto permit = PveWritePermit::ForWitnesses(std::move(witnesses));
    if (!permit || _pendingAt)
        return permit;

    // Require a common, explicitly unfinished mandatory encounter before an all-DONE observation.
    // A missing event gate, optional boss or unknown native value is never evidence of a new kill.
    for (auto const& rule : objectives->Rules)
    {
        if (rule.Optional || rule.Kind != PveObjectiveKind::Encounter ||
            !(rule.DifficultyMask & (1u << run.Difficulty)) || rule.Selector >= profile->Selectors.size())
            continue;
        if (!std::all_of(frame.Members.begin(), frame.Members.end(),
                         [&](auto const& member)
                         {
                             auto value = member.Actor.Content->Values[rule.Selector];
                             return value && (*value == NOT_STARTED || *value == FAIL);
                         }))
            continue;
        _pendingAt = now;
        _control = run.Control;
        _group = run.GroupGuid;
        _instance = run.Instance;
        _map = run.Map;
        _difficulty = run.Difficulty;
        _groupAuthority = owner.GroupAuthority;
        break;
    }
    return {};
}

void PveRunController::Process(std::shared_ptr<Entry> const& entry)
{
    if (entry->Progress.Phase == PveAdmissionPhase::RdfCleanupPending ||
        entry->Progress.Phase == PveAdmissionPhase::RaidCleanupPending)
        return;  // Only actual native absence and exact DB/lease reconciliation can retire this owner.
    if (entry->Progress.Phase == PveAdmissionPhase::Quarantined)
    {
        // Cancellation may precede the queued reservation's definite failure result.
        // No acknowledged reservation and no possible native effect means that a
        // proven non-commit can retire RAM ownership without inventing a DB release.
        if (!entry->Progress.Run.Revision && !entry->Progress.NativeMayExist && entry->WriteResult)
        {
            auto const& result = *entry->WriteResult;
            bool const notCommitted = !result.Database || result.Database->Outcome == TransactionOutcome::NotCommitted;
            if (notCommitted && result.Status != PveWriteStatus::ReconcileRequired)
                Drop(entry->Progress.Run.Control.Run);
        }
        return;
    }
    if (entry->WriteResult)
    {
        ObserveWrite(entry);
        return;
    }
    if (entry->WriteTicket && _writes.Inspect(entry->WriteTicket))
        return;
    auto permit = Permit(*entry);
    if (_stopped || !permit || !permit->IsValid())
    {
        if (!entry->Progress.DatabaseMayOwn && !entry->Progress.NativeMayExist)
            Drop(entry->Progress.Run.Control.Run);
        else
            Quarantine(*entry);
        return;
    }
    auto& run = entry->Progress.Run;
    if (entry->Progress.Phase != PveAdmissionPhase::ReadingLeases &&
        entry->Progress.Phase != PveAdmissionPhase::Reserving && entry->Lease.RenewDue(_now))
    {
        entry->Renew = true;
        if (!SubmitWrite(entry, PveRenewRequest{run, entry->Proposal.Reservation.Participants}, std::move(permit)))
            Quarantine(*entry);
        return;
    }
    // A committed raid remains on ownership/lease maintenance. No normal gameplay tick,
    // map refresh or corpse recovery may route this entry back to portal dispatch.
    if (entry->RaidStage)
    {
        // Permit re-read the full native roster and bind set above. Never invoke LFG finish/return logic.
        if (run.State == PveRunState::Completed || run.State == PveRunState::Returning)
            return ProcessRaidReturn(entry, std::move(permit));
        if (entry->Progress.Phase != PveAdmissionPhase::RaidStaged || !entry->Proposal.Raid || entry->Proposal.Random ||
            entry->Proposal.Reservation.Participants.empty())
            return Quarantine(*entry);
        auto now = std::max(_now, MonotonicNow());
        auto const& first = entry->Proposal.Reservation.Participants.front();
        auto owner = _ownershipStore->Read(run.GroupGuid, {first.Guid, first.SessionEpoch, first.AiEpoch, false}, now);
        if (!owner || owner->RunAuthority != entry->Authority.Capture() || owner->Policy != entry->Proposal.Policy)
            return;
        auto frame = _mapStore->Read(run.GroupGuid, run.Map, run.Instance, now);
        if (!frame)
            return;
        auto proof =
            entry->RaidCompletion.Observe(*entry->RaidStage, run, *owner, *frame, std::max(now, MonotonicNow()));
        if (!proof || !proof->IsValid() || !permit->IsValid())
            return;
        PveRecordCompletionRequest request;
        request.Expected = run;
        request.Participants = entry->Proposal.Reservation.Participants;
        request.Event.Operation = _operationIds();
        if (!request.Event.Operation.IsValid() || entry->OperationIds.size() >= 128 ||
            !entry->OperationIds.insert(request.Event.Operation).second)
            return Quarantine(*entry);
        request.Event.Step = "raid-native-completed";
        request.Event.NativeReference = run.Instance;
        request.Event.Detail = "pending-at=" + std::to_string(entry->RaidCompletion.PendingAt()) +
                               ";all-done-publication=" + std::to_string(frame->Publication) +
                               ";permanent-binds=" + std::to_string(frame->Members.size());
        entry->Progress.Phase = PveAdmissionPhase::WritingRaidCompletion;
        if (!SubmitWrite(entry, std::move(request), std::move(proof)))
            Quarantine(*entry);
        return;
    }
    if (entry->RaidTransit)
    {
        ProcessRaidTransit(entry, std::move(permit));
        return;
    }
    if (entry->RdfActive)
    {
        ProcessRdf(entry, std::move(permit));
        return;
    }
    if (entry->Progress.Phase == PveAdmissionPhase::ReadingLeases)
    {
        if (!entry->ReadFinished)
            return;
        if (!entry->Candidates || entry->Candidates->size() != entry->Proposal.Reservation.Participants.size())
            return Drop(run.Control.Run);
        for (auto& member : entry->Proposal.Reservation.Participants)
        {
            auto candidate = std::find_if(entry->Candidates->begin(), entry->Candidates->end(),
                                          [&](auto const& value) { return value.Guid == member.Guid; });
            if (candidate == entry->Candidates->end() || !candidate->Available || candidate->OwnerRun.IsValid() ||
                candidate->Generation >= std::numeric_limits<std::uint64_t>::max() - 1)
                return Drop(run.Control.Run);
            member.Generation = candidate->Generation;
        }
        entry->Progress.Phase = PveAdmissionPhase::Reserving;
        entry->Progress.DatabaseMayOwn = true;
        if (!SubmitWrite(entry, entry->Proposal.Reservation, std::move(permit)))
            Drop(run.Control.Run);
    }
    else if (entry->Progress.Phase == PveAdmissionPhase::Reserved ||
             (entry->Progress.Phase == PveAdmissionPhase::GroupCreated && !entry->Proposal.GroupOperations.empty()))
    {
        if (entry->Progress.Phase == PveAdmissionPhase::Reserved)
            entry->Operation = {entry->Proposal.CreateOperation, PveGroupOperationKind::CreateGroup,
                                entry->Proposal.LeaderGuid};
        else
        {
            if (entry->NextOperation >= entry->Proposal.GroupOperations.size())
            {
                for (auto const& operation : entry->Proposal.GroupOperations)
                    if (!_native.ObserveGroupOperation(entry->Proposal, operation, entry->Progress.NativeGroup))
                        return Quarantine(*entry);
                entry->Progress.Phase = PveAdmissionPhase::Assembled;
                return;
            }
            entry->Operation = entry->Proposal.GroupOperations[entry->NextOperation++];
        }
        PveTransitionRequest intent;
        intent.Expected = run;
        intent.Event.Operation = entry->Operation.Id;
        intent.Event.Step = IntentStep(entry->Operation.Kind);
        intent.Event.ActorGuid = entry->Operation.Actor;
        intent.Participants = entry->Proposal.Reservation.Participants;
        intent.NextState = PveRunState::Assembling;
        intent.NextMode = PveControlMode::Autonomous;
        intent.Map = run.Map;
        intent.Difficulty = run.Difficulty;
        intent.ModeMask = run.ModeMask;
        entry->Progress.Phase = PveAdmissionPhase::WritingIntent;
        if (!SubmitWrite(entry, std::move(intent), std::move(permit)))
            Quarantine(*entry);
    }
    else if (entry->Progress.Phase == PveAdmissionPhase::CreatingGroup)
    {
        if (!permit->IsValid() || !entry->Lease.CanDispatch(run.Control, _now))
            return Quarantine(*entry);
        auto group = entry->Progress.NativeGroup;
        if (!group || !_native.ObserveGroupOperation(entry->Proposal, entry->Operation, group))
        {
            if (!RefreshFormation(*entry))
                return;
            auto ready = _native.Validate(entry->Proposal, group, entry->Authority.Capture(), _now);
            if (!ready || !ready->IsValid())
                return;
            if (!permit->IsValid() || !entry->Lease.CanDispatch(run.Control, _now))
                return Quarantine(*entry);
            bool const previousMayExist = entry->Progress.NativeMayExist;
            entry->Progress.NativeMayExist = true;
            auto result = _native.ApplyGroupOperationDetailed(entry->Proposal, entry->Operation, group);
            if (result.Outcome == PveGroupNativeOutcome::NotApplied && !result.Group)
            {
                if (!group && !previousMayExist)
                    entry->Progress.NativeMayExist = false;
                return Quarantine(*entry);
            }
            if (result.Outcome != PveGroupNativeOutcome::Applied || !result.Group || (group && result.Group != group))
                return Quarantine(*entry);
            group = result.Group;
            entry->Progress.NativeGroup = group;
        }
        if (!_native.ObserveGroupOperation(entry->Proposal, entry->Operation, group))
            return Quarantine(*entry);
        // ACK the observed social operation under its logical owner and native roster.
        // Automatic map-side strategy refresh may already have retired pre-operation readiness.
        auto ackPermit = _native.ValidateFormationOwner(entry->Proposal, group, entry->Authority.Capture(), _now);
        if (!ackPermit || !ackPermit->IsValid())
            return Quarantine(*entry);
        PveRunEvent event;
        event.Operation = entry->Operation.Id;
        event.Step = AckStep(entry->Operation.Kind);
        event.ActorGuid = entry->Operation.Actor;
        event.NativeReference = group;
        entry->Progress.Phase = PveAdmissionPhase::WritingNativeAck;
        if (!SubmitWrite(entry, PveAckRequest{run, event, group}, std::move(ackPermit)))
            Quarantine(*entry);
    }
    else if (entry->Progress.Phase == PveAdmissionPhase::Assembled ||
             entry->Progress.Phase == PveAdmissionPhase::ReadyForTravel ||
             entry->Progress.Phase == PveAdmissionPhase::AtRaidEntrance)
    {
        for (auto const& operation : entry->Proposal.GroupOperations)
            if (!_native.ObserveGroupOperation(entry->Proposal, operation, entry->Progress.NativeGroup))
                return Quarantine(*entry);

        if (!RefreshFormation(*entry))
            return;
        if (entry->Proposal.Random)
        {
            entry->RdfActive = true;
            entry->Progress.Phase = PveAdmissionPhase::WaitingRdf;
            return;
        }

        if (entry->Proposal.Raid && !entry->Approach.InTime(std::max(_now, MonotonicNow())))
            return Quarantine(*entry);
        constexpr std::uint64_t AdmissionInterval = 1000;
        if (_now < entry->NextAdmissionCheck)
            return;

        if (!entry->Lease.CanDispatch(run.Control, _now) ||
            _now > std::numeric_limits<std::uint64_t>::max() - AdmissionInterval)
            return Quarantine(*entry);

        entry->NextAdmissionCheck = _now + AdmissionInterval;
        auto ready = _native.CanTravel(entry->Proposal, entry->Progress.NativeGroup, entry->Authority.Capture(), _now);
        entry->Progress.Phase = ready && *ready ? PveAdmissionPhase::ReadyForTravel : PveAdmissionPhase::Assembled;
        if (entry->Proposal.Raid && entry->Progress.Phase == PveAdmissionPhase::ReadyForTravel &&
            run.Mode == PveControlMode::Autonomous && !run.HumanControlSeen && run.GroupGuid && !run.Instance &&
            run.GroupGuid == entry->Progress.NativeGroup && run.Map == entry->Proposal.ProfileId)
        {
            auto now = std::max(_now, MonotonicNow());
            auto motion = PveRaidMotionStore::Instance().Offer(
                PveRaidApproachStore::Instance(), entry->Proposal.Actors, run.Control, run.GroupGuid, run.Map,
                run.ProfileVersion, run.Difficulty, entry->Authority.Capture(), permit,
                entry->Lease.DispatchDeadline(run.Control, now), now, &entry->Approach);
            if (motion == PveRaidMotionState::AtEntrance)
            {
                entry->Progress.Phase = PveAdmissionPhase::AtRaidEntrance;
                auto reports = PveRaidApproachStore::Instance().Read(entry->Proposal.Actors, run.GroupGuid, run.Map,
                                                                     run.ProfileVersion, run.Difficulty, now);
                if (!reports || !_operationIds || !ValidPveFormationBaseline(entry->Proposal) ||
                    now > std::numeric_limits<Milliseconds>::max() - 180000 ||
                    !std::all_of(reports->begin(), reports->end(), [](auto const& report) { return report.AtTrigger; }))
                    return;
                PveRaidTransit transit;
                transit.Owner = run.Control;
                transit.Deadline = now + 180000;
                transit.Group = run.GroupGuid;
                transit.Portal = reports->front().Entrance;
                transit.Order.push_back(entry->Proposal.LeaderGuid);
                for (auto const& member : entry->Proposal.Reservation.Participants)
                    if (member.Guid != entry->Proposal.LeaderGuid)
                        transit.Order.push_back(member.Guid);
                if (transit.Order.size() != reports->size())
                    return Quarantine(*entry);
                std::sort(transit.Order.begin() + 1, transit.Order.end());
                entry->RaidTransit = std::move(transit);
            }
        }
    }
}

bool PveRunController::RefreshFormation(Entry& entry)
{
    auto actors =
        _native.RefreshFormationActors(entry.Proposal, entry.Progress.NativeGroup, entry.Authority.Capture(), _now);
    if (!actors || actors->size() != entry.Proposal.Reservation.Participants.size())
    {
        // This is a wait for a new valid source, not an extension of snapshot freshness.
        // Keep the existing maximum request lifetime as a bounded preparation window.
        if (!entry.SourceRefreshDeadline)
        {
            if (_now > std::numeric_limits<std::uint64_t>::max() - PveReadinessStore::RequestLifetime)
            {
                Quarantine(entry);
                return false;
            }
            entry.SourceRefreshDeadline = _now + PveReadinessStore::RequestLifetime;
        }
        else if (_now >= entry.SourceRefreshDeadline)
            Quarantine(entry);
        return false;
    }
    entry.SourceRefreshDeadline = 0;
    entry.Proposal.Actors = std::move(*actors);
    return true;
}

std::shared_ptr<PveWritePermit> PveRunController::Permit(Entry& entry)
{
    for (auto const& member : entry.Proposal.Reservation.Participants)
        if (!_claims->Owns(entry.Progress.Run.Control, member.Guid))
            return {};
    if (entry.RaidStage || entry.Progress.Phase == PveAdmissionPhase::RaidStaged)
    {
        auto phase = entry.Progress.Phase;
        bool active = phase == PveAdmissionPhase::RaidStaged || phase == PveAdmissionPhase::WritingRaidCompletion;
        bool completed = phase == PveAdmissionPhase::RaidCompleted || phase == PveAdmissionPhase::WritingRaidReturn;
        bool returning =
            phase == PveAdmissionPhase::RaidReturning || phase == PveAdmissionPhase::WritingRaidExitIntent ||
            phase == PveAdmissionPhase::DispatchingRaidExit || phase == PveAdmissionPhase::AwaitingRaidExit ||
            phase == PveAdmissionPhase::WritingRaidExitAck || phase == PveAdmissionPhase::WritingRaidCleanupIntent ||
            phase == PveAdmissionPhase::DispatchingRaidCleanup;
        if (!entry.RaidStage || entry.RaidTransit || entry.PendingRaidStage || (!active && !completed && !returning) ||
            completed != (entry.Progress.Run.State == PveRunState::Completed) ||
            returning != (entry.Progress.Run.State == PveRunState::Returning) || (returning && !entry.RaidReturn) ||
            !entry.RaidStage->Matches(entry.Progress.Run))
            return {};
        return _native.ValidateRaidOwnership(entry.Proposal, *entry.RaidStage, entry.Authority.Capture(), _now);
    }
    if (entry.RaidTransit)
    {
        if (!entry.RaidTransit->InTime(std::max(_now, MonotonicNow())))
            return {};
        return _native.ValidateRaidTransit(entry.Proposal, *entry.RaidTransit, entry.Authority.Capture(), _now);
    }
    if (entry.RdfArrival)
        return _native.ValidateRdfInstanceOwnership(entry.Proposal, *entry.RdfArrival, entry.Authority.Capture());
    if (entry.RdfHandoff)
        return _native.ValidateRdfTransit(entry.Proposal, *entry.RdfHandoff, entry.Authority.Capture());
    bool started =
        entry.RdfJoined || (entry.RdfDispatched && entry.RdfOperation.Kind == PveRdfOperationKind::JoinQueue);
    return entry.RdfActive ? _native.ValidateRdf(entry.Proposal, entry.Progress.NativeGroup, entry.Authority.Capture(),
                                                 _now, started)
                           : _native.ValidateFormationOwner(entry.Proposal, entry.Progress.NativeGroup,
                                                            entry.Authority.Capture(), _now);
}

void PveRunController::ProcessRaidReturn(std::shared_ptr<Entry> const& entry, std::shared_ptr<PveWritePermit> permit)
{
    auto const& run = entry->Progress.Run;
    auto const& stage = *entry->RaidStage;
    auto now = std::max(_now, MonotonicNow());
    auto lease = entry->Lease.DispatchDeadline(run.Control, now);
    auto& phase = entry->Progress.Phase;
    if (!permit || !permit->IsValid() || !entry->Proposal.Raid || entry->Proposal.Random ||
        !entry->RaidCompletion.PendingAt() || lease <= now || !_operationIds)
        return Quarantine(*entry);
    auto intent = [&](PveAdmissionPhase writing, PveRunEvent event)
    {
        if (!event.Operation.IsValid() || entry->OperationIds.size() >= 128 ||
            !entry->OperationIds.insert(event.Operation).second)
            return Quarantine(*entry);
        PveTransitionRequest request;
        request.Expected = run;
        request.Participants = entry->Proposal.Reservation.Participants;
        request.Event = std::move(event);
        request.NextState = PveRunState::Returning;
        request.NextMode = PveControlMode::Autonomous;
        request.Map = run.Map;
        request.Instance = run.Instance;
        request.Difficulty = run.Difficulty;
        request.ModeMask = run.ModeMask;
        phase = writing;
        if (!SubmitWrite(entry, std::move(request), std::move(permit)))
            Quarantine(*entry);
    };
    if (phase == PveAdmissionPhase::RaidCompleted)
    {
        if (now >= entry->RaidPlanDeadline || entry->RaidReturn)
            return Quarantine(*entry);
        if (now < entry->NextAdmissionCheck)
            return;
        entry->NextAdmissionCheck = now + 1000;
        auto plan = _native.PlanRaidReturn(entry->Proposal, stage, now);
        if (!plan)
            return;  // Wait for pending rolls and item cooldowns before committing any return intent.
        if (!plan->Matches(stage, now) || plan->Confirmed || plan->Operation.IsValid() || plan->ActorDeadline)
            return Quarantine(*entry);
        entry->RaidReturn = std::move(plan);
        return intent(PveAdmissionPhase::WritingRaidReturn,
                      {_operationIds(), "raid-return-start", "hearthstone", 0, run.Instance});
    }
    if (!entry->RaidReturn || !entry->RaidReturn->Matches(stage, now))
        return Quarantine(*entry);
    auto& plan = *entry->RaidReturn;
    if (plan.Confirmed < plan.Order.size())
    {
        auto const& exit = plan.Order[plan.Confirmed];
        auto detail = "item=" + std::to_string(exit.Item) + ";home-map=" + std::to_string(exit.Map);
        if (phase == PveAdmissionPhase::RaidReturning)
        {
            if (plan.Operation.IsValid())
                return Quarantine(*entry);
            plan.Operation = _operationIds();
            return intent(PveAdmissionPhase::WritingRaidExitIntent,
                          {plan.Operation, "raid-hearth", detail, exit.Actor.Guid, run.Instance});
        }
        if (phase == PveAdmissionPhase::DispatchingRaidExit)
        {
            if (!_native.DispatchRaidExit(stage, plan, lease))
            {
                if (plan.Dispatched)
                    Quarantine(*entry);
                return;
            }
            if (!plan.Dispatched)
                return Quarantine(*entry);
            phase = PveAdmissionPhase::AwaitingRaidExit;
            return;
        }
        if (phase != PveAdmissionPhase::AwaitingRaidExit || !plan.Dispatched)
            return Quarantine(*entry);
        if (!_native.ObserveRaidExit(stage, plan))
            return;
        PveAckRequest ack;
        ack.Expected = run;
        ack.ObservedGroupGuid = run.GroupGuid;
        ack.Event = {plan.Operation, "raid-exited", detail, exit.Actor.Guid, run.Instance};
        phase = PveAdmissionPhase::WritingRaidExitAck;
        if (!SubmitWrite(entry, std::move(ack), std::move(permit)))
            Quarantine(*entry);
        return;
    }
    auto owner = _ownershipStore->Read(run.GroupGuid, plan.Order.front().Actor, now);
    if (!owner || owner->Control != run.Control || owner->DatabaseRevision != run.Revision ||
        owner->State != PveRunState::Returning || owner->RunAuthority != entry->Authority.Capture() ||
        owner->Policy != entry->Proposal.Policy || owner->ReturnedActors.size() != run.LeaseCount)
        return;
    if (phase == PveAdmissionPhase::RaidReturning)
    {
        auto before = _native.BeforeRaidCleanup(stage, plan, *owner);
        if (!before || !before->IsCurrent(std::max(_now, MonotonicNow())))
            return;
        std::vector<std::uint64_t> expected;
        for (auto const& member : entry->Proposal.Reservation.Participants)
            expected.push_back(member.Guid & 0xffffffffu);
        std::sort(expected.begin(), expected.end());
        if (!before->GroupPresent || before->LfgPresent || before->Members != expected ||
            before->Group != (run.GroupGuid & 0xffffffffu) ||
            before->Leader != (entry->Proposal.LeaderGuid & 0xffffffffu))
            return Quarantine(*entry);
        entry->GroupCleanupBefore = before;
        entry->GroupCleanupOperation = _operationIds();
        return intent(PveAdmissionPhase::WritingRaidCleanupIntent,
                      {entry->GroupCleanupOperation, "raid-group-cleanup", before->Describe(), 0, run.GroupGuid});
    }
    if (phase != PveAdmissionPhase::DispatchingRaidCleanup || entry->GroupCleanupDispatched ||
        !entry->GroupCleanupOperation.IsValid())
        return Quarantine(*entry);
    if (!_native.CleanupRaid(stage, plan, *owner, entry->GroupCleanupOperation))
        return;
    entry->GroupCleanupDispatched = true;
    entry->Authority.Revoke();
    entry->CleanupAuthority.Revoke();
    entry->Lease.Quarantine();
    _mapStore->Remove(run.Control);
    _ownershipStore->Remove(run.Control);
    phase = PveAdmissionPhase::RaidCleanupPending;
}

void PveRunController::ProcessRaidTransit(std::shared_ptr<Entry> const& entry, std::shared_ptr<PveWritePermit> permit)
{
    auto& run = entry->Progress.Run;
    auto& transit = *entry->RaidTransit;
    if (entry->Progress.Phase == PveAdmissionPhase::RaidStaged)
        return;  // Ownership renewal continues. Staging is not pull authority.
    auto now = std::max(_now, MonotonicNow());
    auto deadline = entry->Lease.DispatchDeadline(run.Control, now);
    if (!transit.InTime(now) || deadline <= now || !permit || !permit->IsValid() || transit.Owner != run.Control ||
        transit.Group != run.GroupGuid || !_operationIds || run.Mode != PveControlMode::Autonomous ||
        run.HumanControlSeen || run.Instance)
        return Quarantine(*entry);
    if (entry->Progress.Phase == PveAdmissionPhase::DispatchingRaidPortal)
    {
        auto dispatched = _native.DispatchRaidPortal(entry->Proposal, transit, entry->Authority.Capture(), deadline);
        if (!dispatched && !transit.Dispatched)
            return;  // A missing pre-dispatch map sample can be refreshed until the deadline.
        if (!dispatched || !*dispatched || !transit.Dispatched)
            return Quarantine(*entry);
        entry->Progress.Phase = PveAdmissionPhase::AwaitingRaidArrival;
        return;
    }
    if (entry->Progress.Phase == PveAdmissionPhase::AwaitingRaidArrival || !transit.Next())
    {
        auto proof = _native.ObserveRaidArrival(entry->Proposal, transit, entry->Authority.Capture(), now);
        if (!proof)
            return;  // Bounded by the per-actor and cohort deadlines. Never retry a dispatched portal.
        if (!proof->Instance || !proof->Permit || !proof->Permit->IsValid() ||
            (transit.Instance && proof->Instance != transit.Instance))
            return Quarantine(*entry);
        if (transit.Next())
        {
            PveAckRequest ack;
            ack.Expected = run;
            ack.ObservedGroupGuid = run.GroupGuid;
            ack.Event.Operation = transit.Operation;
            ack.Event.Step = "raid-member-arrived";
            ack.Event.ActorGuid = transit.Next();
            ack.Event.NativeReference = proof->Instance;
            entry->ObservedRaidInstance = proof->Instance;
            entry->Progress.Phase = PveAdmissionPhase::WritingRaidAck;
            if (!SubmitWrite(entry, std::move(ack), proof->Permit))
                Quarantine(*entry);
            return;
        }
        PveRecordArrivalRequest arrival;
        arrival.Expected = run;
        arrival.Participants = entry->Proposal.Reservation.Participants;
        arrival.Instance = proof->Instance;
        arrival.Event.Operation = _operationIds();
        arrival.Event.Step = "raid-arrival";
        arrival.Event.NativeReference = proof->Instance;
        if (!arrival.Event.Operation.IsValid() || entry->OperationIds.size() >= 128 ||
            !entry->OperationIds.insert(arrival.Event.Operation).second)
            return Quarantine(*entry);
        if (!proof->Stage || proof->Stage->Owner != run.Control || proof->Stage->Group != run.GroupGuid ||
            proof->Stage->Arrival.DestinationInstance != proof->Instance ||
            !proof->Stage->Accepts(proof->Stage->Arrival))
            return Quarantine(*entry);
        entry->PendingRaidStage = std::move(proof->Stage);
        entry->Progress.Phase = PveAdmissionPhase::WritingRaidArrival;
        if (!SubmitWrite(entry, std::move(arrival), proof->Permit))
            Quarantine(*entry);
        return;
    }
    if (entry->Progress.Phase != PveAdmissionPhase::AtRaidEntrance || entry->OperationIds.size() >= 128 ||
        !transit.Arm(_operationIds(), now) || !entry->OperationIds.insert(transit.Operation).second)
        return Quarantine(*entry);
    PveTransitionRequest intent;
    intent.Expected = run;
    intent.Event.Operation = transit.Operation;
    intent.Event.Step = "raid-enter";
    intent.Event.ActorGuid = transit.Next();
    intent.Event.NativeReference = transit.Portal.Trigger;
    intent.Event.Detail = "instance=" + std::to_string(transit.Instance);
    intent.Participants = entry->Proposal.Reservation.Participants;
    intent.NextState = PveRunState::Entering;
    intent.NextMode = PveControlMode::Autonomous;
    intent.Map = run.Map;
    intent.Difficulty = run.Difficulty;
    intent.ModeMask = run.ModeMask;
    entry->Progress.Phase = PveAdmissionPhase::WritingRaidIntent;
    if (!SubmitWrite(entry, std::move(intent), std::move(permit)))
        Quarantine(*entry);
}

void PveRunController::ProcessRdf(std::shared_ptr<Entry> const& entry, std::shared_ptr<PveWritePermit> permit)
{
    auto& run = entry->Progress.Run;
    if (entry->Progress.Phase == PveAdmissionPhase::RdfStaged)
    {
        if (!entry->RdfArrival)
            return Quarantine(*entry);
        auto observation =
            _native.ObserveRdfCompletion(entry->Proposal, *entry->RdfArrival, run, entry->Authority.Capture());
        if (!observation)
            return;
        auto now = std::max(_now, MonotonicNow());
        auto const& owner = observation->Owner;
        if (owner.Control != run.Control || owner.DatabaseRevision != run.Revision || owner.Group != run.GroupGuid ||
            owner.ProfileId != run.Map || owner.ProfileVersion != run.ProfileVersion ||
            owner.Instance != run.Instance || owner.Difficulty != run.Difficulty ||
            owner.RunAuthority != entry->Authority.Capture() || owner.Policy != entry->Proposal.Policy ||
            owner.GroupAuthority != entry->RdfArrival->GroupAuthority)
            return Quarantine(*entry);
        if (!observation->IsConsistent(now))
            return;  // A current observation may expire between capture and this call; await fresh facts.
        auto operation = _operationIds();
        if (!operation.IsValid() || entry->OperationIds.size() >= 128 || !entry->OperationIds.insert(operation).second)
            return Quarantine(*entry);
        PveRecordCompletionRequest request;
        request.Expected = run;
        request.Participants = entry->Proposal.Reservation.Participants;
        request.Event.Operation = operation;
        request.Event.Step = "rdf-native-completed";
        request.Event.NativeReference = run.Instance;
        request.Event.Detail = "category=" + std::to_string(observation->Category) +
                               ";dungeon=" + std::to_string(observation->Destination.Id) +
                               ";content-actor=" + std::to_string(observation->ContentSource.Ticket.Actor.Guid) +
                               ";content-sequence=" + std::to_string(observation->ContentSource.Ticket.Sequence) +
                               ";content-sampled=" + std::to_string(observation->ContentSource.Ticket.SampledAt) +
                               ";native-finished=5;notifications=" + std::to_string(observation->NotificationCount()) +
                               ";missing-notifications=" + std::to_string(5 - observation->NotificationCount()) +
                               ";final-currency-item-delta=unknown";
        for (std::size_t index = 0; index < observation->Notifications.size(); ++index)
        {
            auto const& notification = observation->Notifications[index];
            if (notification)
                request.Event.Detail += ";receipt=" + std::to_string(notification->Member.Actor.Guid) + ":" +
                                        std::to_string(notification->ObservedAt);
            else
                request.Event.Detail +=
                    ";reward-unknown=" + std::to_string(observation->Owner.Members[index].Actor.Guid);
        }
        entry->RdfCompletion = std::move(*observation);
        entry->Progress.Phase = PveAdmissionPhase::WritingRdfCompletion;
        if (!SubmitWrite(entry, std::move(request), entry->RdfCompletion->ObservationPermit))
            Quarantine(*entry);
        return;
    }
    if (entry->Progress.Phase == PveAdmissionPhase::RdfCompleted)
    {
        if (run.State != PveRunState::Completed || !entry->RdfCompletion)
            return Quarantine(*entry);
        auto operation = _operationIds();
        if (!operation.IsValid() || entry->OperationIds.size() >= 128 || !entry->OperationIds.insert(operation).second)
            return Quarantine(*entry);
        PveTransitionRequest request;
        request.Expected = run;
        request.Event = {operation, "rdf-return-start", "native-return-and-cleanup-pending", 0, run.Instance};
        request.Participants = entry->Proposal.Reservation.Participants;
        request.NextState = PveRunState::Returning;
        request.NextMode = PveControlMode::Autonomous;
        request.Map = run.Map;
        request.Instance = run.Instance;
        request.Difficulty = run.Difficulty;
        request.ModeMask = run.ModeMask;
        entry->Progress.Phase = PveAdmissionPhase::WritingRdfReturn;
        if (!SubmitWrite(entry, std::move(request), std::move(permit)))
            Quarantine(*entry);
        return;
    }
    if (entry->Progress.Phase == PveAdmissionPhase::RdfReturning)
    {
        if (!entry->RdfArrival || run.State != PveRunState::Returning)
            return Quarantine(*entry);
        if (entry->RdfReturned.size() == 5)
        {
            if (!_native.CanCleanupRdf(entry->Proposal, *entry->RdfArrival, run, entry->Authority.Capture(),
                                       entry->RdfReturned))
                return;
            auto before = _native.ObserveCleanupDatabaseBefore(entry->Proposal, *entry->RdfArrival, run,
                                                               entry->Authority.Capture(), entry->RdfReturned);
            if (!before || !before->IsCurrent(std::max(_now, MonotonicNow())))
                return;
            std::vector<std::uint64_t> expectedMembers;
            for (auto const& member : entry->Proposal.Reservation.Participants)
                expectedMembers.push_back(member.Guid & 0xffffffffu);
            std::sort(expectedMembers.begin(), expectedMembers.end());
            if (!before->GroupPresent || !before->LfgPresent || before->Members != expectedMembers ||
                before->Group != (run.GroupGuid & 0xffffffffu) ||
                before->Leader != (entry->Proposal.LeaderGuid & 0xffffffffu) ||
                (before->Dungeon & 0x00ffffffu) != entry->RdfArrival->Destination.Id ||
                before->LfgState != lfg::LFG_STATE_FINISHED_DUNGEON)
                return Quarantine(*entry);
            auto id = _operationIds();
            if (!id.IsValid() || entry->OperationIds.size() >= 128 || !entry->OperationIds.insert(id).second)
                return Quarantine(*entry);
            PveTransitionRequest request;
            request.Expected = run;
            request.Event = {id, "rdf-group-cleanup", before->Describe(), 0, run.GroupGuid};
            request.Participants = entry->Proposal.Reservation.Participants;
            request.NextState = PveRunState::Returning;
            request.NextMode = PveControlMode::Autonomous;
            request.Map = run.Map;
            request.Instance = run.Instance;
            request.Difficulty = run.Difficulty;
            request.ModeMask = run.ModeMask;
            entry->GroupCleanupOperation = id;
            entry->GroupCleanupBefore = std::move(before);
            entry->Progress.Phase = PveAdmissionPhase::WritingRdfCleanupIntent;
            if (!SubmitWrite(entry, std::move(request), std::move(permit)))
                Quarantine(*entry);
            return;
        }
        auto operation = _native.PlanRdfReturn(entry->Proposal, *entry->RdfArrival, run, entry->Authority.Capture(),
                                               entry->RdfReturned);
        if (!operation)
            return;
        operation->Id = _operationIds();
        if (!operation->IsValid() || operation->Control != run.Control || operation->DatabaseRevision != run.Revision ||
            operation->Group != run.GroupGuid || operation->SourceMap != run.Map ||
            operation->SourceInstance != run.Instance || operation->RunAuthority != entry->Authority.Capture() ||
            operation->Policy != entry->Proposal.Policy ||
            operation->GroupAuthority != entry->RdfArrival->GroupAuthority || entry->OperationIds.size() >= 128 ||
            !entry->OperationIds.insert(operation->Id).second ||
            std::find(entry->RdfReturned.begin(), entry->RdfReturned.end(), operation->Actor) !=
                entry->RdfReturned.end())
            return Quarantine(*entry);
        auto member = std::find_if(entry->RdfArrival->Actors.begin(), entry->RdfArrival->Actors.end(),
                                   [&](auto const& value) { return value.Ticket.Actor == operation->Actor; });
        if (member == entry->RdfArrival->Actors.end() || member->AiControlEpoch != operation->ControlEpoch ||
            member->ControlAuthority != operation->ControlAuthority)
            return Quarantine(*entry);
        PveTransitionRequest request;
        request.Expected = run;
        request.Event = {operation->Id, "rdf-exit", operation->Describe(), operation->Actor.Guid, run.Instance};
        request.Participants = entry->Proposal.Reservation.Participants;
        request.NextState = PveRunState::Returning;
        request.NextMode = PveControlMode::Autonomous;
        request.Map = run.Map;
        request.Instance = run.Instance;
        request.Difficulty = run.Difficulty;
        request.ModeMask = run.ModeMask;
        entry->RdfReturn = std::move(operation);
        entry->Progress.Phase = PveAdmissionPhase::WritingRdfExitIntent;
        if (!SubmitWrite(entry, std::move(request), std::move(permit)))
            Quarantine(*entry);
        return;
    }
    if (entry->Progress.Phase == PveAdmissionPhase::DispatchingRdfExit)
    {
        if (!entry->RdfArrival || !entry->RdfReturn || std::max(_now, MonotonicNow()) >= entry->RdfExitDeadline)
            return Quarantine(*entry);
        auto result = _native.DispatchRdfReturn(entry->Proposal, *entry->RdfArrival, run, *entry->RdfReturn);
        if (result == PveRdfReturnDispatch::BlockedBeforeCall)
            return;
        if (result != PveRdfReturnDispatch::NativeCallEntered)
            return Quarantine(*entry);
        entry->RdfExitDeadline = std::max(_now, MonotonicNow()) + 60000;
        entry->Progress.Phase = PveAdmissionPhase::AwaitingRdfExit;
        return;
    }
    if (entry->Progress.Phase == PveAdmissionPhase::AwaitingRdfExit)
    {
        if (!entry->RdfArrival || !entry->RdfReturn)
            return Quarantine(*entry);
        auto observed = _native.ObserveRdfReturn(entry->Proposal, *entry->RdfArrival, run, *entry->RdfReturn);
        if (!observed || std::max(_now, MonotonicNow()) >= entry->RdfExitDeadline)
            return Quarantine(*entry);
        if (!*observed)
            return;
        PveAckRequest request;
        request.Expected = run;
        request.Event = {entry->RdfReturn->Id, "rdf-exited", entry->RdfReturn->Describe(), entry->RdfReturn->Actor.Guid,
                         run.Instance};
        request.ObservedGroupGuid = run.GroupGuid;
        entry->Progress.Phase = PveAdmissionPhase::WritingRdfExitAck;
        if (!SubmitWrite(entry, std::move(request), std::move(permit)))
            Quarantine(*entry);
        return;
    }
    if (entry->Progress.Phase == PveAdmissionPhase::DispatchingRdfCleanup)
    {
        if (!entry->RdfArrival || !entry->GroupCleanupOperation.IsValid() || entry->RdfReturned.size() != 5 ||
            std::max(_now, MonotonicNow()) >= entry->RdfExitDeadline)
            return Quarantine(*entry);
        if (!_native.CleanupRdf(entry->Proposal, *entry->RdfArrival, run, entry->Authority.Capture(),
                                entry->RdfReturned, entry->GroupCleanupOperation))
            return;
        entry->GroupCleanupDispatched = true;
        entry->Authority.Revoke();
        entry->CleanupAuthority.Revoke();
        entry->Lease.Quarantine();
        _mapStore->Remove(run.Control);
        _ownershipStore->Remove(run.Control);
        entry->Progress.Phase = PveAdmissionPhase::RdfCleanupPending;
        return;
    }
    if (entry->Progress.Phase == PveAdmissionPhase::ResolvingRdfDestination)
    {
        if (!entry->RdfHandoff)
            return Quarantine(*entry);
        auto destination =
            _native.ResolveRdfDestination(entry->Proposal, *entry->RdfHandoff, entry->Authority.Capture());
        if (!destination || destination->Dungeon != entry->RdfHandoff->Destination.Id ||
            destination->Map != entry->RdfHandoff->Destination.Map || destination->Difficulty != run.Difficulty ||
            destination->Profile.empty() || !destination->ProfileVersion)
            return Quarantine(*entry);
        auto operation = _operationIds();
        if (!operation.IsValid() || entry->OperationIds.size() >= 128 || !entry->OperationIds.insert(operation).second)
            return Quarantine(*entry);
        entry->RdfDestination = std::move(destination);
        PveResolveDestinationRequest request;
        request.Expected = run;
        request.Event.Operation = operation;
        request.Event.Step = "rdf-destination";
        request.Event.NativeReference = entry->RdfDestination->Dungeon;
        request.Event.Detail = "proposal=" + std::to_string(entry->RdfHandoff->Proposal);
        request.Participants = entry->Proposal.Reservation.Participants;
        request.Destination = *entry->RdfDestination;
        entry->Progress.Phase = PveAdmissionPhase::WritingRdfDestination;
        if (!SubmitWrite(entry, std::move(request), std::move(permit)))
            Quarantine(*entry);
        return;
    }
    if (entry->Progress.Phase == PveAdmissionPhase::AwaitingRdfArrival)
    {
        if (!entry->RdfHandoff || !entry->RdfDestination)
            return Quarantine(*entry);
        auto arrival = _native.ObserveRdfArrival(entry->Proposal, *entry->RdfHandoff, entry->Authority.Capture(),
                                                 &*entry->RdfDestination);
        if (!arrival)
            return;
        if (!arrival->Instance || arrival->Control != run.Control || arrival->Group != run.GroupGuid ||
            arrival->Destination.Id != entry->RdfDestination->Dungeon || arrival->Destination.Map != run.Map ||
            arrival->Destination.Difficulty != run.Difficulty || arrival->Actors.size() != 5 ||
            !arrival->ObservationPermit || !arrival->ObservationPermit->IsValid())
            return Quarantine(*entry);
        auto operation = _operationIds();
        if (!operation.IsValid() || entry->OperationIds.size() >= 128 || !entry->OperationIds.insert(operation).second)
            return Quarantine(*entry);
        entry->RdfArrival = std::move(arrival);
        // The source-proven physical observation is journaled as a fact, never as a replayable native action.
        PveRecordArrivalRequest request;
        request.Expected = run;
        request.Event.Operation = operation;
        request.Event.Step = "rdf-arrival";
        request.Event.NativeReference = entry->RdfArrival->Instance;
        request.Participants = entry->Proposal.Reservation.Participants;
        request.Instance = entry->RdfArrival->Instance;
        entry->Progress.Phase = PveAdmissionPhase::WritingRdfArrival;
        if (!SubmitWrite(entry, std::move(request), entry->RdfArrival->ObservationPermit))
            Quarantine(*entry);
        return;
    }

    if (entry->Progress.Phase == PveAdmissionPhase::AwaitingRdfArrival)
        return;  // Destination persistence, physical-arrival ACK and staging are separate next phases.
    if (entry->Progress.Phase == PveAdmissionPhase::WaitingRdf || entry->Progress.Phase == PveAdmissionPhase::Queued)
    {
        if (!entry->Lease.CanDispatch(run.Control, _now))
            return Quarantine(*entry);
        auto next = entry->QueueConfirmed ? _native.PlanRdfProposal(entry->Proposal, entry->Progress.NativeGroup,
                                                                    entry->RdfCommittedAnswers, _now)
                                          : _native.PlanRdfOperation(entry->Proposal, entry->Progress.NativeGroup,
                                                                     entry->RdfJoined, entry->QueueObserved, _now);
        if (!next)
            return;
        try
        {
            next->Id = _operationIds();
        }
        catch (...)
        {
            return Quarantine(*entry);
        }
        constexpr std::size_t maximumOperations = 128;
        if (!next->Id.IsValid() || entry->OperationIds.size() >= maximumOperations ||
            !entry->OperationIds.insert(next->Id).second || !next->Actor || next->PlannedAt != _now ||
            !std::any_of(entry->Proposal.Reservation.Participants.begin(),
                         entry->Proposal.Reservation.Participants.end(),
                         [&](auto const& member) { return member.Guid == next->Actor; }))
            return Quarantine(*entry);
        if ((next->Kind == PveRdfOperationKind::AnswerProposal) != entry->QueueConfirmed ||
            (entry->QueueConfirmed && (!next->ProposalSource || next->ProposalSource->Actor.Guid != next->Actor ||
                                       next->CommittedAnswers != entry->RdfCommittedAnswers)))
            return Quarantine(*entry);
        entry->RdfOperation = std::move(*next);
        entry->RdfDispatched = false;
        entry->RdfNativeAnswer.reset();
        PveTransitionRequest intent;
        intent.Expected = run;
        intent.Event.Operation = entry->RdfOperation.Id;
        intent.Event.Step = RdfStep(entry->RdfOperation.Kind, false);
        intent.Event.ActorGuid = entry->RdfOperation.Actor;
        intent.Event.NativeReference = entry->Proposal.Random->Category.CategoryId;
        intent.Event.Detail = "category=" + std::to_string(entry->Proposal.Random->Category.CategoryId) +
                              ";role=" + std::to_string(entry->RdfOperation.Role) +
                              ";planned=" + std::to_string(entry->RdfOperation.PlannedAt);
        if (entry->RdfOperation.Kind == PveRdfOperationKind::JoinQueue)
            intent.Event.Detail += ";previous-nonce=" + std::to_string(entry->RdfOperation.PreviousRoleNonce);
        if (entry->RdfOperation.RoleSource)
            intent.Event.Detail += ";nonce=" + std::to_string(entry->RdfOperation.RoleSource->Nonce) +
                                   ";revision=" + std::to_string(entry->RdfOperation.RoleSource->Revision);
        if (entry->RdfOperation.ProposalSource)
        {
            auto const& source = *entry->RdfOperation.ProposalSource;
            intent.Event.NativeReference = source.Id;
            intent.Event.Detail +=
                ";proposal=" + std::to_string(source.Id) + ";generation=" + std::to_string(source.Generation) +
                ";control=" + std::to_string(source.ControlEpoch) + ";spatial=" + std::to_string(source.SpatialEpoch) +
                ";roster=" + std::to_string(source.RosterRevision) +
                ";committed=" + std::to_string(entry->RdfCommittedAnswers.size());
        }
        intent.Participants = entry->Proposal.Reservation.Participants;
        intent.NextState = (entry->QueueConfirmed || entry->RdfOperation.Kind == PveRdfOperationKind::ConfirmQueue)
                               ? PveRunState::Queued
                               : PveRunState::Assembling;
        intent.NextMode = PveControlMode::Autonomous;
        intent.Difficulty = run.Difficulty;
        intent.ModeMask = run.ModeMask;
        entry->Progress.Phase = PveAdmissionPhase::WritingRdfIntent;
        if (!SubmitWrite(entry, std::move(intent), std::move(permit)))
            Quarantine(*entry);
    }
    else if (entry->Progress.Phase == PveAdmissionPhase::DispatchingRdf)
    {
        if (entry->RdfDispatched || !permit->IsValid() || !entry->Lease.CanDispatch(run.Control, _now))
            return Quarantine(*entry);
        entry->RdfDispatched = true;
        auto observed = _native.ApplyRdfOperation(entry->Proposal, entry->RdfOperation, entry->Progress.NativeGroup,
                                                  entry->Authority.Capture(), _now);
        if (!observed.Acknowledged)
            return Quarantine(*entry);
        if (entry->RdfOperation.Kind == PveRdfOperationKind::AnswerProposal)
        {
            auto const& before = entry->RdfOperation.ProposalSource;
            auto const& after = observed.ProposalAnswer;
            bool last = entry->RdfCommittedAnswers.size() == 4;
            if (!entry->QueueConfirmed || !before || !after || after->Actor != before->Actor ||
                after->Id != before->Id || after->Generation <= before->Generation || !after->Answered ||
                !after->Accepted || after->GroupGuid != entry->Progress.NativeGroup ||
                after->ControlEpoch != before->ControlEpoch || after->Role != before->Role ||
                after->SameGroupMembers != 5 || observed.Handoff.has_value() != last)
                return Quarantine(*entry);
            if (observed.Handoff &&
                (observed.Handoff->Control != run.Control || observed.Handoff->Operation != entry->RdfOperation.Id ||
                 observed.Handoff->Proposal != after->Id || observed.Handoff->Group != entry->Progress.NativeGroup ||
                 observed.Handoff->Answers.size() != 5))
                return Quarantine(*entry);
            entry->RdfNativeAnswer = *after;
            // Native final acceptance can already convert and teleport the party. Retain its exact proof
            // before checking an ACK permit; pre-entry readiness is no longer the correct context there.
            entry->RdfHandoff = std::move(observed.Handoff);
        }
        entry->QueueObserved = entry->QueueObserved || observed.QueueObserved;
        auto ackPermit = Permit(*entry);
        if (!ackPermit || !ackPermit->IsValid())
            return Quarantine(*entry);
        PveRunEvent event;
        event.Operation = entry->RdfOperation.Id;
        event.Step = RdfStep(entry->RdfOperation.Kind, true);
        event.ActorGuid = entry->RdfOperation.Actor;
        event.NativeReference = entry->RdfNativeAnswer           ? entry->RdfNativeAnswer->Id
                                : entry->RdfOperation.RoleSource ? entry->RdfOperation.RoleSource->Nonce
                                                                 : entry->Progress.NativeGroup;
        if (entry->RdfNativeAnswer)
            event.Detail = "proposal=" + std::to_string(entry->RdfNativeAnswer->Id) +
                           ";generation=" + std::to_string(entry->RdfNativeAnswer->Generation);
        if (entry->RdfHandoff)
            event.Detail += ";dungeon=" + std::to_string(entry->RdfHandoff->Destination.Id) +
                            ";map=" + std::to_string(entry->RdfHandoff->Destination.Map) +
                            ";difficulty=" + std::to_string(entry->RdfHandoff->Destination.Difficulty);
        entry->Progress.Phase = PveAdmissionPhase::WritingRdfAck;
        if (!SubmitWrite(entry, PveAckRequest{run, event, entry->Progress.NativeGroup}, std::move(ackPermit)))
            Quarantine(*entry);
    }
}

void PveRunController::PublishMapFrame(Entry& entry)
{
    auto& store = *_mapStore;
    auto const& run = entry.Progress.Run;
    auto now = std::max(_now, MonotonicNow());
    auto deadline = entry.Lease.DispatchDeadline(run.Control, now);
    bool raidReturn = run.State == PveRunState::Returning && entry.RaidReturn &&
                      entry.Progress.Phase != PveAdmissionPhase::Quarantined &&
                      entry.Progress.Phase != PveAdmissionPhase::RaidCleanupPending;
    bool raid = (entry.Progress.Phase == PveAdmissionPhase::RaidStaged || raidReturn) && entry.Proposal.Raid &&
                entry.RaidStage && !entry.RaidTransit && !entry.RdfArrival && entry.RaidStage->Matches(run);
    bool staged = entry.Progress.Phase == PveAdmissionPhase::RdfStaged && run.State == PveRunState::Staging;
    bool closing =
        (entry.Progress.Phase == PveAdmissionPhase::WritingRdfCompletion && run.State == PveRunState::Staging) ||
        ((entry.Progress.Phase == PveAdmissionPhase::RdfCompleted ||
          entry.Progress.Phase == PveAdmissionPhase::WritingRdfReturn) &&
         run.State == PveRunState::Completed) ||
        ((entry.Progress.Phase == PveAdmissionPhase::RdfReturning ||
          entry.Progress.Phase == PveAdmissionPhase::WritingRdfExitIntent ||
          entry.Progress.Phase == PveAdmissionPhase::DispatchingRdfExit ||
          entry.Progress.Phase == PveAdmissionPhase::AwaitingRdfExit ||
          entry.Progress.Phase == PveAdmissionPhase::WritingRdfExitAck ||
          entry.Progress.Phase == PveAdmissionPhase::WritingRdfCleanupIntent ||
          entry.Progress.Phase == PveAdmissionPhase::DispatchingRdfCleanup) &&
         run.State == PveRunState::Returning);
    if ((!raid && ((!staged && !closing) || !entry.RdfArrival)) || run.Mode != PveControlMode::Autonomous ||
        run.HumanControlSeen || !deadline)
    {
        store.Remove(run.Control);
        _ownershipStore->Remove(run.Control);
        return;
    }
    auto ownership = Permit(entry);
    if (!ownership || !ownership->IsValid())
        return Quarantine(entry);
    PveOwnedRunFrame owner;
    owner.Control = run.Control;
    owner.DatabaseRevision = run.Revision;
    owner.Group = run.GroupGuid;
    owner.ProfileId = run.Map;
    owner.ProfileVersion = run.ProfileVersion;
    owner.Instance = run.Instance;
    owner.Difficulty = run.Difficulty;
    owner.PublishedAt = now;
    owner.LeaseDeadline = deadline;
    owner.RunAuthority = entry.Authority.Capture();
    owner.Policy = entry.Proposal.Policy;
    auto const& initialActors = raid ? entry.Proposal.Actors : entry.RdfArrival->Actors;
    auto const& groupAuthority = raid ? entry.RaidStage->GroupAuthority : entry.RdfArrival->GroupAuthority;
    owner.GroupAuthority = groupAuthority;
    owner.State = run.State;
    owner.ReturnedActors = entry.RdfReturned;
    if (raidReturn)
    {
        if (entry.RaidReturn->Confirmed > entry.RaidReturn->Order.size())
            return Quarantine(entry);
        for (std::size_t i = 0; i < entry.RaidReturn->Confirmed; ++i)
            owner.ReturnedActors.push_back(entry.RaidReturn->Order[i].Actor);
    }
    for (auto const& member : entry.Proposal.Reservation.Participants)
    {
        auto initial = std::find_if(initialActors.begin(), initialActors.end(),
                                    [&](auto const& value) { return value.Ticket.Actor.Guid == member.Guid; });
        if (initial == initialActors.end())
            return Quarantine(entry);
        owner.Members.push_back({initial->Ticket.Actor, AssignedRole(member.Role), member.ControlEpoch,
                                 initial->ControlAuthority, member.Subgroup});
    }
    // Native ownership includes all original bindings and the current lease. It deliberately
    // precedes living/map readiness: a legal death/ghost transit is not an ownership transfer.
    if (!ownership->IsValid() || !_ownershipStore->Publish(owner, now))
        return Quarantine(entry);
    if (raidReturn)
    {
        store.Remove(run.Control);
        _ownershipStore->RemoveRecovery(run.Control);
        return;
    }
    PveRunRecoveryFrame recovery;
    recovery.Owner = std::move(owner);
    PveStagedRunFrame frame;
    frame.Control = run.Control;
    frame.DatabaseRevision = run.Revision;
    frame.Group = run.GroupGuid;
    frame.ProfileId = run.Map;
    frame.ProfileVersion = run.ProfileVersion;
    frame.Instance = run.Instance;
    frame.Difficulty = run.Difficulty;
    if (!raid)
        frame.Entrance = _native.ObserveRdfEntrance(entry.RdfArrival->Destination);
    frame.PublishedAt = now;
    frame.LeaseDeadline = deadline;
    frame.RunAuthority = entry.Authority.Capture();
    frame.Policy = entry.Proposal.Policy;
    frame.GroupAuthority = groupAuthority;
    auto& readiness = PveReadinessStore::Instance();
    // Request the complete roster in one pass, even if the first observation is pending.
    for (auto const& initial : initialActors)
        readiness.Request(initial.Ticket.Actor, initial.Ticket.Query, now);
    for (auto const& member : entry.Proposal.Reservation.Participants)
    {
        auto initial = std::find_if(initialActors.begin(), initialActors.end(),
                                    [&](auto const& value) { return value.Ticket.Actor.Guid == member.Guid; });
        if (initial == initialActors.end())
            return Quarantine(entry);
        auto generation = readiness.Request(initial->Ticket.Actor, initial->Ticket.Query, now);
        auto current = readiness.Read(initial->Ticket.Actor, generation, now);
        if (!current || current->ControlAuthority != initial->ControlAuthority ||
            current->AiControlEpoch != member.ControlEpoch)
        {
            store.Remove(run.Control);
            _ownershipStore->RemoveRecovery(run.Control);
            return;
        }
        recovery.Members.push_back(*current);
        frame.Members.push_back({AssignedRole(member.Role), std::move(*current)});
    }
    // Recovery facts remain usable while an original-instance corpse is legally on the exterior.
    // They describe native state only; a release decision still needs current map/event prerequisites.
    bool matchesRaid = raid && MatchesPveRaidMapOwner(recovery.Owner, frame, MonotonicNow());
    bool recovered = ownership->IsValid() && _ownershipStore->PublishRecovery(std::move(recovery), MonotonicNow());
    if (!recovered)
        _ownershipStore->RemoveRecovery(run.Control);
    // Death and recovery can retain ownership but cannot publish an incomplete living raid.
    // RDF completion still gates only RDF gameplay and never queries a non-LFG group.
    auto active = raid ? std::optional<bool>{} : _native.ObserveRdfGameplayActive(*entry.RdfArrival);
    if (raid ? !matchesRaid || !recovered : !staged || !active || !*active)
    {
        store.Remove(run.Control);
        return;
    }
    // Publishing these facts is not an intent/native effect and grants no gameplay permission.
    auto publishedAt = std::max(now, MonotonicNow());
    frame.PublishedAt = publishedAt;
    if (!frame.IsCurrent(publishedAt) || !ownership->IsValid() || !store.Publish(std::move(frame), publishedAt))
        store.Remove(run.Control);
}

bool PveRunController::Update(std::uint64_t now)
{
    if (_updating || !now || now < _now)
        return false;
    _updating = true;
    _now = now;
    _native.Update(now);
    _writes.Update(now);
    std::vector<std::shared_ptr<Entry>> entries;
    for (auto const& [id, entry] : _runs)
        entries.push_back(entry);
    for (auto const& entry : entries)
        if (_runs.contains(entry->Progress.Run.Control.Run))
        {
            Process(entry);
            if (_runs.contains(entry->Progress.Run.Control.Run))
                PublishMapFrame(*entry);
        }
    _updating = false;
    return true;
}

void PveRunController::Stop()
{
    _stopped = true;
    std::vector<PveId> readOnly;
    for (auto const& [id, entry] : _runs)
        if (!entry->Progress.DatabaseMayOwn && !entry->Progress.NativeMayExist)
            readOnly.push_back(id);
        else
            Quarantine(*entry);
    for (auto const& id : readOnly)
        Drop(id);
}

bool PveRunController::Holds(std::uint64_t actor) const { return _actors.contains(actor); }

std::vector<PveId> PveRunController::QuarantinedCleanupRuns() const
{
    std::vector<PveId> result;
    for (auto const& [id, entry] : _runs)
        if (entry->Progress.Phase == PveAdmissionPhase::Quarantined && entry->Progress.DatabaseMayOwn &&
            (entry->Progress.NativeGroup || !entry->Progress.NativeMayExist))
            result.push_back(id);
    return result;
}

std::vector<PveId> PveRunController::CleanupRuns() const
{
    auto result = QuarantinedCleanupRuns();
    for (auto const& [id, entry] : _runs)
        if (((entry->Progress.Phase == PveAdmissionPhase::RdfCleanupPending && entry->RdfReturned.size() == 5) ||
             (entry->Progress.Phase == PveAdmissionPhase::RaidCleanupPending && entry->RaidReturn &&
              entry->RaidReturn->Confirmed == entry->Progress.Run.LeaseCount)) &&
            entry->Progress.DatabaseMayOwn && entry->Progress.NativeGroup && entry->GroupCleanupOperation.IsValid())
            result.push_back(id);
    return result;
}

std::shared_ptr<PveRunCleanupContext const> PveRunController::CaptureCleanup(PveId const& run)
{
    auto found = _runs.find(run);
    if (found == _runs.end())
        return {};
    auto& entry = *found->second;
    auto const& control = entry.Progress.Run.Control;
    bool completed = entry.Progress.Phase == PveAdmissionPhase::RdfCleanupPending &&
                     entry.Progress.Run.State == PveRunState::Returning && entry.RdfReturned.size() == 5 &&
                     entry.GroupCleanupOperation.IsValid() && entry.GroupCleanupDispatched && entry.GroupCleanupBefore;
    bool raid = entry.Progress.Phase == PveAdmissionPhase::RaidCleanupPending && entry.RaidReturn &&
                entry.Progress.Run.State == PveRunState::Returning &&
                entry.RaidReturn->Confirmed == entry.Progress.Run.LeaseCount && entry.GroupCleanupOperation.IsValid() &&
                entry.GroupCleanupDispatched && entry.GroupCleanupBefore;
    if ((!completed && !raid && entry.Progress.Phase != PveAdmissionPhase::Quarantined) ||
        !entry.Progress.DatabaseMayOwn || (!entry.Progress.NativeGroup && entry.Progress.NativeMayExist) ||
        (!entry.Progress.Run.Revision && (entry.Progress.NativeGroup || entry.Progress.NativeMayExist)) ||
        !control.IsValid())
        return {};
    for (auto const& member : entry.Proposal.Reservation.Participants)
        if ((entry.Progress.Run.Revision ? !member.Generation
                                         : member.Generation >= std::numeric_limits<std::uint64_t>::max() - 1) ||
            !_claims->Owns(control, member.Guid))
            return {};
    auto context = std::make_shared<PveRunCleanupContext>();
    context->Control = control;
    context->CompletedRdfReturn = completed;
    context->CompletedRaidReturn = raid;
    context->ExpectedRevision = completed || raid ? entry.Progress.Run.Revision : 0;
    if (entry.GroupCleanupDispatched)
    {
        context->NativeCleanupOperation = entry.GroupCleanupOperation;
        context->NativeCleanupBefore = entry.GroupCleanupBefore;
    }
    context->ReservationOperation = entry.Proposal.Reservation.Event.Operation;
    context->ReservationStep = entry.Proposal.Reservation.Event.Step;
    context->ReservationAcknowledged = entry.Progress.Run.Revision != 0;
    context->NativeGroup = entry.Progress.NativeGroup;
    // NativeMayExist is set immediately before any native dispatch. Quarantined
    // entries cannot dispatch later; groupGUID0 alone never establishes this fact.
    context->Native = entry.Progress.NativeGroup ? PveCleanupNativeDisposition::KnownGroup
                                                 : PveCleanupNativeDisposition::NeverDispatched;
    context->Participants = entry.Proposal.Reservation.Participants;
    if (!context->ReservationAcknowledged)
        for (auto& member : context->Participants)
            ++member.Generation;  // Expected result of this original attempt, never an admission ACK.
    context->Authority = entry.CleanupAuthority.Capture();
    return context;
}

std::optional<PveAdmissionProgress> PveRunController::Inspect(PveId const& run) const
{
    auto found = _runs.find(run);
    return found == _runs.end() ? std::nullopt : std::optional(found->second->Progress);
}

bool PveRunController::AcknowledgeReleased(PveControlFence const& fence, bool durableClear, bool nativeClear)
{
    auto found = _runs.find(fence.Run);
    if (found == _runs.end() || found->second->Progress.Run.Control != fence ||
        (found->second->Progress.Phase != PveAdmissionPhase::Quarantined &&
         found->second->Progress.Phase != PveAdmissionPhase::RdfCleanupPending &&
         found->second->Progress.Phase != PveAdmissionPhase::RaidCleanupPending) ||
        !durableClear || !nativeClear ||
        (found->second->WriteTicket && _writes.Inspect(found->second->WriteTicket) &&
         !_writes.Inspect(found->second->WriteTicket)->Quarantined))
        return false;
    if (found->second->WriteTicket)
        _writes.AcknowledgeReconciled(found->second->WriteTicket);
    Drop(fence.Run);
    return true;
}
}  // namespace PlayerbotPve
