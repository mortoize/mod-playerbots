/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_CONTROLLED_SPELL_CAST_H
#define PLAYERBOTS_CONTROLLED_SPELL_CAST_H

#include <cstdint>

class PlayerbotAI;
class Unit;

namespace PlayerbotPve
{
// Borrowed map-thread units only. Native preparation owns spell costs, GCD and cooldowns.
bool CastCharmedSpell(PlayerbotAI& ai, Unit& caster, std::uint32_t spellId, Unit& target);
}  // namespace PlayerbotPve

#endif
