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

#include "ObjectGuid.h"

class Creature;
class Player;

namespace EncounterHelpers
{
// Map thread only. Return the current live main guardian without clearing an unresolved pet slot.
// Other controlled units may coexist. This pointer is valid only for the current observation.
Creature* FindNativeMainGuardian(Player const& owner);

// Owner-map-thread observation only: complete bounded local group/phase membership, not
// world roster/ownership or action permission. Nullopt means unknown, never a solo fallback.
// Returned native pointers live only within the caller's current map-owned action; do not retain.
std::optional<std::vector<Player*>> ObserveCurrentMapParty(Player* observer, std::uint8_t maximumMembers);
// Current instance observation, using immutable world role flags plus exact local sessions.
// Native pointers are action-local; the main GUID preserves an explicit absent/dead nomination.
struct NativeTankSource
{
    struct Member
    {
        Player* Actor = nullptr;
        std::uint8_t Flags = 0;
    };
    std::vector<Member> Members;
    ObjectGuid Main;
    bool ExplicitMain = false;

    // Stable across deaths by default; living-only explicitly compresses those indices.
    std::int32_t AssistIndex(Player const* player, bool livingOnly = false) const;
};
std::optional<NativeTankSource> CurrentNativeTankSource(Player* observer);
}  // namespace EncounterHelpers

#endif
