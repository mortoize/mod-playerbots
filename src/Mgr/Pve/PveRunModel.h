/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_RUN_MODEL_H
#define PLAYERBOTS_PVE_RUN_MODEL_H

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <optional>

namespace PlayerbotPve
{
// Persisted codes are part of the module-owned database schema.
enum class PveRunState : std::uint8_t
{
    Planned = 1,
    Reserved,
    Assembling,
    Queued,
    Travelling,
    Entering,
    Staging,
    Running,
    Recovering,
    Paused,
    Completed,
    Failed,
    Returning,
    Released
};

enum class PveRunOutcome : std::uint8_t
{
    Clear = 1,
    Failed,
    Cancelled,
    Partial,
    Assisted
};

enum class PveControlMode : std::uint8_t
{
    Autonomous = 1,
    SupportOnly,
    Paused
};

enum class PveRunEventKind : std::uint8_t
{
    Intent = 1,
    NativeAck,
    Failure,
    Reconcile,
    StateTransition,
    Release
};

struct PveId
{
    std::array<std::uint8_t, 16> Bytes{};
    bool IsValid() const
    {
        return std::any_of(Bytes.begin(), Bytes.end(), [](auto value) { return value != 0; });
    }
    bool operator==(PveId const&) const = default;
    bool operator<(PveId const& other) const { return Bytes < other.Bytes; }
};

// ParticipantRevision describes the leased participant set, not incidental
// native Group callbacks caused by this run's own pending invite operation.
struct PveControlFence
{
    std::uint32_t Realm = 0;
    PveId Run;
    PveId Boot;
    std::uint64_t AuthorityEpoch = 0;
    std::uint64_t ParticipantRevision = 0;
    bool IsValid() const { return Realm && Run.IsValid() && Boot.IsValid() && AuthorityEpoch && ParticipantRevision; }
    bool operator==(PveControlFence const&) const = default;
};

struct PveOperationFence
{
    PveControlFence Control;
    PveId Operation;
    std::uint64_t ExpectedRevision = 0;
    bool IsValid() const
    {
        return Control.IsValid() && Operation.IsValid() && ExpectedRevision &&
               ExpectedRevision != std::numeric_limits<std::uint64_t>::max();
    }
    bool operator==(PveOperationFence const&) const = default;
};

// World-thread authority only. It never writes a native spell cooldown or
// character state. A DB result must be validated against current native fences
// before the owner acknowledges it here.
class PveLeaseWindow
{
public:
    static constexpr std::uint64_t LeaseDuration = 90000;
    static constexpr std::uint64_t RenewInterval = 20000;
    static constexpr std::uint64_t MissedRenewLimit = 40000;
    static constexpr std::uint64_t MinimumSafetyMargin = 5000;

    bool Acknowledge(PveControlFence const& fence, std::uint64_t sent, std::uint64_t received)
    {
        if (!fence.IsValid() || !sent || received < sent ||
            sent > std::numeric_limits<std::uint64_t>::max() - LeaseDuration || (_fence.IsValid() && _fence != fence) ||
            (_lastAck && sent < _lastAck))
            return false;
        auto latency = received - sent;
        if (latency >= LeaseDuration - MinimumSafetyMargin)
            return false;
        auto safeUntil = sent + LeaseDuration - latency - MinimumSafetyMargin;
        if (safeUntil <= received)
            return false;
        _fence = fence;
        _lastAck = received;
        _safeUntil = safeUntil;
        _quarantined = false;
        return true;
    }

    bool CanDispatch(PveControlFence const& fence, std::uint64_t now) const
    {
        return !_quarantined && _lastAck && fence == _fence && now >= _lastAck && now < _safeUntil &&
               now - _lastAck < MissedRenewLimit;
    }

    std::uint64_t DispatchDeadline(PveControlFence const& fence, std::uint64_t now) const
    {
        if (!CanDispatch(fence, now) || _lastAck > std::numeric_limits<std::uint64_t>::max() - MissedRenewLimit)
            return 0;
        return std::min(_safeUntil, _lastAck + MissedRenewLimit);
    }

    bool RenewDue(std::uint64_t now) const { return _lastAck && now >= _lastAck && now - _lastAck >= RenewInterval; }
    void Quarantine() { _quarantined = true; }

private:
    PveControlFence _fence;
    std::uint64_t _lastAck = 0;
    std::uint64_t _safeUntil = 0;
    bool _quarantined = true;
};

enum class PveCommitOutcome : std::uint8_t
{
    Committed,
    RolledBack,
    Unknown
};

enum class PveOperationPhase : std::uint8_t
{
    Idle,
    AwaitingCommit,
    Retryable,
    Quarantined,
    ReadyToDispatch,
    AwaitingNative,
    NativeObserved,
    Completed,
    Rejected
};

// One organizing transition at a time. Native observations and their persisted
// ACK are distinct; a failed/unknown ACK commit must never reissue an invite,
// queue entry, teleport or gameobject interaction already observed natively.
class PveOperationGate
{
public:
    bool Begin(PveOperationFence const& fence)
    {
        if (!fence.IsValid() || _needsReconcile ||
            (_phase != PveOperationPhase::Idle && _phase != PveOperationPhase::Completed &&
             _phase != PveOperationPhase::Rejected) ||
            (_fence.Control.Run == fence.Control.Run && _fence.Operation == fence.Operation))
            return false;
        _fence = fence;
        _phase = PveOperationPhase::AwaitingCommit;
        _needsReconcile = false;
        _retries = 0;
        return true;
    }

    bool ObserveCommit(PveOperationFence const& fence, PveControlFence const& current, PveCommitOutcome outcome)
    {
        if (fence != _fence || _phase != PveOperationPhase::AwaitingCommit)
            return false;
        if (outcome == PveCommitOutcome::Unknown)
        {
            _phase = PveOperationPhase::Quarantined;
            _needsReconcile = true;
            return false;
        }
        if (current != fence.Control)
        {
            _phase = PveOperationPhase::Rejected;
            _needsReconcile = outcome == PveCommitOutcome::Committed;
            return false;
        }
        _phase =
            outcome == PveCommitOutcome::Committed ? PveOperationPhase::ReadyToDispatch : PveOperationPhase::Retryable;
        return outcome == PveCommitOutcome::Committed;
    }

    bool Retry(PveOperationFence const& fence, PveControlFence const& current)
    {
        if (_phase != PveOperationPhase::Retryable || fence != _fence || current != _fence.Control || _retries >= 3)
            return false;
        ++_retries;
        _phase = PveOperationPhase::AwaitingCommit;
        return true;
    }

    bool TakeDispatch(PveControlFence const& current, PveLeaseWindow const& lease, std::uint64_t now)
    {
        if (_phase != PveOperationPhase::ReadyToDispatch)
            return false;
        if (current != _fence.Control)
        {
            _phase = PveOperationPhase::Rejected;
            _needsReconcile = true;
            return false;
        }
        if (!lease.CanDispatch(current, now))
            return false;
        _phase = PveOperationPhase::AwaitingNative;
        return true;
    }

    bool ObserveNative(PveOperationFence const& fence, PveControlFence const& current)
    {
        if (fence != _fence || _phase != PveOperationPhase::AwaitingNative)
            return false;
        if (current != _fence.Control)
        {
            _phase = PveOperationPhase::Rejected;
            _needsReconcile = true;
            return false;
        }
        _phase = PveOperationPhase::NativeObserved;
        return true;
    }

    bool ObserveNativeAckCommit(PveOperationFence const& fence, PveControlFence const& current,
                                PveCommitOutcome outcome)
    {
        if (fence != _fence || _phase != PveOperationPhase::NativeObserved)
            return false;
        if (current != _fence.Control)
        {
            _phase = PveOperationPhase::Rejected;
            _needsReconcile = true;
            return false;
        }
        if (outcome == PveCommitOutcome::Committed)
        {
            _phase = PveOperationPhase::Completed;
            return true;
        }
        if (outcome == PveCommitOutcome::Unknown)
        {
            _phase = PveOperationPhase::Quarantined;
            _needsReconcile = true;
        }
        // A definite rollback remains NativeObserved: retry the DB ACK only.
        return false;
    }

    bool Reconcile(PveOperationFence const& fence, PveControlFence const& current, std::optional<bool> intentRecorded,
                   std::optional<bool> nativePresent, std::optional<bool> ackRecorded)
    {
        if (fence != _fence || current != _fence.Control || _phase != PveOperationPhase::Quarantined ||
            !intentRecorded || !nativePresent || !ackRecorded || (*ackRecorded && !*intentRecorded) ||
            (*nativePresent && !*intentRecorded))
            return false;
        if (*ackRecorded && !*nativePresent)
            return false;
        _phase = *ackRecorded      ? PveOperationPhase::Completed
                 : *nativePresent  ? PveOperationPhase::NativeObserved
                 : *intentRecorded ? PveOperationPhase::ReadyToDispatch
                                   : PveOperationPhase::Retryable;
        _needsReconcile = false;
        return true;
    }

    PveOperationPhase Phase() const { return _phase; }
    std::uint8_t Retries() const { return _retries; }
    bool NeedsReconcile() const { return _needsReconcile; }
    PveOperationFence const& Fence() const { return _fence; }

    // Called only after the owner has reconciled native state and confirmed a
    // generation-guarded DB compensation/release for this abandoned operation.
    bool AcknowledgeAbandoned(PveOperationFence const& fence)
    {
        if (fence != _fence || !_needsReconcile)
            return false;
        _phase = PveOperationPhase::Rejected;
        _needsReconcile = false;
        return true;
    }

private:
    PveOperationFence _fence;
    PveOperationPhase _phase = PveOperationPhase::Idle;
    bool _needsReconcile = false;
    std::uint8_t _retries = 0;
};
}  // namespace PlayerbotPve

#endif
