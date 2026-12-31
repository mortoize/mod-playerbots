/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_ONYXIA_WARDER_CONTACT_H
#define PLAYERBOTS_PVE_ONYXIA_WARDER_CONTACT_H

#include "PveOnyxiaWarderPlan.h"
#include "PveRouteApproach.h"

class Creature;

namespace PlayerbotPve
{
// First direct Flash Heal on the original warder's current tank, without a pull grant.
bool HasWarderHealBudget(Player& priest, Player& tank, Creature& enemy);

// Current original movement only. Caller still owns encounter, frame and party validation.
bool IsPveOnyxiaWarderMotion(Creature& unit, unsigned mode);

// Owner-map physical evidence, shared with the isolated original warder
// trial. Neither observation grants movement, an opening or a role.
struct PveWarderThrowObservation
{
    float Range = 0;
    bool InRange = false;
    bool Available = false;
    bool Facing = false;
};

PveWarderThrowObservation ObservePveWarderThrow(Player& tank, Creature& target);
std::optional<PveGroundPathObservation> ObservePveWarderStep(Player& tank, Creature& target,
                                                             PveGroundPathDiagnostic* diagnostic = nullptr);

struct PveWarderSpacing
{
    std::uint64_t Guid = 0;
    std::array<float, 3> Position{};
    float TankDistance = 0;
    float EnemyDistance = 0;
    float AggroRadius = 0;
    bool EnemyLos = false;
    bool TankLos = false;
};

struct PveWarderExposure
{
    std::uint64_t Guid = 0;
    std::uint32_t Spawn = 0;
    std::uint32_t Waypoint = 0;
    std::array<float, 3> Position{};
    float TankRange = 0;
    bool TankLos = false;
    bool NativeAssist = false;
    bool PatrolAssistRisk = false;
    std::vector<std::uint64_t> NativeAttack;
    std::vector<std::uint64_t> PatrolProximity;
    std::vector<PveWarderSpacing> Spacing;
    PveActorIdentity ProposedTank;
};

// Physical observation only. Requires every distinct raid actor in the same
// instance, stationary and cohesive. Includes both actual attack eligibility
// and projected patrol risk; neither is a grant to start an encounter.
std::optional<PveWarderExposure> ObservePveWarderExposure(Player& tank, Creature& warder,
                                                          std::span<Player* const> party, unsigned delay);

struct PveOnyxiaWarderContact
{
    PveStagedRunFrame Source;
    Milliseconds SampledAt = 0;
    PveAuthorityWitness RosterAuthority;
    std::array<PveActorIdentity, 2> Tanks{};
    std::uint16_t Goal = 0;
    std::uint64_t Actor = 0;
    std::uint64_t Target = 0;
    std::uint32_t TargetSpawn = 0;
    std::uint32_t AssistanceDelayMs = 0;
    float AssistanceRadius = 0;
    std::vector<PveWarderExposure> Warders;  // First is the actual clearance blocker.
    std::vector<std::uint64_t> OtherHelpers;
    bool UnobservedPatrol = false;
    bool UnassignedRisk = false;
    std::optional<OnyxiaWarder::Plan> Opening;
    OnyxiaWarder::Decision Evaluation;
};

// Synchronous owner-map evidence only. No path, attack, capacity or readiness
// grant. Re-evaluate the exact stationary cohort and its rejected next step.
std::optional<PveOnyxiaWarderContact> ObservePveOnyxiaWarderContact(Map& map, PveStagedRunFrame const& frame,
                                                                    PveRouteApproachDiagnostic* diagnostic = nullptr);
}  // namespace PlayerbotPve

#endif
