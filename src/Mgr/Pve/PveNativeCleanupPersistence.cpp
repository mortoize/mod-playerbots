/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveNativeCleanupPersistence.h"

#include <algorithm>
#include <limits>
#include <map>
#include <tuple>

#include "LFG.h"
#include "ObjectGuid.h"
#include "PveNativeRecovery.h"
#include "PveRunMapStore.h"
#include "PveRunRecovery.h"

namespace PlayerbotPve
{
namespace
{
bool Alive(PveAuthorityWitness const& witness) { return witness && witness->load(std::memory_order_acquire); }
using Key = std::tuple<std::uint32_t, PveId, PveId, std::uint64_t, std::uint64_t, std::uint64_t>;
Key OwnerKey(PveControlFence const& control, std::uint64_t group)
{
    return {control.Realm, control.Run, control.Boot, control.AuthorityEpoch, control.ParticipantRevision, group};
}

std::optional<std::uint32_t> NativeCounter(std::uint64_t guid, bool group)
{
    ObjectGuid value(guid);
    if ((group ? !value.IsGroup() : !value.IsPlayer()) || !value.GetCounter() ||
        value.GetCounter() > std::numeric_limits<std::uint32_t>::max())
        return std::nullopt;
    return static_cast<std::uint32_t>(value.GetCounter());
}

bool SameSource(PveOwnedRunFrame const& old, PveOwnedRunFrame const& current)
{
    return old.Control == current.Control && old.Group == current.Group && old.Instance == current.Instance &&
           old.ProfileId == current.ProfileId && old.ProfileVersion == current.ProfileVersion &&
           old.Difficulty == current.Difficulty && old.RunAuthority == current.RunAuthority &&
           old.Policy == current.Policy && old.GroupAuthority == current.GroupAuthority &&
           old.Members.size() == current.Members.size() &&
           std::is_permutation(old.Members.begin(), old.Members.end(), current.Members.begin());
}

bool MatchesBefore(PveNativeGroupPersistenceSnapshot const& snapshot, PveOwnedRunFrame const& owner,
                   std::uint64_t leader, std::uint32_t dungeon, Milliseconds now)
{
    auto group = NativeCounter(owner.Group, true);
    auto nativeLeader = NativeCounter(leader, false);
    if (!group || !nativeLeader || !snapshot.IsCurrent(now) || snapshot.Group != *group || !snapshot.GroupPresent ||
        snapshot.Leader != *nativeLeader)
        return false;
    bool raid = owner.Members.size() == 10 || owner.Members.size() == 25;
    if (raid ? (dungeon || snapshot.LfgPresent)
             : (!dungeon || !snapshot.LfgPresent || (snapshot.Dungeon & 0x00ffffffu) != dungeon ||
                snapshot.LfgState != lfg::LFG_STATE_FINISHED_DUNGEON))
        return false;
    std::vector<std::uint64_t> expected;
    for (auto const& member : owner.Members)
    {
        auto actor = NativeCounter(member.Actor.Guid, false);
        if (!actor)
            return false;
        expected.push_back(*actor);
    }
    std::sort(expected.begin(), expected.end());
    return snapshot.Members == expected;
}
}  // namespace

struct PveNativeCleanupPersistence::State
{
    struct Entry
    {
        PveOwnedRunFrame Owner;
        std::uint64_t Leader = 0;
        std::uint32_t Dungeon = 0;
        std::optional<PveNativeGroupPersistenceSnapshot> Observation;
        Milliseconds NextRead = 0;
        std::uint64_t Generation = 0;
        bool InFlight = false;
        bool Dispatched = false;
        PveId Operation;
        PveAuthorityWitness Terminal;
        PveAuthorityWitness Policy;
        PveAuthoritySource Cleared;
        PveStoredRun StoppedOwner;
        bool DatabaseAbsenceConfirmed = false;
    };

    explicit State(std::string connection) : Reader(std::move(connection)) {}
    PveNativeGroupPersistence Reader;
    std::map<Key, std::shared_ptr<Entry>> Entries;
    Milliseconds OpenRetry = 0;
    bool Opened = false;
    bool Stopped = false;

    void Confirm(std::shared_ptr<Entry> const& entry, Milliseconds now)
    {
        if (!entry->Dispatched || !Alive(entry->Terminal) || !Alive(entry->Policy))
            return;
        if (!entry->DatabaseAbsenceConfirmed &&
            (!entry->Observation || !entry->Observation->IsCurrent(now) || !entry->Observation->IsAbsent()))
            return;
        auto native = CapturePveNativeRecoveryProof(entry->StoppedOwner, entry->Policy);
        if (native.State == PveRecoveryNativeState::Cleared)
        {
            entry->DatabaseAbsenceConfirmed = true;
            entry->Cleared.Capture();
        }
    }

    void Request(std::shared_ptr<Entry> const& entry, Milliseconds now)
    {
        if (Stopped || entry->InFlight || now < entry->NextRead)
            return;
        auto group = NativeCounter(entry->Owner.Group, true);
        if (!group || entry->Generation == std::numeric_limits<std::uint64_t>::max())
            return;
        if (!Opened)
        {
            if (now < OpenRetry)
                return;
            Opened = Reader.Open();
            OpenRetry = now + 5000;
            if (!Opened)
                return;
        }
        entry->InFlight = true;
        entry->NextRead = now + 250;
        auto generation = ++entry->Generation;
        std::weak_ptr<Entry> weak = entry;
        bool dispatched = entry->Dispatched;
        if (!Reader.Read(*group,
                         [weak, generation, dispatched](auto observation)
                         {
                             if (auto current = weak.lock();
                                 current && current->Generation == generation && current->Dispatched == dispatched)
                             {
                                 current->InFlight = false;
                                 current->Observation = std::move(observation);
                             }
                         }))
            entry->InFlight = false;
    }
};

PveNativeCleanupPersistence::PveNativeCleanupPersistence(std::string connection)
    : _state(std::make_shared<State>(std::move(connection)))
{
}
PveNativeCleanupPersistence::~PveNativeCleanupPersistence() { Stop(); }

std::optional<PveNativeGroupPersistenceSnapshot> PveNativeCleanupPersistence::Before(PveOwnedRunFrame const& owner,
                                                                                     std::uint64_t leader,
                                                                                     std::uint32_t dungeon)
{
    auto state = _state;
    auto now = MonotonicNow();
    bool const raid = owner.Members.size() == 10 || owner.Members.size() == 25;
    if (state->Stopped || !owner.IsCurrent(now) || owner.State != PveRunState::Returning ||
        owner.ReturnedActors.size() != owner.Members.size() || !leader ||
        (raid ? dungeon != 0 : (owner.Members.size() != 5 || !dungeon)))
        return std::nullopt;
    auto key = OwnerKey(owner.Control, owner.Group);
    auto found = state->Entries.find(key);
    if (found == state->Entries.end())
    {
        if (state->Entries.size() >= PveNativeGroupPersistence::MaximumPending)
            return std::nullopt;
        auto entry = std::make_shared<State::Entry>();
        entry->Owner = owner;
        entry->Leader = leader;
        entry->Dungeon = dungeon;
        found = state->Entries.emplace(key, std::move(entry)).first;
    }
    auto& entry = found->second;
    if (entry->Dispatched || !SameSource(entry->Owner, owner) || entry->Leader != leader || entry->Dungeon != dungeon)
        return std::nullopt;
    entry->Owner = owner;
    if (entry->Observation && MatchesBefore(*entry->Observation, owner, leader, dungeon, now))
        return entry->Observation;
    state->Request(entry, now);
    return std::nullopt;
}

void PveNativeCleanupPersistence::Dispatched(PveControlFence const& control, std::uint64_t group,
                                             PveId const& operation)
{
    auto state = _state;
    auto found = state->Entries.find(OwnerKey(control, group));
    if (state->Stopped || !operation.IsValid() || found == state->Entries.end() || found->second->Dispatched)
        return;
    auto& entry = found->second;
    entry->Dispatched = true;
    entry->Operation = operation;
    entry->Observation.reset();
    entry->InFlight = false;
    entry->NextRead = 0;
    ++entry->Generation;
}

PveRecoveryNativeProof PveNativeCleanupPersistence::After(PveStoredRun const& stopped,
                                                          PveAuthorityWitness const& policy)
{
    auto state = _state;
    auto const& run = stopped.Run;
    auto found = state->Entries.find(OwnerKey(run.Control, run.GroupGuid));
    if (state->Stopped || !Alive(policy) || !Alive(stopped.NativeCleanupAuthority) ||
        !stopped.NativeCleanupOperation.IsValid() || found == state->Entries.end())
        return {};
    auto& entry = found->second;
    if (!entry->Dispatched || entry->Operation != stopped.NativeCleanupOperation ||
        stopped.Members.size() != entry->Owner.Members.size())
        return {};
    for (auto const& expected : entry->Owner.Members)
        if (std::none_of(stopped.Members.begin(), stopped.Members.end(),
                         [&](auto const& member)
                         {
                             auto const& value = member.Member;
                             return value.Guid == expected.Actor.Guid &&
                                    value.SessionEpoch == expected.Actor.SessionEpoch &&
                                    value.AiEpoch == expected.Actor.AiEpoch &&
                                    value.ControlEpoch == expected.ControlEpoch &&
                                    value.Subgroup == expected.Subgroup && !member.Human;
                         }))
            return {};
    if (entry->Terminal != stopped.NativeCleanupAuthority || entry->Policy != policy)
        entry->Cleared.Revoke();
    entry->Terminal = stopped.NativeCleanupAuthority;
    entry->Policy = policy;
    entry->StoppedOwner = stopped;
    auto now = MonotonicNow();
    state->Confirm(entry, now);
    if (entry->DatabaseAbsenceConfirmed)
        return {PveRecoveryNativeState::Cleared, entry->Cleared.Capture(), true};
    state->Request(entry, now);
    return {};
}

void PveNativeCleanupPersistence::Update(Milliseconds now)
{
    auto state = _state;
    if (state->Stopped || !now)
        return;
    state->Reader.Update();
    for (auto current = state->Entries.begin(); current != state->Entries.end();)
    {
        auto& entry = current->second;
        if (!entry->Dispatched &&
            (!Alive(entry->Owner.RunAuthority) || !Alive(entry->Owner.Policy) || !Alive(entry->Owner.GroupAuthority)))
            current = state->Entries.erase(current);
        else
        {
            if ((entry->Policy && !Alive(entry->Policy)) || (entry->Terminal && !Alive(entry->Terminal)))
                entry->Cleared.Revoke();
            state->Confirm(entry, now);
            if (entry->Dispatched && Alive(entry->Terminal) && Alive(entry->Policy) && !entry->DatabaseAbsenceConfirmed)
                state->Request(entry, now);
            ++current;
        }
    }
}

void PveNativeCleanupPersistence::Retire(PveControlFence const& control)
{
    auto state = _state;
    for (auto current = state->Entries.begin(); current != state->Entries.end();)
        if (current->second->Owner.Control == control)
            current = state->Entries.erase(current);
        else
            ++current;
}

void PveNativeCleanupPersistence::Stop()
{
    auto state = _state;
    if (state->Stopped)
        return;
    state->Stopped = true;
    state->Reader.Stop();
    state->Entries.clear();
}
}  // namespace PlayerbotPve
