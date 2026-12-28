/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_COMBAT_STRATEGY_CONSTRAINTS_H
#define PLAYERBOTS_PVE_COMBAT_STRATEGY_CONSTRAINTS_H

#include <span>

#include "PveReadinessStore.h"

namespace PlayerbotPve
{
inline bool ValidPveCombatStrategyNameData(std::span<std::string const> names)
{
    // Bound byte inspection before any sort or comparison of external value-only observations.
    return names.size() <= 64 && std::all_of(names.begin(), names.end(),
                                             [](auto const& name)
                                             {
                                                 return !name.empty() && name.size() <= 128 &&
                                                        std::none_of(name.begin(), name.end(), [](unsigned char ch)
                                                                     { return ch < 32 || ch == 127; });
                                             });
}

inline bool ValidPveCombatStrategyNames(std::span<std::string const> names)
{
    return ValidPveCombatStrategyNameData(names) && std::is_sorted(names.begin(), names.end()) &&
           std::adjacent_find(names.begin(), names.end()) == names.end();
}

// A structural negative/data-quality gate only. Compatible names never establish role
// performance, profile capacity, human intent, readiness, or action authority.
inline Readiness EvaluatePveCombatStrategyConstraints(PveReadinessSnapshot const& actor)
{
    if (actor.CombatStrategyData != Readiness::Ready || !ValidPveCombatStrategyNames(actor.CombatStrategies))
        return Readiness::Unknown;
    if (actor.CombatStrategies.empty() ||
        std::binary_search(actor.CombatStrategies.begin(), actor.CombatStrategies.end(), "passive"))
        return Readiness::NotReady;
    return Readiness::Ready;
}
}  // namespace PlayerbotPve

#endif
