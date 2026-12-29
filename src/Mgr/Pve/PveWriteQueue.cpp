/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveWriteQueue.h"

#include <mysqld_error.h>

#include <algorithm>
#include <array>
#include <limits>
#include <type_traits>
#include <utility>

#include "Random.h"

namespace PlayerbotPve
{
namespace
{
PveControlFence Control(PveWriteRequest const& request)
{
    return std::visit(
        [](auto const& value)
        {
            if constexpr (std::is_same_v<std::decay_t<decltype(value)>, PveReserveRequest>)
                return value.Run.Control;
            else
                return value.Expected.Control;
        },
        request);
}

PlayerbotsDatabaseTransaction Build(PveWriteRequest const& request, std::shared_ptr<PveWritePermit> const& permit)
{
    return std::visit(
        [&](auto const& value) -> PlayerbotsDatabaseTransaction
        {
            using Request = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<Request, PveReserveRequest>)
                return PveRunRepository::Reserve(value, permit);
            else if constexpr (std::is_same_v<Request, PveResolveDestinationRequest>)
                return PveRunRepository::ResolveDestination(value, permit);
            else if constexpr (std::is_same_v<Request, PveRecordArrivalRequest>)
                return PveRunRepository::RecordArrival(value, permit);
            else if constexpr (std::is_same_v<Request, PveRecordCompletionRequest>)
                return PveRunRepository::RecordCompletion(value, permit);
            else if constexpr (std::is_same_v<Request, PveTransitionRequest>)
                return PveRunRepository::Advance(value, permit);
            else if constexpr (std::is_same_v<Request, PveRenewRequest>)
                return PveRunRepository::Renew(value.Expected, value.Participants, permit);
            else if constexpr (std::is_same_v<Request, PveAckRequest>)
                return PveRunRepository::Acknowledge(value.Expected, value.Event, value.ObservedGroupGuid, permit);
            else if constexpr (std::is_same_v<Request, PveReleaseRequest>)
                return PveRunRepository::Release(value.Expected, value.Event, value.Participants,
                                                 value.NativeCleanupConfirmed, permit);
            else
                return PveRunRepository::Adopt(value.Expected, value.Event, value.Participants, value.NewBoot, permit);
        },
        request);
}

bool Retryable(TransactionExecutionResult const& result)
{
    return result.CanRetryDeadlock() ||
           (result.Outcome == TransactionOutcome::NotCommitted && !result.RollbackErrorCode &&
            result.Failure == TransactionFailure::StatementFailed && result.ErrorCode == ER_LOCK_WAIT_TIMEOUT);
}
}  // namespace

struct PveWriteQueue::Job
{
    std::uint64_t Ticket = 0;
    PveWriteRequest Request;
    PveControlFence Fence;
    std::shared_ptr<PveWritePermit> Permit;
    Validator Validate;
    Completion Complete;
    PveWriteProgress Progress;
    std::uint8_t AdmissionFailures = 0;
    bool ResultReady = false;
    std::optional<TransactionExecutionResult> Result;
};

PveWriteQueue::PveWriteQueue(PveRunRepository& repository, Jitter jitter)
    : _repository(repository),
      _jitter(jitter ? std::move(jitter) : Jitter([](auto maximum) { return urand(0, maximum); }))
{
}

PveWriteQueue::~PveWriteQueue()
{
    for (auto const& [ticket, job] : _jobs)
        job->Permit->Revoke();
}

std::optional<std::uint64_t> PveWriteQueue::Submit(PveWriteRequest request, std::shared_ptr<PveWritePermit> permit,
                                                   Validator validator, Completion completion)
{
    auto fence = Control(request);
    if (!fence.IsValid() || !permit || !permit->IsValid() || !validator || !completion ||
        _jobs.size() >= MaximumPending || _nextTicket == std::numeric_limits<std::uint64_t>::max())
        return std::nullopt;
    for (auto const& [ticket, job] : _jobs)
        if (job->Fence.Realm == fence.Realm && job->Fence.Run == fence.Run)
            return std::nullopt;
    auto job = std::make_shared<Job>();
    job->Ticket = _nextTicket++;
    job->Request = std::move(request);
    job->Fence = fence;
    job->Permit = std::move(permit);
    job->Validate = std::move(validator);
    job->Complete = std::move(completion);
    _jobs.emplace(job->Ticket, job);
    return job->Ticket;
}

bool PveWriteQueue::Delay(Job& job, std::uint64_t now, std::uint8_t index)
{
    static constexpr std::array<std::uint32_t, 3> Delays{100, 300, 900};
    if (index >= Delays.size())
        return false;
    auto base = Delays[index];
    auto maximumJitter = base / 5;
    auto delay = base + std::min(maximumJitter, _jitter(maximumJitter));
    if (now > std::numeric_limits<std::uint64_t>::max() - delay)
        return false;
    job.Progress.NotBefore = now + delay;
    return true;
}

void PveWriteQueue::Finish(std::shared_ptr<Job> const& job, PveWriteStatus status)
{
    job->Progress.Quarantined = status == PveWriteStatus::ReconcileRequired;
    if (job->Progress.Quarantined)
        job->Permit->Revoke();
    auto completion = std::move(job->Complete);
    PveWriteResult result{job->Ticket, status, job->Progress.Attempts, job->Result};
    if (!job->Progress.Quarantined)
        _jobs.erase(job->Ticket);
    if (completion)
        completion(result);
}

void PveWriteQueue::Process(std::shared_ptr<Job> const& job, std::uint64_t now)
{
    if (job->Progress.Quarantined)
        return;
    auto valid = job->Permit->IsValid() && job->Validate(job->Fence);
    if (!valid)
        job->Permit->Revoke();
    if (job->Progress.InFlight)
        return;
    if (job->ResultReady)
    {
        job->ResultReady = false;
        if (job->Result->Outcome == TransactionOutcome::Indeterminate ||
            (!valid && job->Result->Outcome == TransactionOutcome::Committed))
            return Finish(job, PveWriteStatus::ReconcileRequired);
        if (!valid)
            return Finish(job, PveWriteStatus::Revoked);
        if (job->Result->Outcome == TransactionOutcome::Committed)
            return Finish(job, PveWriteStatus::Committed);
        if (!Retryable(*job->Result))
            return Finish(job, PveWriteStatus::Rejected);
        if (!Delay(*job, now, job->Progress.Attempts - 1))
            return Finish(job, PveWriteStatus::RetryExhausted);
        return;
    }
    if (!valid)
        return Finish(job, PveWriteStatus::Revoked);
    if (now < job->Progress.NotBefore)
        return;
    auto transaction = Build(job->Request, job->Permit);
    if (!transaction)
        return Finish(job, PveWriteStatus::Rejected);
    auto attempt = static_cast<std::uint8_t>(job->Progress.Attempts + 1);
    if (!_repository.Submit(std::move(transaction),
                            [job, attempt](auto const& result)
                            {
                                if (!job->Progress.InFlight || job->Progress.Attempts != attempt)
                                    return;
                                job->Progress.InFlight = false;
                                job->Result = result;
                                job->ResultReady = true;
                            }))
    {
        if (!Delay(*job, now, job->AdmissionFailures++))
            Finish(job, PveWriteStatus::Unavailable);
        return;
    }
    job->AdmissionFailures = 0;
    job->Progress.Attempts = attempt;
    job->Progress.InFlight = true;
}

bool PveWriteQueue::Update(std::uint64_t now)
{
    if (_updating || now < _lastUpdate)
        return false;
    _updating = true;
    _lastUpdate = now;
    for (auto const& [ticket, job] : _jobs)
        if (!job->Progress.Quarantined && job->Permit->IsValid() && !job->Validate(job->Fence))
            job->Permit->Revoke();
    _repository.Update();
    std::vector<std::shared_ptr<Job>> jobs;
    jobs.reserve(_jobs.size());
    for (auto const& [ticket, job] : _jobs)
        jobs.push_back(job);
    for (auto const& job : jobs)
        if (_jobs.contains(job->Ticket))
            Process(job, now);
    _updating = false;
    return true;
}

bool PveWriteQueue::Revoke(std::uint64_t ticket)
{
    auto found = _jobs.find(ticket);
    if (found == _jobs.end())
        return false;
    found->second->Permit->Revoke();
    return true;
}

std::optional<PveWriteProgress> PveWriteQueue::Inspect(std::uint64_t ticket) const
{
    auto found = _jobs.find(ticket);
    return found == _jobs.end() ? std::nullopt : std::optional(found->second->Progress);
}

bool PveWriteQueue::AcknowledgeReconciled(std::uint64_t ticket)
{
    auto found = _jobs.find(ticket);
    if (found == _jobs.end() || !found->second->Progress.Quarantined)
        return false;
    _jobs.erase(found);
    return true;
}
}  // namespace PlayerbotPve
