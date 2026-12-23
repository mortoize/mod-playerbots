/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <errmsg.h>
#include <mysqld_error.h>

#include <future>
#include <limits>

#include "PlayerbotsDatabase.h"
#include "PveTransaction.h"
#include "PveWriteQueue.h"
#include "gtest/gtest.h"

using namespace PlayerbotPve;

TEST(PveWriteQueueTest, AggregatePermitsRejectUnknownWitnessesAndNeverReviveAfterAnActorChanges)
{
    PveAuthoritySource first;
    PveAuthoritySource second;
    auto initial = first.Capture();
    auto other = second.Capture();
    EXPECT_FALSE(PveWritePermit::ForWitnesses({}));
    EXPECT_FALSE(PveWritePermit::ForWitnesses({{}}));
    EXPECT_FALSE(
        PveWritePermit::ForWitnesses(std::vector<PveAuthorityWitness>(PveWritePermit::MaximumWitnesses + 1, initial)));
    auto permit = PveWritePermit::ForWitnesses({initial, other});
    ASSERT_TRUE(permit);
    first.Revoke();
    EXPECT_FALSE(permit->IsValid());
    auto replacement = first.Capture();
    EXPECT_FALSE(permit->IsValid());
    auto next = PveWritePermit::ForWitnesses({replacement, other});
    ASSERT_TRUE(next);
    EXPECT_TRUE(next->IsValid());
    second.Revoke();
    EXPECT_FALSE(next->IsValid());
}

TEST(PveWriteQueueTest, AWorkerReadsRevocationFromPublishedValuesWithoutTheActorOrWorldCallback)
{
    auto source = std::make_unique<PveAuthoritySource>();
    auto permit = PveWritePermit::ForWitnesses({source->Capture()});
    ASSERT_TRUE(permit);
    std::promise<void> revoked;
    auto observed = std::async(std::launch::async,
                               [permit, ready = revoked.get_future()]()
                               {
                                   ready.wait();
                                   return permit->IsValid();
                               });
    source.reset();
    revoked.set_value();
    EXPECT_FALSE(observed.get());
}

TEST(PveWriteQueueTest, ATwentyFiveActorRaidCanAlsoFenceItsNativeGroupAndRunPolicy)
{
    std::vector<std::unique_ptr<PveAuthoritySource>> sources;
    std::vector<PveAuthorityWitness> witnesses;
    for (std::size_t index = 0; index < 27; ++index)
    {
        sources.push_back(std::make_unique<PveAuthoritySource>());
        witnesses.push_back(sources.back()->Capture());
    }
    auto permit = PveWritePermit::ForWitnesses(witnesses);
    ASSERT_TRUE(permit);
    EXPECT_TRUE(permit->IsValid());
    sources[25]->Revoke();
    EXPECT_FALSE(permit->IsValid());
}

namespace
{
PveReserveRequest QueueRequest(std::uint8_t id = 1);
}

TEST(PveWriteQueueTest, AnUnavailablePoolUsesBoundedAdmissionBackoffWithoutDatabaseAttempts)
{
    PlayerbotsDatabasePool pool;
    PveRunRepository repository(pool);
    PveWriteQueue queue(repository, [](auto) { return std::numeric_limits<std::uint32_t>::max(); });
    std::optional<PveWriteResult> completed;
    auto ticket = queue.Submit(
        QueueRequest(), std::make_shared<PveWritePermit>(), [](auto const&) { return true; },
        [&](auto const& result) { completed = result; });
    ASSERT_TRUE(ticket);
    std::array<std::uint64_t, 4> times{1000, 1120, 1480, 2560};
    for (std::size_t index = 0; index < times.size(); ++index)
    {
        ASSERT_TRUE(queue.Update(times[index]));
        if (index + 1 < times.size())
        {
            ASSERT_FALSE(completed);
            EXPECT_EQ(queue.Inspect(*ticket)->NotBefore, times[index + 1]);
            EXPECT_EQ(queue.Inspect(*ticket)->Attempts, 0u);
            ASSERT_TRUE(queue.Update(times[index + 1] - 1));
        }
    }
    ASSERT_TRUE(completed);
    EXPECT_EQ(completed->Status, PveWriteStatus::Unavailable);
    EXPECT_EQ(completed->Attempts, 0u);
    EXPECT_FALSE(completed->Database);
    EXPECT_EQ(queue.Pending(), 0u);
}

TEST(PveWriteQueueTest, OneRunOwnsOneSlotAndTheQueueHasAFixedCapacity)
{
    PlayerbotsDatabasePool pool;
    PveRunRepository repository(pool);
    PveWriteQueue queue(repository);
    auto done = [](auto const&) {};
    auto valid = [](auto const&) { return true; };
    auto ticket = queue.Submit(QueueRequest(), std::make_shared<PveWritePermit>(), valid, done);
    ASSERT_TRUE(ticket);
    auto duplicate = QueueRequest();
    ++duplicate.Run.Control.AuthorityEpoch;
    EXPECT_FALSE(queue.Submit(duplicate, std::make_shared<PveWritePermit>(), valid, done));
    for (std::uint8_t id = 2; id <= PveWriteQueue::MaximumPending; ++id)
        ASSERT_TRUE(queue.Submit(QueueRequest(id), std::make_shared<PveWritePermit>(), valid, done));
    EXPECT_EQ(queue.Pending(), PveWriteQueue::MaximumPending);
    EXPECT_FALSE(queue.Submit(QueueRequest(100), std::make_shared<PveWritePermit>(), valid, done));
    EXPECT_FALSE(queue.AcknowledgeReconciled(*ticket));
    EXPECT_FALSE(queue.Revoke(999));
    EXPECT_FALSE(queue.Inspect(999));
    EXPECT_TRUE(queue.Revoke(*ticket));
    ASSERT_TRUE(queue.Update(1000));
    EXPECT_EQ(queue.Pending(), PveWriteQueue::MaximumPending - 1);
}

TEST(PveWriteQueueTest, DeadlineOverflowClockRegressionAndReentrantUpdatesCannotSubmitWork)
{
    PlayerbotsDatabasePool pool;
    PveRunRepository repository(pool);
    PveWriteQueue queue(repository);
    auto now = std::numeric_limits<std::uint64_t>::max() - 10;
    std::optional<PveWriteResult> completed;
    ASSERT_TRUE(queue.Submit(
        QueueRequest(), std::make_shared<PveWritePermit>(), [](auto const&) { return true; },
        [&](auto const& result)
        {
            EXPECT_FALSE(queue.Update(now));
            completed = result;
        }));
    ASSERT_TRUE(queue.Update(now));
    ASSERT_TRUE(completed);
    EXPECT_EQ(completed->Status, PveWriteStatus::Unavailable);
    EXPECT_EQ(completed->Attempts, 0u);
    EXPECT_FALSE(queue.Update(now - 1));
    EXPECT_EQ(repository.Pending(), 0u);
}

TEST(PveWriteQueueTest, DestructionRevokesWorkAndInvalidAdmissionDoesNotProduceACompletion)
{
    PlayerbotsDatabasePool pool;
    PveRunRepository repository(pool);
    auto permit = std::make_shared<PveWritePermit>();
    auto valid = [](auto const&) { return true; };
    auto unexpected = [](auto const&) { ADD_FAILURE() << "Invalid or destroyed work produced a completion"; };
    {
        PveWriteQueue queue(repository);
        EXPECT_FALSE(queue.Submit(QueueRequest(), {}, valid, unexpected));
        EXPECT_FALSE(queue.Submit(QueueRequest(), permit, {}, unexpected));
        EXPECT_FALSE(queue.Submit(QueueRequest(), permit, valid, {}));
        EXPECT_FALSE(queue.Submit(PveReserveRequest{}, permit, valid, unexpected));
        ASSERT_TRUE(queue.Submit(QueueRequest(), permit, valid, unexpected));
    }
    EXPECT_FALSE(permit->IsValid());
    EXPECT_EQ(repository.Pending(), 0u);
}

namespace
{
PveReserveRequest QueueRequest(std::uint8_t id)
{
    PveReserveRequest request;
    request.Run.Control.Realm = 42;
    request.Run.Control.Run.Bytes.back() = id;
    request.Run.Control.Boot.Bytes.back() = 99;
    request.Run.Control.AuthorityEpoch = request.Run.Control.ParticipantRevision = 1;
    request.Run.Profile = "utgarde-keep-normal";
    request.Run.ProfileVersion = 1;
    request.Event.Operation.Bytes.back() = 80;
    for (std::uint64_t guid = 1; guid <= 5; ++guid)
    {
        PveLeaseParticipant member;
        member.Guid = guid;
        member.SessionEpoch = member.AiEpoch = member.ControlEpoch = 1;
        member.Role = guid == 1 ? PveMemberRole::Tank : guid == 2 ? PveMemberRole::Healer : PveMemberRole::Damage;
        request.Participants.push_back(member);
    }
    return request;
}

class PveAttemptConnection : public PlayerbotsDatabaseConnection
{
public:
    explicit PveAttemptConnection(MySQLConnectionInfo& info) : PlayerbotsDatabaseConnection(info) {}
    TransactionExecutionResult Next;
    int Error = 0;
    uint32 Calls = 0;

protected:
    int ExecutePveAttempt(std::shared_ptr<TransactionBase> const&, TransactionExecutionResult& result) override
    {
        ++Calls;
        result = Next;
        return Error;
    }
};

class PveAttemptTask : public TransactionWithResultTask
{
public:
    using TransactionWithResultTask::TransactionWithResultTask;
    bool Run(MySQLConnection& connection)
    {
        SetConnection(&connection);
        return Execute();
    }
};

class PveTransactionAttemptTest : public testing::Test
{
protected:
    void SetUp() override
    {
        Connection.Next.Outcome = TransactionOutcome::Committed;
        Connection.Next.Failure = TransactionFailure::None;
        Connection.Next.Phase = TransactionPhase::Commit;
        Connection.Next.Attempts = 1;
        Connection.Next.ConnectionId = 42;
    }

    void Deadlock()
    {
        Connection.Next.Outcome = TransactionOutcome::NotCommitted;
        Connection.Next.Failure = TransactionFailure::StatementFailed;
        Connection.Next.Phase = TransactionPhase::Statement;
        Connection.Next.ErrorCode = ER_LOCK_DEADLOCK;
        Connection.Error = ER_LOCK_DEADLOCK;
    }

    MySQLConnectionInfo Info{".;/unused-pve-test.sock;unused;;unused"};
    PveAttemptConnection Connection{Info};
    std::shared_ptr<PveTransaction> Batch = std::make_shared<PveTransaction>();
};

TEST_F(PveTransactionAttemptTest, ACommittedPveTransactionKeepsItsNativeResult)
{
    TransactionExecutionResult result;
    EXPECT_EQ(ExecuteTransactionWithDeadlockRetry(Connection, Batch, result, TransactionRetryMode::Asynchronous), 0);
    EXPECT_EQ(Connection.Calls, 1u);
    EXPECT_TRUE(result.IsCommitted());
    EXPECT_EQ(Batch->ResultForCallback(result).ConnectionId, 42u);
}

TEST_F(PveTransactionAttemptTest, TheCoreDeadlockLoopDoesNotReplayAPveAttempt)
{
    Deadlock();
    TransactionExecutionResult result;
    EXPECT_EQ(ExecuteTransactionWithDeadlockRetry(Connection, Batch, result, TransactionRetryMode::Asynchronous),
              ER_LOCK_DEADLOCK);
    EXPECT_EQ(Connection.Calls, 1u);
    EXPECT_FALSE(result.CanRetryDeadlock());
    auto reported = Batch->ResultForCallback(result);
    EXPECT_TRUE(reported.CanRetryDeadlock());
    EXPECT_EQ(reported.Failure, TransactionFailure::StatementFailed);
    EXPECT_EQ(reported.Phase, TransactionPhase::Statement);
    EXPECT_EQ(reported.ErrorCode, ER_LOCK_DEADLOCK);
    EXPECT_EQ(reported.Attempts, 1u);
    EXPECT_EQ(reported.ConnectionId, 42u);
}

TEST_F(PveTransactionAttemptTest, AnIndeterminateCommitNeverBecomesARetryableRollback)
{
    Connection.Next.Outcome = TransactionOutcome::Indeterminate;
    Connection.Next.Failure = TransactionFailure::CommitFailed;
    Connection.Next.ErrorCode = CR_SERVER_LOST;
    Connection.Error = CR_SERVER_LOST;
    TransactionExecutionResult result;
    EXPECT_EQ(ExecuteTransactionWithDeadlockRetry(Connection, Batch, result, TransactionRetryMode::Asynchronous),
              CR_SERVER_LOST);
    EXPECT_EQ(Connection.Calls, 1u);
    auto reported = Batch->ResultForCallback(result);
    EXPECT_EQ(reported.Outcome, TransactionOutcome::Indeterminate);
    EXPECT_EQ(reported.Failure, TransactionFailure::CommitFailed);
    EXPECT_EQ(reported.ErrorCode, CR_SERVER_LOST);
    EXPECT_FALSE(reported.CanRetryDeadlock());
}

TEST_F(PveTransactionAttemptTest, ARejectedGuardKeepsItsDefiniteNativeFailure)
{
    Connection.Next.Outcome = TransactionOutcome::NotCommitted;
    Connection.Next.Failure = TransactionFailure::GuardRejected;
    Connection.Next.Phase = TransactionPhase::Guard;
    Connection.Error = 1;
    TransactionExecutionResult result;
    EXPECT_NE(ExecuteTransactionWithDeadlockRetry(Connection, Batch, result, TransactionRetryMode::Asynchronous), 0);
    EXPECT_EQ(Connection.Calls, 1u);
    EXPECT_EQ(Batch->ResultForCallback(result).Failure, TransactionFailure::GuardRejected);
}

TEST_F(PveTransactionAttemptTest, TheSameTransactionCannotBeSubmittedTwice)
{
    EXPECT_TRUE(Batch->ClaimSubmission());
    EXPECT_FALSE(Batch->ClaimSubmission());
}

TEST_F(PveTransactionAttemptTest, AConsumedTransactionCannotBeSubmittedAsAnotherAttempt)
{
    TransactionExecutionResult result;
    ASSERT_EQ(Connection.ExecuteTransaction(Batch, &result), 0);
    EXPECT_FALSE(Batch->ClaimSubmission());
    EXPECT_NE(Connection.ExecuteTransaction(Batch, &result), 0);
    EXPECT_EQ(Connection.Calls, 1u);
    EXPECT_EQ(result.Outcome, TransactionOutcome::NotCommitted);
    EXPECT_EQ(result.Failure, TransactionFailure::Cancelled);
}

TEST_F(PveTransactionAttemptTest, TheActualNativeTaskCallbackCanReportTheOriginalDeadlock)
{
    Deadlock();
    auto task = std::make_unique<PveAttemptTask>(Batch);
    auto callback = task->GetCallback();
    ASSERT_FALSE(task->Run(Connection));
    task.reset();
    bool completed = false;
    callback.AfterCompleteDetailed(
        [&](TransactionExecutionResult const& result)
        {
            auto reported = Batch->ResultForCallback(result);
            EXPECT_EQ(reported.Outcome, TransactionOutcome::NotCommitted);
            EXPECT_EQ(reported.ErrorCode, ER_LOCK_DEADLOCK);
            EXPECT_EQ(reported.Attempts, 1u);
            completed = true;
        });
    EXPECT_TRUE(callback.InvokeIfReady());
    EXPECT_TRUE(completed);
    EXPECT_EQ(Connection.Calls, 1u);
}

TEST_F(PveTransactionAttemptTest, ADroppedNativeTaskDoesNotInventACommittedAttempt)
{
    auto task = std::make_unique<PveAttemptTask>(Batch);
    auto callback = task->GetCallback();
    task.reset();
    bool completed = false;
    callback.AfterCompleteDetailed(
        [&](TransactionExecutionResult const& result)
        {
            auto reported = Batch->ResultForCallback(result);
            EXPECT_EQ(reported.Outcome, TransactionOutcome::NotCommitted);
            EXPECT_EQ(reported.Failure, TransactionFailure::Cancelled);
            completed = true;
        });
    EXPECT_TRUE(callback.InvokeIfReady());
    EXPECT_TRUE(completed);
    EXPECT_EQ(Connection.Calls, 0u);
}
}  // namespace
