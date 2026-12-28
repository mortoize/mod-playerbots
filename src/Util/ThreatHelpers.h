/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_THREATHELPERS_H
#define PLAYERBOTS_THREATHELPERS_H

#include <cstdint>
#include <string_view>

class Player;
class Unit;

// The "find target" value without the value machinery. Like it, this sees only units that have the
// bot on their threat list, ignores case, and returns null if the bot has no group.
Unit* FindThreatTarget(Player* bot, std::string_view name);

enum class NativeThreatSourceKind : std::uint8_t
{
    Spawn,
    InstanceGuid
};

struct NativeEncounterThreatSource
{
    std::uint32_t Map = 0;
    std::uint32_t Entry = 0;
    std::string_view InstanceScript;
    NativeThreatSourceKind Kind = NativeThreatSourceKind::Spawn;
    std::uint32_t Selector = 0;  // Spawn ID or original InstanceScript::GetGuidData selector.
};

// Owner-map read only: an exact native spawn or instance GUID with this actor's actual
// threat reference. No name/nearest-entry lookup, movement, pull or encounter-clear authority.
Unit* FindNativeThreatTarget(Player* bot, NativeEncounterThreatSource const& source);

// Same exact native identity/context checks, without requiring this observer's threat reference.
// For landed source-bound effects only; this does not authorize attacking or pulling the source.
Unit* FindNativeEncounterSource(Player* bot, NativeEncounterThreatSource const& source);

#endif
