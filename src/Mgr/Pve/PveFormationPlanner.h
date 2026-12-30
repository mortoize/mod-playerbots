/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_FORMATION_PLANNER_H
#define PLAYERBOTS_PVE_FORMATION_PLANNER_H

#include <functional>

#include "PveRunController.h"

namespace PlayerbotPve
{
// World-thread facts for one discovery pass. Native queue checks run again after group creation.
struct PveRandomApplicant
{
    PveActorIdentity Actor;
    float AverageItemLevel = 0.0f;
    std::uint8_t Team = 0;
    std::uint8_t DungeonDifficulty = 0;
    std::uint8_t Expansion = 0;
};

struct PveFormationCandidate
{
    PveReadinessSnapshot Actor;
    // Profile-specific gear/capacity assessment; native statistics alone never imply Ready.
    Readiness Capacity = Readiness::Unknown;
    std::optional<PveRandomApplicant> Applicant = std::nullopt;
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

// One synchronous world observation. A missing actor/observation is ineligible for this pass.
struct PveRaidApplicant
{
    PveActorIdentity Actor;
    std::uint8_t Team = 0;
    std::uint8_t Expansion = 0;
    std::uint8_t Difficulty = 0;
    std::uint32_t Instance = 0;
    float AverageItemLevel = 0.0f;
    std::uint32_t EntranceTrigger = 0;
};

struct PveRaidEntryWindow
{
    std::uint32_t Map = 0;
    std::uint8_t Difficulty = 0;
    std::uint32_t MaximumPlayers = 0;
    std::uint32_t Expansion = 0;
    std::uint32_t MinimumLevel = 0;
    std::uint32_t MaximumLevel = 0;
    std::uint16_t MinimumItemLevel = 0;
};

// Exact same-destination normal Onyxia roster. A successful baseline measurement can veto
// unsuitable proposals but cannot grant capacity. Span lifetime is limited to this call.
using PveOnyxiaEntryProbe = std::function<bool(std::span<PveReadinessSnapshot const>)>;

// Formation only. Exact native bindings, schedule and post-group admission remain mandatory.
PveFormationDecision PlanPveRaidEntry(PveFormationRequest const& request,
                                      std::span<PveFormationCandidate const> candidates,
                                      PveRaidEntryWindow const& window, std::span<PveRaidApplicant const> applicants,
                                      Milliseconds now, bool allowCrossFaction, PveOnyxiaEntryProbe const& probe = {});

// One cursor per raid map. A declared profile yields a blocked template for diagnostics only.
std::optional<PveFormationRequest> NextPveRaidFormationRequest(std::uint32_t map, std::uint32_t version,
                                                               std::uint8_t& nextDifficulty);

// Native Wrath random categories only. Missing cohort coverage stays Unknown.
// This creates a request template, not capacity, actor ownership or native queue permission.
std::optional<PveFormationRequest> BuildPveRandomFormationRequest(PveRandomCategory category,
                                                                  std::vector<PveRandomMapReadiness> coverage = {});

using PveRandomAccessProbe = std::function<Readiness(PveRandomDungeonSlot const&, PveFormationCandidate const&)>;

// Select a prospective 1/1/3 party with a common native level window. Keep all category slots,
// capacity states and assessment requirements. A level match never grants queue admission.
// With a probe, fill each open role from actors with access to that same destination.
// Access must be independent of other members (the sole tank will lead).
std::vector<PveFormationCandidate> SelectPveRandomLevelCohort(PveFormationRequest const& request,
                                                              std::span<PveFormationCandidate const> candidates,
                                                              std::span<PveRandomLevelWindow const> windows,
                                                              Milliseconds now, bool allowCrossFaction = false,
                                                              PveRandomAccessProbe const& access = {});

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
