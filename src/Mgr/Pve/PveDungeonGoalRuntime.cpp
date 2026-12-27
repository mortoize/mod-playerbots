/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <cmath>

#include "Creature.h"
#include "InstanceScript.h"
#include "Map.h"
#include "ObjectMgr.h"
#include "PveDungeonGoals.h"
#include "PveOrderedPackGoals.h"

namespace PlayerbotPve
{
namespace
{
std::optional<std::vector<PveNativeAnchorObservation>> ObserveAnchors(Map& map,
                                                                      std::span<PveNativeSpawnAnchor const> anchors,
                                                                      std::uint32_t phase)
{
    if (!map.GetInstanceId() || !phase || anchors.empty() || anchors.size() > 8)
        return std::nullopt;
    std::vector<PveNativeAnchorObservation> result;
    for (auto const& anchor : anchors)
    {
        auto const* data = sObjectMgr->GetCreatureData(anchor.Spawn);
        if (!data || !data->dbData || data->mapid != map.GetId() || data->id != anchor.Entry ||
            map.GetDifficulty() > 1 || !(data->spawnMask & (1u << map.GetDifficulty())))
            return std::nullopt;
        Creature* found = nullptr;
        auto range = map.GetCreatureBySpawnIdStore().equal_range(anchor.Spawn);
        std::size_t visited = 0;
        for (auto it = range.first; it != range.second; ++it)
        {
            if (++visited > 8)
                return std::nullopt;
            auto* creature = it->second;
            if (!creature || creature->GetMap() != &map || !creature->IsInWorld() ||
                !(creature->GetPhaseMask() & phase))
                continue;
            if (found || creature->GetSpawnId() != anchor.Spawn || creature->GetCreatureData() != data ||
                creature->GetEntry() != anchor.Entry)
                return std::nullopt;
            found = creature;
        }
        if (!found || !std::isfinite(found->GetPositionX()) || !std::isfinite(found->GetPositionY()) ||
            !std::isfinite(found->GetPositionZ()))
            return std::nullopt;  // Missing/unloaded or ambiguous is not a fabricated anchor or defeated boss.
        result.push_back({anchor,
                          found->GetGUID().GetRawValue(),
                          found->GetPhaseMask(),
                          {found->GetPositionX(), found->GetPositionY(), found->GetPositionZ()},
                          MonotonicNow(),
                          found->IsAlive(),
                          found->isTargetableForAttack()});
    }
    return result;
}
}  // namespace

std::optional<std::vector<PveNativeAnchorObservation>> ObservePveDungeonGoalAnchors(Map& map,
                                                                                    std::uint32_t profileVersion,
                                                                                    std::uint16_t goal,
                                                                                    std::uint32_t phase)
{
    auto* instanceMap = map.ToInstanceMap();
    auto* instance = instanceMap ? instanceMap->GetInstanceScript() : nullptr;
    auto content = instance ? CapturePveContent(*instance) : std::nullopt;
    auto goals = FindPveDungeonEncounterGoals(map.GetId(), profileVersion);
    auto selected = std::find_if(goals.begin(), goals.end(), [&](auto const& value) { return value.Id == goal; });
    if (!content || content->ProfileVersion != profileVersion || selected == goals.end() ||
        selected->Anchors.size() > 2)
        return std::nullopt;
    return ObserveAnchors(map, selected->Anchors, phase);
}

std::optional<PveOrderedPackSnapshot> ObservePveOrderedPackGoals(Map& map, std::uint32_t version, std::uint32_t phase)
{
    auto* instanceMap = map.ToInstanceMap();
    auto* instance = instanceMap ? instanceMap->GetInstanceScript() : nullptr;
    auto content = instance ? CapturePveContent(*instance) : std::nullopt;
    auto goals = FindPveOrderedPackGoals(map.GetId(), version);
    if (!content || content->ProfileVersion != version || goals.empty() || goals.size() > 8 || map.GetDifficulty() > 1)
        return std::nullopt;
    std::vector<PveNativeSpawnAnchor> sources;
    for (auto const& goal : goals)
        sources.push_back(goal.Anchor);
    auto anchors = ObserveAnchors(map, sources, phase);
    if (!anchors)
        return std::nullopt;
    return PveOrderedPackSnapshot{
        std::move(*content), map.GetInstanceId(), phase, static_cast<std::uint8_t>(map.GetDifficulty()),
        MonotonicNow(),      std::move(*anchors)};
}
}  // namespace PlayerbotPve
