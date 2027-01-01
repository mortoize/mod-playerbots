/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ICC_TANK_HANDOFF_H
#define PLAYERBOTS_ICC_TANK_HANDOFF_H

#include <cstdint>

namespace PlayerbotPve
{
struct PveOwnedRunFrame;
struct PveOwnedRunMember;
}  // namespace PlayerbotPve

class Player;
class PlayerbotAI;
class Unit;

bool IccMatchesTankAssignments(PlayerbotPve::PveOwnedRunFrame const& owner,
                               PlayerbotPve::PveOwnedRunMember const& candidate,
                               PlayerbotPve::PveOwnedRunMember const& holder, std::uint64_t group,
                               std::uint32_t instance, std::uint8_t difficulty, std::uint64_t now);
bool IccTankControlMatches(Player& candidate, Player& holder);
bool IccTryTankHandoff(PlayerbotAI& ai, Unit& boss);
bool IccNeedsTankHandoff(Player& candidate, Unit& boss);
bool IccProtectCurrentTank(Player& bot, Unit& boss);

#endif
