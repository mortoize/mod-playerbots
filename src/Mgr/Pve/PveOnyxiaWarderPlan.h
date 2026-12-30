/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_ONYXIA_WARDER_PLAN_H
#define PLAYERBOTS_PVE_ONYXIA_WARDER_PLAN_H

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace PlayerbotPve::OnyxiaWarder
{
// db_world.smart_scripts 12129. One cycle before the next possible Nova
// (1s + 12s). Every amount is a component under unchanged conditions.
inline constexpr unsigned WindowMs = 12000;

struct Cast
{
    std::uint64_t Actor = 0;
    std::uint64_t Target = 0;
    unsigned Spell = 0;
    unsigned FirstImpactMs = 0;
    unsigned Count = 0;
    unsigned Mana = 0;
    std::uint64_t Potential = 0;
    unsigned CadenceMs = 0;
};

inline Cast Project(std::uint64_t actor, std::uint64_t target, unsigned spell, unsigned mana, unsigned pending,
                    std::uint64_t cost, unsigned delay, unsigned occupancy, unsigned gcd, unsigned flight,
                    unsigned minimum)
{
    auto first = std::uint64_t{delay} + occupancy + flight;
    if (!actor || !target || !spell || !minimum || !occupancy || first > WindowMs || !cost || pending > mana ||
        cost > mana - pending)
        return {};
    auto timed = 1 + (WindowMs - first) / std::max(gcd, occupancy);
    auto count = static_cast<unsigned>(std::min<std::uint64_t>(timed, (mana - pending) / cost));
    return {actor,
            target,
            spell,
            static_cast<unsigned>(first),
            count,
            static_cast<unsigned>(count * cost),
            std::uint64_t{minimum} * count,
            std::max(gcd, occupancy)};
}

struct Load
{
    std::uint64_t Tank = 0;
    std::uint64_t Warder = 0;
    unsigned Health = 0;
    unsigned MaximumHealth = 0;
    unsigned TargetHealth = 0;
    unsigned SwingMs = 0;
    unsigned Swing = 0;
    unsigned Lash = 0;
    unsigned Novas = 0;
    std::optional<std::uint64_t> Pressure;
    float Range = 0;
    bool InRange = false;
    bool ThrowAvailable = false;
    bool Facing = false;
};

// Noncritical, unmitigated swing component plus one Lash, all assigned
// Novas and one 110% Cleave (Spell.dbc 15284). No armor credit under
// Pierce Armor (12097). Not a bound on criticals, cleave splash or threat.
inline std::optional<std::uint64_t> Pressure(Load const& load)
{
    if (!load.SwingMs || !load.Swing || !load.Lash || !load.Novas)
        return {};
    std::uint64_t swing = load.Swing;
    return swing * (1 + WindowMs / load.SwingMs) + (swing * 110 + 99) / 100 + load.Lash + load.Novas;
}

struct Allocation
{
    std::array<std::uint64_t, 2> Potential{};
    std::vector<Cast> Assignments;
};

// Enumerate up to 2^6 distinct assignments. Never spend the same healer's
// mana twice. Prefer coverage of both tanks, then minimize the worst gap.
inline std::optional<Allocation> Split(std::array<Load, 2> const& loads,
                                       std::vector<std::array<Cast, 2>> const& options)
{
    if (!loads[0].Tank || options.size() > 6 || loads[1].Tank == loads[0].Tank)
        return {};
    for (unsigned i = 0; i < options.size(); ++i)
    {
        auto actor = options[i][0].Actor ? options[i][0].Actor : options[i][1].Actor;
        for (unsigned t = 0; t < 2; ++t)
        {
            auto const& row = options[i][t];
            if (row.Actor && (row.Actor != actor || !loads[t].Tank || row.Target != loads[t].Tank || !row.Potential))
                return {};
        }
        for (unsigned j = 0; j < i; ++j)
            if (actor && (options[j][0].Actor == actor || options[j][1].Actor == actor))
                return {};
    }
    std::optional<Allocation> best;
    std::array<std::uint64_t, 3> score{};
    for (unsigned mask = 0; mask < (1u << options.size()); ++mask)
    {
        Allocation candidate;
        for (unsigned i = 0; i < options.size(); ++i)
        {
            unsigned t = (mask >> i) & 1;
            auto const& row = options[i][t];
            if (row.Actor)
            {
                candidate.Assignments.push_back(row);
                candidate.Potential[t] += row.Potential;
            }
        }
        std::array<std::uint64_t, 3> rank{};
        for (unsigned t = 0; t < 2; ++t)
        {
            auto demand = loads[t].Pressure.value_or(0);
            auto value = candidate.Potential[t];
            rank[0] += loads[t].Tank && !value;
            rank[1] = std::max(rank[1], demand - std::min(value, demand));
            rank[2] += value;
        }
        rank[2] = ~rank[2];
        if (!best || rank < score)
        {
            best = candidate;
            score = rank;
        }
    }
    return best;
}

struct NovaExposure
{
    std::uint64_t Actor = 0;
    unsigned Health = 0;
    std::uint64_t Damage = 0;
};

struct Plan
{
    std::vector<NovaExposure> Party;
    std::vector<std::uint64_t> NoStrategy;
    std::array<Load, 2> Loads{};
    Allocation Healing;
    std::vector<Cast> PrimaryDamage;
    std::vector<std::uint64_t> Unmeasured;
    std::vector<std::uint64_t> Blocked;
    std::vector<std::uint64_t> ReportVeto;
    std::uint64_t PrimaryPotential = 0;
    bool Cohesive = false;
    bool UnassignedRisk = false;
};
}  // namespace PlayerbotPve::OnyxiaWarder

#endif
