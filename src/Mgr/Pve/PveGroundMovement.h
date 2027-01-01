/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_GROUND_MOVEMENT_H
#define PLAYERBOTS_PVE_GROUND_MOVEMENT_H

#include "PveDeathOrigin.h"
#include "PveRunModel.h"

class Map;
class Player;
class PlayerbotAI;

namespace PlayerbotPve
{
struct PveGroundPathObservation;
struct PveCorpseEntrance;
struct PveRaidStepGrant;

enum class PveGroundMovementStatus : std::uint8_t
{
    Pending,
    Moving,
    Arrived,
    Cancelled,
    Failed
};

enum class PveGroundMovementPurpose : std::uint8_t
{
    LivingRun,
    CorpseReturn,
    RaidApproach
};

// Map-owned, short-lived movement subtask. The route/muster planner must issue its authorization
// after its profile, hazard, hostile, gate and cohort checks. Geometry never issues this grant.
// No native object pointer or closure is retained. The issuer revokes Authorization on any source
// change; native callbacks additionally validate the exact session/AI/control/spatial authority.
struct PveGroundMovementSource
{
    PveActorIdentity Actor;
    std::uint64_t ControlEpoch = 0;
    std::uint64_t SpatialEpoch = 0;
    std::uint64_t MapIncarnation = 0;
    std::uint64_t TaskId = 0;
    std::uint32_t Map = 0;
    std::uint32_t Instance = 0;
    std::uint32_t Phase = 0;
    Milliseconds Deadline = 0;
    PveAuthorityWitness ControlAuthority;
    PveAuthorityWitness SpatialAuthority;
    PveAuthorityWitness Authorization;
    std::vector<PveAuthorityWitness> ContextAuthority;
    PveGroundMovementPurpose Purpose = PveGroundMovementPurpose::LivingRun;
    std::uint64_t NativeDeathEpoch = 0;
    std::uint64_t GroupGuid = 0;
    std::uint32_t CorpseMap = 0;
    std::array<float, 3> CorpsePosition{};
    std::optional<PveDeathOrigin> DeathOrigin;
    bool SelfRecovery = false;
    std::uint64_t SelfRecoveryRosterRevision = 0;
    PveControlFence RecoveryOwner;
    std::uint64_t RecoveryDatabaseRevision = 0;
    std::shared_ptr<PveRaidStepGrant const> RaidGrant = {};
    bool operator==(PveGroundMovementSource const&) const = default;
};

struct PveGroundMovementTask
{
    PveGroundMovementSource Source;
    PveGroundMovementStatus Status = PveGroundMovementStatus::Pending;
};

// Only confirms an existing, owned UK regroup spline. Never starts or extends a task.
bool FollowsPveRegroupPath(Player& player, PveGroundMovementTask const& task, PveGroundPathObservation const& plan);

// Owner-map execution only, following a fresh complete native ground path. This low-level executor
// does not issue a task, bypass the AI action policy, prove safe muster, authorize a pull or clear.
// Native Unit owns the spline; caller owns/revokes the shared task. Completion means
// native spline arrival AND native position, never a successful dispatch or forced relocation.
bool StartPveGroundMovement(PlayerbotAI& ai, std::array<float, 3> const& destination,
                            std::shared_ptr<PveGroundMovementTask> const& task,
                            PveGroundPathObservation const* expected = nullptr);
// Separate issuer-granted corpse-entry subtask. Consume an issued owner-map serial once and
// invoke the original CMSG_AREATRIGGER handler only while physically inside the current portal.
// True means dispatch only. The core owns admission/resurrection/worldport and their completion.
// The recovery issuer must cover the original instance/binding/cohort and revoke on any change.
bool DispatchPveCorpseEntrance(PlayerbotAI& ai, PveCorpseEntrance const& entrance,
                               PveGroundMovementSource const& source,
                               std::shared_ptr<PveAuthoritySource const> retainedIssuer = {});
enum class PveCorpseWorldportStatus : std::uint8_t
{
    Unmanaged,
    Ready,
    Blocked
};
// Exact pending corpse entry only. Normal worldports remain unmanaged. Expected spatial
// invalidation during native transit does not refresh control/issuer/death/cohort authority.
PveCorpseWorldportStatus CheckPveCorpseWorldport(PlayerbotAI& ai);
void CompletePveCorpseWorldport(PlayerbotAI& ai);
// Original session logout only: no acknowledgement from this retired session can follow.
void RemovePveCorpseWorldportSession(std::uint64_t guid, std::uint64_t sessionEpoch);
// Owner-map lifecycle. Unit update runs before native spline/MotionMaster advancement.
std::uint64_t PveGroundMovementMapIncarnation(Map& map);
std::uint64_t NextPveGroundMovementTaskId(Map& map);
bool IsPveGroundMovementSourceCurrent(PlayerbotAI& ai, PveGroundMovementSource const& source);
void UpdatePveGroundMovement(Player& player, std::uint32_t diff);
void PrunePveGroundMovements(Map& map);
void DestroyPveGroundMovements(Map& map);
}  // namespace PlayerbotPve

#endif
