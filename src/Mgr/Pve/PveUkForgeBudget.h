/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_UK_FORGE_BUDGET_H
#define PLAYERBOTS_PVE_UK_FORGE_BUDGET_H

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <span>
#include <string_view>

#include "PveOrderedPackGoals.h"
#include "PveRunMapStore.h"

namespace PlayerbotPve
{
// World150 crossed the last two successful waiting positions while the patrol
// briefly left the corridor. Only hold a new forward step, never authorize a pull.
inline bool PveFirstForgePatrolStage(std::uint16_t goal, std::array<float, 3> tank, std::array<float, 3> next)
{
    auto corridor = [](auto point)
    {
        return point[1] >= -65 && point[1] <= -55 && point[2] >= 24 && point[2] <= 25;
    };
    return goal == 4 && corridor(tank) && corridor(next) && tank[0] >= 229 && tank[0] <= 235.5f &&
           next[0] > 235.5f && next[0] - tank[0] <= 8;
}

// Only optional burst and its Fireball fallback. Leave the budgeted
// Frostbolt, survival tools and tank recovery available. The 70% cutoff
// mirrors AutomaticPowerInfusion, not an upper bound on crit damage.
inline bool PveForgeBurstRoom(bool heldByTank, float lead, float mage)
{
    return heldByTank && std::isfinite(lead) && lead > 0 && std::isfinite(mage) && mage >= 0 && mage < lead * 0.70f;
}

inline bool IsPveForgeGoal(std::uint16_t goal) { return goal >= 4 && goal <= 6; }

struct PveForgePullWindow
{
    std::uint64_t Tank = 0;
    std::uint64_t Enemy = 0;
    Milliseconds Started = 0;
    bool RangedKeeper = false;

    bool Waiting(Milliseconds now, std::uint64_t actor, std::uint64_t target, std::uint64_t victim, bool melee) const
    {
        return Tank && Enemy && Started && now >= Started && now - Started < (RangedKeeper ? 18000u : 5000u) &&
               actor == Tank && target == Enemy &&
               (victim == Tank || (!victim && now - Started < 1000)) && !melee;
    }
};

// Noncombat regroup has no boss, contact, spell or pull semantics. It must
// never become a shared destination for the other four actors.
inline constexpr std::uint16_t PveForgeRegroupGoal = 8;
// A ranged member can back away across the second arch during the pull.
// Only the cleared second workshop permits the longer sight repair here.
inline bool PveSecondForgeArch(std::uint16_t goal, std::array<float, 3> const& point)
{
    return goal == 6 && point[0] >= 365 && point[0] <= 387 && point[1] >= -53 && point[1] <= -20 && point[2] >= 22.5f &&
           point[2] <= 26;
}

// A five-yard worker exit leaves seven yards of the shared twelve-yard
// path budget. Close the formation before trying to round the first corner.
inline bool PveFirstForgeCorner(std::array<float, 3> tank, float gap, float tankToGoal, float memberToGoal)
{
    // The southern approach passes the blind side of 125899. Bring
    // stragglers within one five-yard step before a shared exit there.
    float limit = tank[0] >= 260 && tank[1] <= -54 ? 5.0f : 7.0f;
    return tank[0] >= 250 && tank[0] <= 270 && tank[1] >= -58 && tank[1] <= -35 && tank[2] >= 24 && tank[2] <= 25 &&
           gap > limit && gap <= 35 && std::isfinite(tankToGoal) && std::isfinite(memberToGoal) && tankToGoal > 0 &&
           memberToGoal > tankToGoal;
}

// creature.sql 125899: the south pocket is closer to the master but on the
// worker's side of the blind corner. Only nominate a return to the tank.
// The original native clearance and outward-only spline checks still apply.
inline bool PveFirstForgeSouthReturn(std::array<float, 3> tank, std::array<float, 3> member)
{
    auto range = [](auto const& p)
    { return std::hypot(p[0] - 268.927f, p[1] + 73.4635f, p[2] - 24.7641f); };
    auto gap = std::hypot(tank[0] - member[0], tank[1] - member[1], tank[2] - member[2]);
    // A tank that has already rounded the corner may be north of the pocket.
    // Keep the first-forge floor and catch-up envelope, and require a safer rally.
    return tank[0] >= 260 && tank[0] <= 270 && tank[1] >= -58 && tank[1] <= -35 && tank[2] >= 24 && tank[2] <= 25 &&
           member[2] >= 24 && member[2] <= 25 && member[1] < tank[1] && gap > 5 && gap <= 35 &&
           range(member) > 11.5f && range(member) <= 16 && range(tank) > range(member) + 2;
}

// If the direct approach clips a worker margin, try short planar
// alternatives. None grants movement without a native path and clearance.
inline constexpr std::array<float, 6> PveForgeOffsets{-1.0f, -2.0f, -3.0f, 1.0f, 2.0f, 3.0f};
inline std::optional<std::array<float, 3>> PveForgeSideStep(std::array<float, 3> start, std::array<float, 3> tank,
                                                            unsigned side)
{
    float dx = tank[0] - start[0], dy = tank[1] - start[1];
    float gap = std::hypot(dx, dy);
    if (side >= PveForgeOffsets.size() || !std::isfinite(gap) || (gap <= 10 && !PveFirstForgeSouthReturn(tank, start)) ||
        gap > 35 || !std::isfinite(start[2]) ||
        !std::isfinite(tank[2]) || std::abs(tank[2] - start[2]) > 0.75f)
        return {};
    float lateral = PveForgeOffsets[side];
    return std::array{start[0] + (3 * dx - lateral * dy) / gap, start[1] + (3 * dy + lateral * dx) / gap, start[2]};
}

inline bool PveForgeTrailingSupport(float separation, float tankToGoal, float memberToGoal, float elevation = 0)
{
    // At the first forge ramp, a six-yard advance by the tank can put the shared destination
    // across a grade change from a lagging caster. Let one supporter close the gap first,
    // with an independent complete native path to a step toward the stationary tank.
    bool const slope = std::isfinite(elevation) && elevation > 1.0f && elevation <= 3.0f;
    return std::isfinite(separation) && separation > (slope ? 4.0f : 10.0f) && separation <= 35 &&
           std::isfinite(tankToGoal) && std::isfinite(memberToGoal) && tankToGoal > 0 && memberToGoal > tankToGoal;
}

// creature.sql, normal Utgarde Keep, metalworkers flanking the last forge.
// Select only the original exit workers eligible for the same stationary
// validation as before the third kill. Never identify an intended pull.
inline bool PveForgeExitWorker(std::uint32_t entry, std::uint32_t spawn, std::array<float, 3> const& position)
{
    if (entry != 24078 || !std::isfinite(position[0]) || !std::isfinite(position[1]) || !std::isfinite(position[2]))
        return false;
    auto home = [&](float x, float y, float z)
    { return std::hypot(position[0] - x, position[1] - y, position[2] - z) <= 0.1f; };
    switch (spawn)
    {
        case 125896:
            return home(334.303f, 18.5946f, 22.8404f);
        case 125897:
            return home(331.563f, 0.776747f, 22.8404f);
        case 125901:
            return home(396.622f, -6.05642f, 22.8404f);
        case 125902:
            return home(389.558f, 2.44944f, 22.8409f);
        default:
            return false;
    }
}

// Creature::CanStartAttack tests centre distance without either combat reach.
// A trailing member already inside our extra margin may only move outward,
// never toward the worker. A verified idle 125899 can have a member already inside
// the two-yard buffer. Require a larger outward gain and restoration of the buffer.
inline bool PveForgeOutwardRegroup(std::array<float, 3> const& enemy, float aggro, std::array<float, 3> start,
                                   std::span<std::array<float, 3> const> points, std::uint32_t spawn = 0)
{
    auto range = [&](auto const& p) { return std::hypot(p[0] - enemy[0], p[1] - enemy[1], p[2] - enemy[2]); };
    float initial = range(start);
    bool const recovering = spawn == 125899 && initial <= aggro + 2.0f;
    if (!std::isfinite(initial) || !std::isfinite(aggro) || aggro <= 0 || initial <= aggro + (recovering ? 1.5f : 2.0f) ||
        points.size() < 2 || points.front() != start)
        return false;
    for (auto const& end : points)
    {
        // The derivative of squared distance along a line is nondecreasing.
        double dot = 0;
        for (std::size_t i = 0; i < 3; ++i)
            dot += double(start[i] - enemy[i]) * (end[i] - start[i]);
        if (!std::isfinite(dot) || dot < 0)
            return false;
        start = end;
    }
    return std::isfinite(range(start)) && range(start) >= initial + (recovering ? 2.0f : 0.5f);
}

// A stale shared waypoint can hide the independent regroup check. Permit a fresh
// observation only after a stable obstruction. A probe grants neither movement nor combat.
struct PveForgeRegroupProbe
{
    std::uint64_t Actor = 0;
    std::uint64_t Obstacle = 0;
    Milliseconds Since = 0;
    Milliseconds Last = 0;
    std::uint16_t Goal = 0;

    bool Due(Milliseconds now, std::uint16_t goal, std::uint64_t actor, std::uint64_t blocker, std::string_view reason,
             bool idle)
    {
        // The normal stair may need a fresh step after part of the party
        // reached a waypoint. Never retry a blocked pull this way.
        bool hallPath = goal == 1 && reason == "ground-path" && !blocker;
        if (!now || !idle || (!IsPveForgeGoal(goal) && !hallPath) || !actor ||
            !(reason == "ground-path" || (reason == "native-aggro-clearance" && blocker)))
        {
            *this = {};
            return false;
        }
        if (!Since || now < Since || now < Last || actor != Actor || blocker != Obstacle || goal != Goal)
        {
            *this = {actor, blocker, now, 0, goal};
            return false;
        }
        if (now - Since < 3000 || (Last && now - Last < 2000))
            return false;
        Last = now;
        return true;
    }
};

// A blocked step restores observation only. The exact map, run and actor authority,
// party estimate, native pull and path gates are still checked by the dispatcher.
inline bool CanResumePveForgeWatch(PveRunMapReadiness const& report, std::uint16_t goal, std::string_view reason,
                                   std::uint64_t blocker)
{
    return blocker && IsPveForgeGoal(goal) &&
           (reason == "native-aggro-clearance" || (goal == 4 && reason == "first-patrol-stage")) &&
           report.Cohesion == Readiness::Ready && report.OpeningPack.State == PveObjectiveState::Satisfied &&
           report.OrderedPacks.State == PveObjectiveState::Pending && report.OrderedPacks.Goal == goal &&
           !report.OrderedPacks.InProgress && report.Encounter.State == PveObjectiveState::Pending &&
           report.Encounter.Goal == 1 && !report.Encounter.InProgress;
}

// World98: at waypoint 4 the chase of 125907 runs back past 125900.
// The reverse pull can be isolated during that pause. This selects a probe only.
inline bool PveFirstForgeWorkerPair(std::uint32_t patrol, std::uint32_t worker, bool stopped,
                                    std::array<float, 3> const& at, std::array<float, 3> const& home)
{
    return patrol == 125907 && worker == 125900 && stopped &&
           std::hypot(at[0] - 281.25f, at[1] + 50.5522f, at[2] - 24.6786f) <= 0.25f &&
           std::hypot(home[0] - 264.441f, home[1] + 59.6614f, home[2] - 24.7641f) <= 0.1f;
}

inline bool PveFirstForgeWorkerIsolated(bool firstPatrolAlive, std::size_t helpers, std::uint64_t workerHelper,
                                        std::span<std::uint32_t const> spawns)
{
    return !firstPatrolAlive && !helpers && !workerHelper && spawns.size() == 1 && spawns.front() == 125900;
}

inline bool PveFirstForgeWorkerProbe(std::uint16_t goal, std::string_view denial, std::uint32_t patrol,
                                     std::uint32_t worker, bool stopped, std::array<float, 3> const& at,
                                     std::array<float, 3> const& home)
{
    return goal == 4 && denial == "periodic-assistance" && PveFirstForgeWorkerPair(patrol, worker, stopped, at, home);
}

// The route obstruction may be a neighbour of the objective. Resolve the next master from
// the paired creature.sql homes and DATA_FORGE_* order in PveOrderedPackGoals.cpp. Never infer
// a kill from distance or use this as permission to approach the alternate target on foot.
inline std::uint64_t PveLaterForgeAlternative(PveRunMapReadiness const& report, std::uint16_t goal,
                                              std::string_view reason, std::uint64_t blocker, Milliseconds now)
{
    if ((goal != 5 && goal != 6) || !CanResumePveForgeWatch(report, goal, reason, blocker) ||
        report.OpeningActorControl != Readiness::Ready || !report.SampledAt || report.SampledAt > now ||
        now - report.SampledAt > PveOrderedPackSnapshot::MaximumAge)
        return 0;
    auto goals = FindPveOrderedPackGoals(574, 1);
    auto const& anchors = report.OrderedPackAnchors;
    auto const& respawns = report.OrderedPackRespawns;
    if (anchors.size() + respawns.size() != goals.size())
        return 0;
    for (auto const& expected : goals)
    {
        auto matches = [&](auto const& value)
        { return value.Source.Spawn == expected.Anchor.Spawn && value.Source.Entry == expected.Anchor.Entry; };
        auto observed = std::find_if(anchors.begin(), anchors.end(), matches);
        auto absent = std::find_if(respawns.begin(), respawns.end(), matches);
        if (absent != respawns.end())
        {
            if (expected.Id >= goal || observed != anchors.end() || !IsPveNativeRespawnPending(*absent, now))
                return 0;
            continue;
        }
        if (observed == anchors.end() || !observed->Guid || !observed->SampledAt || observed->SampledAt > now ||
            now - observed->SampledAt > PveOrderedPackSnapshot::MaximumAge)
            return 0;
        if (expected.Id == goal)
            return observed->Alive && observed->Targetable && observed->Guid != blocker ? observed->Guid : 0;
        if (observed->Alive)
            return 0;
    }
    return 0;
}

// A different obstruction, linked worker, roster or target cannot inherit a previous quiet period.
struct PveLaterForgeWatch
{
    std::uint64_t Blocker = 0;
    std::uint64_t Target = 0;
    std::uint64_t Worker = 0;
    PveAuthorityWitness Authority;
    Milliseconds Since = 0;
    Milliseconds Last = 0;

    bool Observe(std::uint64_t blocker, std::uint64_t target, std::uint64_t worker,
                 PveAuthorityWitness const& authority, Milliseconds now)
    {
        if (!now || !blocker || !target || target == blocker || !authority ||
            !authority->load(std::memory_order_acquire))
        {
            *this = {};
            return false;
        }
        if (!Last || now < Last || now - Last > 1500 || Blocker != blocker || Target != target || Worker != worker ||
            Authority != authority)
            *this = {blocker, target, worker, authority, now, now};
        Last = now;
        return now - Since >= 6000;
    }
};

// Clear the front patrol before committing to a stationary source behind it. The
// native ordered goal and spawn identity are revalidated independently on the map.
inline bool IsPveForgePullTarget(std::uint16_t goal, std::uint32_t entry, std::uint32_t spawn, bool firstPatrolAlive)
{
    if (!IsPveForgeGoal(goal))
        return false;
    // World120: 125906 joined the 125907/125900 pair eight seconds after impact, beyond the
    // observed patrol leg. A clear instantaneous leg is not proof of isolation for that fight.
    if (firstPatrolAlive)
        return entry == 24080 && spawn == 125906;
    if (entry == 24080)
        return spawn >= 125906 && spawn <= 125910;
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
