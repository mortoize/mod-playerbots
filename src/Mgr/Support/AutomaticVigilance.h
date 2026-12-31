/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_AUTOMATIC_VIGILANCE_H
#define PLAYERBOTS_AUTOMATIC_VIGILANCE_H

#include <functional>
#include <span>

#include "SupportReservations.h"

class Player;
class PlayerbotAI;

namespace PlayerbotPve
{
struct GroupRosterSnapshot;
struct SupportRequest;

using SubmitVigilance = std::function<bool(PlayerbotAI&, SupportRequest const&, std::uint64_t)>;
void AssignRaidVigilance(std::span<Player* const> players, GroupRosterSnapshot const& roster,
                         SupportReservations& ledger, Milliseconds now, SubmitVigilance const& submit);
bool UsesRaidVigilance(PlayerbotAI& ai);
bool RecheckRaidVigilance(PlayerbotAI& ai, SupportTask const& task, SupportReservations& ledger, Milliseconds now);
}  // namespace PlayerbotPve

#endif
