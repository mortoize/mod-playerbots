/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_LFG_ROLE_CHECK_H
#define PLAYERBOTS_PVE_LFG_ROLE_CHECK_H

#include "PveReadinessStore.h"

namespace PlayerbotPve
{
struct PveLfgRoleMember
{
    std::uint64_t Guid = 0;
    std::uint32_t Role = 0;
    std::uint8_t Level = 0;
    bool Ready = false;
};

// Native beginning/own-answer source, not a queue, destination or admission acknowledgement.
struct PveLfgRoleReceipt
{
    PveActorIdentity Actor;
    std::uint64_t GroupGuid = 0;
    std::uint64_t RosterRevision = 0;
    std::uint64_t ControlEpoch = 0;
    std::uint64_t SpatialEpoch = 0;
    std::uint64_t Nonce = 0;
    std::uint64_t Revision = 0;
    Milliseconds BegunAt = 0;
    std::uint64_t LeaderGuid = 0;
    std::uint32_t State = 0;
    std::uint32_t Role = 0;
    bool Ready = false;
    std::vector<std::uint32_t> Dungeons;
    std::vector<PveLfgRoleMember> Members;
};

std::optional<PveLfgRoleReceipt> ReadPveLfgRoleCheck(PveActorIdentity const& actor, Milliseconds now);
bool IsCurrentPveLfgRoleCheck(PveLfgRoleReceipt const& source, Milliseconds now);
bool ObservePveLfgRoleAnswer(PveLfgRoleReceipt const& source, std::uint8_t role, Milliseconds now);
}  // namespace PlayerbotPve

#endif
