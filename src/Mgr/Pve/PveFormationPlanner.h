/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_FORMATION_PLANNER_H
#define PLAYERBOTS_PVE_FORMATION_PLANNER_H

#include "PveRunController.h"

namespace PlayerbotPve
{
struct PveFormationCandidate
{
    PveReadinessSnapshot Actor;
    // Profile-specific gear/capacity assessment; native statistics alone never imply Ready.
    Readiness Capacity = Readiness::Unknown;
};

struct PveFormationRequest
{
    std::uint32_t ProfileId = 0;
    std::uint32_t ProfileVersion = 0;
    std::string Profile;
    std::uint16_t Map = 0;
    std::uint8_t Difficulty = 0;
    bool Raid = false;
    Readiness Content = Readiness::Unknown;
    std::vector<RoleRequirement> Roles;
    std::optional<PveRdfPlan> Random;
};

struct PveFormationDecision
{
    ReadinessReport Composition;
    std::optional<PveRunProposal> Proposal;
};

// Native Wrath random categories only. Missing cohort coverage stays Unknown.
// This creates a request template, not capacity, actor ownership or native queue permission.
std::optional<PveFormationRequest> BuildPveRandomFormationRequest(PveRandomCategory category,
                                                                  std::vector<PveRandomMapReadiness> coverage = {});

// Initial formation/reservation only. Map-level Ready flags do not identify their assessed cohort.
Readiness EvaluatePveRandomCohortSource(PveRdfPlan const& plan, std::span<PveReadinessSnapshot const> actors,
                                        std::span<PveLeaseParticipant const> participants, std::uint32_t profileVersion,
                                        Milliseconds now);

// Value-only, bounded selection for an ungrouped headless cohort. This does not reserve actors,
// assign ownership/operation IDs, validate native admission or grant movement/pull permission.
// The world-side runtime must submit the result through ProposeAutonomousPveRun.
PveFormationDecision PlanPveFormation(PveFormationRequest const& request,
                                      std::span<PveFormationCandidate const> candidates, Milliseconds now);
}  // namespace PlayerbotPve

#endif
