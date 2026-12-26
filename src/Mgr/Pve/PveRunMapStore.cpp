/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveRunMapStore.h"

#include <limits>
#include <set>

namespace PlayerbotPve
{
namespace
{
bool Alive(PveAuthorityWitness const& witness) { return witness && witness->load(std::memory_order_acquire); }
}  // namespace

bool PveStagedRunFrame::IsCurrent(Milliseconds now) const
{
    if (!Control.IsValid() || !DatabaseRevision || !Group || !ProfileId || !ProfileVersion || !Instance ||
        Difficulty > 1 || !PublishedAt || now < PublishedAt || now - PublishedAt > PveRunMapStore::MaximumAge ||
        LeaseDeadline <= now || !Alive(RunAuthority) || !Alive(Policy) || !Alive(GroupAuthority) || Members.size() != 5)
        return false;
    std::set<std::uint64_t> actors;
    std::size_t tanks = 0, healers = 0;
    for (auto const& member : Members)
    {
        auto const& actor = member.Actor;
        auto const& ticket = actor.Ticket;
        if (!ticket.Actor.IsValid() || ticket.Actor.Human || !actors.insert(ticket.Actor.Guid).second ||
            !ticket.Query.IsValid() || actor.Spells.size() > SupportAbilityDefinitions.size() + 64 ||
            actor.Items.size() > 32 || actor.Talents.size() > 256 || !ticket.Generation || !ticket.Sequence ||
            !ticket.SampledAt || now < ticket.SampledAt || now - ticket.SampledAt > PveReadinessStore::MaximumAge ||
            ticket.Query.ProfileId != ProfileId || ticket.Query.ProfileVersion != ProfileVersion ||
            actor.ControllerGuid || actor.GroupGuid != Group || actor.MapId != ProfileId ||
            actor.InstanceId != Instance || actor.Difficulty != Difficulty || !actor.AiControlEpoch ||
            !actor.AiSpatialEpoch || !actor.PhaseMask || !Alive(actor.Authority) || !Alive(actor.ControlAuthority) ||
            (member.Role != Role::Tank && member.Role != Role::Healer && member.Role != Role::Damage))
            return false;
        tanks += member.Role == Role::Tank;
        healers += member.Role == Role::Healer;
    }
    return tanks == 1 && healers == 1;
}

PveRunMapStore& PveRunMapStore::Instance() { return *SharedPveRunMapStore(); }

std::shared_ptr<PveRunMapStore> const& SharedPveRunMapStore()
{
    static auto store = std::make_shared<PveRunMapStore>();
    return store;
}

bool PveRunMapStore::Publish(PveStagedRunFrame frame, Milliseconds now)
{
    if (frame.Publication || frame.PublishedAt != now || !frame.IsCurrent(now))
        return false;
    std::unique_lock lock(_mutex);
    if (_publication == std::numeric_limits<std::uint64_t>::max())
        return false;
    auto old = _frames.find(frame.Control.Run);
    if (old == _frames.end() && _frames.size() >= MaximumFrames)
        return false;
    if (old != _frames.end() &&
        (old->second.Control != frame.Control || old->second.DatabaseRevision > frame.DatabaseRevision ||
         old->second.PublishedAt > now || old->second.Group != frame.Group ||
         old->second.ProfileId != frame.ProfileId || old->second.ProfileVersion != frame.ProfileVersion ||
         old->second.Instance != frame.Instance || old->second.Difficulty != frame.Difficulty ||
         old->second.RunAuthority != frame.RunAuthority || old->second.Policy != frame.Policy ||
         old->second.GroupAuthority != frame.GroupAuthority))
        return false;
    if (old != _frames.end())
        for (auto const& member : frame.Members)
        {
            auto original = std::find_if(old->second.Members.begin(), old->second.Members.end(), [&](auto const& value)
                                         { return value.Actor.Ticket.Actor == member.Actor.Ticket.Actor; });
            if (original == old->second.Members.end() ||
                original->Actor.AiControlEpoch != member.Actor.AiControlEpoch ||
                original->Actor.ControlAuthority != member.Actor.ControlAuthority || original->Role != member.Role)
                return false;
        }
    if (std::any_of(_frames.begin(), _frames.end(), [&](auto const& value)
                    { return value.first != frame.Control.Run && value.second.Group == frame.Group; }))
        return false;
    frame.Publication = ++_publication;
    auto run = frame.Control.Run;
    _frames.insert_or_assign(run, std::move(frame));
    return true;
}

std::optional<PveStagedRunFrame> PveRunMapStore::Read(std::uint64_t group, std::uint32_t map, std::uint32_t instance,
                                                      Milliseconds now) const
{
    if (!group || !map || !instance)
        return std::nullopt;
    std::shared_lock lock(_mutex);
    for (auto const& [run, frame] : _frames)
        if (frame.Group == group && frame.ProfileId == map && frame.Instance == instance && frame.IsCurrent(now))
            return frame;
    return std::nullopt;
}

bool PveRunMapStore::Remove(PveControlFence const& owner)
{
    std::unique_lock lock(_mutex);
    auto found = _frames.find(owner.Run);
    if (!owner.IsValid() || found == _frames.end() || found->second.Control != owner)
        return false;
    _frames.erase(found);
    return true;
}

void PveRunMapStore::Prune(Milliseconds now)
{
    std::unique_lock lock(_mutex);
    std::erase_if(_frames, [&](auto const& value) { return !value.second.IsCurrent(now); });
}

std::size_t PveRunMapStore::Size() const
{
    std::shared_lock lock(_mutex);
    return _frames.size();
}
}  // namespace PlayerbotPve
