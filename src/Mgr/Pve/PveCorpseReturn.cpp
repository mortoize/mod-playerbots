/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveCorpseReturn.h"

#include <algorithm>

#include "Group.h"
#include "GroupRosterStore.h"
#include "InstanceScript.h"
#include "Map.h"
#include "MoveSpline.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotAccess.h"
#include "PlayerbotAdminMgr.h"
#include "PveActorClaims.h"
#include "PveContent.h"
#include "PveCorpseEntrance.h"
#include "PveGroundMovement.h"
#include "PveReadinessRuntime.h"
#include "PveRunMapStore.h"
#include "SupportExecutionPolicy.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
struct PveCorpseReturnState
{
    std::shared_ptr<PveAuthoritySource> Issuer;
    std::shared_ptr<PveGroundMovementTask> Movement;
};

namespace
{
bool HasExteriorRoute(std::uint32_t map)
{
    return map == 574 || map == 576;
}

std::optional<PveOwnedRunFrame> OwnedRecovery(PlayerbotAI& ai, PveDeathOrigin const& origin)
{
    auto* player = ai.GetBot();
    if (!player || !player->GetGroup() || ai.GetMaster() || ai.GetSupportState().IsPaused() || !HasExteriorRoute(origin.Map) ||
        origin.Difficulty > 1 || origin.Actor != CapturePveActor(player, &ai))
        return std::nullopt;
    auto owner = PveRunOwnershipStore::Instance().Read(player->GetGroup()->GetGUID().GetRawValue(), origin.Actor,
                                                       MonotonicNow());
    if (!owner || owner->ProfileId != origin.Map || owner->Instance != origin.Instance ||
        owner->Difficulty != origin.Difficulty || owner->Group != origin.Group)
        return std::nullopt;
    auto const& support = ai.GetSupportState();
    auto member = std::find_if(owner->Members.begin(), owner->Members.end(),
                               [&](auto const& value) { return value.Actor == origin.Actor; });
    if (member == owner->Members.end() || member->ControlEpoch != support.ControlEpoch() ||
        member->ControlAuthority != ai.GetSupportState().CaptureControlAuthority() ||
        std::any_of(owner->Members.begin(), owner->Members.end(),
                    [&](auto const& value) { return !SharedPveActorClaims()->Owns(owner->Control, value.Actor.Guid); }))
        return std::nullopt;
    return owner;
}
}  // namespace

bool IsPveSelfCorpseReturnCandidate(PlayerbotAI& ai)
{
    auto* player = ai.GetBot();
    auto* session = player ? player->GetSession() : nullptr;
    if (!sPlayerbotAIConfig.Enabled || !sPlayerbotAIConfig.GroupSupportEnabled || !IsPveContentCoreCurrent() ||
        !player || !session || session->GetSessionOrigin() != SessionOrigin::Headless || player->IsAlive() ||
        !player->IsInWorld() || player->IsBeingTeleported() || player->InBattleground() || !player->GetGroup() ||
        !player->HasPlayerFlag(PLAYER_FLAGS_GHOST) || !player->HasCorpse() || player->GetMapId() != 571)
        return false;
    auto origin = ReadPveDeathOrigin(ai);
    // Only the native Utgarde Keep and Nexus exterior routes have ground surveys.
    return origin && HasExteriorRoute(origin->Map) && origin->Difficulty <= 1;
}

bool IsPveSelfCorpseReturnContextCurrent(PlayerbotAI& ai, PveGroundMovementSource const& source)
{
    auto* player = ai.GetBot();
    if (!IsPveContentCoreCurrent() || !player || player->isResurrectRequested() ||
        player->HasPreventResurectionAura() || IsPveActorClaimed(source.Actor.Guid) || source.RecoveryOwner.IsValid() ||
        source.RecoveryDatabaseRevision || !source.DeathOrigin || !HasExteriorRoute(source.DeathOrigin->Map) ||
        source.DeathOrigin->Difficulty > 1 || source.Purpose != PveGroundMovementPurpose::CorpseReturn ||
        ai.HasStrategy("stay", BOT_STATE_NON_COMBAT) || ai.HasStrategy("guard", BOT_STATE_NON_COMBAT))
        return false;
    // Issuance checked the exact published member/session. Its atomic roster fence and fresh
    // revision prove the same values without copying up to40 members on every native Unit tick.
    return CapturePveActor(player, &ai) == source.Actor && source.ContextAuthority.size() == 1 &&
           source.ContextAuthority.front() && source.ContextAuthority.front()->load(std::memory_order_acquire) &&
           GroupRosterStore::Instance().IsCurrent(source.GroupGuid, source.SelfRecoveryRosterRevision, MonotonicNow(),
                                                  source.ContextAuthority.front());
}

bool CanPveOwnedCorpseRelease(PlayerbotAI& ai)
{
    auto* player = ai.GetBot();
    auto* session = player ? player->GetSession() : nullptr;
    if (!sPlayerbotAIConfig.Enabled || !sPlayerbotAIConfig.GroupSupportEnabled || !IsPveContentCoreCurrent() ||
        !player || !session || session->GetSessionOrigin() != SessionOrigin::Headless || session->IsLoggingOut() ||
        !player->IsInWorld() || player->IsBeingTeleported() || player->IsDuringRemoveFromWorld() || !player->isDead() ||
        player->HasPlayerFlag(PLAYER_FLAGS_GHOST) || player->InBattleground() || player->IsInCombat() ||
        player->isResurrectRequested() || player->HasPreventResurectionAura() || !HasExteriorRoute(player->GetMapId()) ||
        player->GetTransport() || player->GetVehicle() || player->GetCharmerGUID() ||
        PlayerbotAdmin::IsBlocked(player->GetGUID()) || PlayerbotAdmin::IsHeld(player->GetGUID()) ||
        PlayerbotAdmin::IsSaving(player->GetGUID()) || !PlayerbotAccess::CanUse(player) ||
        ai.HasStrategy("stay", BOT_STATE_NON_COMBAT) || ai.HasStrategy("guard", BOT_STATE_NON_COMBAT))
        return false;
    SupportExecutionPolicy::Refresh(ai);
    auto origin = ReadPveDeathOrigin(ai);
    auto owner = origin ? OwnedRecovery(ai, *origin) : std::nullopt;
    auto* map = player->GetMap()->ToInstanceMap();
    auto* instance = map ? map->GetInstanceScript() : nullptr;
    if (!owner || !origin || player->GetInstanceId() != origin->Instance || !instance ||
        instance->IsEncounterInProgress())
        return false;
    auto recovery = PveRunOwnershipStore::Instance().ReadRecovery(owner->Group, origin->Actor, MonotonicNow());
    if (!recovery || recovery->Owner.Control != owner->Control || recovery->Owner.RunAuthority != owner->RunAuthority ||
        recovery->Owner.Policy != owner->Policy || recovery->Owner.GroupAuthority != owner->GroupAuthority)
        return false;
    return std::all_of(recovery->Members.begin(), recovery->Members.end(),
                       [&](auto const& member)
                       {
                           return !member.InCombat && !member.NativeBlocked && !member.OnTaxi && !member.CharmerGuid &&
                                  !member.VehicleGuid && (member.PhaseMask & origin->Phase);
                       });
}

bool IsPveOwnedCorpseReturnCandidate(PlayerbotAI& ai)
{
    if (!IsPveSelfCorpseReturnCandidate(ai))
        return false;
    SupportExecutionPolicy::Refresh(ai);
    auto origin = ReadPveDeathOrigin(ai);
    return origin && OwnedRecovery(ai, *origin).has_value();
}

bool IsPveOwnedCorpseReturnContextCurrent(PlayerbotAI& ai, PveGroundMovementSource const& source)
{
    auto* player = ai.GetBot();
    if (!IsPveContentCoreCurrent() || !player || source.SelfRecovery || !source.RecoveryOwner.IsValid() ||
        !source.RecoveryDatabaseRevision || source.Purpose != PveGroundMovementPurpose::CorpseReturn ||
        !source.DeathOrigin || CapturePveActor(player, &ai) != source.Actor || player->isResurrectRequested() ||
        player->HasPreventResurectionAura() || ai.HasStrategy("stay", BOT_STATE_NON_COMBAT) ||
        ai.HasStrategy("guard", BOT_STATE_NON_COMBAT) || source.ContextAuthority.size() != 4)
        return false;
    auto owner = OwnedRecovery(ai, *source.DeathOrigin);
    return owner && owner->Control == source.RecoveryOwner && owner->Group == source.GroupGuid &&
           source.ControlEpoch == ai.GetSupportState().ControlEpoch() &&
           source.ControlAuthority == ai.GetSupportState().CaptureControlAuthority() &&
           owner->DatabaseRevision >= source.RecoveryDatabaseRevision &&
           source.ContextAuthority[1] == owner->RunAuthority && source.ContextAuthority[2] == owner->Policy &&
           source.ContextAuthority[3] == owner->GroupAuthority &&
           GroupRosterStore::Instance().IsCurrent(source.GroupGuid, source.SelfRecoveryRosterRevision, MonotonicNow(),
                                                  source.ContextAuthority[0]);
}

bool ExecutePveCorpseReturn(PlayerbotAI& ai, std::shared_ptr<PveCorpseReturnState>& state)
{
    auto* player = ai.GetBot();
    auto automatic = player ? BeginPveAutomaticUse(player->GetGUID().GetRawValue()) : PveActorClaims::AutomaticUse{};
    if (!IsPveSelfCorpseReturnCandidate(ai) || (!automatic && !IsPveOwnedCorpseReturnCandidate(ai)) ||
        player->isResurrectRequested() || player->HasPreventResurectionAura())
    {
        state.reset();
        return false;
    }
    SupportExecutionPolicy::Refresh(ai);
    if (state && state->Movement)
    {
        if (!IsPveGroundMovementSourceCurrent(ai, state->Movement->Source))
            state.reset();
        else if (state->Movement->Status == PveGroundMovementStatus::Moving)
            return true;
        else
            state.reset();
    }
    auto origin = ReadPveDeathOrigin(ai);
    auto entrance = ObservePveCorpseEntrance(*player);
    auto roster = GroupRosterStore::Instance().Snapshot(player->GetGroup()->GetGUID().GetRawValue(), MonotonicNow());
    auto actor = CapturePveActor(player, &ai);
    if (!origin || !entrance || !roster ||
        std::none_of(roster->Members.begin(), roster->Members.end(),
                     [&](auto const& member)
                     {
                         return member.Guid == actor.Guid && member.SessionEpoch == actor.SessionEpoch &&
                                member.Kind == RosterMemberKind::Bot;
                     }) ||
        !IsPveCorpseDestinationCurrent(ai, *origin) || !player->IsStopped() || !player->movespline->Finalized())
        return false;
    auto next = std::make_shared<PveCorpseReturnState>();
    next->Issuer = std::make_shared<PveAuthoritySource>();
    next->Movement = std::make_shared<PveGroundMovementTask>();
    auto& source = next->Movement->Source;
    auto& support = ai.GetSupportState();
    source.Actor = actor;
    source.ControlEpoch = support.ControlEpoch();
    source.SpatialEpoch = support.SpatialEpoch();
    source.ControlAuthority = support.CaptureControlAuthority();
    source.SpatialAuthority = support.CapturePveAuthority();
    source.Authorization = next->Issuer->Capture();
    source.ContextAuthority = {roster->Authority};
    source.MapIncarnation = PveGroundMovementMapIncarnation(*player->GetMap());
    source.TaskId = NextPveGroundMovementTaskId(*player->GetMap());
    source.Map = player->GetMapId();
    source.Instance = player->GetInstanceId();
    source.Phase = player->GetPhaseMask();
    source.Deadline = MonotonicNow() + 10000;
    source.Purpose = PveGroundMovementPurpose::CorpseReturn;
    source.SelfRecovery = static_cast<bool>(automatic);
    source.SelfRecoveryRosterRevision = roster->Revision;
    if (!automatic)
    {
        auto owner = OwnedRecovery(ai, *origin);
        if (!owner)
            return false;
        source.RecoveryOwner = owner->Control;
        source.RecoveryDatabaseRevision = owner->DatabaseRevision;
        source.ContextAuthority.insert(source.ContextAuthority.end(),
                                       {owner->RunAuthority, owner->Policy, owner->GroupAuthority});
    }
    source.NativeDeathEpoch = origin->NativeDeathEpoch;
    source.GroupGuid = origin->Group;
    source.CorpseMap = player->GetCorpseLocation().GetMapId();
    source.CorpsePosition = {player->GetCorpseLocation().GetPositionX(), player->GetCorpseLocation().GetPositionY(),
                             player->GetCorpseLocation().GetPositionZ()};
    source.DeathOrigin = origin;
    if (automatic ? !IsPveSelfCorpseReturnContextCurrent(ai, source)
                  : !IsPveOwnedCorpseReturnContextCurrent(ai, source))
        return false;
    if (IsAtPveCorpseEntrance(*player, *entrance))
    {
        // The native transit ledger retains only the issuer's value lifetime through the far ACK.
        // AI/session/control/group/death fences still decide whether that ACK may execute.
        auto dispatched = DispatchPveCorpseEntrance(ai, *entrance, source, next->Issuer);
        if (dispatched)
            state = std::move(next);
        return dispatched;
    }
    auto path = ObservePveCorpseEntranceRouteStep(*player, *entrance);
    if (!path || !StartPveGroundMovement(ai, path->Destination, next->Movement))
        return false;
    state = std::move(next);
    return true;
}
}  // namespace PlayerbotPve
