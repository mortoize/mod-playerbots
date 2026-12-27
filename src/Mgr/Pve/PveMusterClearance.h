/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_MUSTER_CLEARANCE_H
#define PLAYERBOTS_PVE_MUSTER_CLEARANCE_H

#include <array>

#include "PveReadiness.h"

class Player;
class Creature;

namespace PlayerbotPve
{
// Native local object clearance only. Missing native object-grid data or exhausted scan is Unknown.
// A clear observation is not a dungeon route, movement authorization or global readiness.
Readiness ObservePveMusterClearance(Player& observer, std::array<float, 3> const& center);
// Exact pinned entry-NPC metadata observation only; callers still preserve native aggro clearance.
bool IsPveCurrentUkEntryQuestGiver(Player& observer, Creature& creature);
}  // namespace PlayerbotPve

#endif
