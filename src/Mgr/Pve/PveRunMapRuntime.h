/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_RUN_MAP_RUNTIME_H
#define PLAYERBOTS_PVE_RUN_MAP_RUNTIME_H

#include "PveRunMapStore.h"

class Map;
class Player;
class PlayerbotAI;

namespace PlayerbotPve
{
struct PveOpeningApproachObservation;

// Invoke only on this map's owner thread. Native pointers remain local to the call.
std::optional<PveRunMapReadiness> ObservePveRunMapReadiness(
    Map& map, PveStagedRunFrame const& frame, Milliseconds now, PveOpeningApproachObservation* approach = nullptr,
    std::optional<std::array<float, 3>> contactDestination = std::nullopt,
    std::vector<PveReadinessSnapshot>* captured = nullptr);
Readiness ObserveOpeningCooldownSchedule(PveStagedRunFrame const& frame, std::span<Player* const> players,
                                         Milliseconds now);
void UpdatePveRunMapReadiness(Map* map, Milliseconds now);
enum class PveRestResource : std::uint8_t
{
    Health,
    Mana
};
// Trigger demand only. The existing typed food action and native item/cast checks still execute it.
bool NeedsPveRunRest(PlayerbotAI& ai, PveRestResource resource);
}  // namespace PlayerbotPve

#endif
