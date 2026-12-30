/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_UK_FORGE_BUDGET_H
#define PLAYERBOTS_PVE_UK_FORGE_BUDGET_H

#include <cmath>

#include "PveRunMapStore.h"

namespace PlayerbotPve
{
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
