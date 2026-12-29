/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_RDF_COMPLETION_H
#define PLAYERBOTS_PVE_RDF_COMPLETION_H

#include <array>
#include <optional>

#include "PveLfgReward.h"
#include "PveRdfHandoff.h"
#include "PveRunRepository.h"

namespace PlayerbotPve
{
struct PveRunProposal;

// Current native terminal observation, never a new pull, reward, teleport or cleanup grant.
// Native completion is independent of optional historical reward notices. Missing notices remain
// unknown; this observer never fabricates or replays rewards.
struct PveRdfCompletionObservation
{
    PveOwnedRunFrame Owner;
    PveNativeLfgDestination Destination;
    std::uint64_t Leader = 0;
    std::uint32_t Category = 0;
    Milliseconds ObservedAt = 0;
    PveReadinessSnapshot ContentSource;
    std::array<PveNativeLfgSnapshot, 5> Native;
    std::array<std::optional<PveLfgRewardObservation>, 5> Notifications;
    std::shared_ptr<PveWritePermit> ObservationPermit;
    bool IsConsistent(Milliseconds now) const;
    std::size_t NotificationCount() const;
};

// World owner only. Reuses independent map-produced recovery content after gameplay publication
// stops. Actual final currency/item delta, loot, return and release need separate proof.
std::optional<PveRdfCompletionObservation> ObserveOwnedPveRdfCompletion(PveRunProposal const& proposal,
                                                                        PveRdfArrival const& arrival,
                                                                        PveRunRecord const& current,
                                                                        PveAuthorityWitness const& run);
}  // namespace PlayerbotPve

#endif
