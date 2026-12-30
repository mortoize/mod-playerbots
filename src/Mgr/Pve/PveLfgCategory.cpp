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
#include "ObjectMgr.h"
#include "Player.h"
#include "PveContent.h"
#include "PveContentCatalog.h"
#include "World.h"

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

std::optional<std::vector<PveRandomLevelWindow>> CapturePveRandomLevelWindows(PveRandomCategory const& category)
{
    if (!ValidCategory(category.CategoryId, category.Difficulty) || category.Slots.empty() ||
        category.Slots.size() > 64)
        return std::nullopt;
    // Match LFGMgr::InitializeLockedDungeons without a write to the native per-player lock cache.
    bool const useAccess = sWorld->getBoolConfig(CONFIG_DUNGEON_ACCESS_REQUIREMENTS_LFG_DBC_LEVEL_OVERRIDE);
    std::vector<PveRandomLevelWindow> result;
    result.reserve(category.Slots.size());
    for (auto const& slot : category.Slots)
    {
        auto const* native = sLFGMgr->GetLFGDungeon(slot.DungeonId);
        if (!native || native->id != slot.DungeonId || native->map != slot.MapId ||
            native->difficulty != category.Difficulty || slot.Difficulty != category.Difficulty)
            return std::nullopt;
        PveRandomLevelWindow window{slot.DungeonId, native->minlevel, native->maxlevel};
        auto const* access = sObjectMgr->GetAccessRequirement(native->map, native->difficulty);
        window.MinimumItemLevel = access ? access->reqItemLevel : 0;
        window.Enabled = !sLFGMgr->IsDungeonDisabled(native->map, native->difficulty) &&
                         (!native->seasonal || sLFGMgr->IsSeasonActive(native->id));
        if (useAccess)
        {
            window.Minimum = access ? access->levelMin : 0;
            window.Maximum = access && access->levelMax ? access->levelMax : 255;
        }
        result.push_back(window);
    }
    return result;
}
}  // namespace PlayerbotPve
