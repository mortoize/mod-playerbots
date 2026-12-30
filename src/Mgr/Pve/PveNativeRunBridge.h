/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_NATIVE_RUN_BRIDGE_H
#define PLAYERBOTS_PVE_NATIVE_RUN_BRIDGE_H

#include "PveRunController.h"

class Player;

namespace PlayerbotPve
{
// World owner, pre-entry only. Never starts an item cast or mutates a save.
bool HasPveRaidHearthstone(Player* player, PveActorIdentity const& actor);
class PveNativeCleanupPersistence;
struct PveRecoveryNativeProof;

class PveNativeRunBridge : public PveRunNativeApi
{
public:
    using Eligibility = std::function<bool(Player*)>;
    using FormationPolicy = std::function<bool(PveRunProposal const&)>;
    explicit PveNativeRunBridge(Eligibility eligibility = {}, FormationPolicy formation = {});
    ~PveNativeRunBridge() override;
    std::optional<PveRaidReturn> PlanRaidReturn(PveRunProposal const&, PveRaidStage const&, Milliseconds) override;
    bool DispatchRaidExit(PveRaidStage const&, PveRaidReturn&, Milliseconds) override;
    bool ObserveRaidExit(PveRaidStage const&, PveRaidReturn const&) override;
    std::optional<PveNativeGroupPersistenceSnapshot> BeforeRaidCleanup(PveRaidStage const&, PveRaidReturn const&,
                                                                       PveOwnedRunFrame const&) override;
    bool CleanupRaid(PveRaidStage const&, PveRaidReturn const&, PveOwnedRunFrame const&, PveId const&) override;
    void Update(Milliseconds now) override;
    void Retire(PveControlFence const& control) override;
    void StopPersistence();
    PveRecoveryNativeProof ObserveCleanupDatabaseAfter(PveStoredRun const& stopped, PveAuthorityWitness const& policy);

    std::shared_ptr<PveWritePermit> ValidateFormationOwner(PveRunProposal const& proposal, std::uint64_t ownedGroup,
                                                           PveAuthorityWitness const& run, std::uint64_t now) override;
    std::optional<std::vector<PveReadinessSnapshot>> RefreshFormationActors(PveRunProposal const& proposal,
                                                                            std::uint64_t ownedGroup,
                                                                            PveAuthorityWitness const& run,
                                                                            std::uint64_t now) override;
    std::shared_ptr<PveWritePermit> ValidateRdf(PveRunProposal const& proposal, std::uint64_t ownedGroup,
                                                PveAuthorityWitness const& run, std::uint64_t now,
                                                bool started) override;
    std::optional<PveRdfOperation> PlanRdfOperation(PveRunProposal const& proposal, std::uint64_t group, bool joined,
                                                    bool queueObserved, std::uint64_t now) override;
    PveRdfNativeResult ApplyRdfOperation(PveRunProposal const& proposal, PveRdfOperation const& operation,
                                         std::uint64_t group, PveAuthorityWitness const& run,
                                         std::uint64_t now) override;
    std::optional<PveRdfOperation> PlanRdfProposal(PveRunProposal const& proposal, std::uint64_t group,
                                                   std::span<PveLfgProposalReceipt const> committed,
                                                   std::uint64_t now) override;
    std::shared_ptr<PveWritePermit> ValidateRdfTransit(PveRunProposal const& proposal, PveRdfHandoff const& handoff,
                                                       PveAuthorityWitness const& run) override;
    std::optional<PveDestinationResolution> ResolveRdfDestination(PveRunProposal const& proposal,
                                                                  PveRdfHandoff const& handoff,
                                                                  PveAuthorityWitness const& run) override;
    std::shared_ptr<PveWritePermit> ValidateRdfInstanceOwnership(PveRunProposal const& proposal,
                                                                 PveRdfArrival const& arrival,
                                                                 PveAuthorityWitness const& run) override;
    std::optional<bool> ObserveRdfGameplayActive(PveRdfArrival const& arrival) override;
    std::optional<PveRdfCompletionObservation> ObserveRdfCompletion(PveRunProposal const& proposal,
                                                                    PveRdfArrival const& arrival,
                                                                    PveRunRecord const& current,
                                                                    PveAuthorityWitness const& run) override;
    std::optional<PveRdfReturnOperation> PlanRdfReturn(PveRunProposal const& proposal, PveRdfArrival const& arrival,
                                                       PveRunRecord const& current, PveAuthorityWitness const& run,
                                                       std::span<PveActorIdentity const> returned) override;
    PveRdfReturnDispatch DispatchRdfReturn(PveRunProposal const& proposal, PveRdfArrival const& arrival,
                                           PveRunRecord const& current,
                                           PveRdfReturnOperation const& operation) override;
    std::optional<bool> ObserveRdfReturn(PveRunProposal const& proposal, PveRdfArrival const& arrival,
                                         PveRunRecord const& current, PveRdfReturnOperation const& operation) override;
    bool CanCleanupRdf(PveRunProposal const& proposal, PveRdfArrival const& arrival, PveRunRecord const& current,
                       PveAuthorityWitness const& run, std::span<PveActorIdentity const> returned) override;
    std::optional<PveNativeGroupPersistenceSnapshot> ObserveCleanupDatabaseBefore(
        PveRunProposal const& proposal, PveRdfArrival const& arrival, PveRunRecord const& current,
        PveAuthorityWitness const& run, std::span<PveActorIdentity const> returned) override;
    bool CleanupRdf(PveRunProposal const& proposal, PveRdfArrival const& arrival, PveRunRecord const& current,
                    PveAuthorityWitness const& run, std::span<PveActorIdentity const> returned,
                    PveId const& operation) override;
    std::optional<PveNativeEntrance> ObserveRdfEntrance(PveNativeLfgDestination const& destination) override;
    std::optional<PveRdfArrival> ObserveRdfArrival(PveRunProposal const& proposal, PveRdfHandoff const& handoff,
                                                   PveAuthorityWitness const& run,
                                                   PveDestinationResolution const* resolution = nullptr) override;
    std::shared_ptr<PveWritePermit> ValidateRaidOwnership(PveRunProposal const& proposal, PveRaidStage& stage,
                                                          PveAuthorityWitness const& run, Milliseconds now) override;
    // World owner only. Physical roster and save evidence, never authority to dispatch or acknowledge.
    std::optional<PveNativeBindingSnapshot> ObserveRaidTransitRoster(PveRunProposal const& proposal,
                                                                     PveRaidTransit const& transit);
    std::shared_ptr<PveWritePermit> ValidateRaidTransit(PveRunProposal const& proposal, PveRaidTransit const& transit,
                                                        PveAuthorityWitness const& run, Milliseconds now) override;
    std::optional<bool> DispatchRaidPortal(PveRunProposal const& proposal, PveRaidTransit& transit,
                                           PveAuthorityWitness const& run, Milliseconds leaseDeadline) override;
    std::optional<PveRaidArrivalProof> ObserveRaidArrival(PveRunProposal const& proposal, PveRaidTransit const& transit,
                                                          PveAuthorityWitness const& run, Milliseconds now) override;
    std::optional<bool> CanTravel(PveRunProposal const& proposal, std::uint64_t ownedGroup,
                                  PveAuthorityWitness const& run, std::uint64_t now) override;
    std::shared_ptr<PveWritePermit> Validate(PveRunProposal const& proposal, std::uint64_t ownedGroup,
                                             PveAuthorityWitness const& run, std::uint64_t now) override;
    std::optional<std::uint64_t> CreateGroup(PveRunProposal const& proposal) override;
    bool ObserveGroup(PveRunProposal const& proposal, std::uint64_t group) override;
    std::optional<std::uint64_t> ApplyGroupOperation(PveRunProposal const& proposal, PveGroupOperation const& operation,
                                                     std::uint64_t group) override;
    PveGroupNativeResult ApplyGroupOperationDetailed(PveRunProposal const& proposal, PveGroupOperation const& operation,
                                                     std::uint64_t group) override;
    bool ObserveGroupOperation(PveRunProposal const& proposal, PveGroupOperation const& operation,
                               std::uint64_t group) override;

private:
    PveRdfNativeResult ApplyRdfProposalOperation(PveRunProposal const& proposal, PveRdfOperation const& operation,
                                                 std::uint64_t group, PveAuthorityWitness const& run,
                                                 std::uint64_t now);
    std::shared_ptr<PveWritePermit> ValidateImpl(PveRunProposal const& proposal, std::uint64_t ownedGroup,
                                                 PveAuthorityWitness const& run, std::uint64_t now, bool rdfStarted);
    std::unique_ptr<PveNativeCleanupPersistence> _persistence;
    PveNativeCleanupPersistence& Persistence();
    Eligibility _eligible;
    FormationPolicy _formation;
};
}  // namespace PlayerbotPve

#endif
