/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveDamageWorkload.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "PveReadinessStore.h"

namespace PlayerbotPve
{
namespace
{
bool AddDamage(std::uint64_t& total, std::uint32_t damage, std::uint32_t hits)
{
    auto product = static_cast<std::uint64_t>(damage) * hits;
    if (total > std::numeric_limits<std::uint64_t>::max() - product)
        return false;
    total += product;
    return true;
}
}  // namespace

std::optional<std::uint32_t> PreviewPveArmorReducedDamage(std::uint32_t damage, std::uint32_t attackerLevel,
                                                          std::uint32_t armor)
{
    if (damage > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()) || !attackerLevel ||
        attackerLevel > 255 || armor > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()))
        return std::nullopt;
    float level = static_cast<float>(attackerLevel);
    if (level > 59.0f)
        level += 4.5f * (level - 59.0f);
    float reduction = 0.1f * static_cast<float>(armor) / (8.5f * level + 40.0f);
    reduction = reduction / (1.0f + reduction);
    reduction = std::clamp(reduction, 0.0f, 0.75f);
    float reduced = std::ceil(std::max(damage * (1.0f - reduction), 0.0f));
    if (!std::isfinite(reduced) || reduced < 0 ||
        static_cast<double>(reduced) > std::numeric_limits<std::uint32_t>::max())
        return std::nullopt;
    return static_cast<std::uint32_t>(reduced);
}

std::optional<PveDamageWorkloadCost> EstimatePveDamageWorkloadCost(PveReadinessSnapshot const& snapshot,
                                                                   std::span<PveIncomingHitWork const> demands)
{
    if (demands.empty() || demands.size() > 64 || !snapshot.MaximumHealth || snapshot.Health > snapshot.MaximumHealth)
        return std::nullopt;
    PveDamageWorkloadCost result;
    for (auto const& demand : demands)
    {
        if (!demand.DamagePerHit || !demand.Hits ||
            demand.DamagePerHit > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()))
            return std::nullopt;
        auto incoming = demand.DamagePerHit;
        if (demand.Mitigation == PveDamageMitigation::Armor)
        {
            if (!demand.AttackerLevel || demand.AttackerLevel > 255 || snapshot.Combat.Data != Readiness::Ready ||
                snapshot.Armor > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()) ||
                !snapshot.Combat.IsFinite())
                return std::nullopt;
            // Round each hit before multiplying; rounding the combined burst would undercount.
            auto reduced = PreviewPveArmorReducedDamage(demand.DamagePerHit, demand.AttackerLevel, snapshot.Armor);
            if (!reduced)
                return std::nullopt;
            incoming = *reduced;
        }
        else if (demand.Mitigation != PveDamageMitigation::Unmitigated)
            return std::nullopt;
        if (!AddDamage(result.RawDamage, demand.DamagePerHit, demand.Hits) ||
            !AddDamage(result.IncomingDamage, incoming, demand.Hits))
            return std::nullopt;
    }
    return result;
}
}  // namespace PlayerbotPve
