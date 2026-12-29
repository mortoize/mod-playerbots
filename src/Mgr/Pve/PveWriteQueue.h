/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_WRITE_QUEUE_H
#define PLAYERBOTS_PVE_WRITE_QUEUE_H

#include <map>
#include <variant>

#include "PveRunRepository.h"

namespace PlayerbotPve
{
struct PveRenewRequest
{
    PveRunRecord Expected;
    std::vector<PveLeaseParticipant> Participants;
};

struct PveAckRequest
{
    PveRunRecord Expected;
    PveRunEvent Event;
    std::uint64_t ObservedGroupGuid = 0;
};

struct PveReleaseRequest
{
    PveRunRecord Expected;
    PveRunEvent Event;
    std::vector<PveLeaseParticipant> Participants;
    bool NativeCleanupConfirmed = false;
};

struct PveAdoptRequest
{
    PveRunRecord Expected;
    PveRunEvent Event;
    std::vector<PveLeaseParticipant> Participants;
    PveId NewBoot;
};

using PveWriteRequest =
    std::variant<PveReserveRequest, PveTransitionRequest, PveResolveDestinationRequest, PveRecordArrivalRequest,
                 PveRecordCompletionRequest, PveRenewRequest, PveAckRequest, PveReleaseRequest, PveAdoptRequest>;

enum class PveWriteStatus : std::uint8_t
{
    Committed,
    Rejected,
    Revoked,
    Unavailable,
    RetryExhausted,
    ReconcileRequired
};

struct PveWriteResult
{
    std::uint64_t Ticket = 0;
    PveWriteStatus Status = PveWriteStatus::Rejected;
    std::uint8_t Attempts = 0;
    std::optional<TransactionExecutionResult> Database;
};

struct PveWriteProgress
{
    std::uint8_t Attempts = 0;
    std::uint64_t NotBefore = 0;
    bool InFlight = false;
    bool Quarantined = false;
};

// Own and poll this queue on the world thread. Validators must resolve current value-based authority.
class PveWriteQueue
{
public:
    using Validator = std::function<bool(PveControlFence const&)>;
    using Completion = std::function<void(PveWriteResult const&)>;
    using Jitter = std::function<std::uint32_t(std::uint32_t)>;
    static constexpr std::size_t MaximumPending = 64;

    explicit PveWriteQueue(PveRunRepository& repository, Jitter jitter = {});
    ~PveWriteQueue();
    PveWriteQueue(PveWriteQueue const&) = delete;
    PveWriteQueue& operator=(PveWriteQueue const&) = delete;

    std::optional<std::uint64_t> Submit(PveWriteRequest request, std::shared_ptr<PveWritePermit> permit,
                                        Validator validator, Completion completion);
    bool Update(std::uint64_t now);
    bool Revoke(std::uint64_t ticket);
    std::optional<PveWriteProgress> Inspect(std::uint64_t ticket) const;
    std::size_t Pending() const { return _jobs.size(); }
    // Call only after native state and persisted run/opID/lease generations have been reconciled.
    bool AcknowledgeReconciled(std::uint64_t ticket);

private:
    struct Job;
    PveRunRepository& _repository;
    Jitter _jitter;
    std::map<std::uint64_t, std::shared_ptr<Job>> _jobs;
    std::uint64_t _nextTicket = 1;
    std::uint64_t _lastUpdate = 0;
    bool _updating = false;

    bool Delay(Job& job, std::uint64_t now, std::uint8_t index);
    void Process(std::shared_ptr<Job> const& job, std::uint64_t now);
    void Finish(std::shared_ptr<Job> const& job, PveWriteStatus status);
};
}  // namespace PlayerbotPve

#endif
