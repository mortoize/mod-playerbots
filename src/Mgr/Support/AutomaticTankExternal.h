/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_AUTOMATIC_TANK_EXTERNAL_H
#define PLAYERBOTS_AUTOMATIC_TANK_EXTERNAL_H

#include <map>
#include <span>

#include "SupportCasterRotation.h"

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

private:
    GroupContextKey _context;
    SupportCasterRotation _rotation;
    std::map<std::uint64_t, std::uint64_t> _covered;
};
}  // namespace PlayerbotPve

#endif
