/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_RDF_COMPLETION_H
#define PLAYERBOTS_PVE_RDF_COMPLETION_H

#include <array>

#include "PveLfgReward.h"
#include "PveRdfHandoff.h"
#include "PveRunRepository.h"

namespace PlayerbotPve
{
struct PveRunProposal;

// Current native terminal observation, never a new pull, reward, teleport or cleanup grant.
// The initial producer requires all five original reward notifications; denied/missing branches
// remain unknown until their explicit settlement policy is implemented.
struct PveRdfCompletionObservation
{
    PveOwnedRunFrame Owner;
    PveNativeLfgDestination Destination;
    std::uint64_t Leader = 0;
    std::uint32_t Category = 0;
    Milliseconds ObservedAt = 0;
    PveReadinessSnapshot ContentSource;
    std::array<PveNativeLfgSnapshot, 5> Native;
    std::array<PveLfgRewardObservation, 5> Notifications;
    std::shared_ptr<PveWritePermit> ObservationPermit;
    bool IsConsistent(Milliseconds now) const;
};

// World owner only. Reuses independent map-produced recovery content after gameplay publication
// stops. Actual final currency/item delta, loot, return and release need separate proof.
std::optional<PveRdfCompletionObservation> ObserveOwnedPveRdfCompletion(PveRunProposal const& proposal,
                                                                        PveRdfArrival const& arrival,
                                                                        PveRunRecord const& current,
                                                                        PveAuthorityWitness const& run);
}  // namespace PlayerbotPve

#endif
