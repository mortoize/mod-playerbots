/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveCurrentRunRecovery.h"

#include <algorithm>
#include <limits>

namespace PlayerbotPve
{
namespace
{
bool SameMember(PveLeaseParticipant const& left, PveLeaseParticipant const& right)
{
    return left.Guid == right.Guid && left.Generation == right.Generation && left.SessionEpoch == right.SessionEpoch &&
           left.AiEpoch == right.AiEpoch && left.ControlEpoch == right.ControlEpoch &&
           left.ControllerGuid == right.ControllerGuid && left.Role == right.Role && left.Subgroup == right.Subgroup;
}

bool OwnedSnapshot(PveStoredRun const& stored, PveRunCleanupContext const& owner)
{
    auto const& run = stored.Run;
    if (run.Control.Realm != owner.Control.Realm || run.Control.Run != owner.Control.Run ||
        run.Control.Boot != owner.Control.Boot || (run.GroupGuid && run.GroupGuid != owner.NativeGroup) ||
        stored.Members.size() != owner.Participants.size() || run.LeaseCount != owner.Participants.size())
        return false;
    if ((owner.CompletedRdfReturn || owner.CompletedRaidReturn) &&
        (run.State != PveRunState::Returning || run.Mode != PveControlMode::Autonomous || run.HumanControlSeen ||
         run.Revision != owner.ExpectedRevision || stored.Outcome != static_cast<std::uint8_t>(PveRunOutcome::Clear)))
        return false;
    if (!owner.ReservationAcknowledged &&
        (run.State != PveRunState::Reserved || run.Revision != 1 || run.EventSequence != 1 || run.GroupGuid ||
         !stored.LastConfirmedStep.empty()))
        return false;
    for (auto const& expected : owner.Participants)
    {
        auto found = std::find_if(stored.Members.begin(), stored.Members.end(),
                                  [&](auto const& value) { return value.Member.Guid == expected.Guid; });
        if (found == stored.Members.end() || found->Human || !SameMember(found->Member, expected) || !found->Lease ||
            found->Lease->OwnerRun != owner.Control.Run || found->Lease->OwnerBoot != owner.Control.Boot ||
            found->Lease->Generation != expected.Generation)
            return false;
    }
    return true;
}

PveStoredRun NativeFacts(PveRunCleanupContext const& owner)
{
    PveStoredRun facts;
    facts.Run.Control = owner.Control;
    facts.Run.GroupGuid = owner.NativeGroup;
    facts.NativeCleanupOperation = owner.NativeCleanupOperation;
    facts.NativeCleanupAuthority = owner.Authority;
    for (auto const& participant : owner.Participants)
    {
        PveStoredMember member;
        member.Member = participant;
        facts.Members.push_back(member);
    }
    return facts;
}
}  // namespace

struct PveCurrentRunRecovery::State
{
    PveCurrentRecoveryStatistics Statistics;
    std::vector<PveId> Hints;
    std::size_t Index = 0;
    std::shared_ptr<PveRunCleanupContext const> Owner;
    std::optional<PveSnapshotRead> Read;
    std::optional<std::optional<std::vector<PveLeaseCandidate>>> Candidates;
    std::optional<TransactionExecutionResult> Write;
    std::optional<std::optional<PveOperationRecord>> ReservationRead;
    bool ReservationConfirmed = false;
    PveRecoveryNativeProof Native;
    PveId Operation;
    bool Terminal = false;
    bool OwnCommit = false;
    bool Waiting = false;
};

PveCurrentRunRecovery::PveCurrentRunRecovery(PveRunRepository& repository, std::uint32_t realm, PveId boot,
                                             PveRunRecovery::NativeProbe probe, PveRunRecovery::IdGenerator ids,
                                             PveCurrentRecoveryHooks hooks)
    : _repository(repository),
      _realm(realm),
      _boot(boot),
      _probe(std::move(probe)),
      _ids(std::move(ids)),
      _hooks(std::move(hooks)),
      _state(std::make_shared<State>())
{
}

PveCurrentRunRecovery::~PveCurrentRunRecovery() { Stop(); }

void PveCurrentRunRecovery::Stop()
{
    _authority.Revoke();
    _state->Statistics.Stopped = true;
}

PveCurrentRecoveryStatistics PveCurrentRunRecovery::Statistics() const { return _state->Statistics; }

void PveCurrentRunRecovery::Finish()
{
    auto& state = *_state;
    state.Owner.reset();
    state.Read.reset();
    state.Candidates.reset();
    state.Write.reset();
    state.ReservationRead.reset();
    state.ReservationConfirmed = false;
    state.Native = {};
    state.Operation = {};
    state.Terminal = state.OwnCommit = false;
}

void PveCurrentRunRecovery::Retry()
{
    if (_now > std::numeric_limits<std::uint64_t>::max() - PveRunRecovery::RetryInterval)
        Stop();
    else
        _retryAt = _now + PveRunRecovery::RetryInterval;
}

void PveCurrentRunRecovery::Defer()
{
    ++_state->Statistics.Deferred;
    Finish();
}

bool PveCurrentRunRecovery::RefreshOwner()
{
    auto& state = *_state;
    auto current = _hooks.Capture(state.Owner->Control.Run);
    if (state.Statistics.Stopped || !state.Owner->IsCurrent() || !current || !current->IsCurrent() ||
        current->Control != state.Owner->Control || current->Control.Realm != _realm ||
        current->Control.Boot != _boot || current->NativeGroup != state.Owner->NativeGroup ||
        current->Native != state.Owner->Native ||
        current->ReservationAcknowledged != state.Owner->ReservationAcknowledged ||
        current->CompletedRdfReturn != state.Owner->CompletedRdfReturn ||
        current->CompletedRaidReturn != state.Owner->CompletedRaidReturn ||
        current->ExpectedRevision != state.Owner->ExpectedRevision ||
        current->NativeCleanupOperation != state.Owner->NativeCleanupOperation ||
        current->NativeCleanupBefore != state.Owner->NativeCleanupBefore ||
        current->ReservationOperation != state.Owner->ReservationOperation ||
        current->ReservationStep != state.Owner->ReservationStep ||
        current->Participants.size() != state.Owner->Participants.size())
        return false;
    for (auto const& member : current->Participants)
        if (std::none_of(state.Owner->Participants.begin(), state.Owner->Participants.end(),
                         [&](auto const& old) { return SameMember(old, member); }))
            return false;
    state.Owner = std::move(current);
    return true;
}

bool PveCurrentRunRecovery::NativeCleanupConfirmed()
{
    auto& state = *_state;
    if (state.Statistics.Stopped || !state.Owner->IsCurrent())
        return false;
    if (state.Owner->Native == PveCleanupNativeDisposition::NeverDispatched)
        return true;  // Exact stopped RAM owner excludes dispatch; this is not a native absence proof.
    if (state.Owner->Native != PveCleanupNativeDisposition::KnownGroup)
        return false;
    if (state.Native.State == PveRecoveryNativeState::Cleared && state.Native.Authority &&
        state.Native.Authority->load() &&
        (!state.Owner->NativeCleanupOperation.IsValid() || state.Native.NativeDatabaseAbsent))
        return true;
    state.Native = _probe(NativeFacts(*state.Owner));
    // This is the one-way disappearance of this known incarnation, not a physical
    // readiness sample or permission to operate on a later reused numeric GUID.
    return !state.Statistics.Stopped && state.Owner->IsCurrent() &&
           state.Native.State == PveRecoveryNativeState::Cleared && state.Native.Authority &&
           state.Native.Authority->load() &&
           (!state.Owner->NativeCleanupOperation.IsValid() || state.Native.NativeDatabaseAbsent);
}

void PveCurrentRunRecovery::Update(std::uint64_t now)
{
    auto& state = *_state;
    if (state.Statistics.Stopped || !now || now < _now || !_realm || !_boot.IsValid() || !_probe || !_ids ||
        !_hooks.List || !_hooks.Capture || !_hooks.Acknowledge)
        return;
    _now = now;
    _repository.Update();
    if (state.Statistics.Stopped || state.Waiting || now < _retryAt)
        return;
    if (state.Owner && !RefreshOwner())
    {
        if (!state.Statistics.Stopped)
            Defer();
        return;
    }
    if (state.Write)
    {
        auto result = *state.Write;
        state.Write.reset();
        if (result.Outcome == TransactionOutcome::Committed)
        {
            ++state.Statistics.Released;
            state.OwnCommit = true;
        }
        else
        {
            if (result.Outcome == TransactionOutcome::Indeterminate)
                ++state.Statistics.UnknownCommits;
            Retry();
        }
        return;
    }
    if (state.ReservationRead)
    {
        auto result = std::move(*state.ReservationRead);
        state.ReservationRead.reset();
        if (!result)
            Retry();
        else if (!result->IntentRecorded || result->AckRecorded)
            Defer();
        else
            state.ReservationConfirmed = true;
        return;
    }
    if (state.Read)
    {
        ProcessRead();
        return;
    }
    if (state.Candidates)
    {
        ProcessCandidates();
        return;
    }
    std::weak_ptr<State> weak = _state;
    if (state.Owner)
    {
        if (state.Terminal)
        {
            std::vector<std::uint64_t> guids;
            for (auto const& member : state.Owner->Participants)
                guids.push_back(member.Guid);
            state.Waiting =
                _repository.ReadCandidates(_realm, std::move(guids),
                                           [weak](std::optional<std::vector<PveLeaseCandidate>> candidates)
                                           {
                                               if (auto current = weak.lock(); current && !current->Statistics.Stopped)
                                               {
                                                   current->Candidates.emplace(std::move(candidates));
                                                   current->Waiting = false;
                                               }
                                           });
        }
        else
            state.Waiting =
                _repository.ReadSnapshot(_realm, state.Owner->Control.Run,
                                         [weak](PveSnapshotRead result)
                                         {
                                             if (auto current = weak.lock(); current && !current->Statistics.Stopped)
                                             {
                                                 current->Read = std::move(result);
                                                 current->Waiting = false;
                                             }
                                         });
        if (!state.Waiting)
            Retry();
        return;
    }
    if (state.Index >= state.Hints.size())
    {
        if (now < _nextScan)
            return;
        state.Hints = _hooks.List();
        if (state.Statistics.Stopped)
            return;
        if (state.Hints.size() > PveRunRepository::MaximumPending)
        {
            Stop();
            return;
        }
        state.Index = 0;
        if (now > std::numeric_limits<std::uint64_t>::max() - PveRunRecovery::RetryInterval)
        {
            Stop();
            return;
        }
        _nextScan = now + PveRunRecovery::RetryInterval;
    }
    if (state.Index < state.Hints.size())
    {
        auto owner = _hooks.Capture(state.Hints[state.Index++]);
        if (!state.Statistics.Stopped && owner && owner->IsCurrent() && owner->Control.Realm == _realm &&
            owner->Control.Boot == _boot)
        {
            state.Owner = std::move(owner);
            ++state.Statistics.Examined;
        }
    }
}

void PveCurrentRunRecovery::ProcessRead()
{
    auto& state = *_state;
    auto read = std::move(*state.Read);
    state.Read.reset();
    if (read.Status == PveReadStatus::Unknown)
    {
        Retry();
        return;
    }
    bool terminal =
        read.Status == PveReadStatus::Missing || (read.Snapshot && read.Snapshot->Run.State == PveRunState::Released);
    if (!terminal && (!read.Snapshot || !OwnedSnapshot(*read.Snapshot, *state.Owner)))
    {
        Defer();
        return;
    }
    if (!terminal && !state.Owner->ReservationAcknowledged && !state.ReservationConfirmed)
    {
        state.Read = std::move(read);
        std::weak_ptr<State> weak = _state;
        PveOperationFence fence{state.Owner->Control, state.Owner->ReservationOperation, 1};
        state.Waiting =
            _repository.ReadOperation(fence,
                                      [weak](std::optional<PveOperationRecord> result)
                                      {
                                          if (auto current = weak.lock(); current && !current->Statistics.Stopped)
                                          {
                                              current->ReservationRead.emplace(std::move(result));
                                              current->Waiting = false;
                                          }
                                      });
        if (!state.Waiting)
            Retry();
        return;
    }
    if (!NativeCleanupConfirmed())
    {
        if (!state.Statistics.Stopped)
            Defer();
        return;
    }
    if (terminal)
    {
        state.Terminal = true;
        return;
    }
    auto run = read.Snapshot->Run;
    run.Control = state.Owner->Control;
    if (!state.Operation.IsValid())
        state.Operation = _ids();
    if (state.Statistics.Stopped)
        return;
    if (!state.Operation.IsValid())
    {
        Retry();
        return;
    }
    PveRunEvent event;
    event.Operation = state.Operation;
    event.Step = state.Owner->CompletedRaidReturn                                      ? "raid-return-released"
                 : state.Owner->CompletedRdfReturn                                     ? "rdf-return-released"
                 : state.Owner->Native == PveCleanupNativeDisposition::NeverDispatched ? "reconcile-undispatched"
                                                                                       : "reconcile-current-clear";
    event.NativeReference = state.Owner->NativeGroup;
    std::vector<PveAuthorityWitness> witnesses{_authority.Capture(), state.Owner->Authority};
    if (state.Owner->Native == PveCleanupNativeDisposition::KnownGroup)
        witnesses.push_back(state.Native.Authority);
    auto permit = PveWritePermit::ForWitnesses(std::move(witnesses));
    auto batch = PveRunRepository::Release(run, event, state.Owner->Participants, true, permit);
    if (!batch)
    {
        Defer();
        return;
    }
    std::weak_ptr<State> weak = _state;
    state.Waiting = _repository.Submit(std::move(batch),
                                       [weak](TransactionExecutionResult const& result)
                                       {
                                           if (auto current = weak.lock(); current && !current->Statistics.Stopped)
                                           {
                                               current->Write = result;
                                               current->Waiting = false;
                                           }
                                       });
    if (!state.Waiting)
        Retry();
}

void PveCurrentRunRecovery::ProcessCandidates()
{
    auto& state = *_state;
    auto candidates = std::move(*state.Candidates);
    state.Candidates.reset();
    if (!candidates)
    {
        Retry();
        return;
    }
    if (candidates->size() != state.Owner->Participants.size())
    {
        Defer();
        return;
    }
    for (auto const& member : state.Owner->Participants)
    {
        auto found = std::find_if(candidates->begin(), candidates->end(),
                                  [&](auto const& value) { return value.Guid == member.Guid; });
        if (found == candidates->end() || found->OwnerRun == state.Owner->Control.Run ||
            found->Generation <= member.Generation)
        {
            Defer();
            return;
        }
    }
    if (!state.Owner->IsCurrent() || !NativeCleanupConfirmed())
    {
        if (!state.Statistics.Stopped)
            Defer();
        return;
    }
    if (!_hooks.Acknowledge(state.Owner->Control))
    {
        Retry();
        return;
    }
    ++state.Statistics.ClaimsReleased;
    if (!state.OwnCommit)
        ++state.Statistics.ObservedReleased;
    Finish();
}
}  // namespace PlayerbotPve
