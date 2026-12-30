/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_UK_FORGE_ASSISTANCE_H
#define PLAYERBOTS_PVE_UK_FORGE_ASSISTANCE_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "PveOrderedPackGoals.h"
#include "PveUkForgePatrol.h"

class Creature;
class Player;
class Unit;

namespace PlayerbotPve
{
// Reset cadence and critical chance at the same shared armor floor as the conditional stages.
// These estimates omit avoidance, parry frequency and the distribution of damage rolls.
struct PveUkForgeNominalStages
{
    double PhysicalStage = 0.0;
    double FireStageWithCritical = 0.0;
};

// Conditional stages for one tank, with every supplied source active for the whole window.
// Overlapping control losses are capped at the horizon. No heals or avoidance are assumed.
struct PveUkForgeTankWindow
{
    std::uint32_t HorizonMs = 0;
    std::uint32_t MinimumArmor = 0;
    std::uint64_t PhysicalStage = 0;
    std::uint64_t FireStageWithCritical = 0;
    std::uint32_t ActionLostMs = 0;
    std::uint32_t MainhandLostMs = 0;
    std::uint32_t SecondaryCleaveOpportunities = 0;
    // Unavailable if any source lacks a complete nominal estimate.
    std::optional<PveUkForgeNominalStages> Nominal;
};

bool IsPveUkForgeMember(Creature& source, std::uint32_t phase);

// A valid prefix of completed masters and a suffix of quiet live masters are required.
// The map observation additionally validates runtime homes, AI and loaded corpse timers.
std::optional<std::uint16_t> SelectPveUkQuietForgeGoal(PveOrderedPackSnapshot const& snapshot, Milliseconds now);
std::optional<std::uint16_t> ObservePveUkQuietForgeGoal(Map& map, std::uint32_t phase);

// Nine workers, five smiths and at most the next quiet normal-mode master.
// Assistance/proximity still report other living masters as hazards.
inline constexpr std::size_t MaximumPveUkForgeDamageSources = 15;
bool IsPveUkForgeDamageSource(Creature& source, std::uint32_t phase);

std::optional<PveUkForgeTankWindow> ObservePveUkForgeTankWindow(std::span<Creature* const> sources, Player& tank,
                                                                std::uint32_t phase, std::uint32_t horizonMs);

// Remaining native linear leg, relative to the current spline clock. No next waypoint inferred.
std::optional<std::vector<PveUkForgePatrolPoint>> ObservePveUkForgePatrolLeg(Creature const& creature);

struct PveUkForgeAssistanceMember
{
    std::uint64_t Guid = 0;
    std::uint32_t Spawn = 0;
    std::uint32_t Entry = 0;
    std::uint32_t Phase = 0;
    std::uint32_t Level = 0;
    std::uint32_t Health = 0;
    std::uint32_t MaximumHealth = 0;
    std::array<float, 3> Position{};
};

struct PveUkForgeAssistanceInput
{
    static constexpr std::uint16_t MaximumVisited = 256;
    static constexpr std::uint8_t MaximumCandidates = 16;
    static constexpr std::uint32_t MaximumAgeMs = 500;
    std::uint64_t SampledAt = 0;
    std::uint32_t Map = 0;
    std::uint32_t Instance = 0;
    std::uint32_t Phase = 0;
    std::uint8_t Difficulty = 0;
    PveUkForgeAssistanceMember Caller;
    std::uint64_t Recipient = 0;
    std::uint32_t RecipientLevel = 0;
    std::uint32_t RecipientPhase = 0;
    std::array<float, 3> RecipientPosition{};
    float Radius = 0.0f;
    std::uint32_t DelayMs = 0;
    std::uint32_t PeriodMs = 0;
    std::uint32_t CallerExtraFlags = 0;
    std::uint16_t Visited = 0;
    std::vector<PveUkForgeAssistanceMember> CurrentEligible;
};

struct PveUkForgeProximityMember
{
    PveUkForgeAssistanceMember Source;
    float NativeAggroRadius = 0.0f;
    float CombatDistance = 0.0f;
    bool Aggressive = false;
    bool NativeProximityCandidate = false;
};

struct PveUkForgeProximityInput
{
    static constexpr std::uint8_t MaximumSources = 17;
    static constexpr std::uint32_t MaximumAgeMs = 500;
    std::uint64_t SampledAt = 0;
    std::uint32_t Map = 0;
    std::uint32_t Instance = 0;
    std::uint32_t Phase = 0;
    std::uint8_t Difficulty = 0;
    std::uint64_t Recipient = 0;
    std::uint64_t RecipientOwner = 0;
    bool RecipientIsPlayer = false;
    std::uint32_t RecipientLevel = 0;
    std::uint32_t RecipientPhase = 0;
    std::array<float, 3> RecipientPosition{};
    float AggroRate = 0.0f;
    std::vector<PveUkForgeProximityMember> OriginalForge;
    std::vector<PveNativeRespawnObservation> Respawns;
};

// Owner-thread, value-only observation of all 17 original forge sources, either living or awaiting native respawn.
// Recipient is a quiet player or an uncharmed direct player-owned creature; copied ownership
// is input data, not group/control authority or a complete controlled-unit roster.
// Missing sources without a timer, duplicates and active sources are Unknown. Candidates use aggressive native
// CanStartAttack, not a guarantee of scripted engagement or foreign/future/complete-map coverage.
// This does not grant a pull or load grids, and is independent of family assistance settings.
std::optional<PveUkForgeProximityInput> ObservePveUkForgeInitialProximity(Unit& recipient, std::uint32_t phase);

struct PveUkForgePartyProximityInput
{
    static constexpr std::uint8_t PartySize = 5;
    std::uint64_t SampledAt = 0;
    std::uint64_t Group = 0;
    std::vector<PveUkForgeProximityInput> Recipients;
    std::vector<PveUkForgeAssistanceMember> CurrentCandidates;
};

// Map thread only. Each player precedes its optional main guardian. Other controlled units
// make this observation incomplete. The unique spawn list covers direct proximity only.
std::optional<PveUkForgePartyProximityInput> ObservePveUkForgePartyProximity(Player& observer, std::uint32_t phase);

// Instance-owner-thread observation before an initial pull, with quiet caller/recipient.
// Positive-radius searches require loaded native object grids; terrain alone is insufficient.
// Native current eligibility/center-distance/LOS only. Private already-called/pending-event state,
// future patrol/chase/direct aggro and complete encounter/capacity/pull permission are not inferred.
std::optional<PveUkForgeAssistanceInput> ObservePveUkForgeInitialAssistance(Creature& caller, Player& recipient,
                                                                            std::uint32_t phase);
}  // namespace PlayerbotPve

#endif
