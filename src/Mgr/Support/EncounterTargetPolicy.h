/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ENCOUNTER_TARGET_POLICY_H
#define PLAYERBOTS_ENCOUNTER_TARGET_POLICY_H

class Creature;
class Unit;

namespace PlayerbotPve
{
bool HasEncounterTargetPolicy(Unit const* actor);
bool IsEncounterProtectedTarget(Unit const* actor, Unit const* target);
bool IsBotEncounterProtectedTarget(Unit const* actor, Unit const* target);
bool EnsureEncounterPetPolicy(Creature* pet);
void AddEncounterTargetPolicyScripts();
}  // namespace PlayerbotPve

#endif
