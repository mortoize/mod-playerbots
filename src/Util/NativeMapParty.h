/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_NATIVE_MAP_PARTY_H
#define PLAYERBOTS_NATIVE_MAP_PARTY_H

#include <cstdint>
#include <optional>
#include <vector>

class Player;

namespace EncounterHelpers
{
// Owner-map-thread observation only: complete bounded local group/phase membership, not
// world roster/ownership or action permission. Nullopt means unknown, never a solo fallback.
// Returned native pointers live only within the caller's current map-owned action; do not retain.
std::optional<std::vector<Player*>> ObserveCurrentMapParty(Player* observer, std::uint8_t maximumMembers);
}  // namespace EncounterHelpers

#endif
