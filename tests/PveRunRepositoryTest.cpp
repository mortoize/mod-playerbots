/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <errmsg.h>
#include <mysqld_error.h>

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <memory>
#include <thread>

#include "DBCEnums.h"
#include "MySQLPreparedStatement.h"
#include "MySQLThreading.h"
#include "PveCurrentRunRecovery.h"
#include "PveNativeGroupPersistence.h"
#include "PveRunControllerFixture.h"
#include "PveRunRecovery.h"
#include "PveRunRepository.h"
#include "PveRunStatements.h"
#include "PveWriteQueue.h"
#include "QueryResult.h"
#include "gtest/gtest.h"

using namespace PlayerbotPve;

namespace
{
PveId Id(std::uint8_t value)
{
    PveId id;
    id.Bytes.back() = value;
    return id;
}

class PveTestConnection : public PlayerbotsDatabaseConnection
{
public:
    explicit PveTestConnection(MySQLConnectionInfo& info) : PlayerbotsDatabaseConnection(info) {}
    PveTestConnection(ProducerConsumerQueue<SQLOperation*>* queue, MySQLConnectionInfo& info,
                      std::shared_ptr<std::atomic<bool>> deadlock = {},
                      std::shared_ptr<std::atomic<bool>> lostCommit = {})
        : PlayerbotsDatabaseConnection(queue, info), _deadlock(std::move(deadlock)), _lostCommit(std::move(lostCommit))
    {
    }
    bool LoseCommitAcknowledgement = false;

    bool Execute(std::string_view sql) override
    {
        bool success = MySQLConnection::Execute(sql);
        if (success && sql == "COMMIT" && (LoseCommitAcknowledgement || (_lostCommit && _lostCommit->exchange(false))))
        {
            LoseCommitAcknowledgement = false;
            _lastStatementError = CR_SERVER_LOST;
            _lastQuerySucceeded = false;
            return false;
        }
        return success;
    }

protected:
    int ExecutePveAttempt(std::shared_ptr<TransactionBase> const& transaction,
                          TransactionExecutionResult& result) override
    {
        if (_deadlock && _deadlock->exchange(false))
        {
            result = {};
            result.Outcome = TransactionOutcome::NotCommitted;
            result.Phase = TransactionPhase::Statement;
            result.Failure = TransactionFailure::StatementFailed;
            result.ErrorCode = ER_LOCK_DEADLOCK;
            result.Attempts = 1;
            result.ConnectionId = GetTransactionConnectionId();
            return ER_LOCK_DEADLOCK;
        }
        return PlayerbotsDatabaseConnection::ExecutePveAttempt(transaction, result);
    }

    void DoPrepareStatements() override
    {
        m_stmts.resize(MAX_PLAYERBOTS_STATEMENTS);
        for (auto const& definition : PveStatements)
            PrepareStatement(definition.Index, definition.Sql, CONNECTION_BOTH);
    }

private:
    std::shared_ptr<std::atomic<bool>> _deadlock;
    std::shared_ptr<std::atomic<bool>> _lostCommit;
};

class PveTestPool : public PlayerbotsDatabasePool
{
public:
    std::shared_ptr<std::atomic<bool>> DeadlockNext = std::make_shared<std::atomic<bool>>(false);
    std::shared_ptr<std::atomic<bool>> LostCommitNext = std::make_shared<std::atomic<bool>>(false);

protected:
    MySQLConnection* CreateConnection(MySQLConnectionInfo& info) override { return new PveTestConnection(info); }
    MySQLConnection* CreateAsyncConnection(ProducerConsumerQueue<SQLOperation*>* queue,
                                           MySQLConnectionInfo& info) override
    {
        return new PveTestConnection(queue, info, DeadlockNext, LostCommitNext);
    }
};

class PveRunRepositoryTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        auto setting = std::getenv("PLAYERBOTS_PVE_TEST_DB");
        if (!setting || !*setting)
            GTEST_SKIP() << "Private native MySQL fixture is not selected";
        Info = std::make_unique<MySQLConnectionInfo>(setting);
        ASSERT_EQ(Info->database, "playerbots_pve_test");
        ASSERT_EQ(Info->host, ".");
        ASSERT_EQ(Info->port_or_socket, "/pve-db/mysql.sock");
        MySQL::Library_Init();
        Writer = std::make_unique<PveTestConnection>(*Info);
        Observer = std::make_unique<PveTestConnection>(*Info);
        ASSERT_EQ(Writer->Open(), 0u);
        ASSERT_EQ(Observer->Open(), 0u);
        ASSERT_TRUE(Writer->PrepareStatements());
        ASSERT_TRUE(Observer->Execute("DELETE FROM playerbots_pve_events"));
        ASSERT_TRUE(Observer->Execute("DELETE FROM playerbots_pve_members"));
        ASSERT_TRUE(Observer->Execute("DELETE FROM playerbots_pve_leases"));
        ASSERT_TRUE(Observer->Execute("DELETE FROM playerbots_pve_runs"));
    }

    void PrepareQueuedDestinationResolution(PveReserveRequest& request, PveRunRecord& run)
    {
        request = Request();
        request.Run.Profile = "rdf-random-normal";
        request.Run.Map = 0;
        ASSERT_EQ(Execute(PveRunRepository::Reserve(request, Permit)).Outcome, TransactionOutcome::Committed);
        run = Committed(request);
        auto event = request.Event;
        event.Step = "group-created";
        ASSERT_EQ(Execute(PveRunRepository::Acknowledge(run, event, 555, Permit)).Outcome,
                  TransactionOutcome::Committed);
        run.Revision = run.EventSequence = 2;
        run.GroupGuid = 555;
        PveTransitionRequest queue;
        queue.Expected = run;
        queue.Event.Operation = Id(90);
        queue.Event.Step = "rdf-queue";
        queue.Participants = Owned(request);
        queue.NextState = PveRunState::Queued;
        queue.NextMode = PveControlMode::Autonomous;
        ASSERT_EQ(Execute(PveRunRepository::Advance(queue, Permit)).Outcome, TransactionOutcome::Committed);
        run.State = PveRunState::Queued;
        run.Revision = run.EventSequence = 3;
    }

    void PrepareRdfCompletion(PveRecordCompletionRequest& completion)
    {
        PveReserveRequest reservation;
        PveRunRecord run;
        ASSERT_NO_FATAL_FAILURE(PrepareQueuedDestinationResolution(reservation, run));
        PveResolveDestinationRequest resolve;
        resolve.Expected = run;
        resolve.Event = {Id(91), "rdf-destination", "", 0, 202};
        resolve.Participants = Owned(reservation);
        resolve.Destination = {202, 574, 0, "UK", 1};
        ASSERT_EQ(Execute(PveRunRepository::ResolveDestination(resolve, Permit)).Outcome,
                  TransactionOutcome::Committed);
        run.Profile = "UK";
        run.ProfileVersion = 1;
        run.Map = 574;
        run.State = PveRunState::Entering;
        run.Revision = run.EventSequence = 4;
        PveRecordArrivalRequest arrival{run, {Id(92), "rdf-arrival", "", 0, 8001}, Owned(reservation), 8001};
        ASSERT_EQ(Execute(PveRunRepository::RecordArrival(arrival, Permit)).Outcome, TransactionOutcome::Committed);
        run.State = PveRunState::Staging;
        run.Instance = 8001;
        run.Revision = run.EventSequence = 5;
        completion = {
            run, {Id(93), "rdf-native-completed", "native-finished=5;notifications=5", 0, 8001}, Owned(reservation)};
    }

    void PrepareCompletedRdfCleanup(std::shared_ptr<PveRunCleanupContext>& context)
    {
        PveRecordCompletionRequest completion;
        ASSERT_NO_FATAL_FAILURE(PrepareRdfCompletion(completion));
        ASSERT_EQ(Execute(PveRunRepository::RecordCompletion(completion, Permit)).Outcome,
                  TransactionOutcome::Committed);
        auto run = completion.Expected;
        run.State = PveRunState::Completed;
        run.Revision = run.EventSequence = 6;
        PveTransitionRequest returning;
        returning.Expected = run;
        returning.Event = {Id(94), "rdf-return-start", "", 0, run.Instance};
        returning.Participants = completion.Participants;
        returning.NextState = PveRunState::Returning;
        returning.NextMode = PveControlMode::Autonomous;
        returning.Map = run.Map;
        returning.Instance = run.Instance;
        ASSERT_EQ(Execute(PveRunRepository::Advance(returning, Permit)).Outcome, TransactionOutcome::Committed);
        run.State = PveRunState::Returning;
        run.Revision = run.EventSequence = 7;
        returning.Expected = run;
        returning.Event = {Id(95), "rdf-group-cleanup", "supplied-five-native-exit-acks", 0, run.GroupGuid};
        ASSERT_EQ(Execute(PveRunRepository::Advance(returning, Permit)).Outcome, TransactionOutcome::Committed);
        // This DB-only scene supplies stopped native/exit facts; the original World verifies their production path.
        context = std::make_shared<PveRunCleanupContext>();
        context->Control = run.Control;
        context->ReservationOperation = Id(11);
        context->ReservationStep = "reserve";
        context->ReservationAcknowledged = true;
        context->NativeGroup = run.GroupGuid;
        context->Native = PveCleanupNativeDisposition::KnownGroup;
        context->Participants = completion.Participants;
        context->Authority = std::make_shared<std::atomic<bool>>(true);
        context->CompletedRdfReturn = true;
        context->ExpectedRevision = 8;
        context->NativeCleanupOperation = Id(95);
        context->NativeCleanupBefore =
            PveNativeGroupPersistenceSnapshot{555, true, 1, true, 202, 6, {1, 2, 3, 4, 5}, 1000, 1000};
        ASSERT_TRUE(context->IsCurrent());
    }

    bool PumpCompletedRdfCleanup(PveCurrentRunRecovery& recovery, std::function<bool()> const& done)
    {
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        do
        {
            recovery.Update(1000);
            if (done())
                return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        } while (std::chrono::steady_clock::now() < deadline);
        return false;
    }

    void PrepareNativeGroupPersistenceRows()
    {
        // Only the original columns read by the adapter are supplied in this private schema.
        ASSERT_TRUE(
            Observer->Execute("CREATE TABLE IF NOT EXISTS `groups` "
                              "(guid INT UNSIGNED PRIMARY KEY,leaderGuid INT UNSIGNED NOT NULL) ENGINE=InnoDB"));
        ASSERT_TRUE(Observer->Execute(
            "CREATE TABLE IF NOT EXISTS group_member "
            "(guid INT UNSIGNED,memberGuid INT UNSIGNED,PRIMARY KEY(guid,memberGuid)) ENGINE=InnoDB"));
        ASSERT_TRUE(
            Observer->Execute("CREATE TABLE IF NOT EXISTS lfg_data "
                              "(guid INT UNSIGNED PRIMARY KEY,dungeon INT UNSIGNED,state INT UNSIGNED) ENGINE=InnoDB"));
        ASSERT_TRUE(Observer->Execute("DELETE FROM `groups`"));
        ASSERT_TRUE(Observer->Execute("DELETE FROM group_member"));
        ASSERT_TRUE(Observer->Execute("DELETE FROM lfg_data"));
    }

    bool PumpNativeGroupPersistence(PveNativeGroupPersistence& reader, std::function<bool()> const& done)
    {
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        do
        {
            reader.Update();
            if (done())
                return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        } while (std::chrono::steady_clock::now() < deadline);
        return false;
    }

    PveReserveRequest Request(std::uint8_t id = 1, std::uint64_t offset = 0)
    {
        PveReserveRequest request;
        request.Run.Control = {42, Id(id), Id(99), 1, 1};
        request.Run.Profile = "utgarde-keep-normal";
        request.Run.ProfileVersion = 1;
        request.Run.Map = 574;
        request.Event.Operation = Id(id + 10);
        request.Event.Step = "reserve";
        for (std::uint64_t index = 0; index < 5; ++index)
        {
            PveLeaseParticipant member;
            member.Guid = (std::uint64_t{1} << 48) + offset + index + 1;
            member.SessionEpoch = 2;
            member.AiEpoch = 3;
            member.ControlEpoch = 4;
            member.Role = index == 0 ? PveMemberRole::Tank : index == 1 ? PveMemberRole::Healer : PveMemberRole::Damage;
            request.Participants.push_back(member);
        }
        return request;
    }

    PveRunRecord Committed(PveReserveRequest const& request)
    {
        auto run = request.Run;
        run.Revision = 1;
        run.EventSequence = 1;
        run.LeaseCount = static_cast<std::uint8_t>(request.Participants.size());
        return run;
    }

    std::vector<PveLeaseParticipant> Owned(PveReserveRequest const& request)
    {
        auto members = request.Participants;
        for (auto& member : members)
            ++member.Generation;
        return members;
    }

    TransactionExecutionResult Execute(PlayerbotsDatabaseTransaction const& transaction)
    {
        TransactionExecutionResult result;
        if (!transaction)
        {
            ADD_FAILURE() << "Transaction validation failed";
            return result;
        }
        Writer->ExecuteTransaction(transaction, &result);
        return result;
    }

    std::uint64_t Scalar(std::string_view sql)
    {
        std::unique_ptr<ResultSet> result(Observer->Query(sql));
        if (!result || !result->NextRow())
        {
            ADD_FAILURE() << "Private observer query failed";
            return std::numeric_limits<std::uint64_t>::max();
        }
        return result->Fetch()[0].Get<std::uint64_t>();
    }

    bool Pump(PveWriteQueue& queue, std::uint64_t now, std::function<bool()> const& done)
    {
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        do
        {
            if (!queue.Update(now))
                return false;
            if (done())
                return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        } while (std::chrono::steady_clock::now() < deadline);
        return false;
    }

    bool Pump(PveRunRecovery& recovery, std::uint64_t now, std::function<bool()> const& done)
    {
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        do
        {
            recovery.Update(now);
            if (done())
                return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        } while (std::chrono::steady_clock::now() < deadline);
        return false;
    }

    bool Pump(PveRunController& controller, std::uint64_t now, std::function<bool()> const& done)
    {
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        do
        {
            if (!controller.Update(now))
                return false;
            if (done())
                return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        } while (std::chrono::steady_clock::now() < deadline);
        return false;
    }

    bool PrepareQuarantined(PveRunController& controller, PveRunProposal const& proposal)
    {
        if (!controller.Submit(proposal, 20, 1000) ||
            !Pump(controller, 1000,
                  [&]
                  {
                      auto progress = controller.Inspect(proposal.Reservation.Run.Control.Run);
                      return progress && progress->Phase == PveAdmissionPhase::GroupCreated;
                  }))
            return false;
        controller.Stop();
        return true;
    }

    bool PrepareUnknownReservation(PveTestPool& pool, PveRunController& controller, PveRunProposal const& proposal)
    {
        pool.LostCommitNext->store(true);
        return controller.Submit(proposal, 20, 1000) &&
               Pump(controller, 1000,
                    [&]
                    {
                        auto progress = controller.Inspect(proposal.Reservation.Run.Control.Run);
                        return progress && progress->Phase == PveAdmissionPhase::Quarantined;
                    });
    }

    PveCurrentRecoveryHooks CleanupHooks(PveRunController& controller)
    {
        return {[&controller] { return controller.QuarantinedCleanupRuns(); }, [&controller](PveId const& run)
                { return controller.CaptureCleanup(run); }, [&controller](PveControlFence const& fence)
                { return controller.AcknowledgeReleased(fence, true, true); }};
    }

    bool Pump(PveRunController& controller, PveCurrentRunRecovery& recovery, std::uint64_t now,
              std::function<bool()> const& done)
    {
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        do
        {
            if (!controller.Update(now))
                return false;
            recovery.Update(now);
            if (done())
                return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        } while (std::chrono::steady_clock::now() < deadline);
        return false;
    }

    std::shared_ptr<PveWritePermit> Permit = std::make_shared<PveWritePermit>();
    std::unique_ptr<MySQLConnectionInfo> Info;
    std::unique_ptr<PveTestConnection> Writer;
    std::unique_ptr<PveTestConnection> Observer;
};
}  // namespace

TEST_F(PveRunRepositoryTest, ReservationStoresAllMembersAndFullGuidsAtomically)
{
    auto request = Request();
    std::reverse(request.Participants.begin(), request.Participants.end());
    auto batch = PveRunRepository::Reserve(request, Permit);
    ASSERT_TRUE(batch);
    auto const& queries = batch->GetQueriesForTest();
    for (std::size_t index = 0; index < 5; ++index)
    {
        auto statement = std::get<PreparedStatementBase*>(queries[index * 2].element);
        EXPECT_EQ(std::get<std::uint64_t>(statement->GetParameters()[1].data), (std::uint64_t{1} << 48) + index + 1);
        EXPECT_EQ(queries[index * 2 + 1].type, SQL_ELEMENT_GUARD);
    }
    EXPECT_EQ(Execute(batch).Outcome, TransactionOutcome::Committed);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=1 AND run_id IS NOT NULL"), 5u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_members WHERE member_guid>281474976710656"), 5u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE seq=1 AND event_kind=1"), 1u);
}

TEST_F(PveRunRepositoryTest, ReservationPersistsTheExactBindingFingerprintWithEveryLease)
{
    auto request = Request();
    PveNativeBindingSnapshot bindings;
    bindings.Map = request.Run.Map;
    bindings.Leader = request.Participants.front().Guid;
    for (auto const& member : request.Participants)
        bindings.Members.push_back({member.Guid, member.SessionEpoch});
    std::array snapshots{bindings};
    auto fingerprint = PveNativeBindingFingerprint(snapshots);
    ASSERT_TRUE(fingerprint);
    request.Event.Detail = *fingerprint;
    ASSERT_EQ(Execute(PveRunRepository::Reserve(request, Permit)).Outcome, TransactionOutcome::Committed);
    std::unique_ptr<ResultSet> result(Observer->Query("SELECT detail FROM playerbots_pve_events WHERE seq=1"));
    ASSERT_TRUE(result);
    ASSERT_TRUE(result->NextRow());
    EXPECT_EQ(result->Fetch()[0].Get<std::string>(), *fingerprint);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=1 AND run_id IS NOT NULL"), 5u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs WHERE instance_id=0 OR instance_id IS NULL"), 1u);
}

TEST_F(PveRunRepositoryTest, AMapOwnedWitnessRevokesAnAlreadyBuiltBatchBeforeTheNativeDriverStartsIt)
{
    PveAuthoritySource source;
    auto permit = PveWritePermit::ForWitnesses({source.Capture()});
    ASSERT_TRUE(permit);
    auto transaction = PveRunRepository::Reserve(Request(), permit);
    ASSERT_TRUE(transaction);
    source.Revoke();
    auto result = Execute(transaction);
    EXPECT_EQ(result.Outcome, TransactionOutcome::NotCommitted);
    EXPECT_EQ(result.Failure, TransactionFailure::GuardRejected);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs"), 0u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases"), 0u);
}

TEST_F(PveRunRepositoryTest, OneConflictingBotRollsBackTheWholeNewRoster)
{
    auto first = Request();
    ASSERT_EQ(Execute(PveRunRepository::Reserve(first, Permit)).Outcome, TransactionOutcome::Committed);
    auto second = Request(2, 10);
    second.Participants.back() = first.Participants.front();
    EXPECT_EQ(Execute(PveRunRepository::Reserve(second, Permit)).Failure, TransactionFailure::GuardRejected);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs"), 1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases"), 5u);
}

TEST_F(PveRunRepositoryTest, ExpiryNeedsNativeReconciliationAndKeepsIncreasingGeneration)
{
    auto request = Request();
    ASSERT_EQ(Execute(PveRunRepository::Reserve(request, Permit)).Outcome, TransactionOutcome::Committed);
    ASSERT_TRUE(
        Observer->Execute("UPDATE playerbots_pve_leases SET expires_at=DATE_SUB(UTC_TIMESTAMP(3),INTERVAL 1 SECOND)"));
    auto next = Request(2);
    for (auto& member : next.Participants)
        member.Generation = 1;
    EXPECT_EQ(Execute(PveRunRepository::Reserve(next, Permit)).Failure, TransactionFailure::GuardRejected);
    for (auto& member : next.Participants)
        member.ExpiredOwnershipReconciled = true;
    ASSERT_EQ(Execute(PveRunRepository::Reserve(next, Permit)).Outcome, TransactionOutcome::Committed);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=2"), 5u);
    EXPECT_EQ(
        Execute(PveRunRepository::Release(Committed(request), request.Event, Owned(request), true, Permit)).Failure,
        TransactionFailure::GuardRejected);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=2 AND run_id IS NOT NULL"), 5u);
}

TEST_F(PveRunRepositoryTest, LateReleaseCannotAffectANewOwner)
{
    auto request = Request();
    ASSERT_EQ(Execute(PveRunRepository::Reserve(request, Permit)).Outcome, TransactionOutcome::Committed);
    auto release = PveRunRepository::Release(Committed(request), request.Event, Owned(request), true, Permit);
    ASSERT_EQ(Execute(release).Outcome, TransactionOutcome::Committed);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=2 AND run_id IS NULL"), 5u);
    auto next = Request(2);
    for (auto& member : next.Participants)
        member.Generation = 2;
    ASSERT_EQ(Execute(PveRunRepository::Reserve(next, Permit)).Outcome, TransactionOutcome::Committed);
    auto late = PveRunRepository::Release(Committed(request), request.Event, Owned(request), true, Permit);
    EXPECT_EQ(Execute(late).Failure, TransactionFailure::GuardRejected);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=3 AND run_id IS NOT NULL"), 5u);
}

TEST_F(PveRunRepositoryTest, RenewDoesNotReviveAnExpiredLease)
{
    auto request = Request();
    ASSERT_EQ(Execute(PveRunRepository::Reserve(request, Permit)).Outcome, TransactionOutcome::Committed);
    ASSERT_TRUE(
        Observer->Execute("UPDATE playerbots_pve_leases SET expires_at=DATE_SUB(UTC_TIMESTAMP(3),INTERVAL 1 SECOND)"));
    EXPECT_EQ(Execute(PveRunRepository::Renew(Committed(request), Owned(request), Permit)).Failure,
              TransactionFailure::GuardRejected);
}

TEST_F(PveRunRepositoryTest, PartialRosterAndUnconfirmedCleanupCannotReleaseTheRun)
{
    auto request = Request();
    auto run = Committed(request);
    auto members = Owned(request);
    members.pop_back();
    EXPECT_FALSE(PveRunRepository::Renew(run, members, Permit));
    EXPECT_FALSE(PveRunRepository::Release(run, request.Event, members, true, Permit));
    EXPECT_FALSE(PveRunRepository::Release(run, request.Event, Owned(request), false, Permit));
    run.Revision = std::numeric_limits<std::uint64_t>::max();
    EXPECT_FALSE(PveRunRepository::Renew(run, Owned(request), Permit));
}

TEST_F(PveRunRepositoryTest, ReconciledReleaseRechecksExpiryAtExecutionAndKeepsTheNativeBindingUntilCommit)
{
    auto request = Request();
    ASSERT_EQ(Execute(PveRunRepository::Reserve(request, Permit)).Outcome, TransactionOutcome::Committed);
    auto run = Committed(request);
    ASSERT_EQ(Execute(PveRunRepository::Acknowledge(run, request.Event, 123, Permit)).Outcome,
              TransactionOutcome::Committed);
    run.GroupGuid = 123;
    run.Revision = run.EventSequence = 2;
    auto members = Owned(request);
    for (auto& member : members)
        member.ExpiredOwnershipReconciled = true;
    auto event = request.Event;
    event.Operation = Id(80);
    event.Step = "reconcile-native-clear";
    event.NativeReference = run.GroupGuid;
    EXPECT_EQ(Execute(PveRunRepository::ReleaseExpired(run, event, members, true, Permit)).Failure,
              TransactionFailure::GuardRejected);
    ASSERT_TRUE(
        Observer->Execute("UPDATE playerbots_pve_leases SET expires_at=DATE_SUB(UTC_TIMESTAMP(3),INTERVAL 1 SECOND)"));
    auto pending = PveRunRepository::ReleaseExpired(run, event, members, true, Permit);
    ASSERT_TRUE(pending);
    // Inject a changed lease timestamp after the caller's expiry observation. The executing
    // transaction must recheck current DB time instead of trusting that stale observation.
    ASSERT_TRUE(Observer->Execute(
        "UPDATE playerbots_pve_leases SET expires_at=DATE_ADD(UTC_TIMESTAMP(3),INTERVAL 90 SECOND) WHERE bot_guid=" +
        std::to_string(members.back().Guid)));
    EXPECT_EQ(Execute(pending).Failure, TransactionFailure::GuardRejected);
    EXPECT_EQ(Scalar("SELECT active_group_guid FROM playerbots_pve_runs"), 123u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=1 AND run_id IS NOT NULL"), 5u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events"), 2u);
    ASSERT_TRUE(
        Observer->Execute("UPDATE playerbots_pve_leases SET expires_at=DATE_SUB(UTC_TIMESTAMP(3),INTERVAL 1 SECOND)"));
    ASSERT_EQ(Execute(PveRunRepository::ReleaseExpired(run, event, members, true, Permit)).Outcome,
              TransactionOutcome::Committed);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs WHERE state=14 AND active_group_guid IS NULL"), 1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=2 AND run_id IS NULL"), 5u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE event_kind=6 AND native_ref=123"), 1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events"), 3u);
}

TEST_F(PveRunRepositoryTest, ExpiredReconciliationRequiresOneCompleteProofAndConfirmedNativeCleanup)
{
    auto request = Request();
    auto run = Committed(request);
    auto members = Owned(request);
    EXPECT_FALSE(PveRunRepository::ReleaseExpired(run, request.Event, members, true, Permit));
    members.front().ExpiredOwnershipReconciled = true;
    EXPECT_FALSE(PveRunRepository::ReleaseExpired(run, request.Event, members, true, Permit));
    for (auto& member : members)
        member.ExpiredOwnershipReconciled = true;
    EXPECT_FALSE(PveRunRepository::ReleaseExpired(run, request.Event, members, false, Permit));
}

TEST_F(PveRunRepositoryTest, ReconciledReleaseCanRetireTheLastLeaseGenerationWithoutResettingIt)
{
    auto request = Request();
    ASSERT_EQ(Execute(PveRunRepository::Reserve(request, Permit)).Outcome, TransactionOutcome::Committed);
    auto run = Committed(request);
    auto members = Owned(request);
    constexpr auto lastOwned = std::numeric_limits<std::uint64_t>::max() - 1;
    for (auto& member : members)
    {
        member.Generation = lastOwned;
        member.ExpiredOwnershipReconciled = true;
    }
    ASSERT_TRUE(
        Observer->Execute("UPDATE playerbots_pve_leases SET generation=18446744073709551614,"
                          "expires_at=DATE_SUB(UTC_TIMESTAMP(3),INTERVAL 1 SECOND)"));
    ASSERT_TRUE(Observer->Execute("UPDATE playerbots_pve_members SET lease_generation=18446744073709551614"));
    auto event = request.Event;
    event.Operation = Id(80);
    event.Step = "reconcile-native-clear";
    ASSERT_EQ(Execute(PveRunRepository::ReleaseExpired(run, event, members, true, Permit)).Outcome,
              TransactionOutcome::Committed);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=18446744073709551615 "
                     "AND run_id IS NULL"),
              5u);
    auto next = Request(2);
    for (auto& member : next.Participants)
        member.Generation = std::numeric_limits<std::uint64_t>::max();
    EXPECT_FALSE(PveRunRepository::Reserve(next, Permit));
}

TEST_F(PveRunRepositoryTest, AReconciledReservationDoesNotRequireExpiryAgainForNormalNativeCleanup)
{
    auto first = Request();
    ASSERT_EQ(Execute(PveRunRepository::Reserve(first, Permit)).Outcome, TransactionOutcome::Committed);
    ASSERT_TRUE(
        Observer->Execute("UPDATE playerbots_pve_leases SET expires_at=DATE_SUB(UTC_TIMESTAMP(3),INTERVAL 1 SECOND)"));
    auto next = Request(2);
    for (auto& member : next.Participants)
    {
        member.Generation = 1;
        member.ExpiredOwnershipReconciled = true;
    }
    ASSERT_EQ(Execute(PveRunRepository::Reserve(next, Permit)).Outcome, TransactionOutcome::Committed);
    auto members = Owned(next);
    ASSERT_TRUE(std::all_of(members.begin(), members.end(),
                            [](auto const& member) { return member.ExpiredOwnershipReconciled; }));
    auto event = next.Event;
    event.Operation = Id(80);
    event.Step = "native-cleanup";
    // The old-owner reconciliation proof is still present in the caller's DTO.
    // It must not turn this new live owner's ordinary release into an expired-only one.
    EXPECT_EQ(Execute(PveRunRepository::ReleaseExpired(Committed(next), event, members, true, Permit)).Failure,
              TransactionFailure::GuardRejected);
    ASSERT_EQ(Execute(PveRunRepository::Release(Committed(next), event, members, true, Permit)).Outcome,
              TransactionOutcome::Committed);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=3 AND run_id IS NULL"), 5u);
}

TEST_F(PveRunRepositoryTest, RecoveryReleasesOnlyAnExpiredOldBootAfterANativeClearProof)
{
    auto request = Request();
    ASSERT_EQ(Execute(PveRunRepository::Reserve(request, Permit)).Outcome, TransactionOutcome::Committed);
    ASSERT_EQ(Execute(PveRunRepository::Acknowledge(Committed(request), request.Event, 123, Permit)).Outcome,
              TransactionOutcome::Committed);
    ASSERT_TRUE(
        Observer->Execute("UPDATE playerbots_pve_leases SET expires_at=DATE_SUB(UTC_TIMESTAMP(3),INTERVAL 1 SECOND)"));
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    PveAuthoritySource native;
    unsigned probes = 0;
    PveRunRecovery recovery(
        repository, 42, Id(200),
        [&](PveStoredRun const& stored)
        {
            ++probes;
            EXPECT_EQ(stored.Run.Control.AuthorityEpoch, 0u);
            EXPECT_EQ(stored.Run.Control.ParticipantRevision, 0u);
            EXPECT_EQ(stored.Run.GroupGuid, 123u);
            return PveRecoveryNativeProof{PveRecoveryNativeState::Cleared, native.Capture()};
        },
        [] { return Id(240); });
    ASSERT_TRUE(Pump(recovery, 1000, [&] { return recovery.Statistics().StartupScanComplete; }));
    EXPECT_EQ(probes, 1u);
    EXPECT_EQ(recovery.Statistics().Released, 1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs WHERE state=14 AND active_group_guid IS NULL"), 1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=2 AND run_id IS NULL"), 5u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE event_kind=6 AND native_ref=123"), 1u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, RecoveryDefersUnknownPresentRevokedAndCurrentBootRuns)
{
    for (std::uint8_t index = 1; index <= 4; ++index)
    {
        auto request = Request(index, index * 10);
        if (index == 4)
            request.Run.Control.Boot = Id(200);
        ASSERT_EQ(Execute(PveRunRepository::Reserve(request, Permit)).Outcome, TransactionOutcome::Committed);
        // This case observes an existing native incarnation, not an undispatched reservation.
        ASSERT_EQ(
            Execute(PveRunRepository::Acknowledge(Committed(request), request.Event, 1000 + index, Permit)).Outcome,
            TransactionOutcome::Committed);
    }
    ASSERT_TRUE(
        Observer->Execute("UPDATE playerbots_pve_leases SET expires_at=DATE_SUB(UTC_TIMESTAMP(3),INTERVAL 1 SECOND)"));
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    auto revoked = std::make_shared<std::atomic_bool>(false);
    PveAuthoritySource native;
    bool cleared = false;
    std::uint8_t identity = 240;
    unsigned probes = 0;
    PveRunRecovery recovery(
        repository, 42, Id(200),
        [&](PveStoredRun const& stored)
        {
            ++probes;
            if (cleared)
                return PveRecoveryNativeProof{PveRecoveryNativeState::Cleared, native.Capture()};
            if (stored.Run.Control.Run == Id(1))
                return PveRecoveryNativeProof{};
            if (stored.Run.Control.Run == Id(2))
                return PveRecoveryNativeProof{PveRecoveryNativeState::Present, {}};
            return PveRecoveryNativeProof{PveRecoveryNativeState::Cleared, revoked};
        },
        [&] { return Id(identity++); });
    ASSERT_TRUE(Pump(recovery, 1000, [&] { return recovery.Statistics().StartupScanComplete; }));
    EXPECT_EQ(probes, 3u);
    EXPECT_EQ(recovery.Statistics().Deferred, 4u);
    EXPECT_EQ(recovery.Statistics().Unresolved, 3u);
    EXPECT_EQ(recovery.Statistics().Released, 0u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=1 AND run_id IS NOT NULL"), 20u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE event_kind=6"), 0u);
    cleared = true;
    ASSERT_TRUE(Pump(recovery, 6000, [&] { return recovery.Statistics().Unresolved == 0; }));
    EXPECT_EQ(recovery.Statistics().Released, 3u);
    EXPECT_EQ(probes, 6u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=1 AND run_id IS NOT NULL"), 5u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, RecoveryObservesALostReleaseCommitWithoutInventingItsOwnAckOrReplayingIt)
{
    auto request = Request();
    ASSERT_EQ(Execute(PveRunRepository::Reserve(request, Permit)).Outcome, TransactionOutcome::Committed);
    // This case observes an existing native incarnation, not an undispatched reservation.
    ASSERT_EQ(Execute(PveRunRepository::Acknowledge(Committed(request), request.Event, 555, Permit)).Outcome,
              TransactionOutcome::Committed);
    ASSERT_TRUE(
        Observer->Execute("UPDATE playerbots_pve_leases SET expires_at=DATE_SUB(UTC_TIMESTAMP(3),INTERVAL 1 SECOND)"));
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    PveAuthoritySource native;
    unsigned probes = 0;
    unsigned identities = 0;
    PveRunRecovery recovery(
        repository, 42, Id(200),
        [&](PveStoredRun const&)
        {
            ++probes;
            pool.LostCommitNext->store(true);
            return PveRecoveryNativeProof{PveRecoveryNativeState::Cleared, native.Capture()};
        },
        [&]
        {
            ++identities;
            return Id(240);
        });
    ASSERT_TRUE(Pump(recovery, 1000, [&] { return recovery.Statistics().UnknownCommits == 1; }));
    EXPECT_EQ(recovery.Statistics().Released, 0u);
    ASSERT_TRUE(Pump(recovery, 6000, [&] { return recovery.Statistics().StartupScanComplete; }));
    EXPECT_EQ(recovery.Statistics().Released, 0u);
    EXPECT_EQ(recovery.Statistics().ObservedReleased, 1u);
    EXPECT_EQ(probes, 1u);
    EXPECT_EQ(identities, 1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE event_kind=6"), 1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=2 AND run_id IS NULL"), 5u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, RecoveryStoppedByItsProbeCannotDispatchACleanupTransaction)
{
    auto request = Request();
    ASSERT_EQ(Execute(PveRunRepository::Reserve(request, Permit)).Outcome, TransactionOutcome::Committed);
    // This case observes an existing native incarnation, not an undispatched reservation.
    ASSERT_EQ(Execute(PveRunRepository::Acknowledge(Committed(request), request.Event, 555, Permit)).Outcome,
              TransactionOutcome::Committed);
    ASSERT_TRUE(
        Observer->Execute("UPDATE playerbots_pve_leases SET expires_at=DATE_SUB(UTC_TIMESTAMP(3),INTERVAL 1 SECOND)"));
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    PveAuthoritySource native;
    PveRunRecovery* owner = nullptr;
    unsigned probes = 0;
    PveRunRecovery recovery(
        repository, 42, Id(200),
        [&](PveStoredRun const&)
        {
            ++probes;
            owner->Stop();
            return PveRecoveryNativeProof{PveRecoveryNativeState::Cleared, native.Capture()};
        },
        [] { return Id(240); });
    owner = &recovery;
    ASSERT_TRUE(Pump(recovery, 1000, [&] { return probes == 1; }));
    EXPECT_EQ(repository.Pending(), 0u);
    EXPECT_EQ(recovery.Statistics().Released, 0u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=1 AND run_id IS NOT NULL"), 5u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, RecoveryContinuesAcrossTheNative128RunPageBoundary)
{
    for (unsigned index = 1; index <= 129; ++index)
    {
        auto request = Request(static_cast<std::uint8_t>(index), index * 10);
        ASSERT_EQ(Execute(PveRunRepository::Reserve(request, Permit)).Outcome, TransactionOutcome::Committed);
        // This case observes an existing native incarnation, not an undispatched reservation.
        ASSERT_EQ(
            Execute(PveRunRepository::Acknowledge(Committed(request), request.Event, 1000 + index, Permit)).Outcome,
            TransactionOutcome::Committed);
    }
    ASSERT_TRUE(
        Observer->Execute("UPDATE playerbots_pve_leases SET expires_at=DATE_SUB(UTC_TIMESTAMP(3),INTERVAL 1 SECOND)"));
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    PveAuthoritySource native;
    PveRunRecovery recovery(
        repository, 42, Id(200),
        [&](PveStoredRun const& stored)
        {
            return stored.Run.Control.Run == Id(129)
                       ? PveRecoveryNativeProof{PveRecoveryNativeState::Cleared, native.Capture()}
                       : PveRecoveryNativeProof{};
        },
        [] { return Id(240); });
    ASSERT_TRUE(Pump(recovery, 1000, [&] { return recovery.Statistics().StartupScanComplete; }));
    EXPECT_EQ(recovery.Statistics().Examined, 129u);
    EXPECT_EQ(recovery.Statistics().Unresolved, 128u);
    EXPECT_EQ(recovery.Statistics().Released, 1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs WHERE state=14"), 1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=2 AND run_id IS NULL"), 5u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, NativeAckNeedsItsPersistedIntentAndPreservesTheGroupUntilRelease)
{
    auto request = Request();
    ASSERT_EQ(Execute(PveRunRepository::Reserve(request, Permit)).Outcome, TransactionOutcome::Committed);
    auto run = Committed(request);
    auto event = request.Event;
    event.Operation = Id(80);
    event.Step = "group-created";
    EXPECT_EQ(Execute(PveRunRepository::Acknowledge(run, event, 123, Permit)).Failure,
              TransactionFailure::GuardRejected);
    event.Operation = request.Event.Operation;
    ASSERT_EQ(Execute(PveRunRepository::Acknowledge(run, event, 123, Permit)).Outcome, TransactionOutcome::Committed);
    run.Revision = run.EventSequence = 2;
    run.GroupGuid = 123;
    PveTransitionRequest returning;
    returning.Expected = run;
    returning.Map = returning.Expected.Map;
    returning.Participants = Owned(request);
    returning.Event.Operation = Id(81);
    returning.NextState = PveRunState::Returning;
    ASSERT_EQ(Execute(PveRunRepository::Advance(returning, Permit)).Outcome, TransactionOutcome::Committed);
    EXPECT_EQ(Scalar("SELECT active_group_guid FROM playerbots_pve_runs"), 123u);
    run.State = PveRunState::Returning;
    run.Mode = PveControlMode::Paused;
    run.Revision = run.EventSequence = 3;
    event.Operation = Id(82);
    ASSERT_EQ(Execute(PveRunRepository::Release(run, event, Owned(request), true, Permit)).Outcome,
              TransactionOutcome::Committed);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs WHERE state=14 AND active_group_guid IS NULL"), 1u);
}

TEST_F(PveRunRepositoryTest, HumanControlRemainsStickyAcrossPauseEvenWithAnIncorrectCallerSnapshot)
{
    auto request = Request();
    ASSERT_EQ(Execute(PveRunRepository::Reserve(request, Permit)).Outcome, TransactionOutcome::Committed);
    PveTransitionRequest next;
    next.Expected = Committed(request);
    next.Map = next.Expected.Map;
    next.Event.Operation = Id(70);
    next.Participants = Owned(request);
    next.NextState = PveRunState::Staging;
    next.NextMode = PveControlMode::SupportOnly;
    ASSERT_EQ(Execute(PveRunRepository::Advance(next, Permit)).Outcome, TransactionOutcome::Committed);
    next.Expected.State = PveRunState::Staging;
    next.Expected.Mode = PveControlMode::SupportOnly;
    next.Expected.Revision = next.Expected.EventSequence = 2;
    next.Event.Operation = Id(71);
    next.NextState = PveRunState::Paused;
    next.NextMode = PveControlMode::Paused;
    ASSERT_EQ(Execute(PveRunRepository::Advance(next, Permit)).Outcome, TransactionOutcome::Committed);
    next.Expected.State = PveRunState::Paused;
    next.Expected.Mode = PveControlMode::Paused;
    next.Expected.Revision = next.Expected.EventSequence = 3;
    next.Event.Operation = Id(72);
    next.NextState = PveRunState::Running;
    next.NextMode = PveControlMode::Autonomous;
    EXPECT_EQ(Execute(PveRunRepository::Advance(next, Permit)).Failure, TransactionFailure::GuardRejected);
    EXPECT_EQ(Scalar("SELECT CAST(human_control_seen AS UNSIGNED) FROM playerbots_pve_runs"), 1u);
}

TEST_F(PveRunRepositoryTest, RevokedPermitRunsNoDatabaseWrite)
{
    auto batch = PveRunRepository::Reserve(Request(), Permit);
    Permit->Revoke();
    auto result = Execute(batch);
    EXPECT_EQ(result.Outcome, TransactionOutcome::NotCommitted);
    EXPECT_EQ(result.Failure, TransactionFailure::GuardRejected);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs"), 0u);
}

TEST_F(PveRunRepositoryTest, LostCommitAcknowledgementLeavesARealCommittedReservationUnknown)
{
    auto request = Request();
    Writer->LoseCommitAcknowledgement = true;
    auto result = Execute(PveRunRepository::Reserve(request, Permit));
    EXPECT_EQ(result.Outcome, TransactionOutcome::Indeterminate);
    EXPECT_EQ(result.Phase, TransactionPhase::Commit);
    EXPECT_FALSE(result.CanRetryDeadlock());
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs"), 1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=1 AND run_id IS NOT NULL"), 5u);
}

TEST_F(PveRunRepositoryTest, RestartAdoptionNeedsExpiryAndNativeProofAndRevokesTheOldBoot)
{
    auto request = Request();
    ASSERT_EQ(Execute(PveRunRepository::Reserve(request, Permit)).Outcome, TransactionOutcome::Committed);
    auto run = Committed(request);
    auto members = Owned(request);
    auto event = request.Event;
    event.Operation = Id(75);
    EXPECT_FALSE(PveRunRepository::Adopt(run, event, members, Id(100), Permit));
    for (auto& member : members)
    {
        member.ExpiredOwnershipReconciled = true;
        member.SessionEpoch = 8;
        member.AiEpoch = 9;
    }
    EXPECT_EQ(Execute(PveRunRepository::Adopt(run, event, members, Id(100), Permit)).Failure,
              TransactionFailure::GuardRejected);
    ASSERT_TRUE(
        Observer->Execute("UPDATE playerbots_pve_leases SET expires_at=DATE_SUB(UTC_TIMESTAMP(3),INTERVAL 1 SECOND)"));
    ASSERT_EQ(Execute(PveRunRepository::Adopt(run, event, members, Id(100), Permit)).Outcome,
              TransactionOutcome::Committed);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs WHERE state=9 AND control_mode=3 AND revision=2"), 1u);
    EXPECT_EQ(
        Scalar(
            "SELECT COUNT(*) FROM playerbots_pve_members WHERE lease_generation=2 AND session_epoch=8 AND ai_epoch=9"),
        5u);
    EXPECT_EQ(Execute(PveRunRepository::Renew(run, Owned(request), Permit)).Failure, TransactionFailure::GuardRejected);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=2 AND run_id IS NOT NULL"), 5u);
}

TEST_F(PveRunRepositoryTest, RestartDoesNotReopenACompletedEncounterRun)
{
    auto request = Request();
    ASSERT_EQ(Execute(PveRunRepository::Reserve(request, Permit)).Outcome, TransactionOutcome::Committed);
    PveTransitionRequest next;
    next.Expected = Committed(request);
    next.Map = next.Expected.Map;
    next.Participants = Owned(request);
    next.Event.Operation = Id(60);
    next.NextState = PveRunState::Completed;
    next.Outcome = 1;
    ASSERT_EQ(Execute(PveRunRepository::Advance(next, Permit)).Outcome, TransactionOutcome::Committed);
    auto run = next.Expected;
    run.State = PveRunState::Completed;
    run.Mode = PveControlMode::Paused;
    run.Revision = run.EventSequence = 2;
    for (auto& member : next.Participants)
        member.ExpiredOwnershipReconciled = true;
    next.Event.Operation = Id(61);
    ASSERT_TRUE(
        Observer->Execute("UPDATE playerbots_pve_leases SET expires_at=DATE_SUB(UTC_TIMESTAMP(3),INTERVAL 1 SECOND)"));
    ASSERT_EQ(Execute(PveRunRepository::Adopt(run, next.Event, next.Participants, Id(101), Permit)).Outcome,
              TransactionOutcome::Committed);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs WHERE state=13 AND outcome=1 AND revision=3"), 1u);
}

TEST_F(PveRunRepositoryTest, DuplicateOperationIdentityRollsBackAnotherRunAndItsWholeRoster)
{
    auto request = Request();
    ASSERT_EQ(Execute(PveRunRepository::Reserve(request, Permit)).Outcome, TransactionOutcome::Committed);
    auto next = Request(2, 20);
    next.Event.Operation = request.Event.Operation;
    EXPECT_EQ(Execute(PveRunRepository::Reserve(next, Permit)).Outcome, TransactionOutcome::NotCommitted);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs"), 1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases"), 5u);
}

TEST_F(PveRunRepositoryTest, ConsistentSnapshotDistinguishesMissingRunAndDoesNotGrantNativeAuthority)
{
    auto request = Request();
    ASSERT_EQ(Execute(PveRunRepository::Reserve(request, Permit)).Outcome, TransactionOutcome::Committed);
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    bool presentDone = false;
    bool missingDone = false;
    ASSERT_TRUE(repository.ReadSnapshot(42, request.Run.Control.Run,
                                        [&](PveSnapshotRead read)
                                        {
                                            presentDone = true;
                                            ASSERT_EQ(read.Status, PveReadStatus::Present);
                                            ASSERT_TRUE(read.Snapshot);
                                            auto const& stored = *read.Snapshot;
                                            EXPECT_EQ(stored.Run.Profile, request.Run.Profile);
                                            EXPECT_EQ(stored.Run.Control.Boot, request.Run.Control.Boot);
                                            EXPECT_FALSE(stored.Run.Control.IsValid());
                                            EXPECT_EQ(stored.Run.Control.AuthorityEpoch, 0u);
                                            EXPECT_EQ(stored.Run.Control.ParticipantRevision, 0u);
                                            EXPECT_EQ(stored.Run.LeaseCount, 5u);
                                            ASSERT_EQ(stored.Members.size(), 5u);
                                            EXPECT_EQ(stored.Members.front().Member.Generation, 1u);
                                            ASSERT_TRUE(stored.Members.front().Lease);
                                            EXPECT_EQ(stored.Members.front().Lease->OwnerRun, request.Run.Control.Run);
                                            EXPECT_FALSE(stored.Members.front().Member.ExpiredOwnershipReconciled);
                                        }));
    ASSERT_TRUE(repository.ReadSnapshot(42, Id(200),
                                        [&](PveSnapshotRead read)
                                        {
                                            missingDone = true;
                                            EXPECT_EQ(read.Status, PveReadStatus::Missing);
                                            EXPECT_FALSE(read.Snapshot);
                                        }));
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while ((!presentDone || !missingDone) && std::chrono::steady_clock::now() < deadline)
    {
        repository.Update();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_TRUE(presentDone);
    EXPECT_TRUE(missingDone);
    EXPECT_EQ(repository.Pending(), 0u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, RaidReservationStoresTwentyFiveMembersAndFiveSubgroups)
{
    auto request = Request();
    auto prototype = request.Participants.front();
    request.Participants.clear();
    for (std::uint64_t index = 0; index < 25; ++index)
    {
        auto member = prototype;
        member.Guid += index;
        member.Subgroup = static_cast<std::uint8_t>(index / 5);
        request.Participants.push_back(member);
    }
    request.Run.Profile = "icc-25-normal";
    request.Run.Map = 631;
    request.Run.Difficulty = 1;
    ASSERT_EQ(Execute(PveRunRepository::Reserve(request, Permit)).Outcome, TransactionOutcome::Committed);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=1 AND run_id IS NOT NULL"), 25u);
    EXPECT_EQ(Scalar("SELECT COUNT(DISTINCT subgroup) FROM playerbots_pve_members"), 5u);
}

TEST_F(PveRunRepositoryTest, AnIncorrectProfileCannotRenewAnOtherwiseMatchingRun)
{
    auto request = Request();
    ASSERT_EQ(Execute(PveRunRepository::Reserve(request, Permit)).Outcome, TransactionOutcome::Committed);
    auto run = Committed(request);
    run.Profile = "another-profile";
    EXPECT_EQ(Execute(PveRunRepository::Renew(run, Owned(request), Permit)).Failure, TransactionFailure::GuardRejected);
}

TEST_F(PveRunRepositoryTest, OneNativeGroupCannotBelongToTwoRuns)
{
    auto first = Request();
    auto second = Request(2, 20);
    ASSERT_EQ(Execute(PveRunRepository::Reserve(first, Permit)).Outcome, TransactionOutcome::Committed);
    ASSERT_EQ(Execute(PveRunRepository::Reserve(second, Permit)).Outcome, TransactionOutcome::Committed);
    ASSERT_EQ(Execute(PveRunRepository::Acknowledge(Committed(first), first.Event, 567, Permit)).Outcome,
              TransactionOutcome::Committed);
    EXPECT_EQ(Execute(PveRunRepository::Acknowledge(Committed(second), second.Event, 567, Permit)).Outcome,
              TransactionOutcome::NotCommitted);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs WHERE active_group_guid=567"), 1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs WHERE active_group_guid IS NULL AND revision=1"), 1u);
}

TEST_F(PveRunRepositoryTest, PersistedOutcomePreventsReopeningAfterPause)
{
    auto request = Request();
    ASSERT_EQ(Execute(PveRunRepository::Reserve(request, Permit)).Outcome, TransactionOutcome::Committed);
    PveTransitionRequest next;
    next.Expected = Committed(request);
    next.Map = next.Expected.Map;
    next.Participants = Owned(request);
    next.Event.Operation = Id(62);
    next.NextState = PveRunState::Completed;
    next.Outcome = 1;
    ASSERT_EQ(Execute(PveRunRepository::Advance(next, Permit)).Outcome, TransactionOutcome::Committed);
    next.Expected.State = PveRunState::Completed;
    next.Expected.Mode = PveControlMode::Paused;
    next.Expected.Revision = next.Expected.EventSequence = 2;
    next.Event.Operation = Id(63);
    next.NextState = PveRunState::Paused;
    next.Outcome = 0;
    ASSERT_EQ(Execute(PveRunRepository::Advance(next, Permit)).Outcome, TransactionOutcome::Committed);
    next.Expected.State = PveRunState::Paused;
    next.Expected.Revision = next.Expected.EventSequence = 3;
    next.Event.Operation = Id(64);
    next.NextState = PveRunState::Running;
    EXPECT_EQ(Execute(PveRunRepository::Advance(next, Permit)).Failure, TransactionFailure::GuardRejected);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs WHERE state=10 AND outcome=1 AND revision=3"), 1u);
}

TEST_F(PveRunRepositoryTest, RetentionKeepsActiveRunsAndEveryLeaseGeneration)
{
    auto first = Request();
    auto second = Request(2, 20);
    ASSERT_EQ(Execute(PveRunRepository::Reserve(first, Permit)).Outcome, TransactionOutcome::Committed);
    ASSERT_EQ(Execute(PveRunRepository::Reserve(second, Permit)).Outcome, TransactionOutcome::Committed);
    ASSERT_EQ(Execute(PveRunRepository::Release(Committed(first), first.Event, Owned(first), true, Permit)).Outcome,
              TransactionOutcome::Committed);
    ASSERT_TRUE(
        Observer->Execute("UPDATE playerbots_pve_runs SET ended_at=DATE_SUB(UTC_TIMESTAMP(3),INTERVAL 100 DAY)"));
    ASSERT_TRUE(
        Observer->Execute("UPDATE playerbots_pve_events SET created_at=DATE_SUB(UTC_TIMESTAMP(3),INTERVAL 100 DAY)"));
    ASSERT_EQ(Execute(PveRunRepository::Purge(42, 30, 90, 500, Permit)).Outcome, TransactionOutcome::Committed);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs"), 1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_members"), 5u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events"), 1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases"), 10u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=2 AND run_id IS NULL"), 5u);
}

TEST_F(PveRunRepositoryTest, RecoveryReadUsesAPageCursorAndExcludesReleasedRuns)
{
    auto first = Request();
    auto second = Request(2, 20);
    auto third = Request(3, 40);
    for (auto const& request : {first, second, third})
        ASSERT_EQ(Execute(PveRunRepository::Reserve(request, Permit)).Outcome, TransactionOutcome::Committed);
    ASSERT_EQ(Execute(PveRunRepository::Release(Committed(first), first.Event, Owned(first), true, Permit)).Outcome,
              TransactionOutcome::Committed);
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    bool pageDone = false;
    bool endDone = false;
    ASSERT_TRUE(repository.ReadRecoverable(42, first.Run.Control.Run,
                                           [&](auto page)
                                           {
                                               pageDone = true;
                                               ASSERT_TRUE(page);
                                               ASSERT_EQ(page->size(), 2u);
                                               EXPECT_EQ((*page)[0].Run, second.Run.Control.Run);
                                               EXPECT_EQ((*page)[1].Run, third.Run.Control.Run);
                                           }));
    ASSERT_TRUE(repository.ReadRecoverable(42, third.Run.Control.Run,
                                           [&](auto page)
                                           {
                                               endDone = true;
                                               ASSERT_TRUE(page);
                                               EXPECT_TRUE(page->empty());
                                           }));
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while ((!pageDone || !endDone) && std::chrono::steady_clock::now() < deadline)
    {
        repository.Update();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_TRUE(pageDone);
    EXPECT_TRUE(endDone);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, AsyncCandidateReadDistinguishesMissingLeasesAndFindsCommittedIntent)
{
    auto request = Request();
    ASSERT_EQ(Execute(PveRunRepository::Reserve(request, Permit)).Outcome, TransactionOutcome::Committed);
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    bool candidatesDone = false;
    bool operationDone = false;
    auto occupied = request.Participants.front().Guid;
    ASSERT_TRUE(repository.ReadCandidates(42, {occupied + 100, occupied},
                                          [&](auto candidates)
                                          {
                                              candidatesDone = true;
                                              ASSERT_TRUE(candidates);
                                              ASSERT_EQ(candidates->size(), 2u);
                                              EXPECT_EQ((*candidates)[0].Guid, occupied);
                                              EXPECT_EQ((*candidates)[0].Generation, 1u);
                                              EXPECT_FALSE((*candidates)[0].Available);
                                              EXPECT_EQ((*candidates)[0].OwnerRun, request.Run.Control.Run);
                                              EXPECT_TRUE((*candidates)[1].Available);
                                              EXPECT_EQ((*candidates)[1].Generation, 0u);
                                              EXPECT_FALSE((*candidates)[1].OwnerRun.IsValid());
                                          }));
    ASSERT_TRUE(repository.ReadOperation({request.Run.Control, request.Event.Operation, 1},
                                         [&](auto operation)
                                         {
                                             operationDone = true;
                                             ASSERT_TRUE(operation);
                                             EXPECT_TRUE(operation->IntentRecorded);
                                             EXPECT_FALSE(operation->AckRecorded);
                                         }));
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while ((!candidatesDone || !operationDone) && std::chrono::steady_clock::now() < deadline)
    {
        repository.Update();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_TRUE(candidatesDone);
    EXPECT_TRUE(operationDone);
    EXPECT_EQ(repository.Pending(), 0u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, UnpreparedOrSynchronousOnlyPoolCannotRunTheRepository)
{
    PveTestPool pool;
    PveRunRepository repository(pool);
    auto callback = [](auto) { ADD_FAILURE() << "Rejected work produced a completion"; };
    EXPECT_FALSE(repository.ReadSnapshot(42, Id(1), callback));
    EXPECT_FALSE(repository.ReadCandidates(42, {123}, callback));
    auto request = Request();
    EXPECT_FALSE(repository.Submit(PveRunRepository::Reserve(request, Permit), callback));
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 0, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    EXPECT_FALSE(repository.ReadSnapshot(42, Id(1), callback));
    EXPECT_FALSE(repository.Submit(PveRunRepository::Reserve(request, Permit), callback));
    EXPECT_EQ(repository.Pending(), 0u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, AsyncReservationUsesTheTaggedNativeWriterAndCannotBeSubmittedTwice)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    auto batch = PveRunRepository::Reserve(Request(), Permit);
    uint32 completions = 0;
    auto completion = [&](TransactionExecutionResult const& result)
    {
        EXPECT_EQ(result.Outcome, TransactionOutcome::Committed);
        ++completions;
    };
    ASSERT_TRUE(repository.Submit(batch, completion));
    EXPECT_FALSE(repository.Submit(batch, completion));
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!completions && std::chrono::steady_clock::now() < deadline)
    {
        repository.Update();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_EQ(completions, 1u);
    EXPECT_EQ(repository.Pending(), 0u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs"), 1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases"), 5u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, AnUntaggedCloneCannotEscapeTheSingleAttemptWriter)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    auto original = PveRunRepository::Reserve(Request(), Permit);
    ASSERT_TRUE(original);
    auto untagged = original->Clone();
    EXPECT_FALSE(repository.Submit(untagged, [](auto) { ADD_FAILURE() << "Untagged work reached the worker"; }));
    EXPECT_EQ(repository.Pending(), 0u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs"), 0u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, AsyncDeadlockCallbackKeepsTheOriginalFailureWithoutDriverReplay)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    pool.DeadlockNext->store(true);
    uint32 completions = 0;
    ASSERT_TRUE(repository.Submit(PveRunRepository::Reserve(Request(), Permit),
                                  [&](TransactionExecutionResult const& result)
                                  {
                                      EXPECT_EQ(result.Outcome, TransactionOutcome::NotCommitted);
                                      EXPECT_EQ(result.Failure, TransactionFailure::StatementFailed);
                                      EXPECT_EQ(result.ErrorCode, ER_LOCK_DEADLOCK);
                                      EXPECT_EQ(result.Attempts, 1u);
                                      ++completions;
                                  }));
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!completions && std::chrono::steady_clock::now() < deadline)
    {
        repository.Update();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_EQ(completions, 1u);
    EXPECT_EQ(repository.Pending(), 0u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs"), 0u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, WorldRetryWaitsForItsDeadlineAndKeepsTheOriginalRequest)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    PveWriteQueue queue(repository, [](auto maximum) { return maximum; });
    auto request = Request();
    auto control = request.Run.Control;
    uint32 completions = 0;
    auto ticket = queue.Submit(
        request, Permit, [control](auto const& current) { return current == control; },
        [&](PveWriteResult const& result)
        {
            EXPECT_EQ(result.Status, PveWriteStatus::Committed);
            EXPECT_EQ(result.Attempts, 2u);
            ASSERT_TRUE(result.Database);
            EXPECT_TRUE(result.Database->IsCommitted());
            ++completions;
        });
    ASSERT_TRUE(ticket);
    request.Event.Operation = Id(80);
    request.Participants.front().Guid = 999;
    pool.DeadlockNext->store(true);
    ASSERT_TRUE(Pump(queue, 1000,
                     [&]
                     {
                         auto p = queue.Inspect(*ticket);
                         return p && p->NotBefore == 1120;
                     }));
    EXPECT_EQ(repository.Pending(), 0u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs"), 0u);
    ASSERT_TRUE(queue.Update(1119));
    EXPECT_EQ(queue.Inspect(*ticket)->Attempts, 1u);
    EXPECT_FALSE(queue.Update(1000));
    ASSERT_TRUE(Pump(queue, 1120, [&] { return completions != 0; }));
    EXPECT_EQ(completions, 1u);
    EXPECT_EQ(queue.Pending(), 0u);
    EXPECT_EQ(
        Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE HEX(operation_id)='0000000000000000000000000000000B'"),
        1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_members WHERE member_guid=999"), 0u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, WorldDeadlockRetriesStopAfterThreeDelayedRetries)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    PveWriteQueue queue(repository, [](auto maximum) { return maximum; });
    std::optional<PveWriteResult> completed;
    auto ticket = queue.Submit(
        Request(), Permit, [](auto const&) { return true; }, [&](auto const& result) { completed = result; });
    ASSERT_TRUE(ticket);
    std::array<std::uint64_t, 4> times{1000, 1120, 1480, 2560};
    for (std::size_t index = 0; index < times.size(); ++index)
    {
        pool.DeadlockNext->store(true);
        ASSERT_TRUE(Pump(queue, times[index],
                         [&]
                         {
                             auto p = queue.Inspect(*ticket);
                             return completed ||
                                    (p && p->Attempts == index + 1 && !p->InFlight && p->NotBefore > times[index]);
                         }));
        if (index + 1 < times.size())
        {
            ASSERT_FALSE(completed);
            EXPECT_EQ(queue.Inspect(*ticket)->NotBefore, times[index + 1]);
            ASSERT_TRUE(queue.Update(times[index + 1] - 1));
            EXPECT_EQ(queue.Inspect(*ticket)->Attempts, index + 1);
        }
    }
    ASSERT_TRUE(completed);
    EXPECT_EQ(completed->Status, PveWriteStatus::RetryExhausted);
    EXPECT_EQ(completed->Attempts, 4u);
    ASSERT_TRUE(completed->Database);
    EXPECT_EQ(completed->Database->ErrorCode, ER_LOCK_DEADLOCK);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs"), 0u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, AChangedNativeFenceCancelsThePendingWorldRetry)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    PveWriteQueue queue(repository, [](auto) { return 0; });
    auto request = Request();
    auto current = request.Run.Control;
    std::optional<PveWriteResult> completed;
    auto ticket = queue.Submit(
        request, Permit, [&](auto const& expected) { return current == expected; },
        [&](auto const& result) { completed = result; });
    ASSERT_TRUE(ticket);
    pool.DeadlockNext->store(true);
    ASSERT_TRUE(Pump(queue, 1000,
                     [&]
                     {
                         auto p = queue.Inspect(*ticket);
                         return p && p->NotBefore == 1100;
                     }));
    ++current.ParticipantRevision;
    ASSERT_TRUE(queue.Update(1050));
    ASSERT_TRUE(completed);
    EXPECT_EQ(completed->Status, PveWriteStatus::Revoked);
    EXPECT_EQ(completed->Attempts, 1u);
    EXPECT_FALSE(Permit->IsValid());
    ASSERT_TRUE(queue.Update(1100));
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs"), 0u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, ARealLostCommitAckQuarantinesTheRunWithoutASecondReservation)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    PveWriteQueue queue(repository);
    std::optional<PveWriteResult> completed;
    auto request = Request();
    auto ticket = queue.Submit(
        request, Permit, [](auto const&) { return true; }, [&](auto const& result) { completed = result; });
    ASSERT_TRUE(ticket);
    pool.LostCommitNext->store(true);
    ASSERT_TRUE(Pump(queue, 1000, [&] { return completed.has_value(); }));
    EXPECT_EQ(completed->Status, PveWriteStatus::ReconcileRequired);
    EXPECT_EQ(completed->Attempts, 1u);
    ASSERT_TRUE(completed->Database);
    EXPECT_EQ(completed->Database->Outcome, TransactionOutcome::Indeterminate);
    EXPECT_FALSE(Permit->IsValid());
    ASSERT_TRUE(queue.Inspect(*ticket));
    EXPECT_TRUE(queue.Inspect(*ticket)->Quarantined);
    EXPECT_FALSE(queue.Submit(
        request, std::make_shared<PveWritePermit>(), [](auto const&) { return true; }, [](auto const&) {}));
    ASSERT_TRUE(queue.Update(100000));
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs"), 1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events"), 1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=1"), 5u);
    EXPECT_FALSE(queue.AcknowledgeReconciled(*ticket + 1));
    EXPECT_TRUE(queue.AcknowledgeReconciled(*ticket));
    EXPECT_EQ(queue.Pending(), 0u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, ACommittedWriteWithAStaleNativeFenceRequiresReconciliation)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    PveWriteQueue queue(repository);
    bool current = true;
    std::optional<PveWriteResult> completed;
    auto ticket = queue.Submit(
        Request(), Permit, [&](auto const&) { return current; }, [&](auto const& result) { completed = result; });
    ASSERT_TRUE(ticket);
    ASSERT_TRUE(queue.Update(1000));
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!Scalar("SELECT COUNT(*) FROM playerbots_pve_runs") && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    ASSERT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs"), 1u);
    current = false;
    ASSERT_TRUE(Pump(queue, 1001, [&] { return completed.has_value(); }));
    EXPECT_EQ(completed->Status, PveWriteStatus::ReconcileRequired);
    ASSERT_TRUE(completed->Database);
    EXPECT_TRUE(completed->Database->IsCommitted());
    EXPECT_TRUE(queue.Inspect(*ticket)->Quarantined);
    EXPECT_FALSE(Permit->IsValid());
    pool.Close();
}

TEST_F(PveRunRepositoryTest, ARealRosterConflictIsRejectedWithoutAnyWorldRetry)
{
    auto first = Request();
    ASSERT_EQ(Execute(PveRunRepository::Reserve(first, Permit)).Outcome, TransactionOutcome::Committed);
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    PveWriteQueue queue(repository);
    std::optional<PveWriteResult> completed;
    ASSERT_TRUE(queue.Submit(
        Request(2), Permit, [](auto const&) { return true; }, [&](auto const& result) { completed = result; }));
    ASSERT_TRUE(Pump(queue, 1000, [&] { return completed.has_value(); }));
    EXPECT_EQ(completed->Status, PveWriteStatus::Rejected);
    EXPECT_EQ(completed->Attempts, 1u);
    ASSERT_TRUE(completed->Database);
    EXPECT_EQ(completed->Database->Failure, TransactionFailure::GuardRejected);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs"), 1u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, ControllerCreatesOneNativeGroupOnlyAfterItsRealLeaseAndIntentCommits)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    native.OnCreate = [&]
    {
        EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=1 AND run_id IS NOT NULL"), 5u);
        EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE step_id='create-group' AND event_kind=1"),
                  1u);
        EXPECT_EQ(Scalar("SELECT revision FROM playerbots_pve_runs"), 2u);
    };
    PveRunController controller(repository, native, 42, Id(99));
    auto proposal = Testing::Proposal(Request());
    ASSERT_TRUE(controller.Submit(proposal, 20, 1000));
    EXPECT_TRUE(controller.Holds(proposal.LeaderGuid));
    EXPECT_EQ(native.Creations, 0u);
    ASSERT_TRUE(Pump(controller, 1000,
                     [&]
                     {
                         auto progress = controller.Inspect(proposal.Reservation.Run.Control.Run);
                         return progress && progress->Phase == PveAdmissionPhase::GroupCreated;
                     }));
    auto progress = controller.Inspect(proposal.Reservation.Run.Control.Run);
    ASSERT_TRUE(progress);
    EXPECT_EQ(progress->Run.Revision, 3u);
    EXPECT_EQ(progress->Run.EventSequence, 3u);
    EXPECT_EQ(progress->Run.GroupGuid, native.Group);
    EXPECT_EQ(native.Creations, 1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE event_kind=2"), 1u);
    EXPECT_EQ(Scalar("SELECT active_group_guid FROM playerbots_pve_runs"), native.Group);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, ControllerRamClaimsRejectOverlapAndRespectTheSharedPoolBudgetBeforeDbCallbacks)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    auto claims = std::make_shared<PveActorClaims>();
    PveRunController controller(repository, native, 42, Id(99), {}, claims);
    ASSERT_TRUE(controller.Submit(Testing::Proposal(Request()), 40, 1000));
    EXPECT_FALSE(controller.Submit(Testing::Proposal(Request(2)), 40, 1000));
    ASSERT_TRUE(controller.Submit(Testing::Proposal(Request(3, 20)), 40, 1000));
    EXPECT_FALSE(controller.Submit(Testing::Proposal(Request(4, 40)), 40, 1000));
    EXPECT_EQ(controller.Runs(), 2u);
    EXPECT_EQ(claims->Size(), 10u);
    EXPECT_FALSE(claims->BeginAutomatic(Request().Participants.front().Guid));
    EXPECT_TRUE(claims->BeginAutomatic(1));
    EXPECT_EQ(native.Creations, 0u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs"), 0u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, StoppingReadOnlyAdmissionDropsRamClaimsAndDrainsOnlyItsNativeRead)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    auto claims = std::make_shared<PveActorClaims>();
    PveRunController controller(repository, native, 42, Id(99), {}, claims);
    auto proposal = Testing::Proposal(Request());
    auto actor = proposal.LeaderGuid;
    ASSERT_TRUE(controller.Submit(proposal, 20, 1000));
    ASSERT_TRUE(controller.Holds(actor));
    ASSERT_EQ(claims->Size(), 5u);
    controller.Stop();
    EXPECT_EQ(controller.Runs(), 0u);
    EXPECT_FALSE(controller.Holds(actor));
    EXPECT_EQ(claims->Size(), 0u);
    EXPECT_TRUE(claims->BeginAutomatic(actor));
    ASSERT_TRUE(Pump(controller, 1000, [&] { return repository.Pending() == 0; }));
    EXPECT_EQ(native.Creations, 0u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs"), 0u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases"), 0u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, StoppingUncommittedReservationDropsClaimsAfterItsDefinitiveCompletion)
{
    for (bool inFlight : {false, true})
    {
        SCOPED_TRACE(inFlight);
        PveTestPool pool;
        pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
        ASSERT_EQ(pool.Open(), 0u);
        ASSERT_TRUE(pool.PrepareStatements());
        PveRunRepository repository(pool);
        Testing::PveRunNativeProbe native;
        auto claims = std::make_shared<PveActorClaims>();
        PveRunController controller(repository, native, 42, Id(99), {}, claims);
        auto proposal = Testing::Proposal(Request(inFlight ? 2 : 1, inFlight ? 10 : 0));
        auto actor = proposal.LeaderGuid;
        auto run = proposal.Reservation.Run.Control.Run;
        ASSERT_TRUE(controller.Submit(proposal, 20, 1000));
        ASSERT_TRUE(Pump(controller, 1000,
                         [&]
                         {
                             auto progress = controller.Inspect(run);
                             return progress && progress->Phase == PveAdmissionPhase::Reserving;
                         }));
        if (inFlight)
        {
            // Inject one tagged native attempt that definitively cannot commit.
            // After cancellation it must not retry or retain an ownership claim.
            pool.DeadlockNext->store(true);
            ASSERT_TRUE(controller.Update(1000));
            ASSERT_EQ(repository.Pending(), 1u);
        }
        controller.Stop();
        ASSERT_TRUE(Pump(controller, 1000, [&] { return repository.Pending() == 0; }));
        EXPECT_EQ(controller.Runs(), 0u);
        EXPECT_FALSE(controller.Holds(actor));
        EXPECT_EQ(claims->Size(), 0u);
        EXPECT_TRUE(claims->BeginAutomatic(actor));
        EXPECT_EQ(native.Creations, 0u);
        EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs"), 0u);
        EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases"), 0u);
        if (inFlight)
            EXPECT_FALSE(pool.DeadlockNext->load());
        pool.Close();
    }
}

TEST_F(PveRunRepositoryTest, ControllerDropsOnlyReadOnlyAdmissionWhenItsNativePolicyIsRevoked)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    auto claims = std::make_shared<PveActorClaims>();
    PveRunController controller(repository, native, 42, Id(99), {}, claims);
    PveAuthoritySource policy;
    auto proposal = Testing::Proposal(Request());
    proposal.Policy = policy.Capture();
    ASSERT_TRUE(controller.Submit(proposal, 20, 1000));
    EXPECT_EQ(claims->Size(), 5u);
    policy.Revoke();
    ASSERT_TRUE(Pump(controller, 1000, [&] { return controller.Runs() == 0; }));
    EXPECT_FALSE(controller.Holds(proposal.LeaderGuid));
    EXPECT_EQ(claims->Size(), 0u);
    EXPECT_TRUE(claims->BeginAutomatic(proposal.LeaderGuid));
    EXPECT_EQ(native.Creations, 0u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs"), 0u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, ControllerRetainsUnknownReservationClaimsUntilRealDurableReleaseIsConfirmed)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    auto claims = std::make_shared<PveActorClaims>();
    PveRunController controller(repository, native, 42, Id(99), {}, claims);
    auto proposal = Testing::Proposal(Request());
    pool.LostCommitNext->store(true);
    ASSERT_TRUE(controller.Submit(proposal, 20, 1000));
    ASSERT_TRUE(Pump(controller, 1000,
                     [&]
                     {
                         auto value = controller.Inspect(proposal.Reservation.Run.Control.Run);
                         return value && value->Phase == PveAdmissionPhase::Quarantined;
                     }));
    EXPECT_TRUE(controller.Holds(proposal.LeaderGuid));
    EXPECT_TRUE(claims->Contains(proposal.LeaderGuid));
    EXPECT_FALSE(claims->BeginAutomatic(proposal.LeaderGuid));
    EXPECT_EQ(native.Creations, 0u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs"), 1u);
    auto fence = proposal.Reservation.Run.Control;
    EXPECT_FALSE(controller.AcknowledgeReleased(fence, false, true));
    EXPECT_FALSE(controller.AcknowledgeReleased(fence, true, false));
    EXPECT_EQ(claims->Size(), 5u);
    auto event = proposal.Reservation.Event;
    event.Operation = Id(222);
    ASSERT_EQ(Execute(PveRunRepository::Release(Committed(proposal.Reservation), event, Owned(proposal.Reservation),
                                                true, Permit))
                  .Outcome,
              TransactionOutcome::Committed);
    EXPECT_TRUE(controller.AcknowledgeReleased(fence, true, true));
    EXPECT_FALSE(controller.Holds(proposal.LeaderGuid));
    EXPECT_EQ(claims->Size(), 0u);
    EXPECT_TRUE(claims->BeginAutomatic(proposal.LeaderGuid));
    EXPECT_EQ(controller.Runs(), 0u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, ControllerCannotCreateAfterAuthorityChangesFollowingTheReservationCommit)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    PveRunController controller(repository, native, 42, Id(99));
    auto proposal = Testing::Proposal(Request());
    ASSERT_TRUE(controller.Submit(proposal, 20, 1000));
    ASSERT_TRUE(Pump(controller, 1000,
                     [&]
                     {
                         auto value = controller.Inspect(proposal.Reservation.Run.Control.Run);
                         return value && value->Phase == PveAdmissionPhase::Reserved;
                     }));
    native.Allowed = false;
    ASSERT_TRUE(controller.Update(1000));
    EXPECT_EQ(controller.Inspect(proposal.Reservation.Run.Control.Run)->Phase, PveAdmissionPhase::Quarantined);
    EXPECT_TRUE(controller.Holds(proposal.LeaderGuid));
    EXPECT_EQ(native.Creations, 0u);
    EXPECT_EQ(Scalar("SELECT revision FROM playerbots_pve_runs"), 1u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, ControllerNeverRecreatesTheGroupAfterAnUnknownNativeAckCommit)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    native.OnCreate = [&] { pool.LostCommitNext->store(true); };
    PveRunController controller(repository, native, 42, Id(99));
    auto proposal = Testing::Proposal(Request());
    ASSERT_TRUE(controller.Submit(proposal, 20, 1000));
    ASSERT_TRUE(Pump(controller, 1000,
                     [&]
                     {
                         auto value = controller.Inspect(proposal.Reservation.Run.Control.Run);
                         return value && value->Phase == PveAdmissionPhase::Quarantined;
                     }));
    EXPECT_EQ(native.Creations, 1u);
    EXPECT_EQ(Scalar("SELECT active_group_guid FROM playerbots_pve_runs"), native.Group);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE event_kind=2"), 1u);
    ASSERT_TRUE(controller.Update(100000));
    EXPECT_EQ(native.Creations, 1u);
    EXPECT_TRUE(controller.Holds(proposal.LeaderGuid));
    pool.Close();
}

TEST_F(PveRunRepositoryTest, ControllerRetainsNativeUncertaintyWithoutRepeatingCreate)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    native.NativeUnknown = true;
    PveRunController controller(repository, native, 42, Id(99));
    auto proposal = Testing::Proposal(Request());
    ASSERT_TRUE(controller.Submit(proposal, 20, 1000));
    ASSERT_TRUE(Pump(controller, 1000,
                     [&]
                     {
                         auto value = controller.Inspect(proposal.Reservation.Run.Control.Run);
                         return value && value->Phase == PveAdmissionPhase::Quarantined;
                     }));
    auto value = controller.Inspect(proposal.Reservation.Run.Control.Run);
    EXPECT_TRUE(value->NativeMayExist);
    EXPECT_EQ(value->NativeGroup, 0u);
    EXPECT_EQ(native.Creations, 1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events"), 2u);
    EXPECT_FALSE(controller.AcknowledgeReleased(proposal.Reservation.Run.Control, true, false));
    ASSERT_TRUE(controller.Update(100000));
    EXPECT_EQ(native.Creations, 1u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, ControllerRenewsTheRealLeaseWithoutChangingTheAckRevisionOrRepeatingTheNativeEffect)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    PveRunController controller(repository, native, 42, Id(99));
    auto proposal = Testing::Proposal(Request());
    ASSERT_TRUE(controller.Submit(proposal, 20, 1000));
    ASSERT_TRUE(Pump(controller, 1000,
                     [&]
                     {
                         auto value = controller.Inspect(proposal.Reservation.Run.Control.Run);
                         return value && value->Phase == PveAdmissionPhase::GroupCreated;
                     }));
    ASSERT_TRUE(controller.Update(21000));
    ASSERT_TRUE(Pump(controller, 21000, [&] { return repository.Pending() == 0; }));
    EXPECT_EQ(controller.Inspect(proposal.Reservation.Run.Control.Run)->Phase, PveAdmissionPhase::GroupCreated);
    EXPECT_EQ(Scalar("SELECT revision FROM playerbots_pve_runs"), 3u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=1 AND run_id IS NOT NULL"), 5u);
    EXPECT_EQ(native.Creations, 1u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, EveryDungeonJoinAndRoleOperationNeedsItsOwnDurableIntentAndAck)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    native.OnOperation = [&](auto const& operation)
    {
        EXPECT_EQ(Scalar("SELECT event_kind FROM playerbots_pve_events ORDER BY seq DESC LIMIT 1"), 1u);
        EXPECT_EQ(Scalar("SELECT actor_guid FROM playerbots_pve_events ORDER BY seq DESC LIMIT 1"), operation.Actor);
    };
    PveRunController controller(repository, native, 42, Id(99));
    auto proposal = Testing::Proposal(Request());
    proposal.GroupOperations = PlanPveGroupAssembly(proposal);
    std::uint8_t id = 100;
    for (auto& operation : proposal.GroupOperations)
        operation.Id = Id(id++);
    ASSERT_TRUE(controller.Submit(proposal, 20, 1000));
    ASSERT_TRUE(Pump(controller, 1000,
                     [&]
                     {
                         auto value = controller.Inspect(proposal.Reservation.Run.Control.Run);
                         return value && value->Phase == PveAdmissionPhase::Assembled;
                     }));
    EXPECT_EQ(native.Creations, 1u);
    EXPECT_EQ(native.Applied.size(), 10u);
    EXPECT_EQ(controller.Inspect(proposal.Reservation.Run.Control.Run)->ConfirmedOperations, 10u);
    EXPECT_EQ(Scalar("SELECT revision FROM playerbots_pve_runs"), 21u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE event_kind=2"), 10u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, ACompleteTwentyFiveMemberRaidKeepsFiftyOneNativeOperationsDistinct)
{
    auto request = Request();
    auto first = request.Participants.front();
    request.Participants.clear();
    request.Run.Profile = "naxxramas-25-normal";
    request.Run.Difficulty = RAID_DIFFICULTY_25MAN_NORMAL;
    for (std::uint64_t index = 0; index < 25; ++index)
    {
        auto member = first;
        member.Guid += index;
        member.Role = index < 2 ? PveMemberRole::Tank : index < 8 ? PveMemberRole::Healer : PveMemberRole::Damage;
        member.Subgroup = static_cast<std::uint8_t>(index / 5);
        request.Participants.push_back(member);
    }
    auto proposal = Testing::Proposal(request);
    proposal.Raid = true;
    proposal.GroupOperations = PlanPveGroupAssembly(proposal);
    std::uint8_t id = 100;
    for (auto& operation : proposal.GroupOperations)
        operation.Id = Id(id++);
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    PveRunController controller(repository, native, 42, Id(99));
    ASSERT_TRUE(controller.Submit(proposal, 100, 1000));
    ASSERT_TRUE(Pump(controller, 1000,
                     [&]
                     {
                         auto value = controller.Inspect(proposal.Reservation.Run.Control.Run);
                         return value && value->Phase == PveAdmissionPhase::Assembled;
                     }));
    ASSERT_EQ(native.Applied.size(), 51u);
    EXPECT_EQ(native.Applied[1].Kind, PveGroupOperationKind::ConvertToRaid);
    EXPECT_EQ(native.Creations, 1u);
    EXPECT_EQ(Scalar("SELECT revision FROM playerbots_pve_runs"), 103u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE event_kind=2"), 51u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=1 AND run_id IS NOT NULL"), 25u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, AnUnknownJoinAckStopsAssemblyWithoutRepeatingTheObservedJoin)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    native.OnOperation = [&](auto const& operation)
    {
        if (operation.Kind == PveGroupOperationKind::JoinMember)
            pool.LostCommitNext->store(true);
    };
    PveRunController controller(repository, native, 42, Id(99));
    auto proposal = Testing::Proposal(Request());
    proposal.GroupOperations = PlanPveGroupAssembly(proposal);
    std::uint8_t id = 100;
    for (auto& operation : proposal.GroupOperations)
        operation.Id = Id(id++);
    ASSERT_TRUE(controller.Submit(proposal, 20, 1000));
    ASSERT_TRUE(Pump(controller, 1000,
                     [&]
                     {
                         auto value = controller.Inspect(proposal.Reservation.Run.Control.Run);
                         return value && value->Phase == PveAdmissionPhase::Quarantined;
                     }));
    ASSERT_EQ(native.Applied.size(), 3u);
    EXPECT_EQ(native.Applied.back().Kind, PveGroupOperationKind::JoinMember);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE event_kind=2"), 3u);
    ASSERT_TRUE(controller.Update(100000));
    EXPECT_EQ(native.Applied.size(), 3u);
    EXPECT_TRUE(controller.Holds(proposal.LeaderGuid));
    pool.Close();
}

TEST_F(PveRunRepositoryTest, AChangedConfirmedAssemblyCannotKeepRunningOrReplayItsConfiguration)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    PveRunController controller(repository, native, 42, Id(99));
    auto proposal = Testing::Proposal(Request());
    proposal.GroupOperations = PlanPveGroupAssembly(proposal);
    std::uint8_t id = 100;
    for (auto& operation : proposal.GroupOperations)
        operation.Id = Id(id++);
    ASSERT_TRUE(controller.Submit(proposal, 20, 1000));
    ASSERT_TRUE(Pump(controller, 1000,
                     [&]
                     {
                         auto value = controller.Inspect(proposal.Reservation.Run.Control.Run);
                         return value && value->Phase == PveAdmissionPhase::Assembled;
                     }));
    native.ObservedOperations.erase(proposal.GroupOperations.front().Id);
    ASSERT_TRUE(controller.Update(1000));
    EXPECT_EQ(controller.Inspect(proposal.Reservation.Run.Control.Run)->Phase, PveAdmissionPhase::Quarantined);
    EXPECT_EQ(native.Applied.size(), 10u);
    EXPECT_TRUE(controller.Holds(proposal.LeaderGuid));
    EXPECT_EQ(Scalar("SELECT revision FROM playerbots_pve_runs"), 21u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, NativePreflightIsThrottledRevocableAndNeverAnEntryAcknowledgement)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    PveRunController controller(repository, native, 42, Id(99));
    auto proposal = Testing::Proposal(Request());
    proposal.GroupOperations = PlanPveGroupAssembly(proposal);
    std::uint8_t id = 100;
    for (auto& operation : proposal.GroupOperations)
        operation.Id = Id(id++);
    auto run = proposal.Reservation.Run.Control.Run;
    ASSERT_TRUE(controller.Submit(proposal, 20, 1000));
    ASSERT_TRUE(Pump(controller, 1000,
                     [&]
                     {
                         auto value = controller.Inspect(run);
                         return value && value->Phase == PveAdmissionPhase::Assembled;
                     }));
    EXPECT_EQ(native.AdmissionChecks, 0u);
    native.AdmissionReady = true;
    ASSERT_TRUE(controller.Update(1000));
    EXPECT_EQ(controller.Inspect(run)->Phase, PveAdmissionPhase::ReadyForTravel);
    EXPECT_EQ(native.AdmissionChecks, 1u);
    ASSERT_TRUE(controller.Update(1500));
    EXPECT_EQ(native.AdmissionChecks, 1u);
    native.AdmissionReady = false;
    ASSERT_TRUE(controller.Update(2000));
    EXPECT_EQ(controller.Inspect(run)->Phase, PveAdmissionPhase::Assembled);
    EXPECT_EQ(native.AdmissionChecks, 2u);
    native.AdmissionReady.reset();
    ASSERT_TRUE(controller.Update(3000));
    EXPECT_EQ(controller.Inspect(run)->Phase, PveAdmissionPhase::Assembled);
    native.AdmissionReady = true;
    ASSERT_TRUE(controller.Update(4000));
    EXPECT_EQ(controller.Inspect(run)->Phase, PveAdmissionPhase::ReadyForTravel);
    EXPECT_EQ(controller.Inspect(run)->Run.Instance, 0u);
    EXPECT_EQ(native.Applied.size(), 10u);
    EXPECT_EQ(native.Creations, 1u);
    EXPECT_EQ(Scalar("SELECT revision FROM playerbots_pve_runs"), 21u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs WHERE instance_id=0 OR instance_id IS NULL"), 1u);
    EXPECT_TRUE(controller.Holds(proposal.LeaderGuid));
    pool.Close();
}

TEST_F(PveRunRepositoryTest, OwnedRdfQueueAndEveryRoleWaitForDistinctDurableIntentsAndAcks)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    auto proposal = Testing::RandomProposal(Request());
    std::uint8_t id = 150;
    PveRunController controller(repository, native, 42, Id(99), {}, {}, [&] { return Id(id++); });
    native.OnRdfOperation = [&](auto const& operation)
    {
        EXPECT_EQ(Scalar("SELECT event_kind FROM playerbots_pve_events ORDER BY seq DESC LIMIT 1"), 1u);
        EXPECT_EQ(Scalar("SELECT actor_guid FROM playerbots_pve_events ORDER BY seq DESC LIMIT 1"), operation.Actor);
    };
    ASSERT_TRUE(controller.Submit(proposal, 20, 1000));
    auto run = proposal.Reservation.Run.Control.Run;
    ASSERT_TRUE(Pump(controller, 1000, [&] { return controller.Inspect(run)->Phase == PveAdmissionPhase::Queued; }));
    EXPECT_EQ(native.Creations, 1u);
    ASSERT_EQ(native.RdfApplied.size(), 6u);
    EXPECT_EQ(native.RdfApplied.front().Kind, PveRdfOperationKind::JoinQueue);
    EXPECT_EQ(native.RdfApplied.back().Kind, PveRdfOperationKind::ConfirmQueue);
    EXPECT_EQ(controller.Inspect(run)->Run.State, PveRunState::Queued);
    EXPECT_EQ(controller.Inspect(run)->Run.Map, 0u);
    EXPECT_EQ(controller.Inspect(run)->Run.Instance, 0u);
    EXPECT_EQ(Scalar("SELECT revision FROM playerbots_pve_runs"), 33u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE event_kind=2"), 16u);
    EXPECT_EQ(Scalar("SELECT COUNT(DISTINCT operation_id) FROM playerbots_pve_events WHERE event_kind=2"), 16u);
    ASSERT_TRUE(controller.Update(1000));
    EXPECT_EQ(native.RdfApplied.size(), 6u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, AnUnknownOwnedRdfAckRetainsClaimsAndNeverRepeatsItsNativeJoin)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    auto proposal = Testing::RandomProposal(Request());
    std::uint8_t id = 150;
    PveRunController controller(repository, native, 42, Id(99), {}, {}, [&] { return Id(id++); });
    native.OnRdfOperation = [&](auto const&) { pool.LostCommitNext->store(true); };
    ASSERT_TRUE(controller.Submit(proposal, 20, 1000));
    auto run = proposal.Reservation.Run.Control.Run;
    ASSERT_TRUE(
        Pump(controller, 1000, [&] { return controller.Inspect(run)->Phase == PveAdmissionPhase::Quarantined; }));
    ASSERT_EQ(native.RdfApplied.size(), 1u);
    EXPECT_EQ(native.RdfApplied.front().Kind, PveRdfOperationKind::JoinQueue);
    EXPECT_TRUE(controller.Holds(proposal.LeaderGuid));
    ASSERT_TRUE(controller.Update(100000));
    EXPECT_EQ(native.RdfApplied.size(), 1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE event_kind=2"), 11u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, AnUnknownOwnedRdfIntentCannotDispatchAndDoesNotRecycleItsOperationId)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    auto proposal = Testing::RandomProposal(Request());
    std::uint8_t id = 150;
    PveRunController controller(repository, native, 42, Id(99), {}, {}, [&] { return Id(id++); });
    native.OnRdfPlan = [&] { pool.LostCommitNext->store(true); };
    ASSERT_TRUE(controller.Submit(proposal, 20, 1000));
    auto run = proposal.Reservation.Run.Control.Run;
    ASSERT_TRUE(
        Pump(controller, 1000, [&] { return controller.Inspect(run)->Phase == PveAdmissionPhase::Quarantined; }));
    EXPECT_TRUE(native.RdfApplied.empty());
    EXPECT_TRUE(controller.Holds(proposal.LeaderGuid));
    ASSERT_TRUE(controller.Update(100000));
    EXPECT_TRUE(native.RdfApplied.empty());
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE event_kind=2"), 10u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, OwnedProposalRepliesWaitForQueueAndPriorReplyDbAcksAndRetainFinalHandoffControl)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    native.AllowRdfProposals = true;
    auto proposal = Testing::RandomProposal(Request());
    std::vector<std::shared_ptr<std::atomic<bool>>> entryContexts;
    for (auto& actor : proposal.Actors)
    {
        auto source = std::make_shared<std::atomic<bool>>(true);
        actor.Authority = source;
        entryContexts.push_back(std::move(source));
    }
    std::uint8_t id = 150;
    PveRunController controller(repository, native, 42, Id(99), {}, {}, [&] { return Id(id++); });
    native.OnRdfProposalPlan = [&](std::size_t committed)
    {
        EXPECT_EQ(
            Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE step_id='rdf-queue-observed' AND event_kind=2"),
            1u);
        EXPECT_EQ(
            Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE step_id='rdf-proposal-observed' AND event_kind=2"),
            committed);
    };
    native.OnRdfOperation = [&](auto const& operation)
    {
        if (operation.Kind != PveRdfOperationKind::AnswerProposal)
            return;
        EXPECT_EQ(Scalar("SELECT event_kind FROM playerbots_pve_events ORDER BY seq DESC LIMIT 1"), 1u);
        EXPECT_EQ(Scalar("SELECT actor_guid FROM playerbots_pve_events ORDER BY seq DESC LIMIT 1"), operation.Actor);
        EXPECT_EQ(
            Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE step_id='rdf-proposal-observed' AND event_kind=2"),
            operation.CommittedAnswers.size());
        if (operation.CommittedAnswers.size() == 4)
            for (auto const& source : entryContexts)
                source->store(false);  // Simulated owner-side context revocation; control remains alive.
    };
    ASSERT_TRUE(controller.Submit(proposal, 20, 1000));
    auto run = proposal.Reservation.Run.Control.Run;
    ASSERT_TRUE(Pump(controller, 1000,
                     [&] { return controller.Inspect(run)->Phase == PveAdmissionPhase::AwaitingRdfArrival; }));
    ASSERT_EQ(native.RdfApplied.size(), 11u);
    EXPECT_EQ(native.Creations, 1u);
    EXPECT_EQ(native.ProposalPlans, 5u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE step_id='rdf-proposal' AND event_kind=1"), 5u);
    EXPECT_EQ(
        Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE step_id='rdf-proposal-observed' AND event_kind=2"),
        5u);
    EXPECT_EQ(Scalar("SELECT COUNT(DISTINCT operation_id) FROM playerbots_pve_events WHERE "
                     "step_id='rdf-proposal-observed' AND event_kind=2"),
              5u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE step_id='rdf-proposal-observed' AND detail LIKE "
                     "'%map=574%'"),
              1u);
    EXPECT_EQ(Scalar("SELECT revision FROM playerbots_pve_runs"), 44u);
    EXPECT_TRUE(controller.Holds(proposal.LeaderGuid));
    ASSERT_TRUE(controller.Update(1001));
    EXPECT_EQ(native.RdfApplied.size(), 11u);
    EXPECT_EQ(controller.Inspect(run)->Phase, PveAdmissionPhase::AwaitingRdfArrival);
    EXPECT_EQ(controller.Inspect(run)->Run.Map, 574u);
    EXPECT_EQ(controller.Inspect(run)->Run.Profile, "UK");
    EXPECT_EQ(controller.Inspect(run)->Run.ProfileVersion, 1u);
    EXPECT_EQ(controller.Inspect(run)->Run.Instance, 0u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, AnUnknownProposalNativeAckRetainsClaimsAndNeverResendsItsAcceptedReply)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    native.AllowRdfProposals = true;
    auto proposal = Testing::RandomProposal(Request());
    std::uint8_t id = 150;
    PveRunController controller(repository, native, 42, Id(99), {}, {}, [&] { return Id(id++); });
    native.OnRdfOperation = [&](auto const& operation)
    {
        if (operation.Kind == PveRdfOperationKind::AnswerProposal)
            pool.LostCommitNext->store(true);
    };
    ASSERT_TRUE(controller.Submit(proposal, 20, 1000));
    auto run = proposal.Reservation.Run.Control.Run;
    ASSERT_TRUE(
        Pump(controller, 1000, [&] { return controller.Inspect(run)->Phase == PveAdmissionPhase::Quarantined; }));
    ASSERT_EQ(native.RdfApplied.size(), 7u);
    EXPECT_EQ(native.RdfApplied.back().Kind, PveRdfOperationKind::AnswerProposal);
    EXPECT_TRUE(controller.Holds(proposal.LeaderGuid));
    ASSERT_TRUE(controller.Update(100000));
    EXPECT_EQ(native.RdfApplied.size(), 7u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, AnUnknownProposalIntentCannotSendAnyNativeProposalReply)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    native.AllowRdfProposals = true;
    auto proposal = Testing::RandomProposal(Request());
    std::uint8_t id = 150;
    PveRunController controller(repository, native, 42, Id(99), {}, {}, [&] { return Id(id++); });
    native.OnRdfProposalPlan = [&](std::size_t) { pool.LostCommitNext->store(true); };
    ASSERT_TRUE(controller.Submit(proposal, 20, 1000));
    auto run = proposal.Reservation.Run.Control.Run;
    ASSERT_TRUE(
        Pump(controller, 1000, [&] { return controller.Inspect(run)->Phase == PveAdmissionPhase::Quarantined; }));
    EXPECT_EQ(native.RdfApplied.size(), 6u);
    EXPECT_EQ(native.ProposalPlans, 1u);
    EXPECT_TRUE(controller.Holds(proposal.LeaderGuid));
    ASSERT_TRUE(controller.Update(100000));
    EXPECT_EQ(native.RdfApplied.size(), 6u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, RandomDestinationResolutionIsOneTimeAndPersistsItsConcreteProfileVersion)
{
    PveReserveRequest request;
    PveRunRecord run;
    ASSERT_NO_FATAL_FAILURE(PrepareQueuedDestinationResolution(request, run));
    PveResolveDestinationRequest resolve;
    resolve.Expected = run;
    resolve.Event.Operation = Id(91);
    resolve.Event.Step = "rdf-destination";
    resolve.Event.NativeReference = 136;
    resolve.Participants = Owned(request);
    resolve.Destination = {136, 574, 0, "UK", 2};  // Supplied source-locked profile version in this DB-only case.
    ASSERT_EQ(Execute(PveRunRepository::ResolveDestination(resolve, Permit)).Outcome, TransactionOutcome::Committed);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs WHERE profile_id='UK' AND profile_version=2 AND state=6 "
                     "AND map_id=574 AND instance_id IS NULL AND active_group_guid=555"),
              1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE step_id='rdf-destination' AND event_kind=5 AND "
                     "native_ref=136"),
              1u);
    EXPECT_EQ(Execute(PveRunRepository::ResolveDestination(resolve, Permit)).Failure,
              TransactionFailure::GuardRejected);
    EXPECT_EQ(Execute(PveRunRepository::Renew(run, Owned(request), Permit)).Failure, TransactionFailure::GuardRejected);
    run.Profile = "UK";
    run.ProfileVersion = 2;
    run.Map = 574;
    run.State = PveRunState::Entering;
    run.Revision = run.EventSequence = 4;
    ASSERT_EQ(Execute(PveRunRepository::Renew(run, Owned(request), Permit)).Outcome, TransactionOutcome::Committed);
    resolve.Expected = run;
    EXPECT_FALSE(PveRunRepository::ResolveDestination(resolve, Permit));
    EXPECT_EQ(Scalar("SELECT revision FROM playerbots_pve_runs"), 4u);
}

TEST_F(PveRunRepositoryTest, InvalidDestinationResolutionCannotBuildAWriteOrRetargetAnExistingInstance)
{
    auto request = Request();
    PveResolveDestinationRequest original;
    original.Expected = Committed(request);
    original.Expected.Profile = "rdf-random-normal";
    original.Expected.Map = 0;
    original.Expected.State = PveRunState::Queued;
    original.Expected.GroupGuid = 555;
    original.Event.Operation = Id(91);
    original.Event.Step = "rdf-destination";
    original.Event.NativeReference = 136;
    original.Participants = Owned(request);
    original.Destination = {136, 574, 0, "UK", 2};
    using Mutation = std::function<void(PveResolveDestinationRequest&)>;
    std::vector<Mutation> changes{[](auto& value) { value.Expected.Map = 574; },
                                  [](auto& value) { value.Expected.Instance = 100; },
                                  [](auto& value) { value.Expected.GroupGuid = 0; },
                                  [](auto& value) { value.Expected.State = PveRunState::Entering; },
                                  [](auto& value) { value.Expected.Mode = PveControlMode::SupportOnly; },
                                  [](auto& value) { value.Expected.HumanControlSeen = true; },
                                  [](auto& value) { value.Expected.LeaseCount = 10; },
                                  [](auto& value) { value.Destination.Map = 0; },
                                  [](auto& value) { value.Destination.Dungeon = 0; },
                                  [](auto& value) { value.Destination.ProfileVersion = 0; },
                                  [](auto& value) { value.Destination.Profile = "bad/profile"; },
                                  [](auto& value) { value.Destination.Difficulty = 1; },
                                  [](auto& value) { ++value.Event.NativeReference; },
                                  [](auto& value) { value.Participants.pop_back(); }};
    for (std::size_t index = 0; index < changes.size(); ++index)
    {
        SCOPED_TRACE(index);
        auto changed = original;
        changes[index](changed);
        EXPECT_FALSE(PveRunRepository::ResolveDestination(changed, Permit));
    }
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs"), 0u);
}

TEST_F(PveRunRepositoryTest, ResolutionCannotAdoptAnotherNativeGroupOrIgnoreTheCapturedCategoryVersion)
{
    PveReserveRequest request;
    PveRunRecord run;
    ASSERT_NO_FATAL_FAILURE(PrepareQueuedDestinationResolution(request, run));
    PveResolveDestinationRequest resolve;
    resolve.Expected = run;
    resolve.Event.Operation = Id(91);
    resolve.Event.Step = "rdf-destination";
    resolve.Event.NativeReference = 136;
    resolve.Participants = Owned(request);
    resolve.Destination = {136, 574, 0, "UK", 2};
    ++resolve.Expected.GroupGuid;
    EXPECT_EQ(Execute(PveRunRepository::ResolveDestination(resolve, Permit)).Failure,
              TransactionFailure::GuardRejected);
    resolve.Expected = run;
    ASSERT_TRUE(Observer->Execute("UPDATE playerbots_pve_runs SET profile_version=2"));
    EXPECT_EQ(Execute(PveRunRepository::ResolveDestination(resolve, Permit)).Failure,
              TransactionFailure::GuardRejected);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE step_id='rdf-destination'"), 0u);
    EXPECT_EQ(
        Scalar(
            "SELECT COUNT(*) FROM playerbots_pve_runs WHERE profile_id='rdf-random-normal' AND active_group_guid=555"),
        1u);
}

TEST_F(PveRunRepositoryTest, DurableOwnedArrivalStagesTheExactInstanceAndRetainsItsLeaseWithoutNativeReplay)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    native.AllowRdfProposals = native.AllowRdfArrival = true;
    auto proposal = Testing::RandomProposal(Request());
    std::uint8_t id = 150;
    PveRunController controller(repository, native, 42, Id(99), {}, {}, [&] { return Id(id++); });
    native.OnRdfArrival = [&]
    {
        EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs WHERE profile_id='UK' AND profile_version=1 "
                         "AND map_id=574 AND instance_id IS NULL AND state=6"),
                  1u);
        EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE step_id='rdf-destination' AND event_kind=5"),
                  1u);
    };
    ASSERT_TRUE(controller.Submit(proposal, 20, 1000));
    auto run = proposal.Reservation.Run.Control.Run;
    ASSERT_TRUE(Pump(controller, 1000, [&] { return controller.Inspect(run)->Phase == PveAdmissionPhase::RdfStaged; }));
    EXPECT_EQ(controller.Inspect(run)->Run.State, PveRunState::Staging);
    EXPECT_EQ(controller.Inspect(run)->Run.Instance, 8001u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs WHERE profile_id='UK' AND profile_version=1 "
                     "AND map_id=574 AND instance_id=8001 AND state=7 AND revision=45"),
              1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE step_id='rdf-arrival' AND event_kind=5 "
                     "AND native_ref=8001"),
              1u);
    auto events = Scalar("SELECT COUNT(*) FROM playerbots_pve_events");
    ASSERT_TRUE(Pump(controller, 32000, [&] { return repository.Pending() == 0; }));
    EXPECT_EQ(controller.Inspect(run)->Phase, PveAdmissionPhase::RdfStaged);
    EXPECT_EQ(native.Creations, 1u);
    EXPECT_EQ(native.RdfApplied.size(), 11u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events"), events);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, AnUnknownArrivalObservationCommitRetainsClaimsWithoutReplayingNativeEffects)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    native.AllowRdfProposals = native.AllowRdfArrival = true;
    auto proposal = Testing::RandomProposal(Request());
    std::uint8_t id = 150;
    PveRunController controller(repository, native, 42, Id(99), {}, {}, [&] { return Id(id++); });
    native.OnRdfArrival = [&] { pool.LostCommitNext->store(true); };
    ASSERT_TRUE(controller.Submit(proposal, 20, 1000));
    auto run = proposal.Reservation.Run.Control.Run;
    ASSERT_TRUE(
        Pump(controller, 1000, [&] { return controller.Inspect(run)->Phase == PveAdmissionPhase::Quarantined; }));
    EXPECT_TRUE(controller.Holds(proposal.LeaderGuid));
    EXPECT_EQ(Scalar("SELECT instance_id FROM playerbots_pve_runs"), 8001u);
    ASSERT_TRUE(controller.Update(100000));
    EXPECT_EQ(native.Creations, 1u);
    EXPECT_EQ(native.RdfApplied.size(), 11u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, NativeCompletionFactIsOneTimePreservesClearThroughReturnAndRelease)
{
    PveRecordCompletionRequest completion;
    ASSERT_NO_FATAL_FAILURE(PrepareRdfCompletion(completion));
    auto run = completion.Expected;
    auto invalid = completion;
    invalid.Event.NativeReference = 8002;
    EXPECT_FALSE(PveRunRepository::RecordCompletion(invalid, Permit));
    invalid = completion;
    invalid.Expected.Instance = 8002;
    invalid.Event.NativeReference = 8002;
    EXPECT_EQ(Execute(PveRunRepository::RecordCompletion(invalid, Permit)).Failure, TransactionFailure::GuardRejected);
    invalid = completion;
    ++invalid.Participants[2].Generation;
    EXPECT_EQ(Execute(PveRunRepository::RecordCompletion(invalid, Permit)).Failure, TransactionFailure::GuardRejected);
    invalid = completion;
    invalid.Expected.HumanControlSeen = true;
    EXPECT_FALSE(PveRunRepository::RecordCompletion(invalid, Permit));
    invalid = completion;
    invalid.Expected.State = PveRunState::Completed;
    EXPECT_FALSE(PveRunRepository::RecordCompletion(invalid, Permit));

    // The repository fixture supplies the native observation. It tests durable fencing,
    // never boss completion, reward delivery or physical cleanup.
    ASSERT_EQ(Execute(PveRunRepository::RecordCompletion(completion, Permit)).Outcome, TransactionOutcome::Committed);
    EXPECT_EQ(Execute(PveRunRepository::RecordCompletion(completion, Permit)).Failure,
              TransactionFailure::GuardRejected);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs WHERE state=11 AND outcome=1 "
                     "AND completed_at IS NOT NULL AND ended_at IS NULL AND active_group_guid=555 "
                     "AND instance_id=8001 AND revision=6"),
              1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE step_id='rdf-native-completed' "
                     "AND event_kind=5"),
              1u);
    run.State = PveRunState::Completed;
    run.Revision = run.EventSequence = 6;
    PveTransitionRequest returning;
    returning.Expected = run;
    returning.Participants = completion.Participants;
    returning.Event = {Id(94), "rdf-return-start", "", 0, 8001};
    returning.NextState = PveRunState::Returning;
    returning.NextMode = PveControlMode::Autonomous;
    returning.Map = run.Map;
    returning.Instance = run.Instance;
    returning.Difficulty = run.Difficulty;
    ASSERT_EQ(Execute(PveRunRepository::Advance(returning, Permit)).Outcome, TransactionOutcome::Committed);
    run.State = PveRunState::Returning;
    run.Revision = run.EventSequence = 7;
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs WHERE state=13 AND outcome=1 "
                     "AND completed_at IS NOT NULL AND ended_at IS NULL AND active_group_guid=555"),
              1u);
    ASSERT_EQ(Execute(PveRunRepository::Release(run, {Id(95), "rdf-native-cleanup", "", 0, 555},
                                                completion.Participants, true, Permit))
                  .Outcome,
              TransactionOutcome::Committed);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs WHERE state=14 AND outcome=1 "
                     "AND completed_at IS NOT NULL AND ended_at IS NOT NULL AND active_group_guid IS NULL "
                     "AND revision=8"),
              1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE run_id IS NULL AND generation=2"), 5u);
}

TEST_F(PveRunRepositoryTest, NativeCompletionUnknownCommitCannotDuplicateOutcomeOrJournal)
{
    PveRecordCompletionRequest completion;
    ASSERT_NO_FATAL_FAILURE(PrepareRdfCompletion(completion));
    Writer->LoseCommitAcknowledgement = true;
    EXPECT_EQ(Execute(PveRunRepository::RecordCompletion(completion, Permit)).Outcome,
              TransactionOutcome::Indeterminate);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs WHERE state=11 AND outcome=1 "
                     "AND completed_at IS NOT NULL AND ended_at IS NULL AND revision=6"),
              1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE step_id='rdf-native-completed'"), 1u);
    EXPECT_EQ(Execute(PveRunRepository::RecordCompletion(completion, Permit)).Failure,
              TransactionFailure::GuardRejected);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE step_id='rdf-native-completed'"), 1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE run_id IS NOT NULL"), 5u);
}

TEST_F(PveRunRepositoryTest, NativeCompletionTypedQueueCommitsOneObservedResult)
{
    PveRecordCompletionRequest completion;
    ASSERT_NO_FATAL_FAILURE(PrepareRdfCompletion(completion));
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    PveWriteQueue queue(repository);
    std::optional<PveWriteResult> result;
    auto ticket = queue.Submit(
        completion, Permit, [&](auto const& control) { return control == completion.Expected.Control; },
        [&](auto const& value) { result = value; });
    ASSERT_TRUE(ticket);
    ASSERT_TRUE(Pump(queue, 1000, [&] { return result.has_value(); }));
    EXPECT_EQ(result->Status, PveWriteStatus::Committed);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs WHERE state=11 AND outcome=1 "
                     "AND revision=6 AND ended_at IS NULL"),
              1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE step_id='rdf-native-completed'"), 1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE run_id IS NOT NULL"), 5u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, NativeCompletionTypedQueueQuarantinesUnknownCommitWithoutRetry)
{
    PveRecordCompletionRequest completion;
    ASSERT_NO_FATAL_FAILURE(PrepareRdfCompletion(completion));
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    PveWriteQueue queue(repository);
    std::optional<PveWriteResult> result;
    pool.LostCommitNext->store(true);
    auto ticket = queue.Submit(
        completion, Permit, [&](auto const& control) { return control == completion.Expected.Control; },
        [&](auto const& value) { result = value; });
    ASSERT_TRUE(ticket);
    ASSERT_TRUE(Pump(queue, 1000, [&] { return result.has_value(); }));
    EXPECT_EQ(result->Status, PveWriteStatus::ReconcileRequired);
    auto pending = queue.Inspect(*ticket);
    ASSERT_TRUE(pending);
    EXPECT_TRUE(pending->Quarantined);
    ASSERT_TRUE(queue.Update(50000));
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs WHERE state=11 AND outcome=1 "
                     "AND revision=6 AND ended_at IS NULL"),
              1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE step_id='rdf-native-completed'"), 1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE run_id IS NOT NULL"), 5u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, ArrivalObservationIsOneTimeAndCannotChangeTheResolvedNativeDestination)
{
    PveReserveRequest request;
    PveRunRecord run;
    ASSERT_NO_FATAL_FAILURE(PrepareQueuedDestinationResolution(request, run));
    PveResolveDestinationRequest resolve;
    resolve.Expected = run;
    resolve.Event = {Id(91), "rdf-destination", "", 0, 136};
    resolve.Participants = Owned(request);
    resolve.Destination = {136, 574, 0, "UK", 1};
    ASSERT_EQ(Execute(PveRunRepository::ResolveDestination(resolve, Permit)).Outcome, TransactionOutcome::Committed);
    run.Profile = "UK";
    run.ProfileVersion = 1;
    run.Map = 574;
    run.State = PveRunState::Entering;
    run.Revision = run.EventSequence = 4;
    PveRecordArrivalRequest arrival{run, {Id(92), "rdf-arrival", "", 0, 8001}, Owned(request), 8001};
    auto changed = arrival;
    ++changed.Expected.Map;
    EXPECT_EQ(Execute(PveRunRepository::RecordArrival(changed, Permit)).Failure, TransactionFailure::GuardRejected);
    changed = arrival;
    ++changed.Expected.GroupGuid;
    EXPECT_EQ(Execute(PveRunRepository::RecordArrival(changed, Permit)).Failure, TransactionFailure::GuardRejected);
    changed = arrival;
    ++changed.Expected.ProfileVersion;
    EXPECT_EQ(Execute(PveRunRepository::RecordArrival(changed, Permit)).Failure, TransactionFailure::GuardRejected);
    ASSERT_EQ(Execute(PveRunRepository::RecordArrival(arrival, Permit)).Outcome, TransactionOutcome::Committed);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs WHERE state=7 AND instance_id=8001 "
                     "AND revision=5 AND map_id=574 AND profile_id='UK'"),
              1u);
    EXPECT_EQ(Execute(PveRunRepository::RecordArrival(arrival, Permit)).Failure, TransactionFailure::GuardRejected);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE step_id='rdf-arrival'"), 1u);
}

TEST_F(PveRunRepositoryTest, InvalidArrivalObservationCannotClaimAnUnresolvedOrAlreadyOwnedInstance)
{
    auto request = Request();
    auto run = Committed(request);
    run.State = PveRunState::Entering;
    run.GroupGuid = 555;
    PveRecordArrivalRequest original{run, {Id(92), "rdf-arrival", "", 0, 8001}, Owned(request), 8001};
    using Mutation = std::function<void(PveRecordArrivalRequest&)>;
    std::vector<Mutation> changes{[](auto& value) { value.Expected.Map = 0; },
                                  [](auto& value) { value.Expected.Instance = 7001; },
                                  [](auto& value) { value.Expected.GroupGuid = 0; },
                                  [](auto& value) { value.Expected.State = PveRunState::Queued; },
                                  [](auto& value) { value.Expected.Mode = PveControlMode::SupportOnly; },
                                  [](auto& value) { value.Expected.HumanControlSeen = true; },
                                  [](auto& value) { value.Expected.Difficulty = 2; },
                                  [](auto& value) { value.Instance = 0; },
                                  [](auto& value) { ++value.Event.NativeReference; },
                                  [](auto& value) { value.Participants.pop_back(); }};
    for (std::size_t index = 0; index < changes.size(); ++index)
    {
        SCOPED_TRACE(index);
        auto changed = original;
        changes[index](changed);
        EXPECT_FALSE(PveRunRepository::RecordArrival(changed, Permit));
    }
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs"), 0u);
}

TEST_F(PveRunRepositoryTest, CurrentOwnerCleanupReleasesKnownAbsentGroupAndItsExactRamCohort)
{
    for (unsigned scenario = 0; scenario < 3; ++scenario)
    {
        SCOPED_TRACE(scenario);  // Own ACK, already Released, lost cleanup COMMIT ACK.
        PveTestPool pool;
        pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
        ASSERT_EQ(pool.Open(), 0u);
        ASSERT_TRUE(pool.PrepareStatements());
        PveRunRepository repository(pool);
        Testing::PveRunNativeProbe native;
        native.Group += scenario;
        auto claims = std::make_shared<PveActorClaims>();
        PveRunController controller(repository, native, 42, Id(99), {}, claims);
        auto proposal = Testing::Proposal(Request(1 + scenario, scenario * 10));
        proposal.CreateOperation = Id(220 + scenario);
        auto run = proposal.Reservation.Run.Control.Run;
        ASSERT_TRUE(PrepareQuarantined(controller, proposal));
        ASSERT_EQ(controller.Runs(), 1u);
        ASSERT_EQ(claims->Size(), 5u);
        auto context = controller.CaptureCleanup(run);
        ASSERT_TRUE(context);
        if (scenario == 1)
        {
            auto stored = controller.Inspect(run)->Run;
            PveRunEvent event;
            event.Operation = Id(230);
            event.Step = "previous-release";
            ASSERT_EQ(Execute(PveRunRepository::Release(stored, event, context->Participants, true, Permit)).Outcome,
                      TransactionOutcome::Committed);
        }
        unsigned identities = 0;
        unsigned probes = 0;
        PveAuthoritySource proof;
        PveCurrentRunRecovery recovery(
            repository, 42, Id(99),
            [&](PveStoredRun const& facts)
            {
                ++probes;
                EXPECT_EQ(facts.Run.GroupGuid, native.Group);
                EXPECT_EQ(facts.Run.Control, context->Control);
                EXPECT_EQ(facts.Members.size(), 5u);
                if (scenario == 2)
                    pool.LostCommitNext->store(true);
                return PveRecoveryNativeProof{PveRecoveryNativeState::Cleared, proof.Capture()};
            },
            [&]
            {
                ++identities;
                return Id(240 + scenario);
            },
            CleanupHooks(controller));
        if (scenario == 2)
        {
            ASSERT_TRUE(Pump(controller, recovery, 1000, [&] { return recovery.Statistics().UnknownCommits == 1; }));
            EXPECT_EQ(controller.Runs(), 1u);
            EXPECT_EQ(claims->Size(), 5u);
        }
        ASSERT_TRUE(Pump(controller, recovery, scenario == 2 ? 6000 : 1000,
                         [&] { return recovery.Statistics().ClaimsReleased == 1; }));
        auto stats = recovery.Statistics();
        EXPECT_EQ(stats.Released, scenario == 0 ? 1u : 0u);
        EXPECT_EQ(stats.ObservedReleased, scenario == 0 ? 0u : 1u);
        EXPECT_EQ(stats.UnknownCommits, scenario == 2 ? 1u : 0u);
        EXPECT_EQ(probes, 1u);
        EXPECT_EQ(identities, scenario == 1 ? 0u : 1u);
        EXPECT_EQ(controller.Runs(), 0u);
        EXPECT_EQ(claims->Size(), 0u);
        EXPECT_TRUE(claims->BeginAutomatic(proposal.LeaderGuid));
        EXPECT_FALSE(context->IsCurrent());
        EXPECT_EQ(native.Creations, 1u);
        EXPECT_EQ(
            Scalar(
                "SELECT COUNT(*) FROM playerbots_pve_runs WHERE state=14 AND revision=4 AND active_group_guid IS NULL"),
            scenario + 1u);
        EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=2 AND run_id IS NULL"),
                  (scenario + 1u) * 5u);
        EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE event_kind=6"), scenario + 1u);
        pool.Close();
    }
}

TEST_F(PveRunRepositoryTest, CurrentOwnerCleanupKeepsClaimsForUnknownPresentOrRevokedNativeProof)
{
    for (unsigned scenario = 0; scenario < 3; ++scenario)
    {
        SCOPED_TRACE(scenario);
        PveTestPool pool;
        pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
        ASSERT_EQ(pool.Open(), 0u);
        ASSERT_TRUE(pool.PrepareStatements());
        PveRunRepository repository(pool);
        Testing::PveRunNativeProbe native;
        native.Group += scenario;
        auto claims = std::make_shared<PveActorClaims>();
        PveRunController controller(repository, native, 42, Id(99), {}, claims);
        auto proposal = Testing::Proposal(Request(1 + scenario, scenario * 10));
        proposal.CreateOperation = Id(220 + scenario);
        ASSERT_TRUE(PrepareQuarantined(controller, proposal));
        unsigned identities = 0;
        auto revoked = std::make_shared<std::atomic_bool>(false);
        PveCurrentRunRecovery recovery(
            repository, 42, Id(99),
            [&](PveStoredRun const&)
            {
                return PveRecoveryNativeProof{scenario == 0   ? PveRecoveryNativeState::Unknown
                                              : scenario == 1 ? PveRecoveryNativeState::Present
                                                              : PveRecoveryNativeState::Cleared,
                                              revoked};
            },
            [&]
            {
                ++identities;
                return Id(240);
            },
            CleanupHooks(controller));
        ASSERT_TRUE(Pump(controller, recovery, 1000, [&] { return recovery.Statistics().Deferred == 1; }));
        EXPECT_EQ(identities, 0u);
        EXPECT_EQ(recovery.Statistics().ClaimsReleased, 0u);
        EXPECT_EQ(controller.Runs(), 1u);
        EXPECT_EQ(claims->Size(), 5u);
        EXPECT_FALSE(claims->BeginAutomatic(proposal.LeaderGuid));
        EXPECT_EQ(native.Creations, 1u);
        EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE event_kind=6"), 0u);
        pool.Close();
    }
}

TEST_F(PveRunRepositoryTest, CurrentOwnerCleanupStoppedInsideHooksCannotDispatchOrReleaseClaims)
{
    for (unsigned scenario = 0; scenario < 4; ++scenario)
    {
        SCOPED_TRACE(scenario);  // List, refreshed RAM owner, native proof, operation generator.
        PveTestPool pool;
        pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
        ASSERT_EQ(pool.Open(), 0u);
        ASSERT_TRUE(pool.PrepareStatements());
        PveRunRepository repository(pool);
        Testing::PveRunNativeProbe native;
        native.Group += scenario;
        auto claims = std::make_shared<PveActorClaims>();
        PveRunController controller(repository, native, 42, Id(99), {}, claims);
        auto proposal = Testing::Proposal(Request(1 + scenario, scenario * 10));
        proposal.CreateOperation = Id(220 + scenario);
        ASSERT_TRUE(PrepareQuarantined(controller, proposal));
        auto hooks = CleanupHooks(controller);
        PveCurrentRunRecovery* owner = nullptr;
        auto list = hooks.List;
        hooks.List = [&]
        {
            if (scenario == 0)
                owner->Stop();
            return list();
        };
        unsigned captures = 0;
        auto capture = hooks.Capture;
        hooks.Capture = [&](PveId const& id)
        {
            if (++captures == 2 && scenario == 1)
                owner->Stop();
            return capture(id);
        };
        PveAuthoritySource proof;
        PveCurrentRunRecovery recovery(
            repository, 42, Id(99),
            [&](PveStoredRun const&)
            {
                if (scenario == 2)
                    owner->Stop();
                return PveRecoveryNativeProof{PveRecoveryNativeState::Cleared, proof.Capture()};
            },
            [&]
            {
                if (scenario == 3)
                    owner->Stop();
                return Id(240);
            },
            std::move(hooks));
        owner = &recovery;
        ASSERT_TRUE(Pump(controller, recovery, 1000, [&] { return recovery.Statistics().Stopped; }));
        for (unsigned tick = 0; tick < 5; ++tick)
            recovery.Update(6000);
        EXPECT_EQ(recovery.Statistics().ClaimsReleased, 0u);
        EXPECT_EQ(controller.Runs(), 1u);
        EXPECT_EQ(claims->Size(), 5u);
        EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE event_kind=6"), 0u);
        EXPECT_EQ(native.Creations, 1u);
        pool.Close();
    }
}

TEST_F(PveRunRepositoryTest, CurrentOwnerCleanupNeedsEveryAdvancedLeaseEvenAfterTheRunIsReleased)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    auto claims = std::make_shared<PveActorClaims>();
    PveRunController controller(repository, native, 42, Id(99), {}, claims);
    auto proposal = Testing::Proposal(Request());
    auto run = proposal.Reservation.Run.Control.Run;
    ASSERT_TRUE(PrepareQuarantined(controller, proposal));
    auto context = controller.CaptureCleanup(run);
    ASSERT_TRUE(context);
    auto wrong = context->Control;
    ++wrong.AuthorityEpoch;
    EXPECT_FALSE(controller.AcknowledgeReleased(wrong, true, true));
    PveRunEvent event;
    event.Operation = Id(230);
    event.Step = "previous-release";
    ASSERT_EQ(
        Execute(PveRunRepository::Release(controller.Inspect(run)->Run, event, context->Participants, true, Permit))
            .Outcome,
        TransactionOutcome::Committed);
    // Deliberately corrupt one row only in this private regression fixture.
    ASSERT_TRUE(Observer->Execute("UPDATE playerbots_pve_leases SET generation=1 ORDER BY bot_guid LIMIT 1"));
    PveAuthoritySource proof;
    PveCurrentRunRecovery recovery(
        repository, 42, Id(99),
        [&](PveStoredRun const&) { return PveRecoveryNativeProof{PveRecoveryNativeState::Cleared, proof.Capture()}; },
        [] { return Id(240); }, CleanupHooks(controller));
    ASSERT_TRUE(Pump(controller, recovery, 1000, [&] { return recovery.Statistics().Deferred == 1; }));
    EXPECT_EQ(recovery.Statistics().ClaimsReleased, 0u);
    EXPECT_EQ(controller.Runs(), 1u);
    EXPECT_EQ(claims->Size(), 5u);
    EXPECT_FALSE(claims->BeginAutomatic(proposal.LeaderGuid));
    EXPECT_EQ(native.Creations, 1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE event_kind=6"), 1u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, CurrentOwnerCleanupReleasesCommittedAdmissionBeforeAnyNativeDispatch)
{
    for (unsigned scenario = 0; scenario < 3; ++scenario)
    {
        SCOPED_TRACE(scenario);  // Reservation ACK, create-intent ACK, lost create-intent COMMIT ACK.
        PveTestPool pool;
        pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
        ASSERT_EQ(pool.Open(), 0u);
        ASSERT_TRUE(pool.PrepareStatements());
        PveRunRepository repository(pool);
        Testing::PveRunNativeProbe native;
        auto claims = std::make_shared<PveActorClaims>();
        PveRunController controller(repository, native, 42, Id(99), {}, claims);
        auto proposal = Testing::Proposal(Request(1 + scenario, scenario * 10));
        proposal.CreateOperation = Id(220 + scenario);
        auto run = proposal.Reservation.Run.Control.Run;
        ASSERT_TRUE(controller.Submit(proposal, 20, 1000));
        ASSERT_TRUE(Pump(controller, 1000,
                         [&]
                         {
                             auto progress = controller.Inspect(run);
                             return progress && progress->Phase == PveAdmissionPhase::Reserved;
                         }));
        if (scenario)
        {
            if (scenario == 2)
                pool.LostCommitNext->store(true);
            ASSERT_TRUE(Pump(controller, 1000,
                             [&]
                             {
                                 auto progress = controller.Inspect(run);
                                 return progress && progress->Phase == (scenario == 1 ? PveAdmissionPhase::CreatingGroup
                                                                                      : PveAdmissionPhase::Quarantined);
                             }));
        }
        controller.Stop();
        auto progress = controller.Inspect(run);
        ASSERT_TRUE(progress);
        ASSERT_FALSE(progress->NativeMayExist);
        ASSERT_EQ(progress->NativeGroup, 0u);
        ASSERT_GE(progress->Run.Revision, 1u);
        ASSERT_EQ(native.Creations, 0u);
        unsigned probes = 0;
        unsigned identities = 0;
        PveCurrentRunRecovery recovery(
            repository, 42, Id(99),
            [&](PveStoredRun const&)
            {
                ++probes;  // An unknown group GUID must never be treated as a native absence proof.
                return PveRecoveryNativeProof{};
            },
            [&]
            {
                ++identities;
                return Id(240 + scenario);
            },
            CleanupHooks(controller));
        ASSERT_TRUE(Pump(controller, recovery, 1000, [&] { return recovery.Statistics().ClaimsReleased == 1; }));
        EXPECT_EQ(recovery.Statistics().Released, 1u);
        EXPECT_EQ(recovery.Statistics().ObservedReleased, 0u);
        EXPECT_EQ(probes, 0u);
        EXPECT_EQ(identities, 1u);
        EXPECT_EQ(native.Creations, 0u);
        EXPECT_EQ(controller.Runs(), 0u);
        EXPECT_EQ(claims->Size(), 0u);
        EXPECT_TRUE(claims->BeginAutomatic(proposal.LeaderGuid));
        EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs WHERE state=14 AND active_group_guid IS NULL"),
                  scenario + 1u);
        EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=2 AND run_id IS NULL"),
                  (scenario + 1u) * 5u);
        EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE event_kind=6"), scenario + 1u);
        EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE event_kind=2"), 0u);
        EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE step_id='reconcile-undispatched'"),
                  scenario + 1u);
        pool.Close();
    }
}

TEST_F(PveRunRepositoryTest, CurrentOwnerCleanupCannotCallUnknownNativeCreationAnUndispatchedAdmission)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    native.NativeUnknown = true;
    auto claims = std::make_shared<PveActorClaims>();
    PveRunController controller(repository, native, 42, Id(99), {}, claims);
    auto proposal = Testing::Proposal(Request());
    auto run = proposal.Reservation.Run.Control.Run;
    ASSERT_TRUE(controller.Submit(proposal, 20, 1000));
    ASSERT_TRUE(Pump(controller, 1000,
                     [&]
                     {
                         auto progress = controller.Inspect(run);
                         return progress && progress->Phase == PveAdmissionPhase::Quarantined;
                     }));
    auto progress = controller.Inspect(run);
    ASSERT_TRUE(progress && progress->NativeMayExist);
    EXPECT_EQ(progress->NativeGroup, 0u);
    EXPECT_FALSE(controller.CaptureCleanup(run));
    unsigned effects = 0;
    PveCurrentRunRecovery recovery(
        repository, 42, Id(99),
        [&](PveStoredRun const&)
        {
            ++effects;
            return PveRecoveryNativeProof{};
        },
        [&]
        {
            ++effects;
            return Id(240);
        },
        CleanupHooks(controller));
    for (unsigned tick = 0; tick < 10; ++tick)
    {
        ASSERT_TRUE(controller.Update(1000));
        recovery.Update(1000);
    }
    EXPECT_EQ(effects, 0u);
    EXPECT_EQ(recovery.Statistics().Examined, 0u);
    EXPECT_EQ(controller.Runs(), 1u);
    EXPECT_EQ(claims->Size(), 5u);
    EXPECT_FALSE(claims->BeginAutomatic(proposal.LeaderGuid));
    EXPECT_EQ(native.Creations, 1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE event_kind=6"), 0u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, CurrentOwnerCleanupRejectsUnexpectedDbGroupForUndispatchedAdmission)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    auto claims = std::make_shared<PveActorClaims>();
    PveRunController controller(repository, native, 42, Id(99), {}, claims);
    auto proposal = Testing::Proposal(Request());
    auto run = proposal.Reservation.Run.Control.Run;
    ASSERT_TRUE(controller.Submit(proposal, 20, 1000));
    ASSERT_TRUE(Pump(controller, 1000,
                     [&]
                     {
                         auto progress = controller.Inspect(run);
                         return progress && progress->Phase == PveAdmissionPhase::Reserved;
                     }));
    controller.Stop();
    // Deliberate inconsistent binding in this private regression DB only.
    ASSERT_TRUE(Observer->Execute("UPDATE playerbots_pve_runs SET active_group_guid=777"));
    unsigned effects = 0;
    PveCurrentRunRecovery recovery(
        repository, 42, Id(99),
        [&](PveStoredRun const&)
        {
            ++effects;
            return PveRecoveryNativeProof{};
        },
        [&]
        {
            ++effects;
            return Id(240);
        },
        CleanupHooks(controller));
    ASSERT_TRUE(Pump(controller, recovery, 1000, [&] { return recovery.Statistics().Deferred == 1; }));
    EXPECT_EQ(effects, 0u);
    EXPECT_EQ(recovery.Statistics().ClaimsReleased, 0u);
    EXPECT_EQ(controller.Runs(), 1u);
    EXPECT_EQ(claims->Size(), 5u);
    EXPECT_EQ(native.Creations, 0u);
    EXPECT_EQ(Scalar("SELECT active_group_guid FROM playerbots_pve_runs"), 777u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE event_kind=6"), 0u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, CurrentOwnerCleanupRetiresUnknownReservationWithoutInventingItsAdmissionAck)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    auto claims = std::make_shared<PveActorClaims>();
    PveRunController controller(repository, native, 42, Id(99), {}, claims);
    auto proposal = Testing::Proposal(Request());
    auto run = proposal.Reservation.Run.Control.Run;
    ASSERT_TRUE(PrepareUnknownReservation(pool, controller, proposal));
    auto progress = controller.Inspect(run);
    ASSERT_TRUE(progress && !progress->NativeMayExist);
    ASSERT_EQ(progress->Run.Revision, 0u);
    auto cleanup = controller.CaptureCleanup(run);
    ASSERT_TRUE(cleanup);
    EXPECT_EQ(controller.Inspect(run)->Run.Revision, 0u);  // Capturing cleanup never invents admission ACK.
    ASSERT_EQ(cleanup->Participants.size(), 5u);
    for (auto const& member : cleanup->Participants)
        EXPECT_EQ(member.Generation, 1u);  // Deterministic expected result of this RAM attempt's generation0.
    unsigned probes = 0;
    unsigned writes = 0;
    PveCurrentRunRecovery recovery(
        repository, 42, Id(99),
        [&](PveStoredRun const&)
        {
            ++probes;
            return PveRecoveryNativeProof{};
        },
        [&]
        {
            ++writes;
            return Id(240);
        },
        CleanupHooks(controller));
    ASSERT_TRUE(Pump(controller, recovery, 1000, [&] { return recovery.Statistics().ClaimsReleased == 1; }));
    EXPECT_EQ(probes, 0u);
    EXPECT_EQ(writes, 1u);
    EXPECT_EQ(recovery.Statistics().Released, 1u);
    EXPECT_EQ(recovery.Statistics().ObservedReleased, 0u);
    EXPECT_EQ(controller.Runs(), 0u);
    EXPECT_EQ(claims->Size(), 0u);
    EXPECT_TRUE(claims->BeginAutomatic(proposal.LeaderGuid));
    EXPECT_FALSE(cleanup->IsCurrent());
    EXPECT_EQ(native.Creations, 0u);
    EXPECT_EQ(Scalar("SELECT revision FROM playerbots_pve_runs WHERE state=14"), 2u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=2 AND run_id IS NULL"), 5u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE event_kind=6"), 1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE event_kind=2"), 0u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, UnknownReservationCleanupKeepsClaimsWithoutItsOriginalDurableIntent)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    auto claims = std::make_shared<PveActorClaims>();
    PveRunController controller(repository, native, 42, Id(99), {}, claims);
    auto proposal = Testing::Proposal(Request());
    ASSERT_TRUE(PrepareUnknownReservation(pool, controller, proposal));
    // Deliberately corrupt only this private fixture's reservation operation identity.
    ASSERT_TRUE(Observer->Execute(
        "UPDATE playerbots_pve_events SET operation_id=UNHEX('000000000000000000000000000000EE') WHERE event_kind=1"));
    unsigned effects = 0;
    PveCurrentRunRecovery recovery(
        repository, 42, Id(99),
        [&](PveStoredRun const&)
        {
            ++effects;
            return PveRecoveryNativeProof{};
        },
        [&]
        {
            ++effects;
            return Id(240);
        },
        CleanupHooks(controller));
    ASSERT_TRUE(Pump(controller, recovery, 1000, [&] { return recovery.Statistics().Deferred == 1; }));
    EXPECT_EQ(effects, 0u);
    EXPECT_EQ(controller.Runs(), 1u);
    EXPECT_EQ(claims->Size(), 5u);
    EXPECT_FALSE(claims->BeginAutomatic(proposal.LeaderGuid));
    EXPECT_EQ(native.Creations, 0u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE event_kind=6"), 0u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, UnknownReservationCleanupRequiresItsExactExpectedPostReservationGeneration)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    auto claims = std::make_shared<PveActorClaims>();
    PveRunController controller(repository, native, 42, Id(99), {}, claims);
    auto proposal = Testing::Proposal(Request());
    ASSERT_TRUE(PrepareUnknownReservation(pool, controller, proposal));
    // Coherent but unexpected ownership generation in this private regression DB.
    ASSERT_TRUE(Observer->Execute("UPDATE playerbots_pve_leases SET generation=2"));
    ASSERT_TRUE(Observer->Execute("UPDATE playerbots_pve_members SET lease_generation=2"));
    unsigned effects = 0;
    PveCurrentRunRecovery recovery(
        repository, 42, Id(99),
        [&](PveStoredRun const&)
        {
            ++effects;
            return PveRecoveryNativeProof{};
        },
        [&]
        {
            ++effects;
            return Id(240);
        },
        CleanupHooks(controller));
    ASSERT_TRUE(Pump(controller, recovery, 1000, [&] { return recovery.Statistics().Deferred == 1; }));
    EXPECT_EQ(effects, 0u);
    EXPECT_EQ(controller.Runs(), 1u);
    EXPECT_EQ(claims->Size(), 5u);
    EXPECT_EQ(native.Creations, 0u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE event_kind=6"), 0u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, UnknownReservationCleanupObservesAlreadyReleasedCohortWithoutReplayingAWrite)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    auto claims = std::make_shared<PveActorClaims>();
    PveRunController controller(repository, native, 42, Id(99), {}, claims);
    auto proposal = Testing::Proposal(Request());
    auto run = proposal.Reservation.Run.Control.Run;
    ASSERT_TRUE(PrepareUnknownReservation(pool, controller, proposal));
    ASSERT_EQ(controller.Inspect(run)->Run.Revision, 0u);
    auto event = proposal.Reservation.Event;
    event.Operation = Id(230);
    event.Step = "previous-release";
    ASSERT_EQ(Execute(PveRunRepository::Release(Committed(proposal.Reservation), event, Owned(proposal.Reservation),
                                                true, Permit))
                  .Outcome,
              TransactionOutcome::Committed);
    unsigned effects = 0;
    PveCurrentRunRecovery recovery(
        repository, 42, Id(99),
        [&](PveStoredRun const&)
        {
            ++effects;
            return PveRecoveryNativeProof{};
        },
        [&]
        {
            ++effects;
            return Id(240);
        },
        CleanupHooks(controller));
    ASSERT_TRUE(Pump(controller, recovery, 1000, [&] { return recovery.Statistics().ClaimsReleased == 1; }));
    EXPECT_EQ(effects, 0u);
    EXPECT_EQ(recovery.Statistics().Released, 0u);
    EXPECT_EQ(recovery.Statistics().ObservedReleased, 1u);
    EXPECT_EQ(controller.Runs(), 0u);
    EXPECT_EQ(claims->Size(), 0u);
    EXPECT_TRUE(claims->BeginAutomatic(proposal.LeaderGuid));
    EXPECT_EQ(native.Creations, 0u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE event_kind=6"), 1u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, PreviousBootInitialReservationReleasesExpiredClaimsWithoutNativeProbeOrReplay)
{
    for (unsigned scenario = 0; scenario < 2; ++scenario)
    {
        SCOPED_TRACE(scenario);  // Own release ACK and actual cleanup COMMIT with a lost ACK.
        auto request = Request(1 + scenario, scenario * 10);
        ASSERT_EQ(Execute(PveRunRepository::Reserve(request, Permit)).Outcome, TransactionOutcome::Committed);
        ASSERT_TRUE(
            Observer->Execute("UPDATE playerbots_pve_leases SET expires_at=DATE_SUB(UTC_TIMESTAMP(3),INTERVAL 1 "
                              "SECOND) WHERE run_id IS NOT NULL"));
        PveTestPool pool;
        pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
        ASSERT_EQ(pool.Open(), 0u);
        ASSERT_TRUE(pool.PrepareStatements());
        PveRunRepository repository(pool);
        unsigned probes = 0;
        unsigned identities = 0;
        PveRunRecovery recovery(
            repository, 42, Id(200),
            [&](PveStoredRun const&)
            {
                ++probes;
                return PveRecoveryNativeProof{};
            },
            [&]
            {
                ++identities;
                if (scenario)
                    pool.LostCommitNext->store(true);
                return Id(240 + scenario);
            });
        if (scenario)
            ASSERT_TRUE(Pump(recovery, 1000, [&] { return recovery.Statistics().UnknownCommits == 1; }));
        ASSERT_TRUE(Pump(recovery, scenario ? 6000 : 1000, [&] { return recovery.Statistics().StartupScanComplete; }));
        EXPECT_EQ(probes, 0u);
        EXPECT_EQ(identities, 1u);
        EXPECT_EQ(recovery.Statistics().Released, scenario ? 0u : 1u);
        EXPECT_EQ(recovery.Statistics().ObservedReleased, scenario ? 1u : 0u);
        EXPECT_EQ(recovery.Statistics().Unresolved, 0u);
        EXPECT_EQ(
            Scalar(
                "SELECT COUNT(*) FROM playerbots_pve_runs WHERE state=14 AND revision=2 AND active_group_guid IS NULL"),
            scenario + 1u);
        EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=2 AND run_id IS NULL"),
                  (scenario + 1u) * 5u);
        EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE event_kind=6 AND native_ref IS NULL"),
                  scenario + 1u);
        EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE event_kind=2"), 0u);
        pool.Close();
    }
}

TEST_F(PveRunRepositoryTest, PreviousBootCreateIntentWithoutGroupGuidStillNeedsNativeReconciliation)
{
    auto request = Request();
    ASSERT_EQ(Execute(PveRunRepository::Reserve(request, Permit)).Outcome, TransactionOutcome::Committed);
    PveTransitionRequest intent;
    intent.Expected = Committed(request);
    intent.Event.Operation = Id(220);
    intent.Event.Step = "create-group";
    intent.Participants = Owned(request);
    intent.NextState = PveRunState::Assembling;
    intent.NextMode = PveControlMode::Autonomous;
    ASSERT_EQ(Execute(PveRunRepository::Advance(intent, Permit)).Outcome, TransactionOutcome::Committed);
    ASSERT_TRUE(
        Observer->Execute("UPDATE playerbots_pve_leases SET expires_at=DATE_SUB(UTC_TIMESTAMP(3),INTERVAL 1 SECOND)"));
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    unsigned probes = 0;
    unsigned identities = 0;
    PveRunRecovery recovery(
        repository, 42, Id(200),
        [&](PveStoredRun const& stored)
        {
            ++probes;
            EXPECT_EQ(stored.Run.GroupGuid, 0u);
            EXPECT_EQ(stored.Run.Revision, 2u);
            return PveRecoveryNativeProof{};
        },
        [&]
        {
            ++identities;
            return Id(240);
        });
    ASSERT_TRUE(Pump(recovery, 1000, [&] { return recovery.Statistics().StartupScanComplete; }));
    EXPECT_EQ(probes, 1u);
    EXPECT_EQ(identities, 0u);
    EXPECT_EQ(recovery.Statistics().Released, 0u);
    EXPECT_EQ(recovery.Statistics().Unresolved, 1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=1 AND run_id IS NOT NULL"), 5u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE event_kind=6"), 0u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, RecoveryCannotTreatAnUnidentifiedCreationAsAClearedNativeGroup)
{
    for (std::uint8_t index = 1; index <= 3; ++index)
    {
        auto request = Request(index, index * 10);
        ASSERT_EQ(Execute(PveRunRepository::Reserve(request, Permit)).Outcome, TransactionOutcome::Committed);
        PveTransitionRequest intent;
        intent.Expected = Committed(request);
        intent.Event.Operation = Id(220 + index);
        intent.Event.Step = index == 3 ? "join-member" : "create-group";
        intent.Event.ActorGuid = index == 2 ? 123 : request.Participants.back().Guid;
        intent.Participants = Owned(request);
        intent.NextState = PveRunState::Assembling;
        intent.NextMode = PveControlMode::Autonomous;
        ASSERT_EQ(Execute(PveRunRepository::Advance(intent, Permit)).Outcome, TransactionOutcome::Committed);
    }
    ASSERT_TRUE(
        Observer->Execute("UPDATE playerbots_pve_leases SET expires_at=DATE_SUB(UTC_TIMESTAMP(3),INTERVAL 1 SECOND)"));
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    PveAuthoritySource native;
    unsigned probes = 0;
    PveRunRecovery recovery(
        repository, 42, Id(200),
        [&](PveStoredRun const& stored)
        {
            ++probes;
            EXPECT_EQ(stored.Run.GroupGuid, 0u);
            if (stored.Run.Control.Run == Id(1))
            {
                EXPECT_TRUE(stored.CreateIntent);
                if (stored.CreateIntent)
                {
                    EXPECT_EQ(stored.CreateIntent->Operation, Id(221));
                    EXPECT_EQ(stored.CreateIntent->LeaderGuid, Request(1, 10).Participants.back().Guid);
                }
            }
            if (stored.Run.Control.Run == Id(3))
                EXPECT_FALSE(stored.CreateIntent);
            return PveRecoveryNativeProof{PveRecoveryNativeState::Cleared, native.Capture(), true};
        },
        [] { return Id(240); });
    for (unsigned pass = 1; pass <= 2; ++pass)
    {
        ASSERT_TRUE(Pump(recovery, 1000 + (pass - 1) * PveRunRecovery::RetryInterval,
                         [&] { return recovery.Statistics().Deferred == 3 * pass; }));
        // Finish the page before checking per-scan counters.
        recovery.Update(1000 + (pass - 1) * PveRunRecovery::RetryInterval);
        EXPECT_TRUE(recovery.Statistics().StartupScanComplete);
        EXPECT_EQ(recovery.Statistics().Unresolved, 3u);
        EXPECT_EQ(recovery.Statistics().UnacknowledgedCreates, 1u);
        EXPECT_EQ(recovery.Statistics().Released, 0u);
        EXPECT_EQ(probes, 3 * pass);
    }
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=1 AND run_id IS NOT NULL"), 15u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE event_kind=6"), 0u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, RecoveryCannotUseStaleReservationHeaderToHideLaterCreateIntent)
{
    auto request = Request();
    ASSERT_EQ(Execute(PveRunRepository::Reserve(request, Permit)).Outcome, TransactionOutcome::Committed);
    PveTransitionRequest intent;
    intent.Expected = Committed(request);
    intent.Event.Operation = Id(220);
    intent.Event.Step = "create-group";
    intent.Event.ActorGuid = request.Participants.front().Guid;
    intent.Participants = Owned(request);
    intent.NextState = PveRunState::Assembling;
    intent.NextMode = PveControlMode::Autonomous;
    ASSERT_EQ(Execute(PveRunRepository::Advance(intent, Permit)).Outcome, TransactionOutcome::Committed);
    // Deliberate inconsistent journal in the private schema only.
    ASSERT_TRUE(Observer->Execute("UPDATE playerbots_pve_runs SET state=2,revision=1,event_seq=1"));
    ASSERT_TRUE(
        Observer->Execute("UPDATE playerbots_pve_leases SET expires_at=DATE_SUB(UTC_TIMESTAMP(3),INTERVAL 1 SECOND)"));
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    unsigned probes = 0;
    PveRunRecovery recovery(
        repository, 42, Id(200),
        [&](PveStoredRun const& stored)
        {
            ++probes;
            EXPECT_FALSE(stored.InitialReservationOperation);
            return PveRecoveryNativeProof{};
        },
        [] { return Id(240); });
    ASSERT_TRUE(Pump(recovery, 1000, [&] { return recovery.Statistics().StartupScanComplete; }));
    EXPECT_EQ(probes, 1u);
    EXPECT_EQ(recovery.Statistics().Unresolved, 1u);
    EXPECT_EQ(recovery.Statistics().UnacknowledgedCreates, 0u);
    EXPECT_EQ(recovery.Statistics().Released, 0u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=1 AND run_id IS NOT NULL"), 5u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, PreviousBootInitialReservationNeedsItsUnambiguousOriginalJournal)
{
    for (unsigned scenario = 0; scenario < 3; ++scenario)
    {
        SCOPED_TRACE(scenario);
        auto request = Request(1 + scenario, scenario * 10);
        ASSERT_EQ(Execute(PveRunRepository::Reserve(request, Permit)).Outcome, TransactionOutcome::Committed);
        // Deliberate contradictory origins only in this private regression namespace.
        if (scenario == 0)
            ASSERT_TRUE(Observer->Execute("UPDATE playerbots_pve_events SET step_id='not-reserve'"));
        else if (scenario == 1)
            ASSERT_TRUE(Observer->Execute("UPDATE playerbots_pve_events SET actor_guid=123"));
        else
            ASSERT_TRUE(Observer->Execute("UPDATE playerbots_pve_events SET native_ref=777"));
        ASSERT_TRUE(Observer->Execute(
            "UPDATE playerbots_pve_leases SET expires_at=DATE_SUB(UTC_TIMESTAMP(3),INTERVAL 1 SECOND)"));
        PveTestPool pool;
        pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
        ASSERT_EQ(pool.Open(), 0u);
        ASSERT_TRUE(pool.PrepareStatements());
        PveRunRepository repository(pool);
        unsigned identities = 0;
        PveRunRecovery recovery(
            repository, 42, Id(200), [](PveStoredRun const&) { return PveRecoveryNativeProof{}; },
            [&]
            {
                ++identities;
                return Id(240);
            });
        ASSERT_TRUE(Pump(recovery, 1000, [&] { return recovery.Statistics().StartupScanComplete; }));
        EXPECT_EQ(identities, 0u);
        EXPECT_EQ(recovery.Statistics().Released, 0u);
        EXPECT_EQ(recovery.Statistics().Unresolved, scenario + 1u);
        EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=1 AND run_id IS NOT NULL"),
                  (scenario + 1u) * 5u);
        EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE event_kind=6"), 0u);
        pool.Close();
    }
}

TEST_F(PveRunRepositoryTest, DefiniteNativeRejectionBeforeMutationRetiresItsIntentWithoutCallingItUnknown)
{
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    native.RejectBeforeCoreCreate = true;
    auto claims = std::make_shared<PveActorClaims>();
    PveRunController controller(repository, native, 42, Id(99), {}, claims);
    auto proposal = Testing::Proposal(Request());
    auto run = proposal.Reservation.Run.Control.Run;
    ASSERT_TRUE(controller.Submit(proposal, 20, 1000));
    ASSERT_TRUE(Pump(controller, 1000,
                     [&]
                     {
                         auto progress = controller.Inspect(run);
                         return progress && progress->Phase == PveAdmissionPhase::Quarantined;
                     }));
    auto progress = controller.Inspect(run);
    ASSERT_TRUE(progress);
    EXPECT_EQ(progress->Run.Revision, 2u);
    EXPECT_EQ(progress->NativeGroup, 0u);
    EXPECT_FALSE(progress->NativeMayExist);
    EXPECT_EQ(native.Creations, 0u);
    EXPECT_EQ(native.DefiniteRejections, 1u);
    auto context = controller.CaptureCleanup(run);
    ASSERT_TRUE(context && context->IsCurrent());
    unsigned probes = 0;
    PveCurrentRunRecovery recovery(
        repository, 42, Id(99),
        [&](PveStoredRun const&)
        {
            ++probes;
            return PveRecoveryNativeProof{};
        },
        [] { return Id(240); }, CleanupHooks(controller));
    ASSERT_TRUE(Pump(controller, recovery, 1000, [&] { return recovery.Statistics().ClaimsReleased == 1; }));
    EXPECT_EQ(probes, 0u);
    EXPECT_EQ(recovery.Statistics().Released, 1u);
    EXPECT_EQ(controller.Runs(), 0u);
    EXPECT_EQ(claims->Size(), 0u);
    EXPECT_TRUE(claims->BeginAutomatic(proposal.LeaderGuid));
    EXPECT_EQ(native.Creations, 0u);
    EXPECT_EQ(native.DefiniteRejections, 1u);
    EXPECT_EQ(Scalar("SELECT revision FROM playerbots_pve_runs WHERE state=14"), 3u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE event_kind=2"), 0u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE generation=2 AND run_id IS NULL"), 5u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, CompletedRdfReturnCleanupPreservesClearAndRetiresOnlyExactLeases)
{
    std::shared_ptr<PveRunCleanupContext> context;
    ASSERT_NO_FATAL_FAILURE(PrepareCompletedRdfCleanup(context));
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    bool acknowledged = false;
    PveCurrentRunRecovery recovery(
        repository, 42, Id(99), [&](PveStoredRun const&)
        { return PveRecoveryNativeProof{PveRecoveryNativeState::Cleared, context->Authority, true}; },
        [] { return Id(240); },
        PveCurrentRecoveryHooks{[&] { return std::vector<PveId>{context->Control.Run}; },
                                [&](PveId const&) { return context; },
                                [&](PveControlFence const& fence)
                                {
                                    acknowledged = fence == context->Control;
                                    return acknowledged;
                                }});
    ASSERT_TRUE(PumpCompletedRdfCleanup(recovery, [&] { return recovery.Statistics().ClaimsReleased == 1; }));
    EXPECT_TRUE(acknowledged);
    EXPECT_EQ(recovery.Statistics().Released, 1u);
    EXPECT_EQ(Scalar("SELECT state FROM playerbots_pve_runs"), 14u);
    EXPECT_EQ(Scalar("SELECT outcome FROM playerbots_pve_runs"), 1u);
    EXPECT_EQ(Scalar("SELECT revision FROM playerbots_pve_runs"), 9u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs WHERE completed_at IS NOT NULL"), 1u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE run_id IS NOT NULL"), 0u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_events WHERE step_id='rdf-return-released'"), 1u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, CompletedRdfReturnCleanupDefersAChangedDatabaseRevision)
{
    std::shared_ptr<PveRunCleanupContext> context;
    ASSERT_NO_FATAL_FAILURE(PrepareCompletedRdfCleanup(context));
    ++context->ExpectedRevision;
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    bool acknowledged = false;
    PveCurrentRunRecovery recovery(
        repository, 42, Id(99), [&](PveStoredRun const&)
        { return PveRecoveryNativeProof{PveRecoveryNativeState::Cleared, context->Authority, true}; },
        [] { return Id(240); },
        PveCurrentRecoveryHooks{[&] { return std::vector<PveId>{context->Control.Run}; },
                                [&](PveId const&) { return context; },
                                [&](PveControlFence const&)
                                {
                                    acknowledged = true;
                                    return true;
                                }});
    ASSERT_TRUE(PumpCompletedRdfCleanup(recovery, [&] { return recovery.Statistics().Deferred > 0; }));
    EXPECT_FALSE(acknowledged);
    EXPECT_EQ(recovery.Statistics().Released, 0u);
    EXPECT_EQ(Scalar("SELECT state FROM playerbots_pve_runs"), 13u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE run_id IS NOT NULL"), 5u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, CompletedRdfReturnCleanupDefersAChangedPersistedOutcome)
{
    std::shared_ptr<PveRunCleanupContext> context;
    ASSERT_NO_FATAL_FAILURE(PrepareCompletedRdfCleanup(context));
    ASSERT_TRUE(Observer->Execute("UPDATE playerbots_pve_runs SET outcome=4"));
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    bool acknowledged = false;
    PveCurrentRunRecovery recovery(
        repository, 42, Id(99), [&](PveStoredRun const&)
        { return PveRecoveryNativeProof{PveRecoveryNativeState::Cleared, context->Authority, true}; },
        [] { return Id(240); },
        PveCurrentRecoveryHooks{[&] { return std::vector<PveId>{context->Control.Run}; },
                                [&](PveId const&) { return context; },
                                [&](PveControlFence const&)
                                {
                                    acknowledged = true;
                                    return true;
                                }});
    ASSERT_TRUE(PumpCompletedRdfCleanup(recovery, [&] { return recovery.Statistics().Deferred > 0; }));
    EXPECT_FALSE(acknowledged);
    EXPECT_EQ(recovery.Statistics().Released, 0u);
    EXPECT_EQ(Scalar("SELECT outcome FROM playerbots_pve_runs"), 4u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE run_id IS NOT NULL"), 5u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, NativeGroupPersistenceReadsOriginalCharacterGroupMetadataAsynchronously)
{
    ASSERT_NO_FATAL_FAILURE(PrepareNativeGroupPersistenceRows());
    ASSERT_TRUE(Observer->Execute("INSERT INTO `groups` VALUES(7,11)"));
    ASSERT_TRUE(Observer->Execute("INSERT INTO group_member VALUES(7,15),(7,11),(7,13),(7,12),(7,14)"));
    ASSERT_TRUE(Observer->Execute("INSERT INTO lfg_data VALUES(7,202,6)"));
    PveNativeGroupPersistence reader(std::getenv("PLAYERBOTS_PVE_TEST_DB"));
    ASSERT_TRUE(reader.Open());
    std::optional<std::optional<PveNativeGroupPersistenceSnapshot>> result;
    ASSERT_TRUE(reader.Read(7, [&](auto value) { result.emplace(std::move(value)); }));
    ASSERT_TRUE(PumpNativeGroupPersistence(reader, [&] { return result.has_value(); }));
    ASSERT_TRUE(*result);
    auto const& value = **result;
    EXPECT_TRUE(value.IsConsistent());
    EXPECT_FALSE(value.IsAbsent());
    EXPECT_TRUE(value.GroupPresent && value.LfgPresent);
    EXPECT_EQ(value.Leader, 11u);
    EXPECT_EQ(value.Dungeon, 202u);
    EXPECT_EQ(value.LfgState, 6u);
    EXPECT_EQ(value.Members, (std::vector<std::uint64_t>{11, 12, 13, 14, 15}));
    EXPECT_EQ(reader.Pending(), 0u);
}

TEST_F(PveRunRepositoryTest, NativeGroupPersistenceKeepsOrphanRowsDistinctFromActualAbsence)
{
    ASSERT_NO_FATAL_FAILURE(PrepareNativeGroupPersistenceRows());
    PveNativeGroupPersistence reader(std::getenv("PLAYERBOTS_PVE_TEST_DB"));
    ASSERT_TRUE(reader.Open());
    auto read = [&]
    {
        std::optional<std::optional<PveNativeGroupPersistenceSnapshot>> result;
        EXPECT_TRUE(reader.Read(7, [&](auto value) { result.emplace(std::move(value)); }));
        EXPECT_TRUE(PumpNativeGroupPersistence(reader, [&] { return result.has_value(); }));
        return result.value_or(std::nullopt);
    };
    auto absent = read();
    ASSERT_TRUE(absent);
    EXPECT_TRUE(absent->IsAbsent());
    ASSERT_TRUE(Observer->Execute("INSERT INTO group_member VALUES(7,11)"));
    auto member = read();
    ASSERT_TRUE(member);
    EXPECT_FALSE(member->IsAbsent());
    EXPECT_FALSE(member->GroupPresent);
    EXPECT_EQ(member->Members.size(), 1u);
    ASSERT_TRUE(Observer->Execute("DELETE FROM group_member"));
    ASSERT_TRUE(Observer->Execute("INSERT INTO lfg_data VALUES(7,202,6)"));
    auto lfg = read();
    ASSERT_TRUE(lfg);
    EXPECT_FALSE(lfg->IsAbsent());
    EXPECT_TRUE(lfg->LfgPresent);
}

TEST_F(PveRunRepositoryTest, NativeGroupPersistenceAccepts25MembersAndRejectsAnOversizedResultAsUnknown)
{
    ASSERT_NO_FATAL_FAILURE(PrepareNativeGroupPersistenceRows());
    for (unsigned id = 1; id <= 25; ++id)
        ASSERT_TRUE(Observer->Execute("INSERT INTO group_member VALUES(7," + std::to_string(id) + ")"));
    PveNativeGroupPersistence reader(std::getenv("PLAYERBOTS_PVE_TEST_DB"));
    ASSERT_TRUE(reader.Open());
    std::optional<std::optional<PveNativeGroupPersistenceSnapshot>> result;
    ASSERT_TRUE(reader.Read(7, [&](auto value) { result.emplace(std::move(value)); }));
    ASSERT_TRUE(PumpNativeGroupPersistence(reader, [&] { return result.has_value(); }));
    ASSERT_TRUE(*result);
    EXPECT_EQ((**result).Members.size(), 25u);
    ASSERT_TRUE(Observer->Execute("INSERT INTO group_member VALUES(7,26)"));
    result.reset();
    ASSERT_TRUE(reader.Read(7, [&](auto value) { result.emplace(std::move(value)); }));
    ASSERT_TRUE(PumpNativeGroupPersistence(reader, [&] { return result.has_value(); }));
    EXPECT_FALSE(*result);  // Unknown is never an empty/absent group receipt.
}

TEST_F(PveRunRepositoryTest, NativeGroupPersistenceBoundsPendingWorkAndSupportsStopInsideItsCallback)
{
    ASSERT_NO_FATAL_FAILURE(PrepareNativeGroupPersistenceRows());
    PveNativeGroupPersistence reader(std::getenv("PLAYERBOTS_PVE_TEST_DB"));
    ASSERT_TRUE(reader.Open());
    unsigned callbacks = 0;
    for (unsigned index = 0; index < PveNativeGroupPersistence::MaximumPending; ++index)
        ASSERT_TRUE(reader.Read(7,
                                [&](auto value)
                                {
                                    EXPECT_TRUE(value && value->IsAbsent());
                                    ++callbacks;
                                    reader.Stop();
                                }));
    EXPECT_FALSE(reader.Read(7, [](auto) { FAIL() << "Work cap exceeded"; }));
    ASSERT_TRUE(PumpNativeGroupPersistence(reader, [&] { return callbacks > 0; }));
    EXPECT_EQ(callbacks, 1u);
    EXPECT_EQ(reader.Pending(), 0u);
    EXPECT_FALSE(reader.Read(7, [](auto) { FAIL() << "Stopped owner cannot dispatch"; }));
}

TEST_F(PveRunRepositoryTest, CompletedRdfReturnCleanupRejectsMemoryOnlyNativeAbsenceWithoutDatabaseProof)
{
    std::shared_ptr<PveRunCleanupContext> context;
    ASSERT_NO_FATAL_FAILURE(PrepareCompletedRdfCleanup(context));
    PveTestPool pool;
    pool.SetConnectionInfo(std::getenv("PLAYERBOTS_PVE_TEST_DB"), 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    PveRunRepository repository(pool);
    bool acknowledged = false;
    PveCurrentRunRecovery recovery(
        repository, 42, Id(99),
        [&](PveStoredRun const& stopped)
        {
            EXPECT_EQ(stopped.NativeCleanupOperation, context->NativeCleanupOperation);
            EXPECT_EQ(stopped.NativeCleanupAuthority, context->Authority);
            return PveRecoveryNativeProof{PveRecoveryNativeState::Cleared, context->Authority, false};
        },
        [] { return Id(240); },
        PveCurrentRecoveryHooks{[&] { return std::vector<PveId>{context->Control.Run}; },
                                [&](PveId const&) { return context; },
                                [&](PveControlFence const&)
                                {
                                    acknowledged = true;
                                    return true;
                                }});
    ASSERT_TRUE(PumpCompletedRdfCleanup(recovery, [&] { return recovery.Statistics().Deferred > 0; }));
    EXPECT_FALSE(acknowledged);
    EXPECT_EQ(recovery.Statistics().Released, 0u);
    EXPECT_EQ(Scalar("SELECT state FROM playerbots_pve_runs"), 13u);
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE run_id IS NOT NULL"), 5u);
    pool.Close();
}

TEST_F(PveRunRepositoryTest, DurableRaidEntryPreservesActorIntentsAndFinalExactLeaseSet)
{
    for (std::uint8_t mode = 0; mode < 4; ++mode)
    {
        auto request = Request(20 + mode, 1000 * (mode + 1));
        request.Run.Profile = "ICC";
        request.Run.Map = 631;
        request.Run.Difficulty = mode;
        std::size_t count = mode % 2 ? 25u : 10u;
        while (request.Participants.size() < count)
        {
            auto member = request.Participants.back();
            ++member.Guid;
            member.Subgroup = static_cast<std::uint8_t>(request.Participants.size() / 5);
            request.Participants.push_back(member);
        }
        ASSERT_EQ(Execute(PveRunRepository::Reserve(request, Permit)).Outcome, TransactionOutcome::Committed);
        auto run = Committed(request);
        auto members = Owned(request);
        auto group = 555u + mode;
        auto event = request.Event;
        event.Step = "group-created";
        ASSERT_EQ(Execute(PveRunRepository::Acknowledge(run, event, group, Permit)).Outcome,
                  TransactionOutcome::Committed);
        run.Revision = run.EventSequence = 2;
        run.GroupGuid = group;
        // The operation/kind index is unique across the realm, including earlier modes.
        std::uint8_t id = static_cast<std::uint8_t>(50 + 32 * mode);
        for (auto const& member : members)
        {
            PveTransitionRequest intent;
            intent.Expected = run;
            intent.Event = {Id(++id), "raid-enter", "", member.Guid, 77};
            intent.Participants = members;
            intent.Map = run.Map;
            intent.Difficulty = mode;
            intent.NextState = PveRunState::Entering;
            intent.NextMode = PveControlMode::Autonomous;
            ASSERT_EQ(Execute(PveRunRepository::Advance(intent, Permit)).Outcome, TransactionOutcome::Committed);
            ++run.Revision;
            ++run.EventSequence;
            run.State = PveRunState::Entering;
            auto ack = intent.Event;
            ack.Step = "raid-member-arrived";
            ack.NativeReference = 8001;
            ASSERT_EQ(Execute(PveRunRepository::Acknowledge(run, ack, group, Permit)).Outcome,
                      TransactionOutcome::Committed);
            ++run.Revision;
            ++run.EventSequence;
        }
        PveRecordArrivalRequest arrival{run, {Id(++id), "raid-arrival", "", 0, 8001}, members, 8001};
        auto bad = arrival;
        bad.Event.Step = "rdf-arrival";
        EXPECT_FALSE(PveRunRepository::RecordArrival(bad, Permit));
        bad = arrival;
        bad.Participants.pop_back();
        EXPECT_FALSE(PveRunRepository::RecordArrival(bad, Permit));
        bad = arrival;
        ++bad.Participants.back().Generation;
        EXPECT_EQ(Execute(PveRunRepository::RecordArrival(bad, Permit)).Failure, TransactionFailure::GuardRejected);
        ASSERT_EQ(Execute(PveRunRepository::RecordArrival(arrival, Permit)).Outcome, TransactionOutcome::Committed);
        EXPECT_EQ(Execute(PveRunRepository::RecordArrival(arrival, Permit)).Failure, TransactionFailure::GuardRejected);
        ++run.Revision;
        ++run.EventSequence;
        run.Instance = arrival.Instance;
        run.State = PveRunState::Staging;
        PveRecordCompletionRequest clear{run, {Id(++id), "raid-native-completed", "", 0, run.Instance}, members};
        auto invalid = clear;
        invalid.Event.Step = "rdf-native-completed";
        EXPECT_FALSE(PveRunRepository::RecordCompletion(invalid, Permit));
        invalid = clear;
        invalid.Expected.Profile = "NAXX";
        EXPECT_FALSE(PveRunRepository::RecordCompletion(invalid, Permit));
        invalid = clear;
        invalid.Participants.pop_back();
        EXPECT_FALSE(PveRunRepository::RecordCompletion(invalid, Permit));
        invalid = clear;
        ++invalid.Participants.back().Generation;
        EXPECT_EQ(Execute(PveRunRepository::RecordCompletion(invalid, Permit)).Failure,
                  TransactionFailure::GuardRejected);
        ASSERT_EQ(Execute(PveRunRepository::RecordCompletion(clear, Permit)).Outcome, TransactionOutcome::Committed);
        EXPECT_EQ(Execute(PveRunRepository::RecordCompletion(clear, Permit)).Failure,
                  TransactionFailure::GuardRejected);
        // DB-only receipts. The live bridge separately verifies item use, cooldown and native arrival.
        run.State = PveRunState::Completed;
        ++run.Revision;
        ++run.EventSequence;
        auto nextOperation = [&]
        {
            auto operation = Id(++id);
            operation.Bytes[0] = static_cast<std::uint8_t>(mode + 1);
            return operation;
        };
        PveTransitionRequest returning;
        returning.Event = {nextOperation(), "raid-return-start", "hearthstone", 0, run.Instance};
        returning.Expected = run;
        returning.Participants = members;
        returning.NextState = PveRunState::Returning;
        returning.NextMode = PveControlMode::Autonomous;
        returning.Map = run.Map;
        returning.Instance = run.Instance;
        returning.Difficulty = mode;
        ASSERT_EQ(Execute(PveRunRepository::Advance(returning, Permit)).Outcome, TransactionOutcome::Committed);
        run.State = PveRunState::Returning;
        ++run.Revision;
        ++run.EventSequence;
        for (auto actor = members.rbegin(); actor != members.rend(); ++actor)
        {
            returning.Event = {nextOperation(), "raid-hearth", "", actor->Guid, run.Instance};
            returning.Expected = run;
            ASSERT_EQ(Execute(PveRunRepository::Advance(returning, Permit)).Outcome, TransactionOutcome::Committed);
            ++run.Revision;
            ++run.EventSequence;
            auto ack = returning.Event;
            ack.Step = "raid-exited";
            ASSERT_EQ(Execute(PveRunRepository::Acknowledge(run, ack, group, Permit)).Outcome,
                      TransactionOutcome::Committed);
            ++run.Revision;
            ++run.EventSequence;
        }
        returning.Expected = run;
        returning.Event = {nextOperation(), "raid-group-cleanup", "", 0, group};
        ASSERT_EQ(Execute(PveRunRepository::Advance(returning, Permit)).Outcome, TransactionOutcome::Committed);
        ++run.Revision;
        ++run.EventSequence;
        PveRunEvent release{nextOperation(), "raid-return-released", "", 0, group};
        EXPECT_FALSE(PveRunRepository::Release(run, release, members, false, Permit));
        auto stale = members;
        ++stale.back().Generation;
        EXPECT_EQ(Execute(PveRunRepository::Release(run, release, stale, true, Permit)).Failure,
                  TransactionFailure::GuardRejected);
        ASSERT_EQ(Execute(PveRunRepository::Release(run, release, members, true, Permit)).Outcome,
                  TransactionOutcome::Committed);
        EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_runs WHERE state=14 AND outcome=1"), mode + 1u);
        EXPECT_EQ(Scalar("SELECT COUNT(*) FROM playerbots_pve_leases WHERE run_id IS NOT NULL"), 0u);
    }
}
