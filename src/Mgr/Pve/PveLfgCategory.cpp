/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveLfgCategory.h"

#include <algorithm>
#include <map>
#include <set>

#include "DBCStores.h"
#include "LFGMgr.h"
#include "PveContent.h"
#include "PveContentCatalog.h"

namespace PlayerbotPve
{
namespace
{
bool ValidCategory(std::uint32_t category, std::uint8_t difficulty)
{
    return (category == lfg::RANDOM_DUNGEON_NORMAL_WOTLK && difficulty == DUNGEON_DIFFICULTY_NORMAL) ||
           (category == lfg::RANDOM_DUNGEON_HEROIC_WOTLK && difficulty == DUNGEON_DIFFICULTY_HEROIC);
}
}  // namespace

std::optional<PveRandomCategory> CapturePveRandomCategory(std::uint32_t category)
{
    if (category != lfg::RANDOM_DUNGEON_NORMAL_WOTLK && category != lfg::RANDOM_DUNGEON_HEROIC_WOTLK)
        return std::nullopt;
    auto* random = sLFGMgr->GetLFGDungeon(category);
    if (!IsPveContentCoreCurrent() || !sLFGMgr->isOptionEnabled(lfg::LFG_OPTION_ENABLE_DUNGEON_FINDER) || !random ||
        random->type != lfg::LFG_TYPE_RANDOM || !random->group || random->seasonal || random->expansion != 2 ||
        !ValidCategory(category, random->difficulty))
        return std::nullopt;
    PveRandomCategory result{category, static_cast<std::uint8_t>(random->difficulty), {}};
    // The native category cache is private. Public loaded DBC/native data provides a conservative superset;
    // do not remove locked, disabled or out-of-level slots and accidentally promise unsupported coverage.
    constexpr std::size_t maximumSlots = 64;
    for (std::uint32_t row = 0; row < sLFGDungeonStore.GetNumRows(); ++row)
    {
        auto* entry = sLFGDungeonStore.LookupEntry(row);
        auto* dungeon = entry ? sLFGMgr->GetLFGDungeon(entry->ID) : nullptr;
        if (!dungeon || dungeon->type == lfg::LFG_TYPE_RANDOM || dungeon->group != random->group)
            continue;
        if (dungeon->difficulty != random->difficulty || dungeon->expansion != 2 || !dungeon->map ||
            (dungeon->type != lfg::LFG_TYPE_DUNGEON && dungeon->type != lfg::LFG_TYPE_HEROIC) ||
            result.Slots.size() == maximumSlots)
            return std::nullopt;
        auto* profile = FindPveContentProfile(dungeon->map);
        auto version = profile ? profile->Version : 0;
        result.Slots.push_back({dungeon->id, dungeon->map, version, result.Difficulty,
                                IsPveProfileReady(dungeon->map, version, false, result.Difficulty)
                                    ? Readiness::Ready
                                    : Readiness::NotReady});
    }
    if (result.Slots.empty())
        return std::nullopt;
    std::sort(result.Slots.begin(), result.Slots.end(),
              [](auto const& left, auto const& right) { return left.DungeonId < right.DungeonId; });
    if (std::adjacent_find(result.Slots.begin(), result.Slots.end(), [](auto const& left, auto const& right)
                           { return left.DungeonId == right.DungeonId; }) != result.Slots.end())
        return std::nullopt;
    return result;
}

Readiness EvaluatePveRandomCoverage(PveRandomCategory const& category, std::span<PveRandomMapReadiness const> cohort)
{
    constexpr std::size_t maximumSlots = 64;
    if (!ValidCategory(category.CategoryId, category.Difficulty) || category.Slots.empty() ||
        category.Slots.size() > maximumSlots || cohort.size() > maximumSlots)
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
