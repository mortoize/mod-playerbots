/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_NATIVE_RECOVERY_H
#define PLAYERBOTS_PVE_NATIVE_RECOVERY_H

#include "PveRunRecovery.h"

namespace PlayerbotPve
{
// World owner only, after the core has loaded all persistent groups. Proves only
// an absent old known group; never adopts offline members or modifies a current group.
PveRecoveryNativeProof CapturePveNativeRecoveryProof(PveStoredRun const& stored, PveAuthorityWitness const& policy);
}  // namespace PlayerbotPve

#endif
