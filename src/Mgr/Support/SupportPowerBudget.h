/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_SUPPORT_POWER_BUDGET_H
#define PLAYERBOTS_SUPPORT_POWER_BUDGET_H

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <numeric>

namespace PlayerbotPve
{
// Generic native Aura::Update drain at the current caster level. Special per-effect costs
// need their own adapter; this observation does not predict duration, recipients or affordability.
struct SupportAuraPowerRate
{
    std::int32_t Type = -1;
    std::uint32_t PerSecond = 0;
};

// Copied current native pools and conservative cost, not a future regeneration/cast guarantee.
struct SupportPowerBudget
{
    std::int32_t Type = -1;
    std::uint32_t CostUpperBound = 0;
    std::uint32_t Current = 0;
    std::uint32_t Maximum = 0;
    std::array<std::uint32_t, 3> RunesRequired{};
    std::array<std::uint8_t, 4> RunesReady{};
    bool RuneBased = false;
    bool ConsumesAll = false;

    bool IsValid() const
    {
        auto limit = static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max());
        return (Type == -2 || (Type >= 0 && Type < 7)) && Current <= Maximum && Maximum <= limit &&
               CostUpperBound <= limit && (!RuneBased || Type == 5) &&
               std::all_of(RunesRequired.begin(), RunesRequired.end(), [limit](auto cost) { return cost <= limit; }) &&
               std::accumulate(RunesReady.begin(), RunesReady.end(), 0u) <= 6;
    }

    bool IsAffordable() const
    {
        if (!IsValid() || (Type == -2 ? Current <= CostUpperBound : Current < CostUpperBound))
            return false;
        std::uint64_t missing = 0;
        if (RuneBased)
            for (std::size_t type = 0; type < RunesRequired.size(); ++type)
                if (RunesRequired[type] > RunesReady[type])
                    missing += RunesRequired[type] - RunesReady[type];
        return !RuneBased || missing <= RunesReady.back();
    }
};
}  // namespace PlayerbotPve

#endif
