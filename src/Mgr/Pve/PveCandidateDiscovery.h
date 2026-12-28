/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_CANDIDATE_DISCOVERY_H
#define PLAYERBOTS_PVE_CANDIDATE_DISCOVERY_H

#include <set>

#include "PveCombatStrategyConstraints.h"
#include "PveFormationPlanner.h"
#include "PveRoleEquipmentConstraints.h"

namespace PlayerbotPve
{
struct PveDiscoveryBatch
{
    bool Valid = false;
    std::size_t Requested = 0;
    std::size_t Pending = 0;
    std::size_t Unavailable = 0;
    std::vector<PveFormationCandidate> Candidates;
};

// Pointer-free observations for world-filtered random/headless identities. Requests never replace
// another live profile/owner request. This does not claim actors, assess capacity or submit a run.
inline PveDiscoveryBatch DiscoverPveFormationCandidates(PveReadinessStore& store, PveReadinessQuery const& query,
                                                        std::span<PveActorIdentity const> actors, Milliseconds now)
{
    PveDiscoveryBatch result;
    if (!now || !query.IsValid() || actors.size() > 128)
        return result;
    std::set<std::uint64_t> unique;
    for (auto const& actor : actors)
        if (!actor.IsValid() || actor.Human || !unique.insert(actor.Guid).second)
            return result;  // Validate the entire input before issuing any request.
    result.Valid = true;
    for (auto const& actor : actors)
    {
        auto generation = store.RequestDiscovery(actor, query, now);
        if (!generation)
        {
            ++result.Unavailable;
            continue;
        }
        ++result.Requested;
        auto observed = store.Read(actor, generation, now);
        if (!observed || observed->FormationAvailability == Readiness::Unknown)
        {
            ++result.Pending;
            continue;
        }
        if (observed->FormationAvailability != Readiness::Ready || !observed->Authority ||
            !observed->ControlAuthority || !observed->ControlAuthority->load(std::memory_order_acquire) ||
            EvaluatePveRoleEquipmentConstraints(*observed, observed->CandidateRole) == Readiness::NotReady)
        {
            ++result.Unavailable;
            continue;
        }
        auto behavior = EvaluatePveCombatStrategyConstraints(*observed);
        if (behavior == Readiness::Unknown)
        {
            ++result.Pending;
            continue;
        }
        if (behavior != Readiness::Ready)
        {
            ++result.Unavailable;
            continue;
        }
        // A current idle observation is not measured tank/heal/DPS capacity.
        result.Candidates.push_back({std::move(*observed), Readiness::Unknown});
    }
    return result;
}
}  // namespace PlayerbotPve

#endif
