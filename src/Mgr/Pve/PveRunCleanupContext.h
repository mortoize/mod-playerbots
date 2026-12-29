/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_RUN_CLEANUP_CONTEXT_H
#define PLAYERBOTS_PVE_RUN_CLEANUP_CONTEXT_H

#include "PveNativeGroupPersistence.h"
#include "PveRunRepository.h"

namespace PlayerbotPve
{
enum class PveCleanupNativeDisposition : std::uint8_t
{
    Unknown,
    NeverDispatched,
    KnownGroup
};

// Published only by the owning terminal controller. These immutable RAM facts
// authorize cleanup of that exact claim, never native AI control or group adoption.
// No native object pointer is retained. A DB snapshot cannot create this authority.
struct PveRunCleanupContext
{
    PveControlFence Control;
    PveId ReservationOperation;
    std::string ReservationStep;
    bool ReservationAcknowledged = false;
    std::uint64_t NativeGroup = 0;
    PveCleanupNativeDisposition Native = PveCleanupNativeDisposition::Unknown;
    std::vector<PveLeaseParticipant> Participants;
    PveAuthorityWitness Authority;
    bool CompletedRdfReturn = false;
    std::uint64_t ExpectedRevision = 0;
    PveId NativeCleanupOperation;
    std::optional<PveNativeGroupPersistenceSnapshot> NativeCleanupBefore;

    bool IsCurrent() const
    {
        bool const native = (Native == PveCleanupNativeDisposition::KnownGroup && NativeGroup) ||
                            (Native == PveCleanupNativeDisposition::NeverDispatched && !NativeGroup);
        bool const reservation = ReservationOperation.IsValid() && !ReservationStep.empty() &&
                                 ReservationStep.size() <= 96 &&
                                 (ReservationAcknowledged || Native == PveCleanupNativeDisposition::NeverDispatched);
        bool const completed =
            !CompletedRdfReturn || (ReservationAcknowledged && Native == PveCleanupNativeDisposition::KnownGroup &&
                                    Participants.size() == 5 && ExpectedRevision);
        bool const persistence =
            !NativeCleanupOperation.IsValid() ||
            (NativeCleanupBefore && NativeCleanupBefore->IsConsistent() && NativeCleanupBefore->GroupPresent &&
             NativeCleanupBefore->LfgPresent && NativeCleanupBefore->Members.size() == Participants.size() &&
             NativeCleanupBefore->Group == (NativeGroup & 0xffffffffu));
        return completed && persistence && (!CompletedRdfReturn || NativeCleanupOperation.IsValid()) &&
               Control.IsValid() && reservation && native && !Participants.empty() && Participants.size() <= 25 &&
               Authority && Authority->load(std::memory_order_acquire);
    }
};
}  // namespace PlayerbotPve

#endif
