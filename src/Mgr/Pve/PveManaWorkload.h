/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_MANA_WORKLOAD_H
#define PLAYERBOTS_PVE_MANA_WORKLOAD_H

#include <cstdint>
#include <limits>
#include <optional>
#include <set>
#include <span>
#include <utility>
#include <vector>

#include "PveReadinessStore.h"

namespace PlayerbotPve
{
struct PveManaSpellWork
{
    AbilityFamily Family = AbilityFamily::Unknown;
    std::uint32_t Spell = 0;
    std::uint32_t Casts = 0;
    std::uint32_t AuraUptimePerCastMs = 0;
    std::uint32_t AuraInstancesPerCast = 0;
};

struct PveManaWorkloadPolicy
{
    std::vector<PveManaSpellWork> Spells;
    std::uint8_t RemainingManaPercent = 0;
};

struct PveManaWorkloadCost
{
    std::uint64_t CastMana = 0;
    std::uint64_t AuraMana = 0;
    std::uint64_t TotalMana = 0;
};

// Cost arithmetic for an explicit workload at the copied current costs, without discounts.
// No rotation, future cost growth, regen, recipients, timing feasibility or role capacity is inferred.
// Rows use distinct learned spells; repeated casts must be aggregated.
// Aura uptime per instance and cost-bearing instance count are caller-supplied bounds per cast.
// Special-effect/all-mana/non-mana costs stay unknown.
inline std::optional<PveManaWorkloadCost> EstimatePveManaWorkloadCost(PveReadinessSnapshot const& snapshot,
                                                                      std::span<PveManaSpellWork const> demands)
{
    if (demands.empty() || demands.size() > 64 || snapshot.Spells.size() > SupportAbilityDefinitions.size() + 64 ||
        !snapshot.MaximumMana || snapshot.Mana > snapshot.MaximumMana ||
        snapshot.MaximumMana > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()))
        return std::nullopt;
    PveManaWorkloadCost result;
    std::set<std::pair<AbilityFamily, std::uint32_t>> requested;
    std::set<std::uint32_t> learned;
    auto addProduct = [](std::uint64_t& destination, std::uint64_t left, std::uint64_t right)
    {
        if (right && left > std::numeric_limits<std::uint64_t>::max() / right)
            return false;
        auto product = left * right;
        if (destination > std::numeric_limits<std::uint64_t>::max() - product)
            return false;
        destination += product;
        return true;
    };
    for (auto const& demand : demands)
    {
        bool validKey = demand.Family == AbilityFamily::Unknown ? demand.Spell != 0
                                                                : FindSupportAbility(demand.Family) && !demand.Spell;
        if (!validKey || !demand.Casts || demand.AuraUptimePerCastMs > 3600000 ||
            !requested.emplace(demand.Family, demand.Spell).second)
            return std::nullopt;
        PveSpellFact const* fact = nullptr;
        for (auto const& observed : snapshot.Spells)
            if (demand.Family == AbilityFamily::Unknown
                    ? observed.Family == AbilityFamily::Unknown && observed.RequestedSpell == demand.Spell
                    : observed.Family == demand.Family)
            {
                if (fact)
                    return std::nullopt;
                fact = &observed;
            }
        if (!fact || fact->Knowledge != Readiness::Ready || !fact->LearnedSpell ||
            !learned.insert(fact->LearnedSpell).second || !fact->PowerWithoutDiscounts || !fact->AuraPowerRate)
            return std::nullopt;
        auto const& power = *fact->PowerWithoutDiscounts;
        auto const& rate = *fact->AuraPowerRate;
        if (!power.IsValid() || power.Type != 0 || power.RuneBased || power.ConsumesAll || rate.Type != 0 ||
            rate.PerSecond > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()) ||
            power.Current != snapshot.Mana || power.Maximum != snapshot.MaximumMana ||
            (rate.PerSecond && (!demand.AuraUptimePerCastMs || !demand.AuraInstancesPerCast)))
            return std::nullopt;
        std::uint64_t ticks = (static_cast<std::uint64_t>(demand.AuraUptimePerCastMs) + 999) / 1000;
        std::uint64_t periodicPerCast = 0;
        if (!addProduct(periodicPerCast, ticks * rate.PerSecond, demand.AuraInstancesPerCast) ||
            !addProduct(result.CastMana, demand.Casts, power.CostUpperBound) ||
            !addProduct(result.AuraMana, demand.Casts, periodicPerCast))
            return std::nullopt;
    }
    result.TotalMana = result.CastMana;
    if (!addProduct(result.TotalMana, 1, result.AuraMana))
        return std::nullopt;
    return result;
}
}  // namespace PlayerbotPve

#endif
