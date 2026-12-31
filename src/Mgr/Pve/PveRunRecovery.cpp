/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveRunRecovery.h"

#include <algorithm>
#include <limits>

#include "Log.h"

namespace PlayerbotPve
{
struct PveRunRecovery::State
{
    PveRecoveryStatistics Statistics;
    std::vector<PveRecoveryHint> Hints;
    std::size_t Index = 0;
    PveId Cursor;
    std::optional<PveRecoveryHint> Current;
    PveId Operation;
    std::optional<std::optional<std::vector<PveRecoveryHint>>> Page;
    std::optional<PveSnapshotRead> Read;
    std::optional<TransactionExecutionResult> Write;
    bool More = true;
    std::uint64_t ScanUnresolved = 0;
    std::uint64_t ScanUnacknowledgedCreates = 0;
    bool Waiting = false;
    bool Stopped = false;
};

PveRunRecovery::PveRunRecovery(PveRunRepository& repository, std::uint32_t realm, PveId boot, NativeProbe probe,
                               IdGenerator ids)
    : _repository(repository),
      _realm(realm),
      _boot(boot),
      _probe(std::move(probe)),
      _ids(std::move(ids)),
      _state(std::make_shared<State>())
{
}

PveRunRecovery::~PveRunRecovery() { Stop(); }

void PveRunRecovery::Stop()
{
    _authority.Revoke();
    _state->Stopped = true;
    _state->Statistics.Stopped = true;
}

PveRecoveryStatistics PveRunRecovery::Statistics() const { return _state->Statistics; }

void PveRunRecovery::FinishCurrent()
{
    _state->Current.reset();
    _state->Operation = {};
    _state->Read.reset();
    _state->Write.reset();
}

void PveRunRecovery::Retry()
{
    _state->Read.reset();
    _state->Write.reset();
    if (_now > std::numeric_limits<std::uint64_t>::max() - RetryInterval)
        Stop();
    else
        _retryAt = _now + RetryInterval;
}

void PveRunRecovery::DeferCurrent()
{
    ++_state->Statistics.Deferred;
    ++_state->ScanUnresolved;
    FinishCurrent();
}

void PveRunRecovery::Update(std::uint64_t now)
{
    if (_state->Stopped || !now || now < _now || !_realm || !_boot.IsValid() || !_probe || !_ids)
        return;
    _now = now;
    _repository.Update();
    if (_state->Waiting || now < _retryAt)
        return;
    auto& state = *_state;
    if (state.Write)
    {
        auto result = *state.Write;
        state.Write.reset();
        if (result.Outcome == TransactionOutcome::Committed)
        {
            ++state.Statistics.Released;
            FinishCurrent();
        }
        else
        {
            if (result.Outcome == TransactionOutcome::Indeterminate)
                ++state.Statistics.UnknownCommits;
            // Read the exact run again before any retry. Keep its operation ID even
            // after a lost commit acknowledgement; never invent a cleanup ACK.
            Retry();
        }
        return;
    }
    if (state.Read)
    {
        ProcessSnapshot();
        return;
    }
    std::weak_ptr<State> weak = _state;
    if (state.Current)
    {
        state.Waiting = _repository.ReadSnapshot(_realm, state.Current->Run,
                                                 [weak](PveSnapshotRead result)
                                                 {
                                                     if (auto current = weak.lock(); current && !current->Stopped)
                                                     {
                                                         current->Read = std::move(result);
                                                         current->Waiting = false;
                                                     }
                                                 });
        if (!state.Waiting)
            Retry();
        return;
    }
    if (state.Page)
    {
        auto page = std::move(*state.Page);
        state.Page.reset();
        if (!page)
        {
            Retry();
            return;
        }
        state.Hints = std::move(*page);
        state.Index = 0;
        state.More = state.Hints.size() == 128;
        if (!state.Hints.empty())
            state.Cursor = state.Hints.back().Run;
    }
    if (state.Index < state.Hints.size())
    {
        state.Current = state.Hints[state.Index++];
        ++state.Statistics.Examined;
        return;
    }
    if (!state.More)
    {
        state.Statistics.StartupScanComplete = true;
        state.Statistics.Unresolved = state.ScanUnresolved;
        if (state.Statistics.UnacknowledgedCreates != state.ScanUnacknowledgedCreates)
            LOG_INFO("playerbots", "PvE recovery realm={} unresolved={} unacknowledged group creations={}", _realm,
                     state.ScanUnresolved, state.ScanUnacknowledgedCreates);
        state.Statistics.UnacknowledgedCreates = state.ScanUnacknowledgedCreates;
        state.ScanUnacknowledgedCreates = 0;
        state.ScanUnresolved = 0;
        state.Cursor = {};
        state.Hints.clear();
        state.Index = 0;
        state.More = true;
        Retry();
        return;
    }
    state.Waiting = _repository.ReadRecoverable(_realm, state.Cursor,
                                                [weak](std::optional<std::vector<PveRecoveryHint>> page)
                                                {
                                                    if (auto current = weak.lock(); current && !current->Stopped)
                                                    {
                                                        current->Page.emplace(std::move(page));
                                                        current->Waiting = false;
                                                    }
                                                });
    if (!state.Waiting)
        Retry();
}

void PveRunRecovery::ProcessSnapshot()
{
    auto& state = *_state;
    auto read = std::move(*state.Read);
    state.Read.reset();
    if (read.Status == PveReadStatus::Unknown)
    {
        Retry();
        return;
    }
    if (read.Status == PveReadStatus::Missing || !read.Snapshot)
    {
        FinishCurrent();
        return;
    }
    auto const& stored = *read.Snapshot;
    auto run = stored.Run;
    if (run.State == PveRunState::Released)
    {
        if (state.Operation.IsValid())
            ++state.Statistics.ObservedReleased;
        FinishCurrent();
        return;
    }
    if (run.Control.Boot == _boot)
    {
        ++state.Statistics.Deferred;
        FinishCurrent();
        return;
    }
    if (!state.Current || run.Control.Boot != state.Current->Boot || stored.Members.size() != run.LeaseCount ||
        stored.Members.empty())
    {
        DeferCurrent();
        return;
    }
    std::vector<PveLeaseParticipant> members;
    for (auto const& observed : stored.Members)
    {
        auto const& lease = observed.Lease;
        if (observed.Human || !lease || !lease->Available || lease->OwnerRun != run.Control.Run ||
            lease->OwnerBoot != run.Control.Boot || lease->Generation != observed.Member.Generation)
        {
            DeferCurrent();
            return;
        }
        auto member = observed.Member;
        member.ExpiredOwnershipReconciled = true;
        members.push_back(member);
    }
    bool const undispatched = run.State == PveRunState::Reserved && run.Revision == 1 && run.EventSequence == 1 &&
                              !run.GroupGuid && !run.Instance && run.Mode == PveControlMode::Autonomous &&
                              !run.HumanControlSeen && stored.LastConfirmedStep.empty() &&
                              stored.InitialReservationOperation.has_value();
    PveAuthorityWitness nativeAuthority;
    if (!undispatched)
    {
        auto native = _probe(stored);
        if (state.Stopped)
            return;
        // An absence probe without a persisted native identity cannot prove which group it checked.
        // Keep even an apparently valid Cleared witness from releasing an unidentified incarnation.
        if (!run.GroupGuid || native.State != PveRecoveryNativeState::Cleared || !native.Authority ||
            !native.Authority->load())
        {
            if (stored.CreateIntent && !run.GroupGuid && !run.Instance && run.State == PveRunState::Assembling &&
                run.Mode == PveControlMode::Autonomous && !run.HumanControlSeen && !stored.Outcome &&
                stored.LastConfirmedStep.empty() &&
                std::none_of(members.begin(), members.end(),
                             [](auto const& member) { return member.ControllerGuid; }) &&
                std::any_of(members.begin(), members.end(),
                            [&](auto const& member) { return member.Guid == stored.CreateIntent->LeaderGuid; }))
                ++state.ScanUnacknowledgedCreates;
            DeferCurrent();
            return;
        }
        nativeAuthority = std::move(native.Authority);
    }
    // Native dispatch requires a durable create-intent ACK and revision2 first.
    // The initial journal state excludes that effect. ReleaseExpired rechecks the
    // exact revision/generations/expiry, serializing against any racing intent.
    // This does not turn an unknown group GUID into a native absence observation.
    if (_serial == std::numeric_limits<std::uint64_t>::max())
    {
        Stop();
        return;
    }
    // DB snapshots deliberately contain zero RAM epochs. These local epochs guard
    // this cleanup attempt only; they grant no native actor/group control.
    run.Control.AuthorityEpoch = ++_serial;
    run.Control.ParticipantRevision = run.Revision;
    if (!state.Operation.IsValid())
        state.Operation = _ids();
    if (state.Stopped)
        return;
    if (!state.Operation.IsValid())
    {
        Retry();
        return;
    }
    PveRunEvent event;
    event.Operation = state.Operation;
    event.Step = undispatched ? "reconcile-no-native-intent" : "reconcile-native-clear";
    event.NativeReference = run.GroupGuid;
    std::vector<PveAuthorityWitness> witnesses{_authority.Capture()};
    if (nativeAuthority)
        witnesses.push_back(std::move(nativeAuthority));
    auto permit = PveWritePermit::ForWitnesses(std::move(witnesses));
    auto batch = PveRunRepository::ReleaseExpired(run, event, members, true, permit);
    if (!batch)
    {
        DeferCurrent();
        return;
    }
    std::weak_ptr<State> weak = _state;
    state.Waiting = _repository.Submit(std::move(batch),
                                       [weak](TransactionExecutionResult const& result)
                                       {
                                           if (auto current = weak.lock(); current && !current->Stopped)
                                           {
                                               current->Write = result;
                                               current->Waiting = false;
                                           }
                                       });
    if (!state.Waiting)
        Retry();
}
}  // namespace PlayerbotPve
