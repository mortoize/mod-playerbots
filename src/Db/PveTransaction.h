/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_TRANSACTION_H
#define PLAYERBOTS_PVE_TRANSACTION_H

#include <atomic>
#include <optional>

#include "Transaction.h"

class PlayerbotsDatabaseConnection;

namespace PlayerbotPve
{
// Rebuild each application retry from the same immutable request. Do not reuse a consumed transaction.
class PveTransaction : public Transaction<PlayerbotsDatabaseConnection>
{
public:
    bool ClaimSubmission()
    {
        return !_attemptTaken.load(std::memory_order_acquire) && !_submitted.exchange(true, std::memory_order_acq_rel);
    }

    bool TakeNativeAttempt() { return !_attemptTaken.exchange(true, std::memory_order_acq_rel); }

    TransactionExecutionResult DriverResult(TransactionExecutionResult const& result)
    {
        if (!result.CanRetryDeadlock())
            return result;
        _originalDeadlock = result;
        // Cancel only the core's internal replay. The world callback receives the original native failure.
        auto bounded = result;
        bounded.Failure = TransactionFailure::Cancelled;
        bounded.ErrorCode = 0;
        return bounded;
    }

    // Read only after the native completion future is ready; its publication orders the worker writes.
    TransactionExecutionResult ResultForCallback(TransactionExecutionResult const& result) const
    {
        return _originalDeadlock ? *_originalDeadlock : result;
    }

private:
    std::atomic<bool> _submitted{false};
    std::atomic<bool> _attemptTaken{false};
    std::optional<TransactionExecutionResult> _originalDeadlock;
};
}  // namespace PlayerbotPve

#endif
