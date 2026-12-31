/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveRunRepository.h"

#include <algorithm>
#include <limits>
#include <set>

#include "PveContentCatalog.h"
#include "PveRunStatements.h"
#include "PveTransaction.h"
#include "QueryResult.h"

namespace PlayerbotPve
{
namespace
{
constexpr auto MaximumGeneration = std::numeric_limits<std::uint64_t>::max();
// Matches the three time modes of PLAYERBOTS_GUARD_PVE_OWNED_LEASE. Identity/generation
// are always required; expiry is an additional condition, never ownership by itself.
enum class LeaseTime : std::uint8_t
{
    Any = 0,
    Unexpired = 1,
    Expired = 2
};

template <PlayerbotsDatabaseStatements Index, typename... Args>
PlayerbotsDatabasePreparedStatement* Statement(Args const&... args)
{
    constexpr auto definition = FindPveStatement(Index);
    static_assert(definition && definition->Parameters() == sizeof...(args));
    auto result = new PlayerbotsDatabasePreparedStatement(Index, definition->Parameters());
    result->SetArguments(args...);
    return result;
}

bool Identifier(std::string const& value, std::size_t maximum, bool empty = false)
{
    return (empty || !value.empty()) && value.size() <= maximum &&
           std::all_of(value.begin(), value.end(),
                       [](unsigned char character)
                       {
                           return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
                                  (character >= '0' && character <= '9') || character == '_' || character == '-' ||
                                  character == '.';
                       });
}

bool Valid(PveRunEvent const& event)
{
    return event.Operation.IsValid() && Identifier(event.Step, 96, true) && event.Detail.size() <= 1024;
}

bool Valid(PveRunRecord const& run, bool existing)
{
    auto state = static_cast<std::uint8_t>(run.State);
    auto mode = static_cast<std::uint8_t>(run.Mode);
    return run.Control.IsValid() && Identifier(run.Profile, 64) && run.ProfileVersion && state >= 1 && state < 14 &&
           mode >= 1 && mode <= 3 && run.Difficulty <= 3 &&
           (!existing || (run.Revision && run.Revision < MaximumGeneration && run.EventSequence &&
                          run.EventSequence < MaximumGeneration && run.LeaseCount && run.LeaseCount <= 25));
}

std::optional<std::vector<PveLeaseParticipant>> Sorted(std::vector<PveLeaseParticipant> participants, bool reserve)
{
    if (participants.empty() || participants.size() > 25 ||
        (reserve && participants.size() != 5 && participants.size() != 10 && participants.size() != 25))
        return std::nullopt;
    std::sort(participants.begin(), participants.end(),
              [](auto const& left, auto const& right) { return left.Guid < right.Guid; });
    std::uint64_t previous = 0;
    for (auto const& member : participants)
    {
        auto role = static_cast<std::uint8_t>(member.Role);
        if (!member.Guid || member.Guid == previous || !member.SessionEpoch || !member.AiEpoch ||
            !member.ControlEpoch || member.Generation == MaximumGeneration ||
            (reserve && member.Generation >= MaximumGeneration - 1) || (!reserve && !member.Generation) || role < 1 ||
            role > 5 || member.Subgroup >= 5)
            return std::nullopt;
        previous = member.Guid;
    }
    return participants;
}

std::uint64_t RunOrderingKey(PveControlFence const& control)
{
    std::uint64_t key = 14695981039346656037ULL;
    for (auto byte : control.Run.Bytes)
        key = (key ^ byte) * 1099511628211ULL;
    return key ^ (static_cast<std::uint64_t>(control.Realm) << 32) ^ 0x50564552554E0000ULL;
}

PlayerbotsDatabaseTransaction Batch(PveRunRecord const& run, std::shared_ptr<PveWritePermit> const& permit)
{
    if (!permit || !permit->IsValid())
        return nullptr;
    auto batch = std::make_shared<PveTransaction>();
    batch->AddOrderingKey(RunOrderingKey(run.Control));
    batch->KeepAlive(permit);
    batch->AddExecutionGuard([permit]() noexcept { return permit->IsValid(); });
    return batch;
}

void MemberOrdering(PlayerbotsDatabaseTransaction const& batch, PveRunRecord const& run,
                    std::vector<PveLeaseParticipant> const& members)
{
    for (auto const& member : members)
        batch->AddOrderingKey(member.Guid ^ (static_cast<std::uint64_t>(run.Control.Realm) << 32) ^
                              0x505645424F540000ULL);
}

void GuardRun(PlayerbotsDatabaseTransaction const& batch, PveRunRecord const& run, PveControlMode nextMode,
              std::optional<PveRunState> nextState = std::nullopt)
{
    batch->AppendGuard(Statement<PLAYERBOTS_GUARD_PVE_RUN>(
        run.Control.Realm, run.Control.Run.Bytes, run.Revision, run.Control.Boot.Bytes, run.State, run.ProfileVersion,
        run.EventSequence, nextMode, run.LeaseCount, run.Profile, nextState.value_or(run.State), run.GroupGuid,
        run.GroupGuid, run.Map, run.Instance, run.Difficulty, run.ModeMask));
}

void GuardMembers(PlayerbotsDatabaseTransaction const& batch, PveRunRecord const& run,
                  std::vector<PveLeaseParticipant> const& members, LeaseTime time)
{
    MemberOrdering(batch, run, members);
    for (auto const& member : members)
        batch->AppendGuard(Statement<PLAYERBOTS_GUARD_PVE_OWNED_LEASE>(
            run.Control.Realm, member.Guid, run.Control.Run.Bytes, member.Generation, run.Control.Boot.Bytes,
            static_cast<std::uint8_t>(time)));
}

void AppendEvent(PlayerbotsDatabaseTransaction const& batch, PveRunRecord const& run, PveRunEvent const& event,
                 PveRunEventKind kind, bool initial = false)
{
    batch->Append(Statement<PLAYERBOTS_INS_PVE_EVENT>(
        run.Control.Realm, run.Control.Run.Bytes, initial ? std::uint64_t{1} : run.EventSequence + 1,
        event.Operation.Bytes, kind, initial ? std::uint64_t{1} : run.Revision + 1, event.Step, event.ActorGuid,
        event.NativeReference, event.Reason, event.Detail));
}

bool BinaryId(Field const& field, PveId& output)
{
    if (field.IsNull())
        return false;
    auto bytes = field.Get<Binary>();
    if (bytes.size() != output.Bytes.size())
        return false;
    std::copy(bytes.begin(), bytes.end(), output.Bytes.begin());
    return output.IsValid();
}

PveSnapshotRead DecodeSnapshot(PreparedQueryResult result, std::uint32_t realm, PveId const& id)
{
    if (!result || result->GetFieldCount() != 34 || !result->GetRowCount() || result->GetRowCount() > 25)
        return {};
    auto fields = result->Fetch();
    if (fields[0].IsNull())
        return result->GetRowCount() == 1 ? PveSnapshotRead{PveReadStatus::Missing, std::nullopt} : PveSnapshotRead{};
    PveStoredRun stored;
    auto& run = stored.Run;
    run.Control.Realm = realm;
    run.Control.Run = id;
    if (!BinaryId(fields[5], run.Control.Boot))
        return {};
    run.Profile = fields[0].Get<std::string>();
    run.ProfileVersion = fields[1].Get<std::uint32_t>();
    auto state = fields[2].Get<std::uint8_t>();
    stored.Outcome = fields[3].IsNull() ? 0 : fields[3].Get<std::uint8_t>();
    run.Revision = fields[4].Get<std::uint64_t>();
    auto mode = fields[6].Get<std::uint8_t>();
    run.GroupGuid = fields[7].IsNull() ? 0 : fields[7].Get<std::uint64_t>();
    run.Map = fields[8].IsNull() ? 0 : fields[8].Get<std::uint16_t>();
    run.Instance = fields[9].IsNull() ? 0 : fields[9].Get<std::uint32_t>();
    run.Difficulty = fields[10].IsNull() ? 0 : fields[10].Get<std::uint8_t>();
    run.ModeMask = fields[11].Get<std::uint32_t>();
    stored.LastConfirmedStep = fields[12].IsNull() ? "" : fields[12].Get<std::string>();
    run.EventSequence = fields[13].Get<std::uint64_t>();
    run.HumanControlSeen = fields[14].Get<std::uint8_t>() != 0;
    run.LeaseCount = fields[15].Get<std::uint8_t>();
    if (fields[31].Get<std::uint64_t>() != 0)
    {
        PveId operation;
        if (!BinaryId(fields[30], operation))
            return {};
        stored.InitialReservationOperation = operation;
    }
    if (!fields[32].IsNull() && !fields[33].IsNull() && stored.InitialReservationOperation)
    {
        PveStoredCreateIntent intent;
        intent.LeaderGuid = fields[33].Get<std::uint64_t>();
        if (intent.LeaderGuid && BinaryId(fields[32], intent.Operation) &&
            intent.Operation != *stored.InitialReservationOperation)
            stored.CreateIntent = intent;
    }
    if (!Identifier(run.Profile, 64) || !run.ProfileVersion || !run.Revision || state < 1 || state > 14 || mode < 1 ||
        mode > 3 || stored.Outcome > 5 || !run.LeaseCount || run.LeaseCount > 25 ||
        !Identifier(stored.LastConfirmedStep, 96, true))
        return {};
    run.State = static_cast<PveRunState>(state);
    run.Mode = static_cast<PveControlMode>(mode);
    do
    {
        fields = result->Fetch();
        if (fields[16].IsNull())
        {
            if (result->GetRowCount() != 1)
                return {};
            break;
        }
        PveStoredMember storedMember;
        auto& member = storedMember.Member;
        member.Guid = fields[16].Get<std::uint64_t>();
        auto kind = fields[17].Get<std::uint8_t>();
        auto role = fields[18].Get<std::uint8_t>();
        member.Subgroup = fields[19].IsNull() ? 255 : fields[19].Get<std::uint8_t>();
        member.SessionEpoch = fields[20].Get<std::uint64_t>();
        member.AiEpoch = fields[21].Get<std::uint64_t>();
        member.ControllerGuid = fields[22].IsNull() ? 0 : fields[22].Get<std::uint64_t>();
        member.ControlEpoch = fields[23].Get<std::uint64_t>();
        member.Generation = fields[24].IsNull() ? 0 : fields[24].Get<std::uint64_t>();
        if (!member.Guid || kind < 1 || kind > 2 || role < 1 || role > 5 || member.Subgroup >= 5 ||
            (!stored.Members.empty() && stored.Members.back().Member.Guid >= member.Guid))
            return {};
        storedMember.Human = kind == 2;
        member.Role = static_cast<PveMemberRole>(role);
        if (!fields[26].IsNull())
        {
            PveLeaseCandidate lease;
            lease.Guid = member.Guid;
            lease.Generation = fields[26].Get<std::uint64_t>();
            lease.Remaining = fields[28].IsNull() ? 0 : fields[28].Get<std::uint64_t>();
            lease.Available = fields[29].Get<std::uint64_t>() != 0;
            if (fields[25].IsNull() != fields[27].IsNull() ||
                (!fields[25].IsNull() &&
                 (!BinaryId(fields[25], lease.OwnerRun) || !BinaryId(fields[27], lease.OwnerBoot))))
                return {};
            storedMember.Lease = lease;
        }
        stored.Members.push_back(storedMember);
    } while (result->NextRow());
    return {PveReadStatus::Present, std::move(stored)};
}
}  // namespace

PlayerbotsDatabaseTransaction PveRunRepository::Reserve(PveReserveRequest const& request,
                                                        std::shared_ptr<PveWritePermit> const& permit)
{
    auto const& run = request.Run;
    auto members = Sorted(request.Participants, true);
    if (!Valid(run, false) || !Valid(request.Event) || !members || run.State != PveRunState::Reserved ||
        run.Mode != PveControlMode::Autonomous || run.HumanControlSeen || run.GroupGuid || run.Instance ||
        run.Revision || run.EventSequence || run.LeaseCount)
        return nullptr;
    auto batch = Batch(run, permit);
    if (!batch)
        return nullptr;
    MemberOrdering(batch, run, *members);
    for (auto const& member : *members)
    {
        batch->Append(Statement<PLAYERBOTS_INS_PVE_LEASE_ROW>(run.Control.Realm, member.Guid));
        batch->AppendGuard(Statement<PLAYERBOTS_GUARD_PVE_AVAILABLE_LEASE>(
            run.Control.Realm, member.Guid, member.Generation, member.ExpiredOwnershipReconciled));
    }
    batch->Append(Statement<PLAYERBOTS_INS_PVE_RUN>(run.Control.Realm, run.Control.Run.Bytes, run.Profile,
                                                    run.ProfileVersion, run.Control.Boot.Bytes, run.Map, run.Difficulty,
                                                    run.ModeMask, static_cast<std::uint8_t>(members->size())));
    for (auto const& member : *members)
    {
        batch->Append(Statement<PLAYERBOTS_UPD_PVE_RESERVE_LEASE>(run.Control.Run.Bytes, run.Control.Boot.Bytes,
                                                                  run.Control.Realm, member.Guid, member.Generation));
        batch->Append(Statement<PLAYERBOTS_INS_PVE_MEMBER>(
            run.Control.Realm, run.Control.Run.Bytes, member.Guid, member.Role, member.Subgroup, member.SessionEpoch,
            member.AiEpoch, member.ControllerGuid, member.ControlEpoch, member.Generation + 1));
    }
    AppendEvent(batch, run, request.Event, PveRunEventKind::Intent, true);
    return batch;
}

PlayerbotsDatabaseTransaction PveRunRepository::Renew(PveRunRecord const& expected,
                                                      std::vector<PveLeaseParticipant> const& participants,
                                                      std::shared_ptr<PveWritePermit> const& permit)
{
    auto members = Sorted(participants, false);
    if (!Valid(expected, true) || !members || members->size() != expected.LeaseCount)
        return nullptr;
    auto batch = Batch(expected, permit);
    if (!batch)
        return nullptr;
    GuardMembers(batch, expected, *members, LeaseTime::Unexpired);
    GuardRun(batch, expected, expected.Mode);
    for (auto const& member : *members)
        batch->Append(Statement<PLAYERBOTS_UPD_PVE_RENEW_LEASE>(expected.Control.Realm, member.Guid,
                                                                expected.Control.Run.Bytes, member.Generation,
                                                                expected.Control.Boot.Bytes));
    return batch;
}

PlayerbotsDatabaseTransaction PveRunRepository::Advance(PveTransitionRequest const& request,
                                                        std::shared_ptr<PveWritePermit> const& permit)
{
    auto const& run = request.Expected;
    auto members = Sorted(request.Participants, false);
    auto state = static_cast<std::uint8_t>(request.NextState);
    auto mode = static_cast<std::uint8_t>(request.NextMode);
    bool resultState = request.NextState == PveRunState::Completed || request.NextState == PveRunState::Failed ||
                       request.NextState == PveRunState::Returning;
    bool validCompletion = request.NextState != PveRunState::Completed || request.Outcome == 1 ||
                           request.Outcome == 4 || request.Outcome == 5;
    bool validFailure = request.NextState != PveRunState::Failed || request.Outcome == 2 || request.Outcome == 3 ||
                        request.Outcome == 4;
    if (!Valid(run, true) || !Valid(request.Event) || !members || members->size() != run.LeaseCount || state < 3 ||
        state >= 14 || mode < 1 || mode > 3 || request.Outcome > 5 || (request.Outcome && !resultState) ||
        !validCompletion || !validFailure || request.Difficulty > 3 ||
        ((run.HumanControlSeen || run.Mode == PveControlMode::SupportOnly) &&
         request.NextMode == PveControlMode::Autonomous))
        return nullptr;
    auto batch = Batch(run, permit);
    if (!batch)
        return nullptr;
    GuardMembers(batch, run, *members, LeaseTime::Unexpired);
    GuardRun(batch, run, request.NextMode, request.NextState);
    batch->Append(Statement<PLAYERBOTS_UPD_PVE_RUN_TRANSITION>(
        request.NextState, request.NextMode, request.NextMode, request.Outcome, request.Outcome, run.Profile,
        run.ProfileVersion, request.Map, request.Instance, request.Difficulty, request.ModeMask, run.Control.Realm,
        run.Control.Run.Bytes, run.Revision));
    AppendEvent(batch, run, request.Event, PveRunEventKind::Intent);
    return batch;
}

PlayerbotsDatabaseTransaction PveRunRepository::ResolveDestination(PveResolveDestinationRequest const& request,
                                                                   std::shared_ptr<PveWritePermit> const& permit)
{
    auto const& run = request.Expected;
    auto const& destination = request.Destination;
    auto members = Sorted(request.Participants, false);
    if (!Valid(run, true) || !Valid(request.Event) || !members || members->size() != 5 || run.LeaseCount != 5 ||
        run.State != PveRunState::Queued || run.Mode != PveControlMode::Autonomous || run.HumanControlSeen || run.Map ||
        run.Instance || !run.GroupGuid || run.Difficulty > 1 || !destination.Dungeon || !destination.Map ||
        destination.Difficulty != run.Difficulty || !Identifier(destination.Profile, 64) ||
        !destination.ProfileVersion || request.Event.NativeReference != destination.Dungeon)
        return nullptr;
    auto batch = Batch(run, permit);
    if (!batch)
        return nullptr;
    GuardMembers(batch, run, *members, LeaseTime::Unexpired);
    GuardRun(batch, run, PveControlMode::Autonomous, PveRunState::Entering);
    batch->Append(Statement<PLAYERBOTS_UPD_PVE_RUN_TRANSITION>(
        PveRunState::Entering, PveControlMode::Autonomous, PveControlMode::Autonomous, 0, 0, destination.Profile,
        destination.ProfileVersion, destination.Map, 0, destination.Difficulty, run.ModeMask, run.Control.Realm,
        run.Control.Run.Bytes, run.Revision));
    AppendEvent(batch, run, request.Event, PveRunEventKind::StateTransition);
    return batch;
}

PlayerbotsDatabaseTransaction PveRunRepository::RecordArrival(PveRecordArrivalRequest const& request,
                                                              std::shared_ptr<PveWritePermit> const& permit)
{
    auto const& run = request.Expected;
    auto members = Sorted(request.Participants, false);
    bool const raid = request.Event.Step == "raid-arrival";
    auto count = raid ? (run.Difficulty % 2 ? 25u : 10u) : 5u;
    if (!Valid(run, true) || !Valid(request.Event) || !members || members->size() != count || run.LeaseCount != count ||
        run.State != PveRunState::Entering || run.Mode != PveControlMode::Autonomous || run.HumanControlSeen ||
        !run.Map || run.Instance || !run.GroupGuid || (!raid && run.Difficulty > 1) || !request.Instance ||
        request.Event.NativeReference != request.Instance)
        return nullptr;
    auto batch = Batch(run, permit);
    if (!batch)
        return nullptr;
    GuardMembers(batch, run, *members, LeaseTime::Unexpired);
    GuardRun(batch, run, PveControlMode::Autonomous, PveRunState::Staging);
    batch->Append(Statement<PLAYERBOTS_UPD_PVE_RUN_TRANSITION>(
        PveRunState::Staging, PveControlMode::Autonomous, PveControlMode::Autonomous, 0, 0, run.Profile,
        run.ProfileVersion, run.Map, request.Instance, run.Difficulty, run.ModeMask, run.Control.Realm,
        run.Control.Run.Bytes, run.Revision));
    AppendEvent(batch, run, request.Event, PveRunEventKind::StateTransition);
    return batch;
}

PlayerbotsDatabaseTransaction PveRunRepository::RecordCompletion(PveRecordCompletionRequest const& request,
                                                                 std::shared_ptr<PveWritePermit> const& permit)
{
    auto const& run = request.Expected;
    auto members = Sorted(request.Participants, false);
    bool active =
        run.State == PveRunState::Staging || run.State == PveRunState::Running || run.State == PveRunState::Recovering;
    bool const raid = request.Event.Step == "raid-native-completed";
    auto count = raid ? (run.Difficulty % 2 ? 25u : 10u) : 5u;
    auto const* profile = FindPveContentProfile(run.Map);
    if (raid && (!profile || !profile->Raid || profile->Version != run.ProfileVersion || profile->Code != run.Profile ||
                 run.Difficulty > 3 || !(profile->DifficultyMask & (1u << run.Difficulty))))
        return nullptr;
    if (!Valid(run, true) || !Valid(request.Event) || !members || members->size() != count || run.LeaseCount != count ||
        !active || run.Mode != PveControlMode::Autonomous || run.HumanControlSeen || !run.Map || !run.Instance ||
        !run.GroupGuid ||
        (!raid && (run.Difficulty > 1 || request.Event.Step != "rdf-native-completed" || (profile && profile->Raid))) ||
        request.Event.NativeReference != run.Instance)
        return nullptr;
    auto batch = Batch(run, permit);
    if (!batch)
        return nullptr;
    GuardMembers(batch, run, *members, LeaseTime::Unexpired);
    GuardRun(batch, run, PveControlMode::Autonomous, PveRunState::Completed);
    batch->Append(Statement<PLAYERBOTS_UPD_PVE_RUN_TRANSITION>(
        PveRunState::Completed, PveControlMode::Autonomous, PveControlMode::Autonomous, PveRunOutcome::Clear,
        PveRunOutcome::Clear, run.Profile, run.ProfileVersion, run.Map, run.Instance, run.Difficulty, run.ModeMask,
        run.Control.Realm, run.Control.Run.Bytes, run.Revision));
    AppendEvent(batch, run, request.Event, PveRunEventKind::StateTransition);
    return batch;
}

PlayerbotsDatabaseTransaction PveRunRepository::Acknowledge(PveRunRecord const& expected, PveRunEvent const& event,
                                                            std::uint64_t observedGroupGuid,
                                                            std::shared_ptr<PveWritePermit> const& permit)
{
    if (!Valid(expected, true) || !Valid(event) || event.Step.empty() ||
        (expected.GroupGuid && observedGroupGuid && expected.GroupGuid != observedGroupGuid))
        return nullptr;
    auto batch = Batch(expected, permit);
    if (!batch)
        return nullptr;
    GuardRun(batch, expected, expected.Mode);
    batch->AppendGuard(Statement<PLAYERBOTS_GUARD_PVE_GROUP_BINDING>(
        expected.Control.Realm, expected.Control.Run.Bytes, expected.Revision, observedGroupGuid, observedGroupGuid));
    batch->AppendGuard(Statement<PLAYERBOTS_GUARD_PVE_INTENT>(expected.Control.Realm, expected.Control.Run.Bytes,
                                                              event.Operation.Bytes));
    batch->Append(Statement<PLAYERBOTS_UPD_PVE_RUN_ACK>(event.Step, observedGroupGuid, expected.Control.Realm,
                                                        expected.Control.Run.Bytes, expected.Revision));
    AppendEvent(batch, expected, event, PveRunEventKind::NativeAck);
    return batch;
}

namespace
{
PlayerbotsDatabaseTransaction ReleaseRun(PveRunRecord const& expected, PveRunEvent const& event,
                                         std::vector<PveLeaseParticipant> const& participants,
                                         bool nativeCleanupConfirmed, LeaseTime time,
                                         std::shared_ptr<PveWritePermit> const& permit)
{
    auto members = Sorted(participants, false);
    if (!Valid(expected, true) || !Valid(event) || !members || members->size() != expected.LeaseCount ||
        !nativeCleanupConfirmed)
        return nullptr;
    if (time == LeaseTime::Expired && std::any_of(members->begin(), members->end(), [](auto const& member)
                                                  { return !member.ExpiredOwnershipReconciled; }))
        return nullptr;
    auto batch = Batch(expected, permit);
    if (!batch)
        return nullptr;
    GuardMembers(batch, expected, *members, time);
    GuardRun(batch, expected, expected.Mode, PveRunState::Released);
    for (auto const& member : *members)
        batch->Append(Statement<PLAYERBOTS_UPD_PVE_RELEASE_LEASE>(expected.Control.Realm, member.Guid,
                                                                  expected.Control.Run.Bytes, member.Generation,
                                                                  expected.Control.Boot.Bytes));
    batch->Append(Statement<PLAYERBOTS_UPD_PVE_MEMBERS_LEFT>(expected.Control.Realm, expected.Control.Run.Bytes));
    batch->Append(Statement<PLAYERBOTS_UPD_PVE_RUN_RELEASE>(expected.Control.Realm, expected.Control.Run.Bytes,
                                                            expected.Revision));
    AppendEvent(batch, expected, event, PveRunEventKind::Release);
    return batch;
}
}  // namespace

PlayerbotsDatabaseTransaction PveRunRepository::Release(PveRunRecord const& expected, PveRunEvent const& event,
                                                        std::vector<PveLeaseParticipant> const& participants,
                                                        bool nativeCleanupConfirmed,
                                                        std::shared_ptr<PveWritePermit> const& permit)
{
    return ReleaseRun(expected, event, participants, nativeCleanupConfirmed, LeaseTime::Any, permit);
}

PlayerbotsDatabaseTransaction PveRunRepository::ReleaseExpired(PveRunRecord const& expected, PveRunEvent const& event,
                                                               std::vector<PveLeaseParticipant> const& participants,
                                                               bool nativeCleanupConfirmed,
                                                               std::shared_ptr<PveWritePermit> const& permit)
{
    return ReleaseRun(expected, event, participants, nativeCleanupConfirmed, LeaseTime::Expired, permit);
}

PlayerbotsDatabaseTransaction PveRunRepository::Adopt(PveRunRecord const& expected, PveRunEvent const& event,
                                                      std::vector<PveLeaseParticipant> const& participants,
                                                      PveId const& newBoot,
                                                      std::shared_ptr<PveWritePermit> const& permit)
{
    auto members = Sorted(participants, false);
    if (!Valid(expected, true) || !Valid(event) || !members || members->size() != expected.LeaseCount ||
        !newBoot.IsValid() || newBoot == expected.Control.Boot ||
        std::any_of(members->begin(), members->end(), [](auto const& member)
                    { return !member.ExpiredOwnershipReconciled || member.Generation >= MaximumGeneration - 1; }))
        return nullptr;
    auto batch = Batch(expected, permit);
    if (!batch)
        return nullptr;
    MemberOrdering(batch, expected, *members);
    for (auto const& member : *members)
    {
        batch->AppendGuard(Statement<PLAYERBOTS_GUARD_PVE_OWNED_LEASE>(expected.Control.Realm, member.Guid,
                                                                       expected.Control.Run.Bytes, member.Generation,
                                                                       expected.Control.Boot.Bytes, false));
        batch->AppendGuard(Statement<PLAYERBOTS_GUARD_PVE_AVAILABLE_LEASE>(expected.Control.Realm, member.Guid,
                                                                           member.Generation, true));
    }
    GuardRun(batch, expected, PveControlMode::Paused, PveRunState::Returning);
    for (auto const& member : *members)
    {
        batch->AppendGuard(Statement<PLAYERBOTS_GUARD_PVE_MEMBER>(expected.Control.Realm, expected.Control.Run.Bytes,
                                                                  member.Guid, member.Generation));
        batch->Append(Statement<PLAYERBOTS_UPD_PVE_RESERVE_LEASE>(
            expected.Control.Run.Bytes, newBoot.Bytes, expected.Control.Realm, member.Guid, member.Generation));
        batch->Append(Statement<PLAYERBOTS_UPD_PVE_ADOPT_MEMBER>(
            member.Role, member.Subgroup, member.SessionEpoch, member.AiEpoch, member.ControllerGuid,
            member.ControlEpoch, member.Generation + 1, expected.Control.Realm, expected.Control.Run.Bytes,
            member.Guid));
    }
    batch->Append(Statement<PLAYERBOTS_UPD_PVE_ADOPT_RUN>(newBoot.Bytes, expected.Control.Realm,
                                                          expected.Control.Run.Bytes, expected.Revision));
    AppendEvent(batch, expected, event, PveRunEventKind::Reconcile);
    return batch;
}

void PveRunRepository::Update()
{
    _transactions.ProcessReadyCallbacks();
    _queries.ProcessReadyCallbacks();
}

PlayerbotsDatabaseTransaction PveRunRepository::Purge(std::uint32_t realm, std::uint32_t eventDays,
                                                      std::uint32_t runDays, std::uint32_t limit,
                                                      std::shared_ptr<PveWritePermit> const& permit)
{
    if (!realm || !eventDays || eventDays > runDays || runDays > 3650 || !limit || limit > 500 || !permit ||
        !permit->IsValid())
        return nullptr;
    auto batch = std::make_shared<PveTransaction>();
    batch->AddOrderingKey(0x5056455055524745ULL ^ realm);
    batch->KeepAlive(permit);
    batch->AddExecutionGuard([permit]() noexcept { return permit->IsValid(); });
    batch->Append(Statement<PLAYERBOTS_DEL_PVE_OLD_EVENTS>(realm, eventDays, realm, limit));
    batch->Append(Statement<PLAYERBOTS_DEL_PVE_OLD_MEMBERS>(realm, realm, runDays, limit));
    batch->Append(Statement<PLAYERBOTS_DEL_PVE_OLD_RUNS>(realm, runDays, limit));
    return batch;
}

bool PveRunRepository::Submit(PlayerbotsDatabaseTransaction transaction, Completion completion)
{
    if (!transaction || !transaction->GetSize() || !completion || !CanSubmit())
        return false;
    auto pve = std::dynamic_pointer_cast<PveTransaction>(transaction);
    if (!pve || !pve->ClaimSubmission())
        return false;
    ++_pending;
    auto& callback = _transactions.AddCallback(_database.AsyncCommitTransaction(std::move(transaction)));
    callback.AfterCompleteDetailed(
        [this, pve = std::move(pve), completion = std::move(completion)](TransactionExecutionResult const& result)
        {
            --_pending;
            completion(pve->ResultForCallback(result));
        });
    return true;
}

bool PveRunRepository::ReadCandidates(std::uint32_t realm, std::vector<std::uint64_t> guids,
                                      CandidateCompletion completion)
{
    std::sort(guids.begin(), guids.end());
    if (!realm || guids.empty() || guids.size() > 25 || !guids.front() ||
        std::adjacent_find(guids.begin(), guids.end()) != guids.end() || !completion || !CanSubmit())
        return false;
    auto definition = FindPveStatement(PLAYERBOTS_SEL_PVE_LEASE_CANDIDATES);
    auto statement = new PlayerbotsDatabasePreparedStatement(definition->Index, definition->Parameters());
    for (std::uint8_t index = 0; index < 25; ++index)
        statement->SetData(index, index < guids.size() ? guids[index] : std::uint64_t{0});
    statement->SetData(25, realm);
    ++_pending;
    _queries.AddCallback(_database.AsyncQuery(statement).WithPreparedCallback(
        [this, guids = std::move(guids), completion = std::move(completion)](PreparedQueryResult result)
        {
            --_pending;
            if (!result || result->GetFieldCount() != 6 || result->GetRowCount() != guids.size())
            {
                completion(std::nullopt);
                return;
            }
            std::vector<PveLeaseCandidate> candidates;
            do
            {
                auto fields = result->Fetch();
                PveLeaseCandidate candidate;
                candidate.Guid = fields[0].Get<std::uint64_t>();
                candidate.Generation = fields[1].IsNull() ? 0 : fields[1].Get<std::uint64_t>();
                candidate.Available = fields[4].Get<std::uint64_t>() != 0;
                candidate.Remaining = fields[5].IsNull() ? 0 : fields[5].Get<std::uint64_t>();
                if (candidate.Guid != guids[candidates.size()] || fields[2].IsNull() != fields[3].IsNull() ||
                    (!fields[2].IsNull() &&
                     (!BinaryId(fields[2], candidate.OwnerRun) || !BinaryId(fields[3], candidate.OwnerBoot))))
                {
                    completion(std::nullopt);
                    return;
                }
                candidates.push_back(candidate);
            } while (result->NextRow());
            completion(std::move(candidates));
        }));
    return true;
}

bool PveRunRepository::ReadOperation(PveOperationFence const& fence, OperationCompletion completion)
{
    if (!fence.IsValid() || !completion || !CanSubmit())
        return false;
    auto statement =
        Statement<PLAYERBOTS_SEL_PVE_OPERATION>(fence.Control.Realm, fence.Control.Run.Bytes, fence.Operation.Bytes,
                                                fence.Control.Realm, fence.Control.Run.Bytes, fence.Operation.Bytes);
    ++_pending;
    _queries.AddCallback(_database.AsyncQuery(statement).WithPreparedCallback(
        [this, completion = std::move(completion)](PreparedQueryResult result)
        {
            --_pending;
            if (!result || result->GetFieldCount() != 2 || result->GetRowCount() != 1)
            {
                completion(std::nullopt);
                return;
            }
            auto fields = result->Fetch();
            completion(PveOperationRecord{fields[0].Get<std::uint64_t>() != 0, fields[1].Get<std::uint64_t>() != 0});
        }));
    return true;
}

bool PveRunRepository::ReadSnapshot(std::uint32_t realm, PveId const& run, SnapshotCompletion completion)
{
    if (!realm || !run.IsValid() || !completion || !CanSubmit())
        return false;
    auto statement = Statement<PLAYERBOTS_SEL_PVE_SNAPSHOT>(realm, run.Bytes);
    ++_pending;
    _queries.AddCallback(_database.AsyncQuery(statement).WithPreparedCallback(
        [this, realm, run, completion = std::move(completion)](PreparedQueryResult result)
        {
            --_pending;
            completion(DecodeSnapshot(std::move(result), realm, run));
        }));
    return true;
}
bool PveRunRepository::ReadRecoverable(std::uint32_t realm, PveId const& after, RecoveryCompletion completion)
{
    if (!realm || !completion || !CanSubmit())
        return false;
    auto statement = Statement<PLAYERBOTS_SEL_PVE_RECOVERABLE_RUNS>(realm, after.IsValid(), after.Bytes);
    ++_pending;
    _queries.AddCallback(_database.AsyncQuery(statement).WithPreparedCallback(
        [this, after, completion = std::move(completion)](PreparedQueryResult result)
        {
            --_pending;
            if (!result || result->GetFieldCount() != 3 || !result->GetRowCount() || result->GetRowCount() > 128)
            {
                completion(std::nullopt);
                return;
            }
            std::vector<PveRecoveryHint> hints;
            do
            {
                auto fields = result->Fetch();
                if (fields[0].IsNull())
                {
                    if (result->GetRowCount() != 1)
                    {
                        completion(std::nullopt);
                        return;
                    }
                    break;
                }
                PveRecoveryHint hint;
                if (!BinaryId(fields[0], hint.Run) || !BinaryId(fields[1], hint.Boot) || !(after < hint.Run) ||
                    (!hints.empty() && !(hints.back().Run < hint.Run)) || fields[2].IsNull())
                {
                    completion(std::nullopt);
                    return;
                }
                hint.Revision = fields[2].Get<std::uint64_t>();
                if (!hint.Revision)
                {
                    completion(std::nullopt);
                    return;
                }
                hints.push_back(hint);
            } while (result->NextRow());
            completion(std::move(hints));
        }));
    return true;
}
bool PveRunRepository::CanSubmit() const
{
    return _pending < MaximumPending && _database.HasAsyncConfiguration() &&
           _database.GetPreparedStatementParamCount(PLAYERBOTS_SEL_PVE_SNAPSHOT) ==
               FindPveStatement(PLAYERBOTS_SEL_PVE_SNAPSHOT)->Parameters();
}
}  // namespace PlayerbotPve
