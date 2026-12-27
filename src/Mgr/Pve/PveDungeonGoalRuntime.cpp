/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <cmath>

#include "Creature.h"
#include "GameTime.h"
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
    PveOrderedPackSnapshot result;
    result.Content = std::move(*content);
    result.Instance = map.GetInstanceId();
    result.Phase = phase;
    result.Difficulty = map.GetDifficulty();
    if (!result.Instance || !phase)
        return std::nullopt;
    for (auto const& goal : goals)
    {
        auto const& source = goal.Anchor;
        auto const* data = sObjectMgr->GetCreatureData(source.Spawn);
        if (!data || !data->dbData || data->mapid != map.GetId() || data->id != source.Entry ||
            !(data->spawnMask & (1u << map.GetDifficulty())) || !(data->phaseMask & phase) ||
            !std::isfinite(data->posX) || !std::isfinite(data->posY) || !std::isfinite(data->posZ) ||
            std::hypot(data->posX - goal.Home[0], data->posY - goal.Home[1], data->posZ - goal.Home[2]) > 0.1f)
            return std::nullopt;  // Native forge identity is derived from its original home.
        auto anchor = ObserveAnchors(map, std::span(&source, 1), phase);
        if (anchor)
        {
            result.Anchors.push_back(anchor->front());
            continue;
        }
        // Never hide ambiguous, out-of-phase or otherwise invalid loaded objects with a respawn record.
        auto range = map.GetCreatureBySpawnIdStore().equal_range(source.Spawn);
        if (range.first != range.second)
            return std::nullopt;
        auto nativeNow = GameTime::GetGameTime().count();
        auto respawnAt = map.GetCreatureRespawnTime(source.Spawn);
        if (nativeNow <= 0 || respawnAt <= 0)
            return std::nullopt;
        PveNativeRespawnObservation respawn{source, data->phaseMask, MonotonicNow(),
                                            static_cast<std::uint64_t>(nativeNow),
                                            static_cast<std::uint64_t>(respawnAt)};
        if (!IsPveNativeRespawnPending(respawn, MonotonicNow()))
            return std::nullopt;
        result.Respawns.push_back(respawn);
    }
    result.SampledAt = MonotonicNow();
    return result;
}
}  // namespace PlayerbotPve
