/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <map>
#include <set>

#include "LFG.h"
#include "PveLfgCategory.h"

namespace PlayerbotPve
{
Readiness EvaluatePveRandomCoverage(PveRandomCategory const& category, std::span<PveRandomMapReadiness const> cohort)
{
    constexpr std::size_t maximumSlots = 64;
    if (!((category.CategoryId == lfg::RANDOM_DUNGEON_NORMAL_WOTLK && category.Difficulty == 0) ||
          (category.CategoryId == lfg::RANDOM_DUNGEON_HEROIC_WOTLK && category.Difficulty == 1)) ||
        category.Slots.empty() || category.Slots.size() > maximumSlots || cohort.size() > maximumSlots)
        return Readiness::Unknown;
    std::set<std::uint32_t> slots;
    std::map<std::uint32_t, PveRandomMapReadiness const*> maps;
    for (auto const& plan : cohort)
        if (!plan.MapId || !plan.ProfileVersion || plan.Difficulty != category.Difficulty ||
            !maps.emplace(plan.MapId, &plan).second)
            return Readiness::Unknown;
    bool unknown = false;
    bool blocked = false;
    for (auto const& slot : category.Slots)
    {
        if (!slot.DungeonId || slot.DungeonId > 0x00ffffff || !slot.MapId || slot.Difficulty != category.Difficulty ||
            !slots.insert(slot.DungeonId).second)
            return Readiness::Unknown;
        auto plan = maps.find(slot.MapId);
        if (!slot.ProfileVersion || slot.Content == Readiness::NotReady)
            blocked = true;
        else if (slot.Content != Readiness::Ready)
            unknown = true;
        if (plan == maps.end() || plan->second->ProfileVersion != slot.ProfileVersion)
            unknown = true;
        else if (plan->second->Cohort == Readiness::NotReady)
            blocked = true;
        else if (plan->second->Cohort != Readiness::Ready)
            unknown = true;
    }
    return blocked ? Readiness::NotReady : unknown ? Readiness::Unknown : Readiness::Ready;
}
}  // namespace PlayerbotPve
