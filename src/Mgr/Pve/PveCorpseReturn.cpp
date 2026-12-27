/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveCorpseReturn.h"

#include <algorithm>

#include "Group.h"
#include "GroupRosterStore.h"
#include "MoveSpline.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PveActorClaims.h"
#include "PveContent.h"
#include "PveCorpseEntrance.h"
#include "PveGroundMovement.h"
#include "PveReadinessRuntime.h"
#include "SupportExecutionPolicy.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
struct PveCorpseReturnState
{
    std::shared_ptr<PveAuthoritySource> Issuer;
    std::shared_ptr<PveGroundMovementTask> Movement;
};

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
    // Only the native UK exterior entry has an exercised ground route. Other content stays unsupported.
    return origin && origin->Map == 574 && origin->Difficulty <= 1;
}

bool IsPveSelfCorpseReturnContextCurrent(PlayerbotAI& ai, PveGroundMovementSource const& source)
{
    auto* player = ai.GetBot();
    if (!IsPveContentCoreCurrent() || !player || player->isResurrectRequested() ||
        player->HasPreventResurectionAura() || IsPveActorClaimed(source.Actor.Guid) || !source.DeathOrigin ||
        source.DeathOrigin->Map != 574 || source.DeathOrigin->Difficulty > 1 ||
        source.Purpose != PveGroundMovementPurpose::CorpseReturn || ai.HasStrategy("stay", BOT_STATE_NON_COMBAT) ||
        ai.HasStrategy("guard", BOT_STATE_NON_COMBAT))
        return false;
    // Issuance checked the exact published member/session. Its atomic roster fence and fresh
    // revision prove the same values without copying up to40 members on every native Unit tick.
    return CapturePveActor(player, &ai) == source.Actor && source.ContextAuthority.size() == 1 &&
           source.ContextAuthority.front() && source.ContextAuthority.front()->load(std::memory_order_acquire) &&
           GroupRosterStore::Instance().IsCurrent(source.GroupGuid, source.SelfRecoveryRosterRevision, MonotonicNow(),
                                                  source.ContextAuthority.front());
}

bool ExecutePveSelfCorpseReturn(PlayerbotAI& ai, std::shared_ptr<PveCorpseReturnState>& state)
{
    auto* player = ai.GetBot();
    auto automatic = player ? BeginPveAutomaticUse(player->GetGUID().GetRawValue()) : PveActorClaims::AutomaticUse{};
    if (!automatic || !IsPveSelfCorpseReturnCandidate(ai) || player->isResurrectRequested() ||
        player->HasPreventResurectionAura())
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
    source.SelfRecovery = true;
    source.SelfRecoveryRosterRevision = roster->Revision;
    source.NativeDeathEpoch = origin->NativeDeathEpoch;
    source.GroupGuid = origin->Group;
    source.CorpseMap = player->GetCorpseLocation().GetMapId();
    source.CorpsePosition = {player->GetCorpseLocation().GetPositionX(), player->GetCorpseLocation().GetPositionY(),
                             player->GetCorpseLocation().GetPositionZ()};
    source.DeathOrigin = origin;
    if (!IsPveSelfCorpseReturnContextCurrent(ai, source))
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
