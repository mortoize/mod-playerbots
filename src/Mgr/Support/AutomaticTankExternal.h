/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_AUTOMATIC_TANK_EXTERNAL_H
#define PLAYERBOTS_AUTOMATIC_TANK_EXTERNAL_H

#include <map>
#include <span>

#include "IccReaperWindow.h"
#include "SupportCasterRotation.h"
#include "TankExternalEpisode.h"

class Map;
class Player;
class PlayerbotAI;

namespace PlayerbotPve
{
struct GroupRosterSnapshot;
class SupportReservations;

bool IsAutomaticTankExternal(SupportTask const& task);
bool CoveredSacrificeCaster(Player& bot, std::uint32_t minimumRemaining);
bool RecheckTankExternal(PlayerbotAI& ai, SupportTask const& task, SupportReservations& reservations);
bool OverlapsTankExternal(PlayerbotAI& ai, std::uint32_t spell, Player& target);

class AutomaticTankExternalPlanner
{
public:
    void Update(std::span<Player* const> players, GroupRosterSnapshot const& roster, SupportReservations& reservations,
                Milliseconds now);

    bool MatchesReaper(Map& map, SupportTrigger const& trigger) const;

private:
    std::optional<IccReaperWindow> _reaper;
    SupportTrigger _witness;
    GroupContextKey _context;
    SupportCasterRotation _rotation;
    std::map<std::uint64_t, TankExternalEpisode> _episodes;
};
}  // namespace PlayerbotPve

#endif
