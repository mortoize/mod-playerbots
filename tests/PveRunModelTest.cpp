/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "PveRunModel.h"

using namespace PlayerbotPve;

namespace
{
PveId Id(std::uint8_t value)
{
    PveId id;
    id.Bytes[15] = value;
    return id;
}

PveOperationFence Operation() { return {{1, Id(1), Id(2), 1, 1}, Id(3), 1}; }

PveLeaseWindow Lease(PveControlFence const& control)
{
    PveLeaseWindow lease;
    EXPECT_TRUE(lease.Acknowledge(control, 9000, 10000));
    return lease;
}
}  // namespace

TEST(PveRunModelTest, TwoMissedRenewalsStopNewEffectsBeforeTheNinetySecondLeaseExpiry)
{
    auto operation = Operation();
    auto lease = Lease(operation.Control);
    EXPECT_FALSE(lease.RenewDue(29999));
    EXPECT_TRUE(lease.RenewDue(30000));
    EXPECT_TRUE(lease.CanDispatch(operation.Control, 49999));
    EXPECT_FALSE(lease.CanDispatch(operation.Control, 50000));
    EXPECT_TRUE(lease.Acknowledge(operation.Control, 49000, 50000));
    EXPECT_TRUE(lease.CanDispatch(operation.Control, 50000));
}

TEST(PveRunModelTest, ADelayedOrOutOfOrderRenewalCannotCreateFreshAuthority)
{
    auto operation = Operation();
    auto lease = Lease(operation.Control);
    EXPECT_FALSE(lease.Acknowledge(operation.Control, 9999, 11000));
    EXPECT_FALSE(lease.Acknowledge(operation.Control, 12000, 11999));
    EXPECT_FALSE(lease.Acknowledge(operation.Control, 12000, 62000));
    EXPECT_FALSE(lease.CanDispatch(operation.Control, 62000));
    EXPECT_FALSE(lease.CanDispatch(operation.Control, 9999));
}

TEST(PveRunModelTest, ANewBootOrControllerCannotUseAnOldLeaseReceipt)
{
    auto operation = Operation();
    auto lease = Lease(operation.Control);
    auto changed = operation.Control;
    changed.Boot = Id(4);
    EXPECT_FALSE(lease.CanDispatch(changed, 10000));
    EXPECT_FALSE(lease.Acknowledge(changed, 11000, 12000));
    changed = operation.Control;
    ++changed.AuthorityEpoch;
    EXPECT_FALSE(lease.CanDispatch(changed, 10000));
}

TEST(PveRunModelTest, AnIntentNeedsAConfirmedCommitBeforeItCanIssueOneNativeOperation)
{
    auto operation = Operation();
    auto lease = Lease(operation.Control);
    PveOperationGate gate;
    ASSERT_TRUE(gate.Begin(operation));
    EXPECT_FALSE(gate.TakeDispatch(operation.Control, lease, 10000));
    ASSERT_TRUE(gate.ObserveCommit(operation, operation.Control, PveCommitOutcome::Committed));
    EXPECT_TRUE(gate.TakeDispatch(operation.Control, lease, 10000));
    EXPECT_FALSE(gate.TakeDispatch(operation.Control, lease, 10001));
    EXPECT_FALSE(gate.ObserveCommit(operation, operation.Control, PveCommitOutcome::Committed));
}

TEST(PveRunModelTest, CommitUnknownQuarantinesTheOperationInsteadOfReplayingIt)
{
    auto operation = Operation();
    auto lease = Lease(operation.Control);
    PveOperationGate gate;
    ASSERT_TRUE(gate.Begin(operation));
    EXPECT_FALSE(gate.ObserveCommit(operation, operation.Control, PveCommitOutcome::Unknown));
    EXPECT_TRUE(gate.NeedsReconcile());
    EXPECT_FALSE(gate.TakeDispatch(operation.Control, lease, 10000));
    EXPECT_FALSE(gate.Retry(operation, operation.Control));
    auto other = operation;
    other.Operation = Id(4);
    EXPECT_FALSE(gate.Begin(other));
}

TEST(PveRunModelTest, ACommittedIntentWithChangedParticipantsNeedsCompensationAndCannotInvite)
{
    auto operation = Operation();
    auto lease = Lease(operation.Control);
    PveOperationGate gate;
    ASSERT_TRUE(gate.Begin(operation));
    auto changed = operation.Control;
    ++changed.ParticipantRevision;
    EXPECT_FALSE(gate.ObserveCommit(operation, changed, PveCommitOutcome::Committed));
    EXPECT_TRUE(gate.NeedsReconcile());
    EXPECT_FALSE(gate.TakeDispatch(changed, lease, 10000));
    auto next = operation;
    next.Operation = Id(4);
    next.Control = changed;
    EXPECT_FALSE(gate.Begin(next));
    auto wrong = operation;
    wrong.Operation = Id(5);
    EXPECT_FALSE(gate.AcknowledgeAbandoned(wrong));
    EXPECT_TRUE(gate.AcknowledgeAbandoned(operation));
    EXPECT_TRUE(gate.Begin(next));
}

TEST(PveRunModelTest, AFailedNativeAckCommitDoesNotResendTheAlreadyObservedInvite)
{
    auto operation = Operation();
    auto lease = Lease(operation.Control);
    PveOperationGate gate;
    ASSERT_TRUE(gate.Begin(operation));
    ASSERT_TRUE(gate.ObserveCommit(operation, operation.Control, PveCommitOutcome::Committed));
    ASSERT_TRUE(gate.TakeDispatch(operation.Control, lease, 10000));
    ASSERT_TRUE(gate.ObserveNative(operation, operation.Control));
    EXPECT_FALSE(gate.ObserveNativeAckCommit(operation, operation.Control, PveCommitOutcome::RolledBack));
    EXPECT_EQ(gate.Phase(), PveOperationPhase::NativeObserved);
    EXPECT_FALSE(gate.TakeDispatch(operation.Control, lease, 10001));
    EXPECT_TRUE(gate.ObserveNativeAckCommit(operation, operation.Control, PveCommitOutcome::Committed));
    EXPECT_FALSE(gate.Begin(operation));
}

TEST(PveRunModelTest, UnknownAckCommitReconcilesTheExistingEffectWithoutADuplicateDispatch)
{
    auto operation = Operation();
    auto lease = Lease(operation.Control);
    PveOperationGate gate;
    ASSERT_TRUE(gate.Begin(operation));
    ASSERT_TRUE(gate.ObserveCommit(operation, operation.Control, PveCommitOutcome::Committed));
    ASSERT_TRUE(gate.TakeDispatch(operation.Control, lease, 10000));
    ASSERT_TRUE(gate.ObserveNative(operation, operation.Control));
    EXPECT_FALSE(gate.ObserveNativeAckCommit(operation, operation.Control, PveCommitOutcome::Unknown));
    EXPECT_FALSE(gate.Reconcile(operation, operation.Control, true, std::nullopt, false));
    EXPECT_TRUE(gate.Reconcile(operation, operation.Control, true, true, false));
    EXPECT_EQ(gate.Phase(), PveOperationPhase::NativeObserved);
    EXPECT_FALSE(gate.TakeDispatch(operation.Control, lease, 10001));
    EXPECT_TRUE(gate.ObserveNativeAckCommit(operation, operation.Control, PveCommitOutcome::Committed));
}

TEST(PveRunModelTest, ReconciledMissingEffectMayDispatchOnlyWhileTheNativeFenceAndLeaseRemainValid)
{
    auto operation = Operation();
    auto lease = Lease(operation.Control);
    PveOperationGate gate;
    ASSERT_TRUE(gate.Begin(operation));
    EXPECT_FALSE(gate.ObserveCommit(operation, operation.Control, PveCommitOutcome::Unknown));
    ASSERT_TRUE(gate.Reconcile(operation, operation.Control, true, false, false));
    lease.Quarantine();
    EXPECT_FALSE(gate.TakeDispatch(operation.Control, lease, 10000));
    ASSERT_TRUE(lease.Acknowledge(operation.Control, 11000, 12000));
    EXPECT_TRUE(gate.TakeDispatch(operation.Control, lease, 12000));
}

TEST(PveRunModelTest, ConfirmedRollbacksHaveABoundedRetryBudgetAndKeepTheirOperationIdentity)
{
    auto operation = Operation();
    PveOperationGate gate;
    ASSERT_TRUE(gate.Begin(operation));
    for (std::size_t retry = 0; retry < 3; ++retry)
    {
        EXPECT_FALSE(gate.ObserveCommit(operation, operation.Control, PveCommitOutcome::RolledBack));
        ASSERT_TRUE(gate.Retry(operation, operation.Control));
        EXPECT_EQ(gate.Fence().Operation, operation.Operation);
    }
    EXPECT_FALSE(gate.ObserveCommit(operation, operation.Control, PveCommitOutcome::RolledBack));
    EXPECT_FALSE(gate.Retry(operation, operation.Control));
    EXPECT_EQ(gate.Retries(), 3u);
}

TEST(PveRunModelTest, UnknownIdentitiesAndRevisionOverflowNeverOpenTheGate)
{
    PveOperationGate gate;
    auto operation = Operation();
    operation.ExpectedRevision = std::numeric_limits<std::uint64_t>::max();
    EXPECT_FALSE(gate.Begin(operation));
    operation = Operation();
    operation.Control.Boot = {};
    EXPECT_FALSE(gate.Begin(operation));
    EXPECT_FALSE(gate.Begin({}));
}
