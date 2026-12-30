/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_CANDIDATE_DISCOVERY_H
#define PLAYERBOTS_PVE_CANDIDATE_DISCOVERY_H

#include <array>
#include <set>

#include "LFG.h"
#include "PveCombatStrategyConstraints.h"
#include "PveFormationPlanner.h"
#include "PveRoleEquipmentConstraints.h"

namespace PlayerbotPve
{
// Native prerequisites for discovery only. Ready is not a performance assessment.
Readiness EvaluatePveRandomPrerequisites(PveReadinessSnapshot const& actor);

// A profile evaluator runs synchronously on the actual five snapshots, in selector order.
// Missing individual measurements or a missing group mechanics plan cannot approve a slot.
struct PveRandomSlotAssessment
{
    std::array<Readiness, 5> Capacity{Readiness::Unknown, Readiness::Unknown, Readiness::Unknown, Readiness::Unknown,
                                      Readiness::Unknown};
    Readiness Mechanics = Readiness::Unknown;
};

using PveRandomSlotEvaluator = PveRandomSlotAssessment (*)(PveRandomDungeonSlot const&,
                                                           std::span<PveFormationCandidate const>);

// Call on the output of SelectPveRandomLevelCohort. No old coverage is transferred to a new selection.
std::optional<PveFormationRequest> AssessPveRandomFormation(PveRandomCategory const& category,
                                                            std::span<PveFormationCandidate> selected,
                                                            std::span<PveRandomLevelWindow const> windows,
                                                            PveRandomAccessProbe const& access, Milliseconds now,
                                                            PveRandomSlotEvaluator evaluate = nullptr);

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
        // Exclude known preparation failures before selecting by GUID. Otherwise a single
        // under-equipped tank can indefinitely hide an eligible second tank.
        if (query.ProfileId == lfg::RANDOM_DUNGEON_NORMAL_WOTLK || query.ProfileId == lfg::RANDOM_DUNGEON_HEROIC_WOTLK)
        {
            auto preparation = EvaluatePveRandomPrerequisites(*observed);
            if (preparation != Readiness::Ready)
            {
                if (preparation == Readiness::NotReady)
                    ++result.Unavailable;
                else
                    ++result.Pending;
                continue;
            }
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
