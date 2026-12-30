/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_NATIVE_BINDINGS_H
#define PLAYERBOTS_PVE_NATIVE_BINDINGS_H

#include "PveBindingBaseline.h"

namespace PlayerbotPve
{
// World-thread guard for new autonomous groups only. It never mutates a player's saves.
bool CanPreservePveSavesOnFormation(std::uint64_t guid);

bool MatchesPveNativeBindings(PveNativeBindingSnapshot const& expected);

// World thread only. Observe again before each native effect; these values grant no entry authority.
std::optional<PveNativeBindingSnapshot> CapturePveNativeBindings(std::uint32_t map, std::uint8_t difficulty,
                                                                 std::uint64_t leader,
                                                                 std::span<std::uint64_t const> members);
}  // namespace PlayerbotPve

#endif
