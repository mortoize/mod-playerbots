/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_RAID_ENTRANCE_H
#define PLAYERBOTS_PVE_RAID_ENTRANCE_H

#include <cmath>
#include <map>
#include <mutex>
#include <span>

#include "PveGroundPath.h"
#include "PveReadinessStore.h"

namespace PlayerbotPve
{
// Owner-map observations only. No spline, trigger, travel intent, admission or worldport authority.
struct PveRaidEntrance
{
    std::uint32_t Trigger = 0;
    std::uint32_t Map = 0;
    std::uint32_t Destination = 0;
    std::uint8_t Difficulty = 0;
    std::array<float, 8> Volume{};
    std::array<float, 4> Exit{};
    bool operator==(PveRaidEntrance const&) const = default;
};

inline constexpr std::uint32_t PveRaidHearthstone = 6948;

// Only a native non-bank count on this exact query; the world bridge checks the actual item and homebind.
inline bool HasPveRaidReturnItem(PveReadinessSnapshot const& actor)
{
    auto const& query = actor.Ticket.Query;
    if (!query.IsValid() || actor.Items.size() != query.Items.size())
        return false;
    bool found = false;
    for (std::size_t i = 0; i < actor.Items.size(); ++i)
    {
        if (actor.Items[i].first != query.Items[i])
            return false;
        if (query.Items[i] == PveRaidHearthstone)
            found = actor.Items[i].second > 0;
    }
    return found;
}

// Same upper bound as the complete PathGenerator corridor in ObserveRouteStep. Same-map only:
// this is an initial filter, never evidence that two ground surfaces actually connect.
inline constexpr float PveRaidCorridorLimit = 1200.0f;

inline bool IsPveRaidSurveyRange(std::uint32_t actorMap, std::uint32_t entranceMap, float distance)
{
    return actorMap == entranceMap && std::isfinite(distance) && distance >= 0 && distance <= PveRaidCorridorLimit;
}

// Geometry probe used by the gated survey. No admission, movement or ownership grant.
std::optional<PveGroundPathObservation> ObservePveRaidPortalStep(Player& player, PveRaidEntrance const& entrance,
                                                                 float& remainingYards,
                                                                 PveGroundPathDiagnostic* diagnostic = nullptr);

struct PveRaidApproach
{
    PveRaidEntrance Entrance;
    PveReadinessTicket Ticket;
    PveAuthorityWitness Authority;
    PveAuthorityWitness Control;
    std::uint64_t Group = 0;
    std::uint32_t Phase = 0;
    bool AtTrigger = false;
    std::optional<PveGroundPathObservation> Step;
    // Measured complete planning corridor only. The independently checked spline remains at most six yards.
    float RemainingYards = 0;
};

// Map producer, world reader. A short-lived observation is never reusable on the next sample.
class PveRaidApproachStore
{
public:
    static PveRaidApproachStore& Instance();
    void Publish(PveRaidApproach observation, Milliseconds now);
    // Solo evidence has its own bounded cache and is never exposed to movement consumers.
    std::optional<PveRaidEntrance> ReadSolo(PveReadinessSnapshot const& actor, std::uint8_t mode,
                                            Milliseconds now) const;
    std::optional<std::vector<PveRaidApproach>> Read(std::span<PveReadinessSnapshot const> actors, std::uint64_t group,
                                                     std::uint32_t map, std::uint32_t version, std::uint8_t difficulty,
                                                     Milliseconds now) const;

private:
    mutable std::mutex _mutex;
    std::map<std::uint64_t, PveRaidApproach> _observations;
    std::map<std::uint64_t, PveRaidApproach> _solo;
};

// Same native final-position observation used by DispatchRaidPortal. Does not confer a travel permit.
std::optional<PveRaidEntrance> ObservePveRaidPortalAtActor(Player& player, std::uint32_t trigger,
                                                           std::uint32_t destination, std::uint8_t difficulty);

// Owner-map only. The core retains area-trigger dispatch and all associated script/admission checks.
std::optional<PveRaidApproach> ObservePveRaidApproach(Player& player, PveReadinessSnapshot const& snapshot);
}  // namespace PlayerbotPve

#endif
