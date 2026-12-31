/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_ENTRANCE_MUSTER_H
#define PLAYERBOTS_PVE_ENTRANCE_MUSTER_H

#include <string_view>

#include "PveGroundPath.h"
#include "PveRunMapStore.h"
#include "PveUkForgeAssistance.h"
#include "PveUkForgeBudget.h"
#include "PveUkForgeDamage.h"
#include "PveUkForgeHealing.h"

class Map;
class PlayerbotAI;
class Unit;

namespace PlayerbotPve
{
inline constexpr std::uint32_t PveHeroicThrow = 57755;

struct PveEntranceMusterMember
{
    PveActorIdentity Actor;
    PveGroundPathObservation Path;
};

struct PveEntranceMusterObservation
{
    PveStagedRunFrame Source;
    Milliseconds SampledAt = 0;
    std::vector<PveEntranceMusterMember> Members;
    std::uint16_t RouteGoal = 0;
    bool OpeningPull = false;
    std::uint32_t PullSpell = 0;
    PveAuthorityWitness OpeningRosterAuthority;
};

enum class PveGroundMovementStatus : std::uint8_t;

// The union includes the route blocker, its immediate helpers and direct proximity risks.
// This is a lower bound on possible participants, never a complete pull or capacity grant.
struct PveForgeContactEstimate
{
    Milliseconds SampledAt = 0;
    std::uint64_t Blocker = 0;
    bool FirstPatrolAlive = true;
    std::uint32_t DelayMs = 0;
    std::uint32_t PeriodMs = 0;
    std::size_t Bodies = 0;
    std::size_t Direct = 0;
    std::size_t Helpers = 0;
    std::uint64_t WorkerHelper = 0;
    std::uint64_t SupportBlocker = 0;
    std::uint64_t SecondaryBlocker = 0;
    // Diagnostic only. Zero means no finite limiting aura was observed.
    std::uint32_t LimitingAuraSpell = 0;
    std::uint64_t LimitingAuraActor = 0;
    std::optional<std::uint32_t> AuraLifetimeMs;
    std::uint32_t ThrowCooldownMs = 0;
    std::size_t MovingPatrols = 0;
    std::optional<double> FirstPatrolContactMs;
    std::vector<std::uint32_t> Spawns;
    std::optional<PveUkForgeTankWindow> TankWindow;
    std::optional<PveUkForgeDamageEstimate> Damage;
    std::optional<PveUkForgeHealing> Healing;
    PveForgeBudget Budget;
    std::string_view Step = "observing";
};

struct PveRouteApproachDiagnostic
{
    std::string_view Reason = "unknown";
    std::uint64_t Actor = 0;
    std::uint64_t Blocker = 0;
    std::uint16_t Goal = 0;
    PveGroundPathDiagnostic Ground;
};

// Copied owner-map diagnostics only; never refreshes, creates, authorizes or executes a task.
struct PveRouteProgressDiagnostic
{
    std::optional<PveRouteApproachDiagnostic> Stop;
    std::uint16_t Goal = 0;
    bool ResumedClearedOpening = false;
    std::optional<std::array<float, 3>> Destination;
    std::optional<PveGroundMovementStatus> TaskStatus;
    std::uint16_t TaskGoal = 0;
    std::uint64_t TaskId = 0;
    Milliseconds TaskDeadline = 0;
    Milliseconds TaskRefreshedAt = 0;
    bool TaskOpeningPull = false;
    bool TaskAuthorized = false;
    std::optional<PveForgeContactEstimate> Forge;
};

std::optional<PveRouteProgressDiagnostic> ReadPveRouteProgressDiagnostic(Map& map, PveId const& run,
                                                                         std::uint64_t actor);

// Current committed UK Staging cohort, bounded native entrance recovery volume, original native
// instance source, loaded native object grids and full geometry. This is not encounter/pull readiness.
std::optional<PveEntranceMusterObservation> ObservePveEntranceMuster(Map& map, PveStagedRunFrame const& frame);
// Own-map planner and typed AI entry; pending grants never become pull/readiness authority.
void UpdatePveEntranceMuster(Map& map);
void DestroyPveEntranceMuster(Map& map);
bool HasPveEntranceMusterTask(PlayerbotAI& ai);
bool ExecutePveEntranceMuster(PlayerbotAI& ai);
// Separate typed noncombat route step; shares the owned executor, not entry-return semantics.
bool HasPveRouteApproachTask(PlayerbotAI& ai);
bool ExecutePveRouteApproach(PlayerbotAI& ai);
// Separate opening-pull purpose; only the assigned tank may execute the qualified contact task.
bool HasPveOpeningContactTask(PlayerbotAI& ai);
// Read-only current owned movement status for diagnostics; never starts or authorizes a task.
bool IsPveOpeningContactMoving(PlayerbotAI& ai);
bool ExecutePveOpeningContact(PlayerbotAI& ai);
// Map-thread DPS preference only. The caller must still check strategy exclusions and explicit orders.
void ObserveUkDrakeKnock(Unit& source);
std::optional<std::array<float, 3>> UkDrakeReturnPoint(PlayerbotAI& ai, bool consume);
Unit* CurrentPveDrakeFocus(PlayerbotAI& ai);
bool HoldPveForgeChase(PlayerbotAI& ai, Unit const* target);
// Only while the typed pull executor is synchronously checking or casting on this target.
bool IsPveForgeThrowDispatch(PlayerbotAI& ai, Unit const& target);
}  // namespace PlayerbotPve

#endif
