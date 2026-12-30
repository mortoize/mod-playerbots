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

// World-run local. Fresh route samples may resume after a short blockage but cannot reset a stalled
// owner indefinitely. This clock holds no movement permits. Travel starts only after admission.
class PveRaidApproachBudget
{
public:
    // Four ordinary readiness request windows tolerate staggered stops on a 25-player approach.
    static constexpr Milliseconds StallLimit = 4 * PveReadinessStore::RequestLifetime;
    // At most one second per yard of the longest supported route. No movement speed is imposed.
    static constexpr Milliseconds TotalLimit = 1200 * PveReadinessStore::SampleInterval;

    bool InTime(Milliseconds now)
    {
        if (!now)
            return false;
        if (!_started)
            _started = now;
        if (now < _started || now - _started >= TotalLimit)
            return false;
        if (_members.empty())
            return now - _started < StallLimit;
        return std::all_of(_members.begin(), _members.end(),
                           [&](auto const& pair)
                           {
                               auto const& current = pair.second;
                               return now >= current.LastProgress && now - current.LastProgress < StallLimit;
                           });
    }

    // Only on a complete, common-phase report from PveRaidApproachStore::Read. A shorter corridor
    // caused only by a mesh reload, a repeated ticket or a stationary actor is not physical progress.
    bool Observe(std::span<PveRaidApproach const> reports, Milliseconds now)
    {
        if (!InTime(now) || reports.empty() || reports.front().Entrance.Difficulty > 3 ||
            reports.size() != (reports.front().Entrance.Difficulty % 2 ? 25u : 10u))
            return false;
        auto const& entrance = reports.front().Entrance;
        auto group = reports.front().Group;
        if (!group || !entrance.Trigger || (_portal && (*_portal != entrance || _group != group)))
            return false;
        std::map<std::uint64_t, Progress> next;
        for (auto const& report : reports)
        {
            auto const& ticket = report.Ticket;
            auto id = ticket.Actor.Guid;
            if (report.Entrance != entrance || report.Group != group || !ticket.Actor.IsValid() || ticket.Actor.Human ||
                !ticket.SampledAt || ticket.SampledAt > now || now - ticket.SampledAt > PveReadinessStore::MaximumAge ||
                next.contains(id) || report.AtTrigger == report.Step.has_value() ||
                !std::isfinite(report.RemainingYards) || report.RemainingYards > PveRaidCorridorLimit ||
                (report.AtTrigger ? report.RemainingYards != 0 : report.RemainingYards <= 0))
                return false;
            auto found = _members.find(id);
            if (!_members.empty() && (found == _members.end() || found->second.Actor != ticket.Actor ||
                                      ticket.SampledAt < found->second.SampledAt))
                return false;
            auto& current = next[id];
            if (found != _members.end())
                current = found->second;
            auto position = report.Step ? report.Step->Start : std::array<float, 3>{};
            if (report.Step && !std::all_of(position.begin(), position.end(), [](float v) { return std::isfinite(v); }))
                return false;
            if (found == _members.end() || report.AtTrigger ||
                (ticket.SampledAt > current.SampledAt && current.Best == 0) ||
                (ticket.SampledAt > current.SampledAt && report.RemainingYards + 1 <= current.Best &&
                 std::hypot(position[0] - current.Position[0], position[1] - current.Position[1],
                            position[2] - current.Position[2]) >= 1))
            {
                current.Actor = ticket.Actor;
                current.LastProgress = ticket.SampledAt;
                current.Best = report.RemainingYards;
                current.Position = position;
            }
            current.SampledAt = ticket.SampledAt;
        }
        _portal = entrance;
        _group = group;
        _members = std::move(next);
        return true;
    }

private:
    struct Progress
    {
        PveActorIdentity Actor;
        Milliseconds LastProgress = 0;
        Milliseconds SampledAt = 0;
        float Best = 0;
        std::array<float, 3> Position{};
    };
    Milliseconds _started = 0;
    std::uint64_t _group = 0;
    std::optional<PveRaidEntrance> _portal;
    std::map<std::uint64_t, Progress> _members;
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
                             std::shared_ptr<PveWritePermit const> permit, Milliseconds leaseDeadline, Milliseconds now,
                             PveRaidApproachBudget* budget = nullptr)
    {
        if (!owner.IsValid() || !now || now > std::numeric_limits<Milliseconds>::max() - 2500 || leaseDeadline <= now ||
            !run || !run->load() || !permit || !permit->IsValid())
            return PveRaidMotionState::Unavailable;
        auto observations = reports.Read(actors, group, map, version, mode, now);
        if (!observations || (budget && !budget->Observe(*observations, now)))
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
