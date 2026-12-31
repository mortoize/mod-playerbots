/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_RUN_REPOSITORY_H
#define PLAYERBOTS_PVE_RUN_REPOSITORY_H

#include <algorithm>
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "AsyncCallbackProcessor.h"
#include "PlayerbotsDatabase.h"
#include "PveAuthority.h"
#include "PveDestinationResolution.h"
#include "PveRunModel.h"
#include "QueryCallback.h"
#include "Transaction.h"

namespace PlayerbotPve
{
enum class PveMemberRole : std::uint8_t
{
    Tank = 1,
    Healer,
    Damage,
    Vehicle,
    Controller
};

// Revoke this object on the world thread when a captured native fence changes.
// The DB worker reads only this atomic value.
class PveWritePermit
{
public:
    static constexpr std::size_t MaximumWitnesses = 64;
    static std::shared_ptr<PveWritePermit> ForWitnesses(std::vector<PveAuthorityWitness> witnesses)
    {
        if (witnesses.empty() || witnesses.size() > MaximumWitnesses)
            return {};
        auto permit = std::make_shared<PveWritePermit>();
        permit->_witnesses = std::move(witnesses);
        return permit->IsValid() ? permit : nullptr;
    }
    bool IsValid() const noexcept
    {
        return _valid.load(std::memory_order_acquire) &&
               std::all_of(_witnesses.begin(), _witnesses.end(),
                           [](auto const& witness) { return witness && witness->load(std::memory_order_acquire); });
    }
    void Revoke() noexcept { _valid.store(false, std::memory_order_release); }

private:
    std::atomic<bool> _valid{true};
    std::vector<PveAuthorityWitness> _witnesses;
};

struct PveLeaseParticipant
{
    std::uint64_t Guid = 0;
    std::uint64_t SessionEpoch = 0;
    std::uint64_t AiEpoch = 0;
    std::uint64_t ControllerGuid = 0;
    std::uint64_t ControlEpoch = 0;
    std::uint64_t Generation = 0;
    PveMemberRole Role = PveMemberRole::Damage;
    std::uint8_t Subgroup = 0;
    bool ExpiredOwnershipReconciled = false;
};

struct PveRunRecord
{
    PveControlFence Control;
    std::string Profile;
    std::uint32_t ProfileVersion = 0;
    PveRunState State = PveRunState::Reserved;
    PveControlMode Mode = PveControlMode::Autonomous;
    std::uint64_t Revision = 0;
    std::uint64_t EventSequence = 0;
    std::uint64_t GroupGuid = 0;
    std::uint16_t Map = 0;
    std::uint32_t Instance = 0;
    std::uint8_t Difficulty = 0;
    std::uint32_t ModeMask = 0;
    std::uint8_t LeaseCount = 0;
    bool HumanControlSeen = false;
};

struct PveRunEvent
{
    PveId Operation;
    std::string Step;
    std::string Detail;
    std::uint64_t ActorGuid = 0;
    std::uint64_t NativeReference = 0;
    std::uint16_t Reason = 0;
};

struct PveReserveRequest
{
    PveRunRecord Run;
    PveRunEvent Event;
    std::vector<PveLeaseParticipant> Participants;
};

struct PveResolveDestinationRequest
{
    PveRunRecord Expected;
    PveRunEvent Event;
    std::vector<PveLeaseParticipant> Participants;
    PveDestinationResolution Destination;
};

// A factual observation of the already owned cohort, never an organizing action.
struct PveRecordArrivalRequest
{
    PveRunRecord Expected;
    PveRunEvent Event;
    std::vector<PveLeaseParticipant> Participants;
    std::uint32_t Instance = 0;
};

// A source-proven terminal RDF or raid fact; does not dispatch or replay a native action.
struct PveRecordCompletionRequest
{
    PveRunRecord Expected;
    PveRunEvent Event;
    std::vector<PveLeaseParticipant> Participants;
};

struct PveTransitionRequest
{
    PveRunRecord Expected;
    PveRunEvent Event;
    std::vector<PveLeaseParticipant> Participants;
    PveRunState NextState = PveRunState::Paused;
    PveControlMode NextMode = PveControlMode::Paused;
    std::uint8_t Outcome = 0;
    std::uint16_t Map = 0;
    std::uint32_t Instance = 0;
    std::uint8_t Difficulty = 0;
    std::uint32_t ModeMask = 0;
};

struct PveLeaseCandidate
{
    std::uint64_t Guid = 0;
    std::uint64_t Generation = 0;
    PveId OwnerRun;
    PveId OwnerBoot;
    bool Available = false;
    std::uint64_t Remaining = 0;
};

struct PveOperationRecord
{
    bool IntentRecorded = false;
    bool AckRecorded = false;
};

enum class PveReadStatus : std::uint8_t
{
    Unknown,
    Missing,
    Present
};

struct PveStoredMember
{
    PveLeaseParticipant Member;
    bool Human = false;
    std::optional<PveLeaseCandidate> Lease;
};

struct PveStoredCreateIntent
{
    PveId Operation;
    std::uint64_t LeaderGuid = 0;
};

struct PveStoredRun
{
    // DB state does not grant current native authority. Both RAM epochs are zero.
    PveRunRecord Run;
    std::uint8_t Outcome = 0;
    std::string LastConfirmedStep;
    // Canonical first reservation event, read in the same statement as run/member/lease facts.
    // This journal evidence can exclude an unrecorded native dispatch, never grant AI control.
    std::optional<PveId> InitialReservationOperation;
    std::vector<PveStoredMember> Members;
    // Current stopped RAM owner only; never reconstructed by the database snapshot parser.
    PveId NativeCleanupOperation;
    PveAuthorityWitness NativeCleanupAuthority;
    // Journal only. The native group GUID is generated inside Group::Create, after this intent.
    std::optional<PveStoredCreateIntent> CreateIntent;
};

struct PveSnapshotRead
{
    PveReadStatus Status = PveReadStatus::Unknown;
    std::optional<PveStoredRun> Snapshot;
};

struct PveRecoveryHint
{
    PveId Run;
    PveId Boot;
    std::uint64_t Revision = 0;
};

// Call and poll this repository on the world thread. Completion means a DB
// result only; the caller must check current native fences before dispatch.
class PveRunRepository
{
public:
    using Completion = std::function<void(TransactionExecutionResult const&)>;
    using CandidateCompletion = std::function<void(std::optional<std::vector<PveLeaseCandidate>>)>;
    using OperationCompletion = std::function<void(std::optional<PveOperationRecord>)>;
    using SnapshotCompletion = std::function<void(PveSnapshotRead)>;
    using RecoveryCompletion = std::function<void(std::optional<std::vector<PveRecoveryHint>>)>;
    static constexpr std::size_t MaximumPending = 64;

    explicit PveRunRepository(PlayerbotsDatabasePool& database) : _database(database) {}
    void Update();
    std::size_t Pending() const { return _pending; }
    bool Submit(PlayerbotsDatabaseTransaction transaction, Completion completion);
    bool ReadCandidates(std::uint32_t realm, std::vector<std::uint64_t> guids, CandidateCompletion completion);
    bool ReadOperation(PveOperationFence const& fence, OperationCompletion completion);
    bool ReadSnapshot(std::uint32_t realm, PveId const& run, SnapshotCompletion completion);
    bool ReadRecoverable(std::uint32_t realm, PveId const& after, RecoveryCompletion completion);

    static PlayerbotsDatabaseTransaction Reserve(PveReserveRequest const& request,
                                                 std::shared_ptr<PveWritePermit> const& permit);
    static PlayerbotsDatabaseTransaction Renew(PveRunRecord const& expected,
                                               std::vector<PveLeaseParticipant> const& participants,
                                               std::shared_ptr<PveWritePermit> const& permit);
    static PlayerbotsDatabaseTransaction Advance(PveTransitionRequest const& request,
                                                 std::shared_ptr<PveWritePermit> const& permit);
    static PlayerbotsDatabaseTransaction ResolveDestination(PveResolveDestinationRequest const& request,
                                                            std::shared_ptr<PveWritePermit> const& permit);
    static PlayerbotsDatabaseTransaction RecordArrival(PveRecordArrivalRequest const& request,
                                                       std::shared_ptr<PveWritePermit> const& permit);
    static PlayerbotsDatabaseTransaction RecordCompletion(PveRecordCompletionRequest const& request,
                                                          std::shared_ptr<PveWritePermit> const& permit);
    static PlayerbotsDatabaseTransaction Acknowledge(PveRunRecord const& expected, PveRunEvent const& event,
                                                     std::uint64_t observedGroupGuid,
                                                     std::shared_ptr<PveWritePermit> const& permit);
    static PlayerbotsDatabaseTransaction Release(PveRunRecord const& expected, PveRunEvent const& event,
                                                 std::vector<PveLeaseParticipant> const& participants,
                                                 bool nativeCleanupConfirmed,
                                                 std::shared_ptr<PveWritePermit> const& permit);
    // Historical-owner cleanup only: native effects must be closed or excluded by journal proof,
    // and all matching leases must still be expired when the transaction executes.
    static PlayerbotsDatabaseTransaction ReleaseExpired(PveRunRecord const& expected, PveRunEvent const& event,
                                                        std::vector<PveLeaseParticipant> const& participants,
                                                        bool nativeCleanupConfirmed,
                                                        std::shared_ptr<PveWritePermit> const& permit);

    static PlayerbotsDatabaseTransaction Adopt(PveRunRecord const& expected, PveRunEvent const& event,
                                               std::vector<PveLeaseParticipant> const& participants,
                                               PveId const& newBoot, std::shared_ptr<PveWritePermit> const& permit);

    static PlayerbotsDatabaseTransaction Purge(std::uint32_t realm, std::uint32_t eventDays, std::uint32_t runDays,
                                               std::uint32_t limit, std::shared_ptr<PveWritePermit> const& permit);

private:
    PlayerbotsDatabasePool& _database;
    AsyncCallbackProcessor<QueryCallback> _queries;
    AsyncCallbackProcessor<TransactionCallback> _transactions;
    std::size_t _pending = 0;
    bool CanSubmit() const;
};
}  // namespace PlayerbotPve

#endif
