/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_AUTOMATIC_REBIRTH_H
#define PLAYERBOTS_AUTOMATIC_REBIRTH_H

#include <map>
#include <span>

#include "GroupSupportModel.h"

class Player;
class PlayerbotAI;

namespace PlayerbotPve
{
class SupportReservations;
struct GroupRosterSnapshot;

bool IsRebirthCorpse(Player& target);
bool IsCurrentRebirth(PlayerbotAI& ai, SupportTask const& task, GroupRosterSnapshot const& roster);
bool UsesAutomaticRebirth(PlayerbotAI& ai);

class AutomaticRebirthPlanner
{
public:
    void Update(std::span<Player* const> players, GroupRosterSnapshot const& roster, SupportReservations& reservations,
                Milliseconds now);

private:
    struct Corpse
    {
        TaskToken Assigned;
        bool Offered = false;
        std::int64_t DeathStamp = 0;
    };

    std::map<std::pair<std::uint64_t, std::uint64_t>, Corpse> _corpses;
};
}  // namespace PlayerbotPve

#endif
