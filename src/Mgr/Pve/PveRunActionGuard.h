/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_RUN_ACTION_GUARD_H
#define PLAYERBOTS_PVE_RUN_ACTION_GUARD_H

#include <cstdint>

class Action;
class Creature;
class Player;
class PlayerbotAI;
class Unit;

namespace PlayerbotPve
{
// Map-owned execution checks. A RAM claim/control match restricts automatic starts, not human input
// or survival, and never grants native/durable action authority. Explicit run movement/pulls use
// their separately validated route directives; ordinary random behavior cannot supply those.
bool IsPveRunWaiting(PlayerbotAI& ai);
// An unmastered headless actor remains held for automatic starts until its GUID claim is actually
// released, including pause/control revocation. This is no ownership/adoption or native permission.
bool HasPveAutomaticRunHold(PlayerbotAI& ai);
// Observation only, including a party mage still preparing Polymorph.
bool PreservePvePolymorph(Player& observer, Unit const& target, std::uint32_t checkingSpell = 0);
// Only cancel an existing attack. Never edits threat or starts a replacement.
bool StopPvePolymorphAttack(Unit& actor);
// Narrow additional veto for the Onyxia off-tank. No pull or profile authorization.
bool IsOwnedOnyxiaGuardCombat(PlayerbotAI& ai, Unit const& target, std::uint64_t mainTank, std::uint64_t victim);
// Resolve only a running owned raid's engaged main-tank Warder. Does not select, move or attack.
Creature* FindOwnedOnyxiaWarderAssist(PlayerbotAI& ai);
bool AllowPveGuardianAttack(PlayerbotAI& ai, Unit const* target);
bool AllowPveRunWaitingAction(PlayerbotAI& ai, Action& action);
bool AllowPveRunWaitingSpell(PlayerbotAI& ai, std::uint32_t spell, Unit* target);
}  // namespace PlayerbotPve

#endif
