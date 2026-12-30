/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_RAID_TRANSIT_H
#define PLAYERBOTS_PVE_RAID_TRANSIT_H

#include <algorithm>
#include <limits>
#include <set>

#include "PveBindingBaseline.h"
#include "PveRaidEntrance.h"
#include "PveRunRepository.h"

namespace PlayerbotPve
{
// Serialized entry. Every actor has its own durable intent and factual ACK. A failed or ambiguous
// dispatch can only go to reconciliation. A restart must never recreate a portal action from this state.
struct PveRaidTransit
{
    PveControlFence Owner;
    PveRaidEntrance Portal;
    std::uint64_t Group = 0;
    std::vector<std::uint64_t> Order;
    std::size_t Confirmed = 0;
    std::uint32_t Instance = 0;
    PveId Operation;
    Milliseconds Deadline = 0;
    Milliseconds ActorDeadline = 0;
    bool Dispatched = false;

    std::uint64_t Next() const { return Confirmed < Order.size() ? Order[Confirmed] : 0; }

    bool InTime(Milliseconds now) const { return now && now < Deadline && (!ActorDeadline || now < ActorDeadline); }

    bool Arm(PveId operation, Milliseconds now)
    {
        if (!Next() || !InTime(now) || Operation.IsValid() || Dispatched || !operation.IsValid() ||
            now > std::numeric_limits<Milliseconds>::max() - 15000)
            return false;
        Operation = operation;
        ActorDeadline = std::min<Milliseconds>(Deadline, now + 15000);
        return true;
    }

    // Consume on entry to the native handler, before any potentially reentrant script.
    bool Consume(Milliseconds now)
    {
        if (!Next() || !InTime(now) || !Operation.IsValid() || Dispatched)
            return false;
        Dispatched = true;
        return true;
    }

    bool Acknowledge(std::uint32_t instance)
    {
        if (!Dispatched || !Next() || !instance || (Instance && Instance != instance))
            return false;
        Instance = instance;
        ++Confirmed;
        Operation = {};
        ActorDeadline = 0;
        Dispatched = false;
        return true;
    }

    bool Accepts(PveNativeBindingSnapshot const& initial, PveNativeBindingSnapshot const& current) const
    {
        auto count = Portal.Difficulty % 2 ? 25u : 10u;
        if (!Group || !Owner.IsValid() || !Portal.Trigger || !Portal.Destination || Portal.Difficulty > 3 ||
            Order.size() != count || Confirmed > count || (Dispatched && (!Next() || !Operation.IsValid())) ||
            (Confirmed && !Instance) || initial.Members.size() != count || current.Members.size() != count ||
            initial.Map != Portal.Destination || current.Map != initial.Map ||
            initial.RequestedDifficulty != Portal.Difficulty || current.RequestedDifficulty != Portal.Difficulty ||
            current.BindDifficulty != initial.BindDifficulty || initial.Leader != Order.front() ||
            current.Leader != initial.Leader || (Instance && current.DestinationInstance != Instance) ||
            (initial.DestinationInstance && initial.DestinationInstance != current.DestinationInstance))
            return false;
        std::set<std::uint64_t> seen;
        for (std::size_t i = 0; i < count; ++i)
        {
            auto const& before = initial.Members[i];
            auto const& after = current.Members[i];
            auto position = std::find(Order.begin(), Order.end(), before.Guid);
            if (!before.Guid || !seen.insert(before.Guid).second || position == Order.end() ||
                before.Guid != after.Guid || !before.SessionEpoch || before.SessionEpoch != after.SessionEpoch ||
                (after.Instance && (after.Instance != current.DestinationInstance || !after.ResetAt)) ||
                (before.Instance && before != after) ||
                (before.Guid == current.Leader && after.Instance != current.DestinationInstance))
                return false;
            auto index = static_cast<std::size_t>(position - Order.begin());
            if (index < Confirmed && after.Instance != Instance)
                return false;
            // InstanceMap::AddPlayerToMap can create a temporary bind only for the currently
            // dispatched actor. The first dispatch is always the leader, never a follower.
            if (!before.Instance && after.Instance &&
                (index > Confirmed || (index == Confirmed && !Dispatched) ||
                 (Confirmed < count && (after.Permanent || after.Extended))))
                return false;
        }
        return true;
    }
};

// The staged owner deliberately contains no portal operation, trigger or entry deadline.
struct PveRaidStage
{
    PveControlFence Owner;
    std::uint64_t Group = 0;
    std::uint32_t ProfileVersion = 0;
    PveAuthorityWitness GroupAuthority;
    PveNativeBindingSnapshot Arrival;

    bool Matches(PveRunRecord const& run) const
    {
        auto count = run.Difficulty % 2 ? 25u : 10u;
        return Owner.IsValid() && Owner == run.Control && Group && Group == run.GroupGuid && ProfileVersion &&
               ProfileVersion == run.ProfileVersion && GroupAuthority && GroupAuthority->load() &&
               run.Mode == PveControlMode::Autonomous && !run.HumanControlSeen && run.Revision &&
               (run.State == PveRunState::Staging || run.State == PveRunState::Running ||
                run.State == PveRunState::Recovering || run.State == PveRunState::Completed ||
                run.State == PveRunState::Returning) &&
               run.Map && run.Map == Arrival.Map && run.Instance && run.Instance == Arrival.DestinationInstance &&
               run.Difficulty <= 3 && run.Difficulty == Arrival.RequestedDifficulty && run.LeaseCount == count &&
               Arrival.Members.size() == count;
    }

    bool Accepts(PveNativeBindingSnapshot const& current) const
    {
        if (!Arrival.Leader || !Arrival.DestinationInstance || current.Map != Arrival.Map ||
            current.DestinationInstance != Arrival.DestinationInstance || current.Leader != Arrival.Leader ||
            current.RequestedDifficulty != Arrival.RequestedDifficulty ||
            current.BindDifficulty != Arrival.BindDifficulty || current.Members.size() != Arrival.Members.size())
            return false;
        // Native snapshots are sorted by GUID. Boss kills can make an existing temporary bind
        // permanent. Never substitute another instance, session, reset or extension.
        bool leader = false;
        std::uint64_t previous = 0;
        for (std::size_t index = 0; index < current.Members.size(); ++index)
        {
            auto const& before = Arrival.Members[index];
            auto const& after = current.Members[index];
            if (before.Guid <= previous || before.Guid != after.Guid || !before.SessionEpoch ||
                before.SessionEpoch != after.SessionEpoch || before.Instance != Arrival.DestinationInstance ||
                after.Instance != before.Instance || !before.ResetAt || before.ResetAt != after.ResetAt ||
                before.Extended != after.Extended || (before.Permanent && !after.Permanent))
                return false;
            previous = before.Guid;
            leader = leader || previous == Arrival.Leader;
        }
        return leader;
    }

    // Pin newly permanent saves only after the live owner and the complete roster have been
    // revalidated. A later observation may never roll back a permanent boss lockout.
    bool ObserveProgress(PveNativeBindingSnapshot const& current)
    {
        if (!Accepts(current))
            return false;
        for (std::size_t i = 0; i < Arrival.Members.size(); ++i)
            Arrival.Members[i].Permanent = current.Members[i].Permanent;
        return true;
    }

    // Only the committed arrival transition may consume the serialized transit state.
    bool Enter(std::optional<PveRaidTransit>& transit, PveRunRecord const& run) const
    {
        if (!transit || !Matches(run) || run.State != PveRunState::Staging || !Accepts(Arrival) ||
            transit->Owner != Owner || transit->Group != Group || transit->Instance != run.Instance ||
            transit->Confirmed != run.LeaseCount || transit->Order.size() != run.LeaseCount ||
            transit->Portal.Destination != run.Map || transit->Portal.Difficulty != run.Difficulty ||
            transit->Dispatched || transit->Operation.IsValid() || transit->ActorDeadline ||
            transit->Order.front() != Arrival.Leader)
            return false;
        for (auto const& member : Arrival.Members)
            if (std::find(transit->Order.begin(), transit->Order.end(), member.Guid) == transit->Order.end())
                return false;
        transit.reset();
        return true;
    }
};

struct PveRaidHearth
{
    PveActorIdentity Actor;
    std::uint64_t Item = 0;
    std::uint32_t Map = 0;
    std::array<float, 3> Home{};
    bool operator==(PveRaidHearth const&) const = default;
};

// Only a committed exit intent can be consumed. A worldport or cooldown by itself is not a receipt.
struct PveRaidReturn
{
    std::vector<PveRaidHearth> Order;
    std::size_t Confirmed = 0;
    PveId Operation;
    Milliseconds Deadline = 0;
    Milliseconds ActorDeadline = 0;
    bool Dispatched = false;

    bool Matches(PveRaidStage const& stage, Milliseconds now) const
    {
        if (!now || now >= Deadline || Order.size() != stage.Arrival.Members.size() ||
            (Order.size() != 10 && Order.size() != 25) || Confirmed > Order.size() ||
            Order.back().Actor.Guid != stage.Arrival.Leader || !stage.Accepts(stage.Arrival) ||
            (Dispatched && !Operation.IsValid()) || (ActorDeadline && now >= ActorDeadline) ||
            (Confirmed == Order.size() && (Operation.IsValid() || ActorDeadline || Dispatched)))
            return false;
        std::set<std::uint64_t> actors, items;
        for (auto const& exit : Order)
        {
            auto const& binds = stage.Arrival.Members;
            auto found = std::find_if(binds.begin(), binds.end(),
                                      [&](auto const& value) { return value.Guid == exit.Actor.Guid; });
            if (!exit.Actor.IsValid() || exit.Actor.Human || found == binds.end() || !found->Permanent ||
                found->SessionEpoch != exit.Actor.SessionEpoch || !exit.Item || exit.Map == stage.Arrival.Map ||
                !actors.insert(exit.Actor.Guid).second || !items.insert(exit.Item).second)
                return false;
        }
        return true;
    }

    bool Consume(Milliseconds now)
    {
        if (!now || now >= Deadline || now >= ActorDeadline || !Operation.IsValid() || Dispatched ||
            Confirmed >= Order.size())
            return false;
        Dispatched = true;
        return true;
    }

    bool Acknowledge(PveId const& id)
    {
        if (!Dispatched || !id.IsValid() || id != Operation || Confirmed >= Order.size())
            return false;
        ++Confirmed;
        Operation = {};
        ActorDeadline = 0;
        Dispatched = false;
        return true;
    }
};

struct PveRaidArrivalProof
{
    std::uint32_t Instance = 0;
    std::shared_ptr<PveWritePermit> Permit;
    std::optional<PveRaidStage> Stage = std::nullopt;
};
}  // namespace PlayerbotPve

#endif
