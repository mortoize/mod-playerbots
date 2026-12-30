/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_RAID_ENTRANCE_H
#define PLAYERBOTS_PVE_RAID_ENTRANCE_H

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
};

// Map producer, world reader. A short-lived observation is never reusable on the next sample.
class PveRaidApproachStore
{
public:
    static PveRaidApproachStore& Instance();
    void Publish(PveRaidApproach observation, Milliseconds now);
    std::optional<std::vector<PveRaidApproach>> Read(std::span<PveReadinessSnapshot const> actors, std::uint64_t group,
                                                     std::uint32_t map, std::uint32_t version, std::uint8_t difficulty,
                                                     Milliseconds now) const;

private:
    mutable std::mutex _mutex;
    std::map<std::uint64_t, PveRaidApproach> _observations;
};

// Owner-map only. The core retains area-trigger dispatch and all associated script/admission checks.
std::optional<PveRaidApproach> ObservePveRaidApproach(Player& player, PveReadinessSnapshot const& snapshot);
}  // namespace PlayerbotPve

#endif
