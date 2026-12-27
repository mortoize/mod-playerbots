/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_PARTY_PRESERVATION_H
#define PLAYERBOTS_PVE_PARTY_PRESERVATION_H

class Player;

namespace PlayerbotPve
{
// Owner-thread maintenance guard: current instance or a dead grouped actor's stored instance corpse.
// Grants no actor control, native resurrection or movement/recovery permission.
bool IsPveInstancePartyParticipant(Player const* player);
}  // namespace PlayerbotPve

#endif
