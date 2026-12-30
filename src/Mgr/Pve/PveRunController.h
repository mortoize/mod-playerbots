/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_RUN_CONTROLLER_H
#define PLAYERBOTS_PVE_RUN_CONTROLLER_H

#include <map>
#include <span>

#include "PveActorClaims.h"
#include "PveBindingBaseline.h"
#include "PveLfgCategory.h"
#include "PveLfgRoleCheck.h"
#include "PveNativeGroupPersistence.h"
#include "PveRaidTransit.h"
#include "PveRdfCompletion.h"
#include "PveRdfHandoff.h"
#include "PveRdfReturn.h"
#include "PveReadinessStore.h"
#include "PveWriteQueue.h"

namespace PlayerbotPve
{
struct PveRunCleanupContext;
struct PveOwnedRunFrame;
struct PveStagedRunFrame;

// World-thread observation of a single committed stage. A pre-cleared native save is never our clear.
class PveRaidCompletionTracker
{
public:
    std::shared_ptr<PveWritePermit> Observe(PveRaidStage const& stage, PveRunRecord const& run,
                                            PveOwnedRunFrame const& owner, PveStagedRunFrame const& frame,
                                            Milliseconds now);
    Milliseconds PendingAt() const { return _pendingAt; }

private:
    Milliseconds _pendingAt = 0;
    PveControlFence _control;
    std::uint64_t _group = 0;
    std::uint32_t _instance = 0;
    std::uint32_t _map = 0;
    std::uint8_t _difficulty = 0;
    PveAuthorityWitness _groupAuthority;
};
class PveRunMapStore;
class PveRunOwnershipStore;
enum class PveGroupOperationKind : std::uint8_t
{
    CreateGroup,
    ConvertToRaid,
    JoinMember,
    ConfigureMember
};

struct PveGroupOperation
{
    PveId Id;
    PveGroupOperationKind Kind = PveGroupOperationKind::CreateGroup;
    std::uint64_t Actor = 0;
};

// Exact source of a pre-group cohort assessment. This is not a capacity evaluator
// or a substitute for fresh native checks after group/strategy changes.
struct PveRdfCohortMember
{
    PveReadinessTicket Ticket;
    Role AssignedRole = Role::Unknown;
    std::uint64_t ControlEpoch = 0;
    std::uint64_t SpatialEpoch = 0;
    std::uint8_t ActiveSpec = 0;
    PveAuthorityWitness Authority;
    PveAuthorityWitness ControlAuthority;
};

struct PveRdfPlan
{
    PveRandomCategory Category;
    std::vector<PveRandomMapReadiness> Coverage;
    std::vector<PveRdfCohortMember> Cohort = {};
};

enum class PveRdfOperationKind : std::uint8_t
{
    JoinQueue,
    AnswerRole,
    ConfirmQueue,
    AnswerProposal
};

struct PveRdfOperation
{
    PveId Id;
    PveRdfOperationKind Kind = PveRdfOperationKind::JoinQueue;
    std::uint64_t Actor = 0;
    std::uint8_t Role = 0;
    Milliseconds PlannedAt = 0;
    std::uint64_t PreviousRoleNonce = 0;
    bool QueuePreviouslyObserved = false;
    std::optional<PveLfgRoleReceipt> RoleSource;
    std::optional<PveLfgProposalReceipt> ProposalSource = std::nullopt;
    // Only answers whose own native ACK and corresponding DB ACK already committed in this run.
    std::vector<PveLfgProposalReceipt> CommittedAnswers = {};
};

struct PveRdfNativeResult
{
    bool Acknowledged = false;
    bool QueueObserved = false;
    std::optional<PveLfgProposalReceipt> ProposalAnswer = std::nullopt;
    std::optional<PveRdfHandoff> Handoff = std::nullopt;
};

struct PveRunProposal
{
    PveReserveRequest Reservation;
    std::vector<PveReadinessSnapshot> Actors;
    std::vector<RoleRequirement> Roles;
    ReadinessReport Composition;
    std::uint32_t ProfileId = 0;
    std::uint64_t LeaderGuid = 0;
    PveId CreateOperation;
    PveAuthorityWitness Policy;
    std::vector<PveGroupOperation> GroupOperations;
    bool Raid = false;
    std::vector<PveNativeBindingSnapshot> FormationBindings;
    std::optional<PveRdfPlan> Random;
};

// Assign fresh operation IDs to this deterministic template before submission.
std::vector<PveGroupOperation> PlanPveGroupAssembly(PveRunProposal const& proposal);
bool ValidPveRunDifficulty(bool raid, std::size_t members, std::uint8_t difficulty);
bool ValidPveFormationBaseline(PveRunProposal const& proposal);

struct PveRunLimits
{
    std::size_t Dungeons = 2;
    std::size_t Raids = 1;
    std::uint8_t PoolPercent = 25;
};

enum class PveAdmissionPhase : std::uint8_t
{
    ReadingLeases,
    Reserving,
    Reserved,
    WritingIntent,
    CreatingGroup,
    WritingNativeAck,
    GroupCreated,
    Assembled,
    ReadyForTravel,
    WaitingRdf,
    WritingRdfIntent,
    DispatchingRdf,
    WritingRdfAck,
    Queued,
    ResolvingRdfDestination,
    WritingRdfDestination,
    AwaitingRdfArrival,
    WritingRdfArrival,
    RdfStaged,
    WritingRdfCompletion,
    RdfCompleted,
    WritingRdfReturn,
    RdfReturning,
    WritingRdfExitIntent,
    DispatchingRdfExit,
    AwaitingRdfExit,
    WritingRdfExitAck,
    WritingRdfCleanupIntent,
    DispatchingRdfCleanup,
    RdfCleanupPending,
    Quarantined,
    AtRaidEntrance,
    WritingRaidIntent,
    DispatchingRaidPortal,
    AwaitingRaidArrival,
    WritingRaidAck,
    WritingRaidArrival,
    RaidStaged,
    WritingRaidCompletion,
    RaidCompleted,
    WritingRaidReturn,
    RaidReturning,
    WritingRaidExitIntent,
    DispatchingRaidExit,
    AwaitingRaidExit,
    WritingRaidExitAck,
    WritingRaidCleanupIntent,
    DispatchingRaidCleanup,
    RaidCleanupPending
};

struct PveAdmissionProgress
{
    PveRunRecord Run;
    PveAdmissionPhase Phase = PveAdmissionPhase::ReadingLeases;
    std::uint64_t NativeGroup = 0;
    bool NativeMayExist = false;
    bool DatabaseMayOwn = false;
    std::size_t ConfirmedOperations = 0;
};

// Invoke only on the world thread. Each method resolves native objects for its current call.
enum class PveGroupNativeOutcome : std::uint8_t
{
    Unknown,
    // Provider proves rejection before entering any native mutation, not a failed/unknown effect.
    NotApplied,
    Applied
};

struct PveGroupNativeResult
{
    PveGroupNativeOutcome Outcome = PveGroupNativeOutcome::Unknown;
    std::uint64_t Group = 0;
};

class PveRunNativeApi
{
public:
    virtual ~PveRunNativeApi() = default;
    virtual std::optional<PveRaidReturn> PlanRaidReturn(PveRunProposal const&, PveRaidStage const&, Milliseconds)
    {
        return std::nullopt;
    }
    virtual bool DispatchRaidExit(PveRaidStage const&, PveRaidReturn&, Milliseconds) { return false; }
    virtual bool ObserveRaidExit(PveRaidStage const&, PveRaidReturn const&) { return false; }
    virtual std::optional<PveNativeGroupPersistenceSnapshot> BeforeRaidCleanup(PveRaidStage const&,
                                                                               PveRaidReturn const&,
                                                                               PveOwnedRunFrame const&)
    {
        return std::nullopt;
    }
    virtual bool CleanupRaid(PveRaidStage const&, PveRaidReturn const&, PveOwnedRunFrame const&, PveId const&)
    {
        return false;
    }
    virtual void Update(Milliseconds) {}
    virtual void Retire(PveControlFence const&) {}
    virtual std::shared_ptr<PveWritePermit> Validate(PveRunProposal const& proposal, std::uint64_t ownedGroup,
                                                     PveAuthorityWitness const& run, std::uint64_t now) = 0;
    // Formation intents/ACKs retain logical ownership; native effects still need fresh Validate proof.
    virtual std::shared_ptr<PveWritePermit> ValidateFormationOwner(PveRunProposal const& proposal,
                                                                   std::uint64_t ownedGroup,
                                                                   PveAuthorityWitness const& run, std::uint64_t now)
    {
        return Validate(proposal, ownedGroup, run, now);
    }
    virtual std::optional<std::vector<PveReadinessSnapshot>> RefreshFormationActors(PveRunProposal const& proposal,
                                                                                    std::uint64_t,
                                                                                    PveAuthorityWitness const&,
                                                                                    std::uint64_t)
    {
        return proposal.Actors;
    }
    virtual std::optional<std::uint64_t> CreateGroup(PveRunProposal const& proposal) = 0;
    virtual bool ObserveGroup(PveRunProposal const& proposal, std::uint64_t group) = 0;
    virtual std::optional<std::uint64_t> ApplyGroupOperation(PveRunProposal const& proposal,
                                                             PveGroupOperation const& operation, std::uint64_t)
    {
        return operation.Kind == PveGroupOperationKind::CreateGroup ? CreateGroup(proposal) : std::nullopt;
    }
    virtual PveGroupNativeResult ApplyGroupOperationDetailed(PveRunProposal const& proposal,
                                                             PveGroupOperation const& operation, std::uint64_t group)
    {
        auto result = ApplyGroupOperation(proposal, operation, group);
        // Legacy providers cannot establish NotApplied merely by returning no GUID.
        return result && *result ? PveGroupNativeResult{PveGroupNativeOutcome::Applied, *result}
                                 : PveGroupNativeResult{};
    }
    virtual bool ObserveGroupOperation(PveRunProposal const& proposal, PveGroupOperation const& operation,
                                       std::uint64_t group)
    {
        return operation.Kind == PveGroupOperationKind::CreateGroup && ObserveGroup(proposal, group);
    }
    virtual std::shared_ptr<PveWritePermit> ValidateRdf(PveRunProposal const&, std::uint64_t,
                                                        PveAuthorityWitness const&, std::uint64_t, bool)
    {
        return {};
    }
    virtual std::optional<PveRdfOperation> PlanRdfOperation(PveRunProposal const&, std::uint64_t, bool, bool,
                                                            std::uint64_t)
    {
        return std::nullopt;
    }
    // Controller may call this only after its exact queue-confirmation DB ACK commits.
    virtual std::optional<PveRdfOperation> PlanRdfProposal(PveRunProposal const&, std::uint64_t,
                                                           std::span<PveLfgProposalReceipt const>, std::uint64_t)
    {
        return std::nullopt;
    }
    virtual std::shared_ptr<PveWritePermit> ValidateRdfTransit(PveRunProposal const&, PveRdfHandoff const&,
                                                               PveAuthorityWitness const&)
    {
        return {};
    }
    virtual std::optional<PveDestinationResolution> ResolveRdfDestination(PveRunProposal const&, PveRdfHandoff const&,
                                                                          PveAuthorityWitness const&)
    {
        return std::nullopt;
    }
    virtual std::shared_ptr<PveWritePermit> ValidateRdfInstanceOwnership(PveRunProposal const&, PveRdfArrival const&,
                                                                         PveAuthorityWitness const&)
    {
        return {};
    }
    // Current world-owned native activity fact, checked only together with fresh instance ownership.
    // Unknown/finished suppresses staged gameplay publication; logical recovery ownership remains.
    virtual std::optional<bool> ObserveRdfGameplayActive(PveRdfArrival const&) { return std::nullopt; }
    virtual std::optional<PveRdfCompletionObservation> ObserveRdfCompletion(PveRunProposal const&, PveRdfArrival const&,
                                                                            PveRunRecord const&,
                                                                            PveAuthorityWitness const&)
    {
        return std::nullopt;
    }
    virtual std::optional<PveRdfReturnOperation> PlanRdfReturn(PveRunProposal const&, PveRdfArrival const&,
                                                               PveRunRecord const&, PveAuthorityWitness const&,
                                                               std::span<PveActorIdentity const>)
    {
        return std::nullopt;
    }
    virtual PveRdfReturnDispatch DispatchRdfReturn(PveRunProposal const&, PveRdfArrival const&, PveRunRecord const&,
                                                   PveRdfReturnOperation const&)
    {
        return PveRdfReturnDispatch::Unknown;
    }
    virtual std::optional<bool> ObserveRdfReturn(PveRunProposal const&, PveRdfArrival const&, PveRunRecord const&,
                                                 PveRdfReturnOperation const&)
    {
        return std::nullopt;
    }
    virtual bool CanCleanupRdf(PveRunProposal const&, PveRdfArrival const&, PveRunRecord const&,
                               PveAuthorityWitness const&, std::span<PveActorIdentity const>)
    {
        return false;
    }
    virtual std::optional<PveNativeGroupPersistenceSnapshot> ObserveCleanupDatabaseBefore(
        PveRunProposal const&, PveRdfArrival const&, PveRunRecord const&, PveAuthorityWitness const&,
        std::span<PveActorIdentity const>)
    {
        return std::nullopt;
    }
    // False proves the native call was not entered. A successful call is never repeated.
    virtual bool CleanupRdf(PveRunProposal const&, PveRdfArrival const&, PveRunRecord const&,
                            PveAuthorityWitness const&, std::span<PveActorIdentity const>, PveId const&)
    {
        return false;
    }
    virtual std::optional<PveNativeEntrance> ObserveRdfEntrance(PveNativeLfgDestination const&) { return std::nullopt; }
    virtual std::optional<PveRdfArrival> ObserveRdfArrival(PveRunProposal const&, PveRdfHandoff const&,
                                                           PveAuthorityWitness const&,
                                                           PveDestinationResolution const* = nullptr)
    {
        return std::nullopt;
    }
    // Called at most once after this exact operation's intent commits. A false result is never replayed.
    virtual PveRdfNativeResult ApplyRdfOperation(PveRunProposal const&, PveRdfOperation const&, std::uint64_t,
                                                 PveAuthorityWitness const&, std::uint64_t)
    {
        return {};
    }
    virtual std::shared_ptr<PveWritePermit> ValidateRaidOwnership(PveRunProposal const&, PveRaidStage&,
                                                                  PveAuthorityWitness const&, Milliseconds)
    {
        return {};
    }
    virtual std::shared_ptr<PveWritePermit> ValidateRaidTransit(PveRunProposal const&, PveRaidTransit const&,
                                                                PveAuthorityWitness const&, Milliseconds)
    {
        return {};
    }
    virtual std::optional<bool> DispatchRaidPortal(PveRunProposal const&, PveRaidTransit&, PveAuthorityWitness const&,
                                                   Milliseconds)
    {
        return false;
    }
    virtual std::optional<PveRaidArrivalProof> ObserveRaidArrival(PveRunProposal const&, PveRaidTransit const&,
                                                                  PveAuthorityWitness const&, Milliseconds)
    {
        return std::nullopt;
    }
    virtual std::optional<bool> CanTravel(PveRunProposal const&, std::uint64_t, PveAuthorityWitness const&,
                                          std::uint64_t)
    {
        return std::nullopt;
    }
};

// World-owned admission and persisted native group operations. Retain uncertain claims for reconciliation.
class PveRunController
{
public:
    PveRunController(PveRunRepository& repository, PveRunNativeApi& native, std::uint32_t realm, PveId boot,
                     PveRunLimits limits = {}, std::shared_ptr<PveActorClaims> claims = {},
                     std::function<PveId()> operationIds = {});
    ~PveRunController();
    PveRunController(PveRunController const&) = delete;
    PveRunController& operator=(PveRunController const&) = delete;

    bool Submit(PveRunProposal proposal, std::size_t eligiblePool, std::uint64_t now);
    bool Update(std::uint64_t now);
    void Stop();
    bool Holds(std::uint64_t actor) const;
    std::size_t Runs() const { return _runs.size(); }
    std::optional<PveAdmissionProgress> Inspect(PveId const& run) const;
    // Both proofs must follow settled DB work and exact run/boot/lease/native-state reconciliation.
    bool AcknowledgeReleased(PveControlFence const& fence, bool durableClear, bool nativeClear);
    std::vector<PveId> QuarantinedCleanupRuns() const;
    std::vector<PveId> CleanupRuns() const;
    std::shared_ptr<PveRunCleanupContext const> CaptureCleanup(PveId const& run);

private:
    struct Entry;
    PveRunRepository& _repository;
    PveRunNativeApi& _native;
    PveWriteQueue _writes;
    std::uint32_t _realm;
    PveId _boot;
    PveRunLimits _limits;
    std::shared_ptr<PveActorClaims> _claims;
    std::shared_ptr<PveRunMapStore> _mapStore;
    std::shared_ptr<PveRunOwnershipStore> _ownershipStore;
    std::function<PveId()> _operationIds;
    std::map<PveId, std::shared_ptr<Entry>> _runs;
    std::map<std::uint64_t, PveId> _actors;
    std::uint64_t _now = 0;
    bool _stopped = false;
    bool _updating = false;

    static bool Valid(PveRunProposal const& proposal);
    void Process(std::shared_ptr<Entry> const& entry);
    void PublishMapFrame(Entry& entry);
    void Quarantine(Entry& entry);
    void Drop(PveId const& run);
    bool SubmitWrite(std::shared_ptr<Entry> const& entry, PveWriteRequest request,
                     std::shared_ptr<PveWritePermit> permit);
    void ObserveWrite(std::shared_ptr<Entry> const& entry);
    std::shared_ptr<PveWritePermit> Permit(Entry& entry);
    bool RefreshFormation(Entry& entry);
    void ProcessRaidTransit(std::shared_ptr<Entry> const& entry, std::shared_ptr<PveWritePermit> permit);
    void ProcessRaidReturn(std::shared_ptr<Entry> const& entry, std::shared_ptr<PveWritePermit> permit);
    void ProcessRdf(std::shared_ptr<Entry> const& entry, std::shared_ptr<PveWritePermit> permit);
};
}  // namespace PlayerbotPve

#endif
