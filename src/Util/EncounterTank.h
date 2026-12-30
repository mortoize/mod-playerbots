/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ENCOUNTER_TANK_H
#define PLAYERBOTS_ENCOUNTER_TANK_H
#include <cstdint>
class Player;

namespace EncounterHelpers
{
bool IsFreeEncounterTank(Player* player);
std::uint32_t EncounterTauntSpell(Player const& player);
}  // namespace EncounterHelpers

#endif
