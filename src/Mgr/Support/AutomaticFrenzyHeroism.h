/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_AUTOMATIC_FRENZY_HEROISM_H
#define PLAYERBOTS_AUTOMATIC_FRENZY_HEROISM_H

#include <functional>
#include <span>

#include "SupportReservations.h"

class Player;
class PlayerbotAI;

namespace PlayerbotPve
{
struct GroupRosterSnapshot;
struct SupportRequest;

using SubmitFrenzyHeroism = std::function<bool(PlayerbotAI&, SupportRequest const&, std::uint64_t)>;
void AssignFrenzyHeroism(std::span<Player* const> players, GroupRosterSnapshot const& roster,
                         SupportReservations& ledger, Milliseconds now, SubmitFrenzyHeroism const& submit);
bool ReserveHeroismForFrenzy(Player& shaman);
bool RecheckFrenzyHeroism(PlayerbotAI& ai, SupportTask const& task, GroupRosterSnapshot const& roster,
                          SupportReservations& ledger, Milliseconds now);
}  // namespace PlayerbotPve

#endif
