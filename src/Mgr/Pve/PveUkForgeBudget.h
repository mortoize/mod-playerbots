/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_UK_FORGE_BUDGET_H
#define PLAYERBOTS_PVE_UK_FORGE_BUDGET_H

#include <algorithm>
#include <cmath>
#include <string_view>

#include "PveOrderedPackGoals.h"
#include "PveRunMapStore.h"

namespace PlayerbotPve
{
inline bool IsPveForgeGoal(std::uint16_t goal) { return goal >= 4 && goal <= 6; }

// Noncombat regroup has no boss, contact, spell or pull semantics. It must
// never become a shared destination for the other four actors.
inline constexpr std::uint16_t PveForgeRegroupGoal = 8;
inline bool PveForgeTrailingSupport(float separation, float tankToGoal, float memberToGoal)
{
    return std::isfinite(separation) && separation > 10 && separation <= 35 && std::isfinite(tankToGoal) &&
           std::isfinite(memberToGoal) && tankToGoal > 0 && memberToGoal > tankToGoal;
}

// A blocked step restores observation only. The exact map, run and actor authority,
// party estimate, native pull and path gates are still checked by the dispatcher.
inline bool CanResumePveForgeWatch(PveRunMapReadiness const& report, std::uint16_t goal, std::string_view reason,
                                   std::uint64_t blocker)
{
    return blocker && reason == "native-aggro-clearance" && IsPveForgeGoal(goal) &&
           report.Cohesion == Readiness::Ready && report.OpeningPack.State == PveObjectiveState::Satisfied &&
           report.OrderedPacks.State == PveObjectiveState::Pending && report.OrderedPacks.Goal == goal &&
           !report.OrderedPacks.InProgress && report.Encounter.State == PveObjectiveState::Pending &&
           report.Encounter.Goal == 1 && !report.Encounter.InProgress;
}

// Clear the front patrol before committing to a stationary source behind it. The
// native ordered goal and spawn identity are revalidated independently on the map.
inline bool IsPveForgePullTarget(std::uint16_t goal, std::uint32_t entry, std::uint32_t spawn, bool firstPatrolAlive)
{
    if (!IsPveForgeGoal(goal))
        return false;
    if (entry == 24080)
        return spawn >= 125906 && spawn <= (firstPatrolAlive ? 125909u : 125910u);
    if (firstPatrolAlive)
        return false;
    if (entry == 24078)
        return spawn >= 125894 && spawn <= 125902;
    auto goals = FindPveOrderedPackGoals(574, 1);
    return std::any_of(
        goals.begin(), goals.end(), [&](auto const& candidate)
        { return candidate.Id == goal && candidate.Anchor.Entry == entry && candidate.Anchor.Spawn == spawn; });
}

// Only one original stationary Metalworker may assist a ranged pull. Reverse
// assistance must not introduce a third enemy, even when it cannot see the caller.
inline bool IsPveForgeWorkerPair(std::uint32_t caller, std::uint32_t helper, std::span<std::uint32_t const> spawns,
                                 std::span<std::uint32_t const> reverse)
{
    return caller >= 125894 && caller <= 125910 && helper >= 125894 && helper <= 125902 && caller != helper &&
           spawns.size() == 2 && std::find(spawns.begin(), spawns.end(), caller) != spawns.end() &&
           std::find(spawns.begin(), spawns.end(), helper) != spawns.end() &&
           (reverse.empty() || (reverse.size() == 1 && reverse.front() == caller));
}

// Use the same planning margins as the entry party. No avoidance, future buff, or cooldown credit.
struct PveForgeBudget
{
    Readiness State = Readiness::Unknown;
    double BeforeFirstHeal = 0;
    double AfterReserve = 0;
};

inline PveForgeBudget EvaluatePveForgeBudget(std::uint32_t health, std::uint32_t maximumHealth, double prefixDamage,
                                             double totalDamage, std::uint64_t healing, Readiness damageState,
                                             std::uint32_t horizon, std::optional<std::uint32_t> auraMs,
                                             Milliseconds age)
{
    PveUkOpeningPartyEstimate const policy;
    if (!health || health > maximumHealth || !horizon || horizon > 120000 || age > 500 ||
        !std::isfinite(prefixDamage) || !std::isfinite(totalDamage) || prefixDamage < 0 || totalDamage < prefixDamage ||
        !auraMs || *auraMs < age + horizon + policy.ApproachAllowanceMs)
        return {};
    PveForgeBudget result;
    result.BeforeFirstHeal = health - policy.IncomingFactor * prefixDamage;
    auto reserve = (std::uint64_t{maximumHealth} * 20 + 99) / 100;
    result.AfterReserve = health + policy.HealerUseFraction * healing - policy.IncomingFactor * totalDamage - reserve;
    if (!std::isfinite(result.BeforeFirstHeal) || !std::isfinite(result.AfterReserve))
        return {};
    result.State = result.BeforeFirstHeal > 0 && result.AfterReserve >= 0 ? damageState : Readiness::NotReady;
    return result;
}
}  // namespace PlayerbotPve

#endif
