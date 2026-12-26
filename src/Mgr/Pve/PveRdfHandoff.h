/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_RDF_HANDOFF_H
#define PLAYERBOTS_PVE_RDF_HANDOFF_H

#include "PveDestinationResolution.h"
#include "PveLfgProposal.h"
#include "PveNativeBindings.h"
#include "PveNativeLfgState.h"
#include "PveRunModel.h"

namespace PlayerbotPve
{
struct PveRunProposal;
class PveWritePermit;

struct PveRdfHandoff
{
    PveControlFence Control;
    PveId Operation;
    std::uint64_t Group = 0;
    std::uint32_t Proposal = 0;
    PveNativeLfgDestination Destination;
    Milliseconds ObservedAt = 0;
    std::uint64_t RosterRevision = 0;
    PveAuthorityWitness GroupAuthority;
    std::vector<PveLfgProposalReceipt> Answers;
};

struct PveRdfArrival
{
    PveControlFence Control;
    std::uint64_t Group = 0;
    PveNativeLfgDestination Destination;
    PveAuthorityWitness GroupAuthority;
    std::uint32_t Instance = 0;
    std::vector<PveReadinessSnapshot> Actors;
    PveNativeBindingSnapshot Binding;
    // ACK/staging observation lifetime only; never authorizes a pull, teleport or organizing effect.
    std::shared_ptr<PveWritePermit> ObservationPermit;
};

// World-only, bounded five actors, no native pointer retention. Capture does not prove a durable intent.
std::optional<PveRdfHandoff> ObserveOwnedPveRdfHandoff(PveRunProposal const& proposal, PveId const& operation,
                                                       std::uint32_t nativeProposal, std::uint64_t group);
// Permit only for lease retention and ACKs of an already observed effect during this exact transit.
// Never use it to create groups, answer a proposal, teleport, cast, pull or otherwise organize.
std::shared_ptr<PveWritePermit> ValidateOwnedPveRdfTransit(PveRunProposal const& proposal, PveRdfHandoff const& handoff,
                                                           PveAuthorityWitness const& run);
// Physical common-instance and fresh snapshot facts only. Not a pull/readiness/clear acknowledgement.
std::optional<PveRdfArrival> ObserveOwnedPveRdfArrival(PveRunProposal const& proposal, PveRdfHandoff const& handoff,
                                                       PveAuthorityWitness const& run,
                                                       PveDestinationResolution const* resolution = nullptr);
std::optional<PveDestinationResolution> ResolveOwnedPveRdfDestination(PveRunProposal const& proposal,
                                                                      PveRdfHandoff const& handoff,
                                                                      PveAuthorityWitness const& run);
// Lease retention/DB observations only. It tolerates readiness/resource changes and grants no action.
std::shared_ptr<PveWritePermit> ValidateOwnedPveRdfInstanceOwnership(PveRunProposal const& proposal,
                                                                     PveRdfArrival const& arrival,
                                                                     PveAuthorityWitness const& run);
}  // namespace PlayerbotPve

#endif
