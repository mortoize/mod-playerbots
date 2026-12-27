/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveRunRuntime.h"

#include <boost/uuid/random_generator.hpp>
#include <set>

#include "LFGMgr.h"
#include "Log.h"
#include "Player.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "PveCurrentRunRecovery.h"
#include "PveNativeBindings.h"
#include "PveNativeRecovery.h"
#include "PveNativeRunBridge.h"
#include "RandomPlayerbotMgr.h"
#include "Realm.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
struct Runtime
{
    PveNativeRunBridge Native;
    PveRunRepository Repository{PlayerbotsDatabase};
    std::unique_ptr<PveRunRecovery> Recovery;
    PveAuthoritySource RecoveryPolicy;
    std::unique_ptr<PveRunController> Controller;
    std::unique_ptr<PveCurrentRunRecovery> CurrentRecovery;
    PveAuthoritySource Policy;
    PveId Boot;
    PveRunLimits Limits;
    bool Active = false;
};

std::unique_ptr<Runtime> State;
bool ShuttingDown = false;
std::uint64_t RetryAt = 0;
Milliseconds NextReadinessPrune = 0;

PveRunLimits Limits()
{
    return {sPlayerbotAIConfig.AutonomousPveMaxDungeons, sPlayerbotAIConfig.AutonomousPveMaxRaids,
            static_cast<std::uint8_t>(std::min(sPlayerbotAIConfig.AutonomousPvePoolPercent, 100u))};
}

bool Available()
{
    return !ShuttingDown && sPlayerbotAIConfig.Enabled && sPlayerbotAIConfig.GroupSupportEnabled &&
           sPlayerbotAIConfig.AutonomousPvePoolPercent <= 100;
}

bool Enabled() { return Available() && sPlayerbotAIConfig.AutonomousPveEnabled; }

PveId RecoveryId()
{
    try
    {
        return GeneratePveId();
    }
    catch (std::exception const& error)
    {
        LOG_ERROR("playerbots", "Cannot create PvE recovery identity: {}", error.what());
        return {};
    }
}

PveRecoveryNativeProof RecoveryProof(PveStoredRun const& stored)
{
    return CapturePveNativeRecoveryProof(stored, State->RecoveryPolicy.Capture());
}

bool EnsureBase(std::uint64_t now)
{
    if (!Available() || now < RetryAt)
        return false;
    if (!State)
    {
        try
        {
            auto state = std::make_unique<Runtime>();
            state->Boot = GeneratePveId();
            State = std::move(state);
        }
        catch (std::exception const& error)
        {
            LOG_ERROR("playerbots", "Cannot initialize autonomous PvE identity: {}", error.what());
            RetryAt = now + 5000;
            return false;
        }
    }
    if (!State->Recovery)
        State->Recovery =
            std::make_unique<PveRunRecovery>(State->Repository, realm.Id.Realm, State->Boot, RecoveryProof, RecoveryId);
    return true;
}

bool Ensure(std::uint64_t now)
{
    if (!Enabled() || !EnsureBase(now))
        return false;
    auto recovery = State->Recovery->Statistics();
    // A previous boot's unresolved binding can collide with a newly allocated native
    // GUID. Do not organize new groups until the old owners have been reconciled.
    if (!recovery.StartupScanComplete || recovery.Unresolved || recovery.Stopped)
        return false;
    auto limits = Limits();
    if (State->Active && (State->Limits.Dungeons != limits.Dungeons || State->Limits.Raids != limits.Raids ||
                          State->Limits.PoolPercent != limits.PoolPercent))
    {
        State->Policy.Revoke();
        State->Controller->Stop();
        State->Active = false;
    }
    if (!State->Active && !State->Repository.Pending() && (!State->Controller || !State->Controller->Runs()))
    {
        State->Limits = limits;
        State->CurrentRecovery.reset();
        State->Controller =
            std::make_unique<PveRunController>(State->Repository, State->Native, realm.Id.Realm, State->Boot, limits,
                                               SharedPveActorClaims(), GeneratePveId);
        State->Active = true;
    }
    return State->Active;
}

std::size_t EligiblePool()
{
    std::size_t count = 0;
    for (auto const& [guid, player] : sRandomPlayerbotMgr.GetAllBots())
    {
        if (!player || !player->GetSession() || player->GetSession()->GetSessionOrigin() != SessionOrigin::Headless ||
            !sRandomPlayerbotMgr.IsRandomBot(player))
            continue;
        if (State->Controller->Holds(guid.GetRawValue()))
        {
            ++count;
            continue;
        }
        if (!player->GetSession()->IsLoggingOut() && !player->GetGroup() && !player->GetGroupInvite() &&
            sPlayerbotsMgr.GetLifecycleAI(player) && !PlayerbotAdmin::IsBlocked(guid) &&
            !PlayerbotAdmin::IsHeld(guid) && !PlayerbotAdmin::IsSaving(guid) &&
            sLFGMgr->GetState(guid) == lfg::LFG_STATE_NONE)
            ++count;
    }
    return count;
}
}  // namespace

PveId GeneratePveId()
{
    static boost::uuids::random_generator generator;
    auto uuid = generator();
    PveId id;
    std::copy(uuid.begin(), uuid.end(), id.Bytes.begin());
    return id;
}

std::optional<PveId> ProposeAutonomousPveRun(PveRunProposal proposal)
{
    if (!IsPveContentCoreCurrent())
        return std::nullopt;
    if (proposal.Random)
    {
        auto category = CapturePveRandomCategory(proposal.Random->Category.CategoryId);
        if (!category || *category != proposal.Random->Category || proposal.Raid || proposal.Reservation.Run.Map ||
            EvaluatePveRandomCoverage(*category, proposal.Random->Coverage) != Readiness::Ready)
            return std::nullopt;
    }
    else if (!IsPveProfileReady(proposal.ProfileId, proposal.Reservation.Run.ProfileVersion, proposal.Raid,
                                proposal.Reservation.Run.Difficulty))
        return std::nullopt;
    auto now = MonotonicNow();
    if (!Ensure(now))
        return std::nullopt;
    std::vector<std::uint64_t> members;
    for (auto const& member : proposal.Reservation.Participants)
        members.push_back(member.Guid);
    std::set<std::uint32_t> maps;
    if (proposal.Random)
        for (auto const& slot : proposal.Random->Category.Slots)
            maps.insert(slot.MapId);
    else
        maps.insert(proposal.Reservation.Run.Map);
    proposal.FormationBindings.clear();
    for (auto map : maps)
    {
        auto bindings =
            CapturePveNativeBindings(map, proposal.Reservation.Run.Difficulty, proposal.LeaderGuid, members);
        if (!bindings)
            return std::nullopt;
        proposal.FormationBindings.push_back(std::move(*bindings));
    }
    auto fingerprint = PveNativeBindingFingerprint(proposal.FormationBindings);
    if (!fingerprint)
        return std::nullopt;
    proposal.Reservation.Event.Detail = std::move(*fingerprint);
    try
    {
        proposal.Reservation.Run.Control = {realm.Id.Realm, GeneratePveId(), State->Boot, 1, 1};
        proposal.Reservation.Event.Operation = GeneratePveId();
        proposal.Reservation.Event.Step = "reserve";
        proposal.CreateOperation = GeneratePveId();
        proposal.GroupOperations = PlanPveGroupAssembly(proposal);
        for (auto& operation : proposal.GroupOperations)
            operation.Id = GeneratePveId();
    }
    catch (std::exception const& error)
    {
        LOG_ERROR("playerbots", "Cannot create autonomous PvE identity: {}", error.what());
        return std::nullopt;
    }
    proposal.Policy = State->Policy.Capture();
    auto run = proposal.Reservation.Run.Control.Run;
    return State->Controller->Submit(std::move(proposal), EligiblePool(), now) ? std::optional(run) : std::nullopt;
}

std::optional<PveAdmissionProgress> InspectAutonomousPveRun(PveId const& run)
{
    return State && State->Controller ? State->Controller->Inspect(run) : std::nullopt;
}

void UpdateAutonomousPveRuns()
{
    auto now = MonotonicNow();
    auto& readiness = PveReadinessStore::Instance();
    if (readiness.HasRequests() && now >= NextReadinessPrune)
    {
        readiness.Prune(now);
        NextReadinessPrune = now + PveReadinessStore::SampleInterval;
    }
    if (State)
        State->Repository.Update();
    if (EnsureBase(now))
        State->Recovery->Update(now);
    else if (State && State->Recovery)
    {
        State->RecoveryPolicy.Revoke();
        State->Recovery->Stop();
        State->Recovery.reset();
        State->CurrentRecovery.reset();
    }
    if (!Enabled() && State && State->Active)
    {
        State->Policy.Revoke();
        State->Controller->Stop();
        State->Active = false;
    }
    if (Enabled())
        Ensure(now);
    if (State && State->Controller)
        State->Controller->Update(now);
    if (Available() && State && State->Controller)
    {
        if (!State->CurrentRecovery)
            State->CurrentRecovery = std::make_unique<PveCurrentRunRecovery>(
                State->Repository, realm.Id.Realm, State->Boot, RecoveryProof, RecoveryId,
                PveCurrentRecoveryHooks{[] { return State->Controller->QuarantinedCleanupRuns(); },
                                        [](PveId const& run) { return State->Controller->CaptureCleanup(run); },
                                        [](PveControlFence const& fence)
                                        { return State->Controller->AcknowledgeReleased(fence, true, true); }});
        State->CurrentRecovery->Update(now);
    }
}

void StopAutonomousPveRuns()
{
    ShuttingDown = true;
    if (State)
    {
        State->RecoveryPolicy.Revoke();
        if (State->Recovery)
            State->Recovery->Stop();
        if (State->CurrentRecovery)
            State->CurrentRecovery->Stop();
        State->Policy.Revoke();
        State->Active = false;
        if (State->Controller)
            State->Controller->Stop();
    }
}
}  // namespace PlayerbotPve
