/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_NATIVE_WORLDPORT_H
#define PLAYERBOTS_PVE_NATIVE_WORLDPORT_H

#include "PveReadinessStore.h"

namespace PlayerbotPve
{
struct PveNativeWorldportProof
{
    PveActorIdentity Before;
    PveActorIdentity After;
    std::uint64_t BeforeControlEpoch = 0;
    std::uint64_t AfterControlEpoch = 0;
    std::uint32_t RequestedMap = 0;
    std::uint32_t AttachedMap = 0;
    bool NativeDestinationKnown = false;
    bool InWorld = false;
    bool Teleporting = true;
    bool Blocked = true;
};

// Context-reset classification only. It grants no spell, lease, handoff, arrival or organizing authority.
// A run must independently prove its exact owned native destination and current cohort/instance/readiness.
inline bool PreservesPveWorldportOwner(PveNativeWorldportProof const& proof)
{
    return proof.Before.IsValid() && !proof.Before.Human && proof.Before == proof.After && proof.BeforeControlEpoch &&
           proof.BeforeControlEpoch == proof.AfterControlEpoch && proof.NativeDestinationKnown &&
           proof.RequestedMap == proof.AttachedMap && proof.InWorld && !proof.Teleporting && !proof.Blocked;
}
}  // namespace PlayerbotPve

#endif
