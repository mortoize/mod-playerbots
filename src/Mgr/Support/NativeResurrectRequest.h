/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_NATIVE_RESURRECT_REQUEST_H
#define PLAYERBOTS_NATIVE_RESURRECT_REQUEST_H

#include "ObjectGuid.h"

class Player;

namespace PlayerbotPve
{
// Consume fresh world-owned membership/session values; resolve only the caster on the target owner map.
// An existing native offer is observed without granting permission to cast or move.
ObjectGuid FindNativePartyResurrectCaster(Player const& target);
}  // namespace PlayerbotPve

#endif
