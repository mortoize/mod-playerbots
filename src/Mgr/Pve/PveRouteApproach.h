/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_ROUTE_APPROACH_H
#define PLAYERBOTS_PVE_ROUTE_APPROACH_H

#include <optional>
#include <span>

#include "PveEntranceMuster.h"
#include "PveOnyxiaWarderDecision.h"
#include "PveUkDrakeDamage.h"
#include "PveUkRoomGuard.h"

class Creature;
class Player;

namespace PlayerbotPve
{
inline bool IsUkReturnCombatant(PveOwnedRunFrame const* owner, std::span<std::uint64_t const> pair, std::uint64_t guid,
                                bool player, bool creature)
{
    if (!owner || owner->ProfileId != 574 || owner->Difficulty || owner->Members.size() != 5 || pair.size() != 2 ||
        !pair[0] || !pair[1] || pair[0] == pair[1] || !guid || player == creature)
        return false;
    if (creature)
        return guid == pair[0] || guid == pair[1];
    for (auto const& member : owner->Members)
        if (member.Actor.Guid == guid)
            return true;
    return false;
}

bool ClearUkDrakeReturn(Player& tank, PveGroundPathObservation const& path, PveOwnedRunFrame const& owner,
                        std::uint64_t drake, std::uint64_t handler);
// No value means the native damage/threat projection is unavailable.
std::optional<bool> ObserveWarderBoltBudget(Player& actor, Creature& enemy, std::uint32_t spell);
bool HasWarderBoltBudget(Player& actor, Creature& enemy, std::uint32_t spell);

struct PveOpeningApproachObservation
{
    Readiness State = Readiness::Unknown;
    std::string_view Reason = "source";
    PveActorIdentity Tank;
    std::uint64_t Target = 0;
    Milliseconds SampledAt = 0;
    std::optional<PveGroundPathObservation> TankPath;
    PveGroundPathDiagnostic Ground;
    std::uint64_t DiagnosticActor = 0;
    std::uint64_t DiagnosticTarget = 0;
    float DiagnosticRange = 0;
    float DiagnosticDistance = 0;
};

// Owner-map value-only contact geometry for an already observed exact current entry cohort.
// The four supporters retain ordinary aggro clearance; only the tank path may approach its two
// exact intended guards. Geometry never issues an action or replaces other readiness owners.
PveOpeningApproachObservation ObservePveUkOpeningApproachGeometry(
    Map& map, PveStagedRunFrame const& frame, PveRunMapReadiness const& report, std::span<Player* const> players,
    std::optional<std::array<float, 3>> fixedDestination = std::nullopt);

// Immutable evidence for one owned, noncombat support spline. No attack grant.
struct PveUkDrakeSpread
{
    std::uint64_t Blocker = 0;
    std::array<float, 3> Source{};
    std::array<float, 3> Tank{};
    PveEntranceMusterMember Move;
    std::uint64_t Helper = 0;
    std::array<float, 3> HandlerPosition{};
    // A lateral move is clear. Only the original approach should remain blocked.
    std::optional<PveGroundPathObservation> DeniedApproach = std::nullopt;
};

inline constexpr std::array<float, 3> PveUkKeeperOrigin{331.706f, 180.414f, 30.8269f};
inline constexpr unsigned PveUkKeeperSites = 40;

struct PveUkKeeperSite
{
    PveGroundPathObservation Incoming;
    std::array<PveGroundPathObservation, 5> Paths;
};

// Geometry only. Tank, healer, three frost mages. Never dispatch Incoming.
std::optional<PveUkKeeperSite> ObserveUkKeeperSite(std::array<Player*, 5> const& party, Creature& keeper,
                                                  unsigned index, PveGroundPathObservation const* active = nullptr);

// An observed, already rejected noncombat step. Ready describes only a clear current
// tank corridor to the intended Keleseth and safe stationary group positions. No pull,
// movement, cooldown, capacity, full-route or encounter-completion authority.
struct PveUkDrakeContact
{
    Milliseconds SampledAt = 0;
    PveActorIdentity Tank;
    std::uint64_t Actor = 0;
    std::uint64_t Blocker = 0;
    std::uint64_t Prince = 0;
    PveNativeSpawnAnchor Source;
    PveAuthorityWitness RosterAuthority;
    std::vector<std::uint64_t> Blockers;
    std::optional<PveGroundPathObservation> TankPath;
    std::optional<PveUkRoomForecast> Split;
    std::uint64_t ThrowTarget() const { return Split && Split->Targets.size() == 1 ? Split->Targets.front() : Blocker; }
    std::optional<PveUkRoomForecast> Room;
    std::optional<PveUkDrakePull> Pull;
    // Exact tank-only stationary throw proposal. Recapture the failed route on execution.
    std::optional<PveUkDrakeSpread> Spread;
    std::optional<PveEntranceMusterObservation> Throw;
    Readiness PrinceClearance = Readiness::Unknown;
    std::string_view Reason = "source";
};

// Synchronous only. Reuse the exact current readiness capture that rejected this route step.
struct PveRouteCapture
{
    std::optional<PveRunMapReadiness> Report;
    std::vector<PveReadinessSnapshot> Members;
    std::optional<PveEntranceMusterObservation> GalleryThrow;
    std::uint64_t GalleryTarget = 0;
    std::optional<PveUkDrakeContact> Drake;
    std::optional<OnyxiaWarder::Decision> Warder;
    std::optional<PveEntranceMusterObservation> WarderThrow;
};

// Full current native pull assessment plus exact tank-only geometry. No movement is dispatched.
std::optional<PveEntranceMusterObservation> ObservePveOpeningContact(
    Map& map, PveStagedRunFrame const& frame, std::optional<std::array<float, 3>> fixedDestination = std::nullopt);

// Normal UK forge goals 4–6. Supply a fresh isolated contact estimate for this frame on the map thread.
// A fixed step must still lead toward the same live target. Only the tank receives a movement path.
std::optional<PveEntranceMusterObservation> ObservePveForgeStep(Map& map, PveStagedRunFrame const& frame,
                                                                std::uint64_t blocker,
                                                                std::optional<std::array<float, 3>> destination,
                                                                PveForgeContactEstimate& estimate,
                                                                PveRouteCapture const& capture);

// Bounded noncombat UK first-floor approach only. This never grants a pull, event interaction,
// boss progression or full-route readiness. Existing active steps supply their fixed destination
// for fresh clearance checks; geometry itself never authorizes movement.
struct PveGroundMovementTask;
bool CanContinuePveForgeRegroup(Map& map, PveStagedRunFrame const& frame, PveEntranceMusterMember const& move,
                                PveGroundMovementTask const& movement);
std::optional<PveEntranceMusterObservation> ObservePveRouteApproach(
    Map& map, PveStagedRunFrame const& frame, std::optional<std::array<float, 3>> fixedDestination = std::nullopt,
    PveRouteApproachDiagnostic* diagnostic = nullptr, PveRouteCapture* capture = nullptr,
    PveUkDrakeSpread const* moving = nullptr);
}  // namespace PlayerbotPve

#endif
