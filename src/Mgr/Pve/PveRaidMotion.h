/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_RAID_MOTION_H
#define PLAYERBOTS_PVE_RAID_MOTION_H

#include <limits>
#include <set>

#include "PveRaidEntrance.h"
#include "PveRunRepository.h"

class PlayerbotAI;

namespace PlayerbotPve
{
// Short-lived, one-shot map task. A witness is invalidated on group/control/gear/session changes.
// A step is not a transition: crossing the portal still requires a separate durable transit intent.
struct PveRaidStepGrant
{
    PveControlFence Owner;
    PveRaidApproach Source;
    std::shared_ptr<PveWritePermit const> Formation;
    std::shared_ptr<PveWritePermit const> Actors;
    PveAuthorityWitness Run;
    Milliseconds PublishedAt = 0;
    Milliseconds Deadline = 0;

    bool Current(Milliseconds now) const
    {
        return Owner.IsValid() && PublishedAt && now >= PublishedAt && now < Deadline && Run && Run->load() &&
               Formation && Formation->IsValid() && Actors && Actors->IsValid();
    }
};

enum class PveRaidMotionState : std::uint8_t
{
    Unavailable,
    Approaching,
    AtEntrance
};

class PveRaidMotionStore
{
public:
    static PveRaidMotionStore& Instance()
    {
        static PveRaidMotionStore store;
        return store;
    }

    // One world issue after current admission. Deadline is bounded by the last acknowledged DB lease.
    PveRaidMotionState Offer(PveRaidApproachStore const& reports, std::span<PveReadinessSnapshot const> actors,
                             PveControlFence const& owner, std::uint64_t group, std::uint32_t map,
                             std::uint32_t version, std::uint8_t mode, PveAuthorityWitness run,
                             std::shared_ptr<PveWritePermit const> permit, Milliseconds leaseDeadline, Milliseconds now)
    {
        if (!owner.IsValid() || !now || now > std::numeric_limits<Milliseconds>::max() - 2500 || leaseDeadline <= now ||
            !run || !run->load() || !permit || !permit->IsValid())
            return PveRaidMotionState::Unavailable;
        auto observations = reports.Read(actors, group, map, version, mode, now);
        if (!observations)
            return PveRaidMotionState::Unavailable;
        std::vector<PveAuthorityWitness> witnesses;
        bool arrived = true;
        for (auto const& report : *observations)
        {
            witnesses.push_back(report.Control);
            witnesses.push_back(report.Authority);
            arrived = arrived && report.AtTrigger;
        }
        auto cohort = PveWritePermit::ForWitnesses(std::move(witnesses));
        if (!cohort)
            return PveRaidMotionState::Unavailable;
        std::lock_guard lock(_mutex);
        std::erase_if(_tasks,
                      [&](auto const& entry)
                      {
                          auto sampled = entry.second.Grant->Source.Ticket.SampledAt;
                          return now >= sampled && now - sampled > PveReadinessStore::MaximumAge;
                      });
        std::size_t extra = 0;
        for (auto const& report : *observations)
        {
            auto found = _tasks.find(report.Ticket.Actor.Guid);
            if (found == _tasks.end())
                extra += !report.AtTrigger;
            else if (found->second.Grant->Owner != owner ||
                     found->second.Grant->Source.Ticket.SampledAt > report.Ticket.SampledAt)
                return PveRaidMotionState::Unavailable;
        }
        if (_tasks.size() + extra > 128)
            return PveRaidMotionState::Unavailable;
        for (auto const& report : *observations)
        {
            auto guid = report.Ticket.Actor.Guid;
            if (report.AtTrigger)
            {
                _tasks.erase(guid);
                continue;
            }
            auto found = _tasks.find(guid);
            if (found != _tasks.end() && found->second.Grant->Source.Ticket.SampledAt == report.Ticket.SampledAt)
                continue;  // An unchanged ticket must never relaunch a consumed spline.
            auto deadline = std::min<Milliseconds>(leaseDeadline, now + 2500);
            auto grant =
                std::make_shared<PveRaidStepGrant>(PveRaidStepGrant{owner, report, permit, cohort, run, now, deadline});
            _tasks.insert_or_assign(guid, Task{std::move(grant), false});
        }
        return arrived ? PveRaidMotionState::AtEntrance : PveRaidMotionState::Approaching;
    }

    std::shared_ptr<PveRaidStepGrant const> Get(PveActorIdentity const& actor, Milliseconds now, bool consume)
    {
        std::lock_guard lock(_mutex);
        auto found = _tasks.find(actor.Guid);
        if (found == _tasks.end() || found->second.Consumed)
            return {};
        auto const& grant = found->second.Grant;
        auto const& ticket = grant->Source.Ticket;
        if (ticket.Actor != actor || !grant->Current(now) || now - grant->PublishedAt >= 1000 ||
            now < ticket.SampledAt || now - ticket.SampledAt > PveReadinessStore::MaximumAge)
            return {};
        found->second.Consumed = consume;
        return grant;
    }

private:
    struct Task
    {
        std::shared_ptr<PveRaidStepGrant const> Grant;
        bool Consumed;
    };
    std::mutex _mutex;
    std::map<std::uint64_t, Task> _tasks;
};

std::optional<PveGroundPathObservation> ObservePveRaidGroundPath(Player& player,
                                                                 std::array<float, 3> const& destination);
bool HasPveRaidApproach(PlayerbotAI& ai);
bool ExecutePveRaidApproach(PlayerbotAI& ai);
}  // namespace PlayerbotPve

#endif
