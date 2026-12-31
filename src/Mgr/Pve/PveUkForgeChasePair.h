/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_UK_FORGE_CHASE_PAIR_H
#define PLAYERBOTS_PVE_UK_FORGE_CHASE_PAIR_H

#include "PveUkForgeAssistance.h"
#include "PveUkForgeBudget.h"
#include "PveUkForgePatrol.h"

namespace PlayerbotPve
{
using ForgeChasePoint = std::array<float, 3>;
std::optional<std::vector<ForgeChasePoint>> ObservePveForgeChase(Creature& caller, ForgeChasePoint const& tank);

// Creature::Update may repeat CallAssistance after the throw. Count the potential second worker
// throughout both budgets. This is neither a combat observation nor permission to engage that worker.
inline bool PveForgeChasePair(PveUkForgeAssistanceInput const& first, PveUkForgeAssistanceInput const& reverse,
                              std::span<ForgeChasePoint const> chase)
{
    auto const& a = first.Caller;
    auto const& b = reverse.Caller;
    if (first.Map != 574 || reverse.Map != first.Map || !first.Instance || reverse.Instance != first.Instance ||
        first.Difficulty || reverse.Difficulty || !first.Phase || reverse.Phase != first.Phase || !first.Recipient ||
        reverse.Recipient != first.Recipient || first.RecipientPosition != reverse.RecipientPosition ||
        !first.PeriodMs || reverse.PeriodMs != first.PeriodMs || !std::isfinite(first.Radius) || first.Radius <= 0 ||
        first.Radius > 100 || reverse.Radius != first.Radius || !first.CurrentEligible.empty() || !a.Guid || !b.Guid ||
        a.Guid == b.Guid || a.Spawn != 125902 || b.Spawn != 125901 ||
        !PveForgeExitWorker(a.Entry, a.Spawn, a.Position) || !PveForgeExitWorker(b.Entry, b.Spawn, b.Position) ||
        chase.size() < 4 || chase.size() > 66 || chase.front() != a.Position || chase.back() != first.RecipientPosition)
        return false;
    for (auto const& point : chase)
        for (auto value : point)
            if (!std::isfinite(value))
                return false;
    if (!reverse.CurrentEligible.empty())
    {
        auto const& other = reverse.CurrentEligible.front();
        if (reverse.CurrentEligible.size() != 1 || other.Guid != a.Guid || other.Entry != a.Entry ||
            other.Spawn != a.Spawn)
            return false;
    }
    return !PveForgeChaseSeparated(chase, b.Position, first.Radius);
}
}  // namespace PlayerbotPve

#endif
