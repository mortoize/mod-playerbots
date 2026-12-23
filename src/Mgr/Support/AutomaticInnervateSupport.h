/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_AUTOMATIC_INNERVATE_SUPPORT_H
#define PLAYERBOTS_AUTOMATIC_INNERVATE_SUPPORT_H

#include <span>

#include "ManaRecipientEpisodes.h"

namespace PlayerbotPve
{
class AutomaticInnervateSupportPlanner
{
public:
    void Update(std::span<Player* const> players, GroupRosterSnapshot const& roster, SupportReservations& reservations,
                Milliseconds now);

private:
    ManaRecipientEpisodes _episodes;
};
}  // namespace PlayerbotPve

#endif
