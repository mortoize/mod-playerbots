/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveNativeLevelRequirements.h"

#include "Map.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "World.h"

namespace PlayerbotPve
{
Readiness EvaluatePveLevelRequirements(std::uint32_t level, std::optional<PveLevelBounds> const& bounds,
                                       bool ignoreLevels)
{
    // Native character/access levels are uint8. Do not silently truncate malformed external inputs.
    if (!level || level > 255 || (bounds && (bounds->Minimum > 255 || bounds->Maximum > 255)))
        return Readiness::Unknown;
    if (ignoreLevels || !bounds)
        return Readiness::Ready;
    if (bounds->Maximum && bounds->Minimum > bounds->Maximum)
        return Readiness::Unknown;
    return (bounds->Minimum && level < bounds->Minimum) || (bounds->Maximum && level > bounds->Maximum)
               ? Readiness::NotReady
               : Readiness::Ready;
}

Readiness ObservePveNativeLevelRequirements(Player const& player, Map const& map)
{
    if (!player.IsInWorld() || player.IsDuringRemoveFromWorld() || player.IsBeingTeleported() ||
        player.GetMap() != &map || !map.IsDungeon() || !map.GetInstanceId())
        return Readiness::Unknown;
    std::optional<PveLevelBounds> bounds;
    if (auto const* native = sObjectMgr->GetAccessRequirement(map.GetId(), map.GetDifficulty()))
        bounds = PveLevelBounds{native->levelMin, native->levelMax};
    return EvaluatePveLevelRequirements(player.GetLevel(), bounds,
                                        player.IsGameMaster() || sWorld->getBoolConfig(CONFIG_INSTANCE_IGNORE_LEVEL));
}
}  // namespace PlayerbotPve
