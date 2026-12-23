/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_NATIVE_ADMISSION_H
#define PLAYERBOTS_PVE_NATIVE_ADMISSION_H

#include "PveNativeBindings.h"
#include "PveReadiness.h"

namespace PlayerbotPve
{
struct PveNativeAdmissionMember
{
    std::uint64_t Guid = 0;
    std::uint64_t SessionEpoch = 0;
    std::uint32_t DestinationInstance = 0;
    std::uint8_t NativeReason = 0;
};

struct PveNativeAdmissionReport
{
    Readiness State = Readiness::Unknown;
    std::vector<PveNativeAdmissionMember> Members;
};

// World thread only. Native hooks can send packets. Ready is a preflight result, never an entry acknowledgement.
PveNativeAdmissionReport CheckPveNativeAdmission(PveNativeBindingSnapshot const& expected, std::uint64_t ownedGroup);
}  // namespace PlayerbotPve

#endif
