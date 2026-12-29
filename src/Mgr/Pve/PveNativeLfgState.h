/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_NATIVE_LFG_STATE_H
#define PLAYERBOTS_PVE_NATIVE_LFG_STATE_H

#include "LFG.h"
#include "PveNativeEntrance.h"
#include "PveReadinessStore.h"

namespace PlayerbotPve
{
struct PveNativeLfgSelection
{
    std::uint32_t Id = 0;
    std::uint8_t Type = 0;
    std::uint8_t Expansion = 0;
    std::uint8_t Difficulty = 0;
    std::uint8_t Group = 0;
    bool Seasonal = false;
    bool Known = false;
};

struct PveNativeLfgDestination
{
    std::uint32_t Id = 0;
    std::uint32_t Map = 0;
    std::uint8_t Difficulty = 0;
};

// Native world facts only. GUID-keyed backend state can outlive a session; this view is not
// dispatch/lease authority or operation correlation, nor a content/character admission decision.
struct PveNativeLfgSnapshot
{
    PveActorIdentity Actor;
    Milliseconds ObservedAt = 0;
    std::uint64_t ControlEpoch = 0;
    std::uint64_t SpatialEpoch = 0;
    std::uint64_t GroupGuid = 0;
    std::uint64_t RosterRevision = 0;
    std::uint64_t LeaderGuid = 0;
    lfg::LfgState PlayerState = lfg::LFG_STATE_NONE;
    lfg::LfgState GroupState = lfg::LFG_STATE_NONE;
    std::uint8_t Roles = 0;
    std::uint8_t GroupDifficulty = 0;
    bool DungeonFinderEnabled = false;
    bool NativeLfgGroup = false;
    bool BackendLfgGroup = false;
    std::vector<std::uint64_t> Members;
    std::vector<PveNativeLfgSelection> Selected;
    std::optional<PveNativeLfgDestination> Destination;
    std::uint32_t Map = 0;
    std::uint32_t Instance = 0;
    std::uint8_t MapDifficulty = 0;
    bool InWorld = false;
    bool Teleporting = false;
    bool DungeonMap = false;
    bool Alive = false;
    bool InCombat = false;
    // Current native group-slot assignment survives original finished-player backend cleanup.
    std::uint8_t GroupMemberRoles = 0;
};

struct PveNativeLfgQueueExpectation
{
    PveActorIdentity Actor;
    std::uint64_t GroupGuid = 0;
    std::uint32_t Category = 0;
    std::uint8_t Difficulty = 0;
    std::uint8_t Role = 0;
};

struct PveNativeLfgArrivalExpectation
{
    PveActorIdentity Actor;
    std::uint64_t GroupGuid = 0;
    PveNativeLfgDestination Destination;
    std::uint32_t Instance = 0;
};

// World-only, copies the native selected dungeon entrance; no action authority.
std::optional<PveNativeEntrance> CapturePveNativeEntrance(PveNativeLfgDestination const& destination);
// World thread only, after map updates; resolves native objects within this call and retains values only.
std::optional<PveNativeLfgSnapshot> CapturePveNativeLfgState(PveActorIdentity const& actor);
// Logical owned-instance role only, never readiness, a queue/proposal answer or new organizing grant.
// Original LfgPlayerData::SetState(FINISHED_DUNGEON) clears backend Roles/SelectedDungeons.
bool MatchesPveNativeLfgOwnedRole(PveNativeLfgSnapshot const& value, std::uint8_t expected);
// Original LfgGroupData clears its backend IsLfgGroup flag at FINISHED, while the
// native Group remains an LFG group. Finished acceptance is explicit and observation-only.
bool MatchesPveNativeLfgOwnedGroup(PveNativeLfgSnapshot const& value, bool allowFinished);
bool MatchesPveNativeLfgQueue(PveNativeLfgSnapshot const& value, PveNativeLfgQueueExpectation const& expected,
                              Milliseconds now);
bool MatchesPveNativeLfgArrival(PveNativeLfgSnapshot const& value, PveNativeLfgArrivalExpectation const& expected,
                                Milliseconds now);
}  // namespace PlayerbotPve

#endif
