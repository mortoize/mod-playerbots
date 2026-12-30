/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ENCOUNTER_MARKERS_H
#define PLAYERBOTS_ENCOUNTER_MARKERS_H

#include <cstdint>

#include "ObjectGuid.h"

class Group;
class Player;

namespace EncounterHelpers
{
// Map-thread automated encounter actions only. Never take over player-issued raid markers.
bool MayMarkEncounter(Player& bot);
bool SetBotEncounterIcon(Player* bot, Group* group, std::uint8_t icon, ObjectGuid target);
}  // namespace EncounterHelpers

#endif
