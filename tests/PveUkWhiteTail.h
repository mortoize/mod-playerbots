/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_TESTS_PVE_UK_WHITE_TAIL_H
#define PLAYERBOTS_TESTS_PVE_UK_WHITE_TAIL_H

#include <boost/multiprecision/cpp_int.hpp>
#include <map>
#include <span>
#include <vector>

#include "PveNpcCombatInput.h"
#include "PveUkDrakeDamage.h"

namespace PlayerbotPve
{
// Diagnostic only. Unit.cpp RollMeleeOutcomeAgainst: a player hit from behind cannot
// dodge, parry or block unless direction is ignored. Never project sampled facing,
// temporary defenses or that exception into a future knockback window.
struct UkRearSeries
{
    unsigned Miss, Crit, Swings, Armored;
};

inline std::optional<UkRearSeries> PreviewUkRearSeries(PveUkWhiteTable const& table, float upperCrit, unsigned swings,
                                                       unsigned armored)
{
    constexpr auto rolls = PveUkWhiteTable::Rolls;
    if (!std::isfinite(upperCrit) || upperCrit < 0 || upperCrit > 100 || !swings || swings > 128 || !armored ||
        std::uint64_t{table.Miss} + table.Dodge + table.Parry + table.Block + table.Crit + table.Normal != rolls ||
        table.AdjustedWhite != double(swings) * armored * (upperCrit > 0 ? 2 : 1))
        return std::nullopt;
    // The front table can hide some or all crit slots behind block. Rebuild the
    // threshold from the untruncated native probability, not from table.Crit.
    auto points = static_cast<unsigned>(upperCrit * 100.0f);
    if (table.Crit != std::min(points, table.Crit + table.Normal))
        return std::nullopt;
    return UkRearSeries{table.Miss, std::min(points, rolls - table.Miss), swings, armored};
}

inline std::optional<UkRearSeries> ObserveUkRearSeries(Creature& source, Player& tank, PveUkDrakeStage const& stage)
{
    auto table = ObservePveUkWhiteTable(source, tank, stage);
    auto chance = ObservePveNpcPhysicalCriticalChance(source, tank);
    if (!table || !chance || !chance->IsConsistent() || chance->CrushingPossible ||
        chance->RecipientSittingOrSleeping || chance->Path != PveNpcPhysicalCriticalPath::BasicMelee)
        return std::nullopt;
    auto maximum = stage.ArmoredWhiteMaximum;
    if (chance->UpperPercent > 0)
    {
        auto crit = ObservePveNpcPhysicalCriticalStage(source, tank, {maximum, maximum});
        if (!crit || !crit->IsConsistent() || crit->Maximum != 2ULL * maximum)
            return std::nullopt;
    }
    return PreviewUkRearSeries(*table, chance->UpperPercent, stage.RageSwingOpportunities, maximum);
}

struct UkRearTail
{
    std::uint64_t P95 = 0, P99 = 0;
    double Mean = 0;
};

// Exact integer counts under independent native rolls and fixed sampled inputs.
// Every normal/critical hit uses the armored maximum, with no absorb or block.
// This is an upper envelope for this roll model only, never a survival guarantee.
inline std::optional<UkRearTail> PreviewUkRearTail(std::span<UkRearSeries const> series)
{
    if (series.empty() || series.size() > 2)
        return std::nullopt;
    using Count = boost::multiprecision::cpp_int;
    constexpr auto rolls = PveUkWhiteTable::Rolls;
    Count denominator = 1;
    std::map<std::uint64_t, Count> joint{{0, 1}};
    UkRearTail result;
    for (auto const& row : series)
    {
        if (!row.Swings || row.Swings > 128 || !row.Armored || row.Miss > rolls || row.Crit > rolls - row.Miss)
            return std::nullopt;
        auto normal = rolls - row.Miss - row.Crit;
        result.Mean += double(row.Swings) * row.Armored * (normal + 2 * row.Crit) / rolls;
        // A single NPC has only 2*n+1 possible damage multiples, even for large weapons.
        std::vector<Count> mass(1, 1);
        for (unsigned swing = 0; swing < row.Swings; ++swing)
        {
            std::vector<Count> next(mass.size() + 2);
            for (std::size_t i = 0; i < mass.size(); ++i)
            {
                next[i] += mass[i] * row.Miss;
                next[i + 1] += mass[i] * normal;
                next[i + 2] += mass[i] * row.Crit;
            }
            mass.swap(next);
            denominator *= rolls;
        }
        // Combine the sources before quantiling. Summing marginal percentiles
        // does not in general produce the percentile of the joint pressure.
        std::map<std::uint64_t, Count> next;
        for (auto const& [damage, count] : joint)
            for (std::size_t i = 0; i < mass.size(); ++i)
                if (mass[i] != 0)
                    next[damage + std::uint64_t{row.Armored} * i] += count * mass[i];
        joint.swap(next);
    }
    Count cumulative = 0;
    bool found = false;
    for (auto const& [damage, count] : joint)
    {
        cumulative += count;
        if (!found && 100 * cumulative >= 95 * denominator)
        {
            result.P95 = damage;
            found = true;
        }
        if (100 * cumulative >= 99 * denominator)
        {
            result.P99 = damage;
            return result;
        }
    }
    return std::nullopt;
}
}  // namespace PlayerbotPve
#endif
