/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveNativeRunBridge.h"

#include <limits>

#include "Config.h"
#include "DBCStores.h"
#include "DatabaseEnv.h"
#include "Group.h"
#include "GroupMgr.h"
#include "GroupRosterRuntime.h"
#include "GroupRosterStore.h"
#include "Item.h"
#include "LFGMgr.h"
#include "MapMgr.h"
#include "MotionMaster.h"
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotAccess.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "PveContent.h"
#include "PveNativeAdmission.h"
#include "PveNativeBindings.h"
#include "PveNativeCleanupPersistence.h"
#include "PveNativeLfgState.h"
#include "PveRaidEntrance.h"
#include "PveRunMapStore.h"
#include "PveRunRecovery.h"
#include "RandomPlayerbotMgr.h"
#include "SpellHistory.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "Strategy.h"
#include "TC9Sidecar.h"
#include "World.h"
#include "WorldPacket.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
Role AssignedCombatRole(PveMemberRole role)
{
    switch (role)
    {
        case PveMemberRole::Tank:
            return Role::Tank;
        case PveMemberRole::Healer:
            return Role::Healer;
        case PveMemberRole::Damage:
            return Role::Damage;
        default:
            return Role::Unknown;
    }
}

bool Known(PveReadinessSnapshot const& snapshot, CapabilityKey const& capability)
{
    if (!capability.Value ||
        (capability.Kind != CapabilityKind::KnownSpell && capability.Kind != CapabilityKind::SupportAbility))
        return false;
    return std::any_of(snapshot.Spells.begin(), snapshot.Spells.end(),
                       [&](auto const& spell)
                       {
                           return spell.Knowledge == Readiness::Ready && spell.LearnedSpell &&
                                  (capability.Kind == CapabilityKind::KnownSpell
                                       ? spell.RequestedSpell == capability.Value
                                       : static_cast<std::uint32_t>(spell.Family) == capability.Value);
                       });
}

Group* FindGroup(std::uint64_t raw)
{
    ObjectGuid guid(raw);
    return guid.IsGroup() ? sGroupMgr->GetGroupByGUID(guid.GetCounter()) : nullptr;
}

std::uint8_t NativeRole(PveMemberRole role)
{
    switch (role)
    {
        case PveMemberRole::Tank:
            return lfg::PLAYER_ROLE_TANK;
        case PveMemberRole::Healer:
            return lfg::PLAYER_ROLE_HEALER;
        default:
            return lfg::PLAYER_ROLE_DAMAGE;
    }
}

bool PrimaryTank(PveRunProposal const& proposal, std::uint64_t guid)
{
    auto result = std::numeric_limits<std::uint64_t>::max();
    for (auto const& member : proposal.Reservation.Participants)
        if (member.Role == PveMemberRole::Tank)
            result = std::min(result, member.Guid);
    return guid == result;
}
}  // namespace

PveNativeRunBridge::PveNativeRunBridge(Eligibility eligibility, FormationPolicy formation)
    : _eligible(eligibility ? std::move(eligibility)
                            : Eligibility([](Player* player) { return sRandomPlayerbotMgr.IsRandomBot(player); })),
      _formation(formation ? std::move(formation)
                           : FormationPolicy(
                                 [](PveRunProposal const& proposal)
                                 {
                                     if (!ValidPveFormationBaseline(proposal))
                                         return false;
                                     if (proposal.Random)
                                     {
                                         auto current = CapturePveRandomCategory(proposal.Random->Category.CategoryId);
                                         if (!current || *current != proposal.Random->Category)
                                             return false;
                                     }
                                     return std::all_of(proposal.FormationBindings.begin(),
                                                        proposal.FormationBindings.end(), MatchesPveNativeBindings);
                                 }))
{
}

std::shared_ptr<PveWritePermit> PveNativeRunBridge::ValidateFormationOwner(PveRunProposal const& proposal,
                                                                           std::uint64_t ownedGroup,
                                                                           PveAuthorityWitness const& run,
                                                                           std::uint64_t now)
{
    if (!now || !sPlayerbotAIConfig.Enabled || !sPlayerbotAIConfig.GroupSupportEnabled || !run || !run->load() ||
        !proposal.Policy || !proposal.Policy->load() ||
        !ValidPveRunDifficulty(proposal.Raid, proposal.Reservation.Participants.size(),
                               proposal.Reservation.Run.Difficulty))
        return {};
    now = std::max(now, MonotonicNow());
    auto* leader = ObjectAccessor::FindConnectedPlayer(ObjectGuid(proposal.LeaderGuid));
    auto* group = ownedGroup ? FindGroup(ownedGroup) : nullptr;
    if (!leader || !leader->GetSession() || (ownedGroup && (!group || !ObserveGroup(proposal, ownedGroup))))
        return {};
    std::vector<PveAuthorityWitness> witnesses{run, proposal.Policy};
    for (auto const& member : proposal.Reservation.Participants)
    {
        auto captured = std::find_if(proposal.Actors.begin(), proposal.Actors.end(),
                                     [&](auto const& value) { return value.Ticket.Actor.Guid == member.Guid; });
        auto* player = ObjectAccessor::FindConnectedPlayer(ObjectGuid(member.Guid));
        auto* ai = player ? sPlayerbotsMgr.GetLifecycleAI(player) : nullptr;
        auto* session = player ? player->GetSession() : nullptr;
        if (captured == proposal.Actors.end() || captured->Ticket.Actor.Human ||
            captured->Ticket.Actor.SessionEpoch != member.SessionEpoch ||
            captured->Ticket.Actor.AiEpoch != member.AiEpoch || captured->AiControlEpoch != member.ControlEpoch ||
            !captured->ControlAuthority || !captured->ControlAuthority->load() || !player || !session || !ai ||
            !_eligible(player) || session->IsLoggingOut() || session->GetSessionOrigin() != SessionOrigin::Headless ||
            session->GetSessionEpoch() != member.SessionEpoch || ai->GetInstanceEpoch() != member.AiEpoch ||
            PlayerbotAdmin::IsBlocked(player->GetGUID()) || PlayerbotAdmin::IsHeld(player->GetGUID()) ||
            PlayerbotAdmin::IsSaving(player->GetGUID()) || !PlayerbotAccess::CanUse(player) ||
            player->GetGroupInvite() || sLFGMgr->GetState(player->GetGUID()) != lfg::LFG_STATE_NONE ||
            (!leader->IsGameMaster() && !sWorld->getBoolConfig(CONFIG_ALLOW_TWO_SIDE_INTERACTION_GROUP) &&
             leader->GetTeamId() != player->GetTeamId()) ||
            (player->GetGroup() && player->GetGroup() != group) ||
            (group && group->IsMember(player->GetGUID()) != (player->GetGroup() == group)) ||
            (member.Guid == proposal.LeaderGuid && group && player->GetGroup() != group))
            return {};
        if (member.Guid == proposal.LeaderGuid &&
            (proposal.Raid ? player->GetRaidDifficulty() : player->GetDungeonDifficulty()) !=
                proposal.Reservation.Run.Difficulty)
            return {};
        witnesses.push_back(captured->ControlAuthority);
    }
    if (group)
    {
        if (!PublishWorldGroupRoster(group, now))
            return {};
        auto roster = GroupRosterStore::Instance().Snapshot(ownedGroup, now);
        if (!roster || !roster->Authority)
            return {};
        witnesses.push_back(roster->Authority);
    }
    if (!_formation(proposal))
        return {};
    return PveWritePermit::ForWitnesses(std::move(witnesses));
}

std::optional<std::vector<PveReadinessSnapshot>> PveNativeRunBridge::RefreshFormationActors(
    PveRunProposal const& proposal, std::uint64_t ownedGroup, PveAuthorityWitness const& run, std::uint64_t now)
{
    auto owner = ValidateFormationOwner(proposal, ownedGroup, run, now);
    if (!owner || !owner->IsValid())
        return std::nullopt;
    now = std::max(now, MonotonicNow());
    std::vector<PveReadinessSnapshot> actors;
    auto& store = PveReadinessStore::Instance();
    for (auto const& captured : proposal.Actors)
    {
        auto generation = store.Request(captured.Ticket.Actor, captured.Ticket.Query, now);
        auto fresh = store.Read(captured.Ticket.Actor, generation, now);
        if (!fresh || fresh->ControlAuthority != captured.ControlAuthority ||
            fresh->AiControlEpoch != captured.AiControlEpoch || fresh->MapId != captured.MapId ||
            fresh->InstanceId != captured.InstanceId || fresh->PhaseMask != captured.PhaseMask ||
            fresh->ActiveSpec != captured.ActiveSpec || fresh->Class != captured.Class || fresh->Race != captured.Race)
            return std::nullopt;
        actors.push_back(std::move(*fresh));
    }
    auto current = proposal;
    current.Actors = actors;
    auto ready = Validate(current, ownedGroup, run, now);
    if (!ready || !ready->IsValid() || !owner->IsValid())
        return std::nullopt;
    auto* group = ownedGroup ? FindGroup(ownedGroup) : nullptr;
    if (group && group->GetMemberSlots().size() == proposal.Reservation.Participants.size())
        for (auto const& snapshot : actors)
        {
            auto member =
                std::find_if(proposal.Reservation.Participants.begin(), proposal.Reservation.Participants.end(),
                             [&](auto const& value) { return value.Guid == snapshot.Ticket.Actor.Guid; });
            if (member == proposal.Reservation.Participants.end() || snapshot.GroupGuid != ownedGroup ||
                SelectPveCombatRole(snapshot.AiRoleMask & STRATEGY_TYPE_TANK, snapshot.AiRoleMask & STRATEGY_TYPE_HEAL,
                                    snapshot.AiRoleMask & STRATEGY_TYPE_DPS) != AssignedCombatRole(member->Role))
                return std::nullopt;
        }
    return actors;
}

std::shared_ptr<PveWritePermit> PveNativeRunBridge::Validate(PveRunProposal const& proposal, std::uint64_t ownedGroup,
                                                             PveAuthorityWitness const& run, std::uint64_t now)
{
    return ValidateImpl(proposal, ownedGroup, run, now, false);
}

std::shared_ptr<PveWritePermit> PveNativeRunBridge::ValidateRdf(PveRunProposal const& proposal,
                                                                std::uint64_t ownedGroup,
                                                                PveAuthorityWitness const& run, std::uint64_t now,
                                                                bool started)
{
    if (!proposal.Random || proposal.Raid || !ownedGroup || !ValidPveFormationBaseline(proposal) ||
        !ObserveGroup(proposal, ownedGroup))
        return {};
    for (auto const& member : proposal.Reservation.Participants)
        if (!SharedPveActorClaims()->Owns(proposal.Reservation.Run.Control, member.Guid))
            return {};
    auto* group = FindGroup(ownedGroup);
    if (!group || group->GetMembersCount() != 5)
        return {};
    for (auto const& operation : proposal.GroupOperations)
        if (!ObserveGroupOperation(proposal, operation, ownedGroup))
            return {};
    std::optional<lfg::LfgState> state;
    for (auto const& member : proposal.Reservation.Participants)
    {
        PveActorIdentity actor{member.Guid, member.SessionEpoch, member.AiEpoch, false};
        auto observed = CapturePveNativeLfgState(actor);
        auto captured = std::find_if(proposal.Actors.begin(), proposal.Actors.end(),
                                     [&](auto const& value) { return value.Ticket.Actor == actor; });
        if (!observed || captured == proposal.Actors.end() || observed->GroupGuid != ownedGroup ||
            observed->LeaderGuid != proposal.LeaderGuid || observed->Members.size() != 5 || observed->NativeLfgGroup ||
            observed->BackendLfgGroup || !observed->DungeonFinderEnabled ||
            observed->ControlEpoch != member.ControlEpoch || observed->SpatialEpoch != captured->AiSpatialEpoch ||
            !observed->InWorld || observed->Teleporting || !observed->Alive || observed->InCombat ||
            observed->PlayerState != observed->GroupState || (state && *state != observed->PlayerState))
            return {};
        state = observed->PlayerState;
        if (started && (observed->Selected.size() != 1 || !observed->Selected.front().Known ||
                        observed->Selected.front().Id != proposal.Random->Category.CategoryId ||
                        observed->Selected.front().Difficulty != proposal.Random->Category.Difficulty))
            return {};
        if (started && observed->PlayerState != lfg::LFG_STATE_ROLECHECK &&
            (observed->Roles & ~lfg::PLAYER_ROLE_LEADER) != NativeRole(member.Role))
            return {};
    }
    return ValidateImpl(proposal, ownedGroup, run, now, started);
}

std::shared_ptr<PveWritePermit> PveNativeRunBridge::ValidateImpl(PveRunProposal const& proposal,
                                                                 std::uint64_t ownedGroup,
                                                                 PveAuthorityWitness const& run, std::uint64_t now,
                                                                 bool rdfStarted)
{
    if (!now || !sPlayerbotAIConfig.Enabled || !sPlayerbotAIConfig.GroupSupportEnabled || !run ||
        !run->load(std::memory_order_acquire) || !proposal.Policy || !proposal.Policy->load(std::memory_order_acquire))
        return {};
    // Native hooks can publish a newer roster inside the caller's tick. Never backdate a
    // source capture to frame time; an explicitly later caller time still enforces expiry.
    now = std::max(now, MonotonicNow());
    if (!ValidPveRunDifficulty(proposal.Raid, proposal.Reservation.Participants.size(),
                               proposal.Reservation.Run.Difficulty))
        return {};
    auto* leader = ObjectAccessor::FindConnectedPlayer(ObjectGuid(proposal.LeaderGuid));
    if (!leader || !leader->GetSession())
        return {};
    std::vector<PveAuthorityWitness> witnesses{run, proposal.Policy};
    Group* group = ownedGroup ? FindGroup(ownedGroup) : nullptr;
    if (ownedGroup && (!group || !ObserveGroup(proposal, ownedGroup)))
        return {};
    for (auto const& member : proposal.Reservation.Participants)
    {
        auto captured = std::find_if(proposal.Actors.begin(), proposal.Actors.end(),
                                     [&](auto const& value) { return value.Ticket.Actor.Guid == member.Guid; });
        if (captured == proposal.Actors.end() || !captured->Authority ||
            !captured->Authority->load(std::memory_order_acquire))
            return {};
        auto current = PveReadinessStore::Instance().Read(captured->Ticket.Actor, captured->Ticket.Generation, now);
        Player* player = ObjectAccessor::FindConnectedPlayer(ObjectGuid(member.Guid));
        auto* ai = player ? sPlayerbotsMgr.GetLifecycleAI(player) : nullptr;
        auto* session = player ? player->GetSession() : nullptr;
        if (!current || !player || !session || !ai || !_eligible(player) || session->IsLoggingOut() ||
            session->GetSessionOrigin() != SessionOrigin::Headless ||
            session->GetSessionEpoch() != member.SessionEpoch || ai->GetInstanceEpoch() != member.AiEpoch ||
            (!leader->IsGameMaster() && !sWorld->getBoolConfig(CONFIG_ALLOW_TWO_SIDE_INTERACTION_GROUP) &&
             leader->GetTeamId() != player->GetTeamId()) ||
            PlayerbotAdmin::IsBlocked(player->GetGUID()) || PlayerbotAdmin::IsHeld(player->GetGUID()) ||
            PlayerbotAdmin::IsSaving(player->GetGUID()) || player->GetGroupInvite() ||
            (!ownedGroup && (!player->IsStopped() ||
                             player->GetMotionMaster()->GetCurrentMovementGeneratorType() != IDLE_MOTION_TYPE)) ||
            !PlayerbotAccess::CanUse(player) ||
            (rdfStarted ? sLFGMgr->GetState(player->GetGUID()) != lfg::LFG_STATE_ROLECHECK &&
                              sLFGMgr->GetState(player->GetGUID()) != lfg::LFG_STATE_QUEUED &&
                              sLFGMgr->GetState(player->GetGUID()) != lfg::LFG_STATE_PROPOSAL
                        : sLFGMgr->GetState(player->GetGUID()) != lfg::LFG_STATE_NONE) ||
            (player->GetGroup() && player->GetGroup() != group) ||
            (group && group->IsMember(player->GetGUID()) != (player->GetGroup() == group)) ||
            (member.Guid == proposal.LeaderGuid && group && player->GetGroup() != group))
            return {};
        if (member.Guid == proposal.LeaderGuid &&
            (proposal.Raid ? player->GetRaidDifficulty() : player->GetDungeonDifficulty()) !=
                proposal.Reservation.Run.Difficulty)
            return {};
        auto const& snapshot = *current;
        // Formation precedes the native group-driven strategy reset. A solo random healer
        // deliberately uses DPS strategies; that does not change its native talent build.
        // RDF dispatch and staged pull readiness still require the actual configured role.
        auto role = snapshot.CandidateRole;
        if (snapshot.Ticket.Query != captured->Ticket.Query || snapshot.Ticket.Query.ProfileId != proposal.ProfileId ||
            snapshot.Ticket.Query.ProfileVersion != proposal.Reservation.Run.ProfileVersion ||
            snapshot.Authority != captured->Authority || snapshot.AiControlEpoch != member.ControlEpoch ||
            snapshot.AiSpatialEpoch != captured->AiSpatialEpoch || snapshot.ControllerGuid ||
            snapshot.GroupGuid && snapshot.GroupGuid != ownedGroup || !snapshot.Alive || snapshot.Ghost ||
            snapshot.InCombat || snapshot.OnTaxi || snapshot.CharmerGuid || snapshot.VehicleGuid ||
            snapshot.NativeBlocked || snapshot.Paused || snapshot.TalentData != Readiness::Ready ||
            !snapshot.ActiveTalentPoints || role == Role::Unknown || role != AssignedCombatRole(member.Role))
            return {};
        auto assignment = std::find_if(proposal.Composition.Assignments.begin(), proposal.Composition.Assignments.end(),
                                       [&](auto const& value) { return value.Guid == member.Guid; });
        if (assignment == proposal.Composition.Assignments.end())
            return {};
        auto requirement = std::find_if(proposal.Roles.begin(), proposal.Roles.end(),
                                        [&](auto const& value) { return value.Slot == assignment->Slot; });
        if (requirement == proposal.Roles.end() ||
            !std::all_of(requirement->Required.begin(), requirement->Required.end(),
                         [&](auto const& capability) { return Known(snapshot, capability); }))
            return {};
        if (PveReadinessStore::Instance().Request(captured->Ticket.Actor, captured->Ticket.Query, now) !=
            captured->Ticket.Generation)
            return {};
        witnesses.push_back(snapshot.Authority);
    }
    if (group)
    {
        if (!PublishWorldGroupRoster(group, now))
            return {};
        auto roster = GroupRosterStore::Instance().Snapshot(ownedGroup, now);
        if (!roster || !roster->Authority)
            return {};
        witnesses.push_back(roster->Authority);
    }
    if (!_formation(proposal))
        return {};
    return PveWritePermit::ForWitnesses(std::move(witnesses));
}

std::optional<bool> PveNativeRunBridge::CanTravel(PveRunProposal const& proposal, std::uint64_t ownedGroup,
                                                  PveAuthorityWitness const& run, std::uint64_t now)
{
    auto permit = Validate(proposal, ownedGroup, run, now);
    if (!permit || !permit->IsValid() || !ValidPveFormationBaseline(proposal))
        return false;

    // Group creation may still have pre-group samples. Travel waits for map-owned proof
    // that every member has actually adopted its assigned combat strategy in this group.
    for (auto const& member : proposal.Reservation.Participants)
    {
        auto captured = std::find_if(proposal.Actors.begin(), proposal.Actors.end(),
                                     [&](auto const& value) { return value.Ticket.Actor.Guid == member.Guid; });
        if (captured == proposal.Actors.end())
            return false;
        auto current = PveReadinessStore::Instance().Read(captured->Ticket.Actor, captured->Ticket.Generation, now);
        if (!current || !ownedGroup || current->GroupGuid != ownedGroup ||
            (proposal.Raid && (!HasPveRaidReturnItem(*current) ||
                               !HasPveRaidHearthstone(ObjectAccessor::FindConnectedPlayer(ObjectGuid(member.Guid)),
                                                      current->Ticket.Actor))) ||
            SelectPveCombatRole(current->AiRoleMask & STRATEGY_TYPE_TANK, current->AiRoleMask & STRATEGY_TYPE_HEAL,
                                current->AiRoleMask & STRATEGY_TYPE_DPS) != AssignedCombatRole(member.Role))
            return false;
    }

    Readiness admission = Readiness::Ready;
    for (auto const& binding : proposal.FormationBindings)
    {
        auto report = CheckPveNativeAdmission(binding, ownedGroup);
        if (report.State == Readiness::NotReady)
            admission = Readiness::NotReady;
        else if (report.State == Readiness::Unknown && admission == Readiness::Ready)
            admission = Readiness::Unknown;
    }
    auto current = Validate(proposal, ownedGroup, run, MonotonicNow());
    if (!permit->IsValid() || !current || !current->IsValid())
        return false;

    if (admission == Readiness::Unknown)
        return std::nullopt;
    // Outdoor readiness for the exact assembled raid needs a common real entrance. The next
    // movement intent must still revalidate path, hazards, group, lease and actor witnesses.
    if (admission == Readiness::Ready && proposal.Raid &&
        !PveRaidApproachStore::Instance().Read(proposal.Actors, ownedGroup, proposal.ProfileId,
                                               proposal.Reservation.Run.ProfileVersion,
                                               proposal.Reservation.Run.Difficulty, MonotonicNow()))
        return std::nullopt;

    return admission == Readiness::Ready;
}

std::optional<std::uint64_t> PveNativeRunBridge::CreateGroup(PveRunProposal const& proposal)
{
    Player* leader = ObjectAccessor::FindConnectedPlayer(ObjectGuid(proposal.LeaderGuid));
    if (!leader || leader->GetGroup() || leader->GetGroupInvite() || !CharacterDatabase.GetConnectionInfo() ||
        !CanPreservePveSavesOnFormation(proposal.LeaderGuid))
        return std::nullopt;
    auto group = std::make_unique<Group>();
    if (!group->Create(leader))
        return std::nullopt;
    auto guid = group->GetGUID().GetRawValue();
    sGroupMgr->AddGroup(group.release());
    return guid;
}

bool PveNativeRunBridge::ObserveGroup(PveRunProposal const& proposal, std::uint64_t raw)
{
    auto* group = FindGroup(raw);
    if (!group || group->GetLeaderGUID().GetRawValue() != proposal.LeaderGuid || group->isBGGroup() ||
        group->isBFGroup() || group->isLFGGroup() || group->GetMemberSlots().empty() ||
        group->GetMemberSlots().size() > proposal.Reservation.Participants.size() ||
        (!proposal.Raid && group->isRaidGroup()))
        return false;
    if ((!proposal.Raid && group->GetDungeonDifficulty() != proposal.Reservation.Run.Difficulty) ||
        (proposal.Raid && group->isRaidGroup() && group->GetRaidDifficulty() != proposal.Reservation.Run.Difficulty))
        return false;
    bool leader = false;
    for (auto const& slot : group->GetMemberSlots())
    {
        if (std::none_of(proposal.Reservation.Participants.begin(), proposal.Reservation.Participants.end(),
                         [&](auto const& member) { return member.Guid == slot.guid.GetRawValue(); }))
            return false;
        leader = leader || slot.guid.GetRawValue() == proposal.LeaderGuid;
    }
    return leader;
}

PveGroupNativeResult PveNativeRunBridge::ApplyGroupOperationDetailed(PveRunProposal const& proposal,
                                                                     PveGroupOperation const& operation,
                                                                     std::uint64_t raw)
{
    if (operation.Kind == PveGroupOperationKind::JoinMember && !CanPreservePveSavesOnFormation(operation.Actor))
        return {PveGroupNativeOutcome::NotApplied, 0};
    if (operation.Kind == PveGroupOperationKind::CreateGroup)
    {
        for (auto const& member : proposal.Reservation.Participants)
            if (!CanPreservePveSavesOnFormation(member.Guid))
                return {PveGroupNativeOutcome::NotApplied, 0};
        auto* leader = ObjectAccessor::FindConnectedPlayer(ObjectGuid(proposal.LeaderGuid));
        if (!leader || leader->GetGroup() || leader->GetGroupInvite() || !CharacterDatabase.GetConnectionInfo())
            return {PveGroupNativeOutcome::NotApplied, 0};
    }
    // Once native code is entered, a missing GUID remains Unknown. Never infer
    // absence of partial effects from an unsuccessful/ambiguous native return.
    return PveRunNativeApi::ApplyGroupOperationDetailed(proposal, operation, raw);
}

std::optional<std::uint64_t> PveNativeRunBridge::ApplyGroupOperation(PveRunProposal const& proposal,
                                                                     PveGroupOperation const& operation,
                                                                     std::uint64_t raw)
{
    if (operation.Kind == PveGroupOperationKind::CreateGroup)
        return CreateGroup(proposal);
    auto* group = FindGroup(raw);
    if (!group || !ObserveGroup(proposal, raw))
        return std::nullopt;
    if (operation.Kind == PveGroupOperationKind::ConvertToRaid)
    {
        if (!proposal.Raid)
            return std::nullopt;
        group->ConvertToRaid();
        return raw;
    }
    auto member = std::find_if(proposal.Reservation.Participants.begin(), proposal.Reservation.Participants.end(),
                               [&](auto const& value) { return value.Guid == operation.Actor; });
    Player* player = ObjectAccessor::FindConnectedPlayer(ObjectGuid(operation.Actor));
    if (member == proposal.Reservation.Participants.end() || !player || !player->GetSession() ||
        player->GetSession()->GetSessionOrigin() != SessionOrigin::Headless || !_eligible(player) ||
        PlayerbotAdmin::IsBlocked(player->GetGUID()) || PlayerbotAdmin::IsHeld(player->GetGUID()) ||
        PlayerbotAdmin::IsSaving(player->GetGUID()))
        return std::nullopt;
    if (operation.Kind == PveGroupOperationKind::JoinMember)
    {
        if (player->GetGroup() || player->GetGroupInvite() || group->IsMember(player->GetGUID()) ||
            !CanPreservePveSavesOnFormation(member->Guid) || !group->AddMember(player, NativeRole(member->Role)))
            return std::nullopt;
        return raw;
    }
    if (operation.Kind != PveGroupOperationKind::ConfigureMember || player->GetGroup() != group)
        return std::nullopt;
    if (group->isRaidGroup() && group->GetMemberGroup(player->GetGUID()) != member->Subgroup &&
        !group->HasFreeSlotSubGroup(member->Subgroup))
        return std::nullopt;
    auto const& slots = group->GetMemberSlots();
    auto slot =
        std::find_if(slots.begin(), slots.end(), [&](auto const& value) { return value.guid == player->GetGUID(); });
    if (slot == slots.end())
        return std::nullopt;
    bool primary = PrimaryTank(proposal, member->Guid);
    bool designated = slot->flags & MEMBER_FLAG_MAINTANK;
    if (group->isRaidGroup() &&
        ((!primary && designated) ||
         (primary && std::any_of(slots.begin(), slots.end(), [&](auto const& value)
                                 { return value.guid != player->GetGUID() && value.flags & MEMBER_FLAG_MAINTANK; }))))
        return std::nullopt;
    group->SetLfgRoles(player->GetGUID(), NativeRole(member->Role));
    if (group->isRaidGroup())
    {
        group->ChangeMembersGroup(player->GetGUID(), member->Subgroup);
        // The native API clears the unique flag even for apply=false. Never call it for an unflagged peer.
        if (primary && !designated)
            group->SetGroupMemberFlag(player->GetGUID(), true, MEMBER_FLAG_MAINTANK);
    }
    return raw;
}

bool PveNativeRunBridge::ObserveGroupOperation(PveRunProposal const& proposal, PveGroupOperation const& operation,
                                               std::uint64_t raw)
{
    auto* group = FindGroup(raw);
    if (!group || !ObserveGroup(proposal, raw))
        return false;
    if (operation.Kind == PveGroupOperationKind::CreateGroup)
        return group->GetMemberSlots().size() == 1;
    if (operation.Kind == PveGroupOperationKind::ConvertToRaid)
        return group->isRaidGroup();
    auto slot = std::find_if(group->GetMemberSlots().begin(), group->GetMemberSlots().end(),
                             [&](auto const& value) { return value.guid.GetRawValue() == operation.Actor; });
    auto* player = ObjectAccessor::FindConnectedPlayer(ObjectGuid(operation.Actor));
    if (slot == group->GetMemberSlots().end() || !player || player->GetGroup() != group)
        return false;
    if (operation.Kind == PveGroupOperationKind::JoinMember)
        return true;
    auto member = std::find_if(proposal.Reservation.Participants.begin(), proposal.Reservation.Participants.end(),
                               [&](auto const& value) { return value.Guid == operation.Actor; });
    return operation.Kind == PveGroupOperationKind::ConfigureMember &&
           member != proposal.Reservation.Participants.end() && slot->roles == NativeRole(member->Role) &&
           slot->group == member->Subgroup &&
           (!group->isRaidGroup() || bool(slot->flags & MEMBER_FLAG_MAINTANK) == PrimaryTank(proposal, member->Guid));
}

std::optional<PveNativeBindingSnapshot> PveNativeRunBridge::ObserveRaidTransitRoster(PveRunProposal const& proposal,
                                                                                     PveRaidTransit const& transit)
{
    auto const& expected = proposal.Reservation.Run;
    auto* group = FindGroup(transit.Group);
    if (!proposal.Raid || proposal.Random || transit.Owner != expected.Control || expected.HumanControlSeen ||
        expected.Mode != PveControlMode::Autonomous || transit.Portal.Destination != expected.Map ||
        transit.Portal.Difficulty != expected.Difficulty || !ValidPveFormationBaseline(proposal) || !group ||
        !group->isRaidGroup() || group->GetMemberSlots().size() != transit.Order.size() ||
        !ObserveGroup(proposal, transit.Group))
        return std::nullopt;
    auto const& portal = transit.Portal;
    auto const* area = sObjectMgr->GetAreaTrigger(portal.Trigger);
    auto const* row = sObjectMgr->GetAreaTriggerTeleport(portal.Trigger);
    if (!area || !row || area->map != portal.Map || row->target_mapId != expected.Map ||
        portal.Exit != std::array{row->target_X, row->target_Y, row->target_Z, row->target_Orientation} ||
        portal.Volume != std::array{area->x, area->y, area->z, area->radius, area->length, area->width, area->height,
                                    area->orientation})
        return std::nullopt;
    auto current = CapturePveNativeBindings(expected.Map, expected.Difficulty, proposal.LeaderGuid, transit.Order);
    if (!current || !transit.Accepts(proposal.FormationBindings.front(), *current))
        return std::nullopt;
    auto assembly = PlanPveGroupAssembly(proposal);
    if (proposal.GroupOperations.size() != assembly.size())
        return std::nullopt;
    for (std::size_t i = 0; i < assembly.size(); ++i)
    {
        auto const& operation = proposal.GroupOperations[i];
        if (assembly[i].Kind != operation.Kind || assembly[i].Actor != operation.Actor ||
            !ObserveGroupOperation(proposal, operation, transit.Group))
            return std::nullopt;
    }
    for (std::size_t index = 0; index < transit.Order.size(); ++index)
    {
        auto guid = transit.Order[index];
        auto* player = ObjectAccessor::FindConnectedPlayer(ObjectGuid(guid));
        auto* session = player ? player->GetSession() : nullptr;
        auto bind = std::find_if(current->Members.begin(), current->Members.end(),
                                 [&](auto const& member) { return member.Guid == guid; });
        if (!session || session->IsLoggingOut() || session->GetSessionOrigin() != SessionOrigin::Headless ||
            bind == current->Members.end() || bind->SessionEpoch != session->GetSessionEpoch() ||
            player->GetGroup() != group || player->IsGameMaster() || player->GetRaidDifficulty() != expected.Difficulty)
            return std::nullopt;
        if (index == transit.Confirmed && transit.Dispatched && player->IsBeingTeleportedFar())
        {
            auto const& target = player->GetTeleportDest();
            if (player->GetMapId() != portal.Map || player->GetInstanceId() || target.GetMapId() != expected.Map ||
                std::array{target.GetPositionX(), target.GetPositionY(), target.GetPositionZ()} !=
                    std::array{portal.Exit[0], portal.Exit[1], portal.Exit[2]})
                return std::nullopt;
            continue;
        }
        if (!player->IsInWorld() || player->IsBeingTeleported() || player->IsDuringRemoveFromWorld())
            return std::nullopt;
        if (index < transit.Confirmed || (index == transit.Confirmed && transit.Dispatched))
        {
            // The leader's destination alone does not prove the pending actor has attached.
            // InstanceMap::AddPlayerToMap establishes that actor's own bind before world insertion.
            auto* map = player->FindMap();
            if (!map || !map->IsRaid() || map->GetId() != expected.Map || map->GetDifficulty() != expected.Difficulty ||
                !map->GetInstanceId() || map->GetInstanceId() != current->DestinationInstance ||
                bind->Instance != map->GetInstanceId())
                return std::nullopt;
        }
        else if (player->GetMapId() != portal.Map || player->GetInstanceId())
            return std::nullopt;
    }
    return current;
}

std::shared_ptr<PveWritePermit> PveNativeRunBridge::ValidateRaidTransit(PveRunProposal const& proposal,
                                                                        PveRaidTransit const& transit,
                                                                        PveAuthorityWitness const& run,
                                                                        Milliseconds now)
{
    auto const& expected = proposal.Reservation.Run;
    if (!run || !run->load() || !IsPveProfileReady(expected.Map, expected.ProfileVersion, true, expected.Difficulty))
        return {};
    auto current = ObserveRaidTransitRoster(proposal, transit);
    if (!current)
        return {};
    // The original reservation fingerprint remains immutable. Recheck only the narrow, proven
    // bind delta produced by native entry instead of requiring a new raid to stay unbound forever.
    auto observed = proposal;
    observed.FormationBindings = {*current};
    auto fingerprint = PveNativeBindingFingerprint(observed.FormationBindings);
    if (!fingerprint)
        return {};
    observed.Reservation.Event.Detail = std::move(*fingerprint);
    auto permit = ValidateFormationOwner(observed, transit.Group, run, now);
    if (!permit || !permit->IsValid())
        return {};
    return permit;
}

std::optional<PveRaidEntrance> ObservePveRaidPortalAtActor(Player& player, std::uint32_t trigger,
                                                           std::uint32_t destination, std::uint8_t difficulty)
{
    auto* session = player.GetSession();
    auto* group = player.GetGroup();
    auto* map = player.FindMap();
    auto const* target = sMapStore.LookupEntry(destination);
    auto const* area = sObjectMgr->GetAreaTrigger(trigger);
    auto const* row = sObjectMgr->GetAreaTriggerTeleport(trigger);
    if (!session || session->IsLoggingOut() || session->GetSessionOrigin() != SessionOrigin::Headless || !map ||
        !map->IsWorldMap() || map->GetInstanceId() || !player.IsInWorld() || player.IsDuringRemoveFromWorld() ||
        player.IsBeingTeleported() || player.IsGameMaster() || !group || !group->isRaidGroup() || group->isLFGGroup() ||
        group->isBGGroup() || group->isBFGroup() || !group->IsMember(player.GetGUID()) ||
        !ValidPveRunDifficulty(true, group->GetMemberSlots().size(), difficulty) ||
        group->GetRaidDifficulty() != difficulty || player.GetRaidDifficulty() != difficulty || !target ||
        !target->IsRaid() || !GetMapDifficultyData(destination, static_cast<Difficulty>(difficulty)) || !trigger ||
        !area || !row || area->map != map->GetId() || row->target_mapId != destination ||
        sObjectMgr->IsTavernAreaTrigger(
            trigger, player.GetTeamId(true) == TEAM_ALLIANCE ? FACTION_MASK_ALLIANCE : FACTION_MASK_HORDE) ||
        !player.IsStopped() || player.GetTransport() || player.IsInFlight() || player.IsFlying() ||
        player.GetVehicle() || player.GetCharmerGUID() || !player.IsAlive() || player.IsInCombat() ||
        player.isSwimming() || player.HasPlayerFlag(PLAYER_FLAGS_GHOST) || !player.IsInAreaTriggerRadius(area))
        return std::nullopt;
    return PveRaidEntrance{
        trigger,
        area->map,
        destination,
        difficulty,
        {area->x, area->y, area->z, area->radius, area->length, area->width, area->height, area->orientation},
        {row->target_X, row->target_Y, row->target_Z, row->target_Orientation}};
}

std::optional<bool> PveNativeRunBridge::DispatchRaidPortal(PveRunProposal const& proposal, PveRaidTransit& transit,
                                                           PveAuthorityWitness const& run, Milliseconds leaseDeadline)
{
    auto now = MonotonicNow();
    auto owner = ValidateRaidTransit(proposal, transit, run, now);
    if (!owner || !owner->IsValid() || !transit.Next() || transit.Dispatched || !transit.InTime(now) ||
        leaseDeadline <= now || !transit.Operation.IsValid())
        return false;
    auto& store = PveReadinessStore::Instance();
    // Refresh all exact sessions. Any previous entrant must still be physically present, and
    // every remaining member must be ready on the original exterior map.
    std::vector<PveAuthorityWitness> witnesses;
    for (auto const& before : proposal.Actors)
    {
        auto const& actor = before.Ticket.Actor;
        auto generation = store.Request(actor, before.Ticket.Query, now);
        auto current = store.Read(actor, generation, now);
        if (!current)
            return std::nullopt;
        if (!HasPveRaidReturnItem(*current) ||
            !HasPveRaidHearthstone(ObjectAccessor::FindConnectedPlayer(ObjectGuid(actor.Guid)), actor) ||
            current->ControlAuthority != before.ControlAuthority || current->AiControlEpoch != before.AiControlEpoch ||
            current->GroupGuid != transit.Group || current->ControllerGuid || !current->Alive || current->Ghost ||
            current->InCombat || current->OnTaxi || current->Paused || current->NativeBlocked || current->VehicleGuid ||
            current->CharmerGuid || current->ActiveSpec != before.ActiveSpec ||
            current->CandidateRole != before.CandidateRole || !current->Authority || !current->Authority->load())
            return false;
        witnesses.push_back(current->Authority);
    }
    auto live = PveWritePermit::ForWitnesses(std::move(witnesses));
    auto const& entrance = transit.Portal;
    auto* player = ObjectAccessor::FindConnectedPlayer(ObjectGuid(transit.Next()));
    if (!player ||
        ObservePveRaidPortalAtActor(*player, entrance.Trigger, entrance.Destination, entrance.Difficulty) != entrance ||
        !live || !live->IsValid() || !owner->IsValid())
        return false;
    // The normal CMSG_AREATRIGGER handler owns scripts, PlayerCannotEnter and worldport.
    // Mark consumed before the callback. Never issue TeleportTo, a forced ACK or a second dispatch.
    WorldPacket packet(CMSG_AREATRIGGER, sizeof(std::uint32_t));
    packet << entrance.Trigger;
    now = MonotonicNow();
    if (now >= leaseDeadline || !transit.Consume(now))
        return false;
    auto guid = player->GetGUID();
    player->GetSession()->HandleAreaTriggerOpcode(packet);
    player = ObjectAccessor::FindConnectedPlayer(guid);
    return player && player->IsBeingTeleportedFar() && player->GetTeleportDest().GetMapId() == entrance.Destination;
}

std::optional<PveRaidArrivalProof> PveNativeRunBridge::ObserveRaidArrival(PveRunProposal const& proposal,
                                                                          PveRaidTransit const& transit,
                                                                          PveAuthorityWitness const& run,
                                                                          Milliseconds now)
{
    auto owner = ValidateRaidTransit(proposal, transit, run, now);
    // ValidateFormationOwner publishes at max(now, MonotonicNow()). A long 25-player
    // validation may cross a tick. Never read the new roster using a pre-publication instant.
    now = std::max(now, MonotonicNow());
    auto roster = GroupRosterStore::Instance().Snapshot(transit.Group, now);
    if (!owner || !owner->IsValid() || !roster || !roster->Authority || (transit.Next() && !transit.Dispatched))
        return std::nullopt;
    auto& store = PveReadinessStore::Instance();
    std::vector<PveAuthorityWitness> witnesses{run, proposal.Policy, roster->Authority};
    std::uint32_t instance = transit.Instance;
    std::uint32_t phases = ~0u;
    for (auto const& before : proposal.Actors)
    {
        auto actor = before.Ticket.Actor;
        auto generation = store.Request(actor, before.Ticket.Query, now);
        witnesses.push_back(before.ControlAuthority);
        if (transit.Next() && actor.Guid != transit.Next())
            continue;
        auto current = store.Read(actor, generation, now);
        auto* player = ObjectAccessor::FindConnectedPlayer(ObjectGuid(actor.Guid));
        if (!current || !player || !player->IsInWorld() || player->IsBeingTeleported() || !current->InstanceId ||
            current->MapId != transit.Portal.Destination || current->Difficulty != transit.Portal.Difficulty ||
            current->GroupGuid != transit.Group || current->MapId != player->GetMapId() ||
            current->InstanceId != player->GetInstanceId() || current->ControlAuthority != before.ControlAuthority ||
            current->AiControlEpoch != before.AiControlEpoch || current->ControllerGuid || !current->Alive ||
            current->Ghost || current->NativeBlocked || current->Paused || !current->Authority ||
            !current->Authority->load() || (instance && instance != current->InstanceId))
            return std::nullopt;
        instance = current->InstanceId;
        phases &= current->PhaseMask;
        witnesses.push_back(current->Authority);
    }
    auto proof = PveWritePermit::ForWitnesses(std::move(witnesses));
    auto binding = CapturePveNativeBindings(transit.Portal.Destination, transit.Portal.Difficulty, proposal.LeaderGuid,
                                            transit.Order);
    if (!instance || !phases || !proof || !proof->IsValid() || !owner->IsValid() || !binding ||
        binding->DestinationInstance != instance || !transit.Accepts(proposal.FormationBindings.front(), *binding))
        return std::nullopt;
    for (auto const& member : binding->Members)
        if ((!transit.Next() || member.Guid == transit.Next()) && member.Instance != instance)
            return std::nullopt;
    PveRaidArrivalProof arrival{instance, std::move(proof)};
    if (!transit.Next())
        arrival.Stage = PveRaidStage{transit.Owner, transit.Group, proposal.Reservation.Run.ProfileVersion,
                                     roster->Authority, std::move(*binding)};
    return arrival;
}

std::shared_ptr<PveWritePermit> PveNativeRunBridge::ValidateRaidOwnership(PveRunProposal const& proposal,
                                                                          PveRaidStage& stage,
                                                                          PveAuthorityWitness const& run,
                                                                          Milliseconds now)
{
    auto const& initial = proposal.Reservation.Run;
    auto* group = FindGroup(stage.Group);
    if (!proposal.Raid || proposal.Random || !run || !run->load() || !stage.GroupAuthority ||
        !stage.GroupAuthority->load() || initial.Control != stage.Owner || initial.Mode != PveControlMode::Autonomous ||
        initial.HumanControlSeen || initial.Map != stage.Arrival.Map ||
        initial.Difficulty != stage.Arrival.RequestedDifficulty || initial.ProfileVersion != stage.ProfileVersion ||
        stage.Arrival.Leader != proposal.LeaderGuid ||
        !IsPveProfileReady(initial.Map, initial.ProfileVersion, true, initial.Difficulty) ||
        !ValidPveFormationBaseline(proposal) || !group || !group->isRaidGroup() ||
        !ObserveGroup(proposal, stage.Group) ||
        group->GetMemberSlots().size() != proposal.Reservation.Participants.size())
        return {};
    std::vector<std::uint64_t> members;
    for (auto const& member : proposal.Reservation.Participants)
    {
        auto* player = ObjectAccessor::FindConnectedPlayer(ObjectGuid(member.Guid));
        auto* ai = player ? sPlayerbotsMgr.GetLifecycleAI(player) : nullptr;
        if (!player || !ai || ai->GetMaster() || player->IsGameMaster() || ai->GetSupportState().IsPaused() ||
            ai->GetSupportState().ControlEpoch() != member.ControlEpoch || player->GetGroup() != group ||
            !SharedPveActorClaims()->Owns(stage.Owner, member.Guid) ||
            !ObserveGroupOperation(proposal, {{}, PveGroupOperationKind::ConfigureMember, member.Guid}, stage.Group))
            return {};
        members.push_back(member.Guid);
    }
    auto current = CapturePveNativeBindings(initial.Map, initial.Difficulty, proposal.LeaderGuid, members);
    if (!current || !stage.Accepts(*current))
        return {};
    // Never use exterior position or the pre-worldport spatial epoch for ongoing ownership.
    // The map and recovery stores independently validate fresh location and control observations.
    auto observed = proposal;
    observed.FormationBindings = {std::move(*current)};
    auto fingerprint = PveNativeBindingFingerprint(observed.FormationBindings);
    if (!fingerprint)
        return {};
    observed.Reservation.Event.Detail = std::move(*fingerprint);
    auto permit = ValidateFormationOwner(observed, stage.Group, run, now);
    auto roster = GroupRosterStore::Instance().Snapshot(stage.Group, std::max(now, MonotonicNow()));
    if (!permit || !permit->IsValid() || !roster || roster->Authority != stage.GroupAuthority ||
        !stage.ObserveProgress(observed.FormationBindings.front()))
        return {};
    return permit;
}

namespace
{
// Paired core: MiscHandler.cpp only invokes TeleportToEntryPoint for LFG groups. Normal raid entry
// does not set a return point. Use a real Hearthstone, following SpellHandler.cpp::HandleUseItemOpcode
// and GenericSpellActions.cpp's native item packet. Never use a cached BG/LFG entry point.
constexpr std::uint32_t HearthItem = PveRaidHearthstone;
constexpr std::uint32_t HearthSpell = 8690;

Player* RaidExitPlayer(PveRaidStage const& stage, PveActorIdentity const& actor)
{
    auto* player = ObjectAccessor::FindConnectedPlayer(ObjectGuid(actor.Guid));
    auto* group = FindGroup(stage.Group);
    auto* session = player ? player->GetSession() : nullptr;
    auto* ai = player ? sPlayerbotsMgr.GetLifecycleAI(player) : nullptr;
    if (!session || session->IsLoggingOut() || session->GetSessionOrigin() != SessionOrigin::Headless ||
        session->GetSessionEpoch() != actor.SessionEpoch || !ai || ai->GetInstanceEpoch() != actor.AiEpoch ||
        ai->GetMaster() || ai->GetSupportState().IsPaused() || !group || !group->isRaidGroup() || group->isLFGGroup() ||
        player->GetGroup() != group || group->isRollLootActive() || player->GetLootGUID() || !player->IsInWorld() ||
        player->IsBeingTeleported() || player->IsDuringRemoveFromWorld() || !player->IsAlive() ||
        player->IsInCombat() || player->GetVehicle() || player->GetTransport() || player->IsInFlight() ||
        player->GetCharmerGUID() || player->GetCharmGUID() || player->GetTradeData() || !stage.GroupAuthority ||
        !stage.GroupAuthority->load() || sToCloud9Sidecar->ClusterModeEnabled())
        return nullptr;
    return player;
}

std::optional<PveRaidHearth> InspectRaidHearthstone(Player* player, PveActorIdentity const& actor, bool casting);

std::optional<PveRaidHearth> HearthAtSource(PveRaidStage const& stage, PveActorIdentity const& actor)
{
    auto* player = RaidExitPlayer(stage, actor);
    if (!player || player->GetMapId() != stage.Arrival.Map ||
        player->GetInstanceId() != stage.Arrival.DestinationInstance || !player->IsStopped() || player->IsFalling() ||
        player->IsFlying() || player->IsMounted() || player->IsNonMeleeSpellCast(false) ||
        !player->SpellQueue.empty() || !CanPreservePveSavesOnFormation(actor.Guid))
        return std::nullopt;
    return InspectRaidHearthstone(player, actor, true);
}

std::optional<PveRaidHearth> InspectRaidHearthstone(Player* player, PveActorIdentity const& actor, bool casting)
{
    auto* home = sMapStore.LookupEntry(player->m_homebindMapId);
    auto* item = player->GetItemByEntry(HearthItem);
    auto const* spell = sSpellMgr->GetSpellInfo(HearthSpell);
    if (!home || home->Instanceable() ||
        !MapMgr::IsValidMapCoord(player->m_homebindMapId, player->m_homebindX, player->m_homebindY, player->m_homebindZ,
                                 0.0f) ||
        !item || !item->GetTemplate() || item->GetOwnerGUID() != player->GetGUID() ||
        !player->HasItemCount(HearthItem, 1, false) ||
        player->GetUseableItemByPos(item->GetBagSlot(), item->GetSlot()) != item ||
        player->CanUseItem(item) != EQUIP_ERR_OK || !spell ||
        (casting && (player->GetSpellHistory()->GetRemainingCooldown(spell, HearthItem) ||
                     !player->CanExecutePendingSpellCastRequest(spell, HearthItem))))
        return std::nullopt;
    bool usable = false;
    for (auto const& effect : item->GetTemplate()->Spells)
        if (effect.SpellTrigger == ITEM_SPELLTRIGGER_ON_USE && effect.SpellId > 0)
        {
            if (effect.SpellId != static_cast<std::int32_t>(HearthSpell) || usable)
                return std::nullopt;
            usable = true;
        }
    if (!usable)
        return std::nullopt;
    return PveRaidHearth{actor,
                         item->GetGUID().GetRawValue(),
                         player->m_homebindMapId,
                         {player->m_homebindX, player->m_homebindY, player->m_homebindZ}};
}

bool RaidOutside(PveRaidStage const& stage, PveRaidHearth const& exit, bool arrival)
{
    auto* player = RaidExitPlayer(stage, exit.Actor);
    if (!player || player->GetMapId() != exit.Map || player->GetInstanceId() || player->m_homebindMapId != exit.Map ||
        std::array{player->m_homebindX, player->m_homebindY, player->m_homebindZ} != exit.Home ||
        !CanPreservePveSavesOnFormation(exit.Actor.Guid))
        return false;
    if (!arrival)
        return true;
    auto* item = player->GetItemByEntry(HearthItem);
    auto const* spell = sSpellMgr->GetSpellInfo(HearthSpell);
    return item && item->GetGUID().GetRawValue() == exit.Item && spell &&
           player->GetSpellHistory()->GetRemainingCooldown(spell, HearthItem) &&
           player->GetExactDist(exit.Home[0], exit.Home[1], exit.Home[2]) <= 5.0f;
}
}  // namespace

std::optional<PveRaidReturn> PveNativeRunBridge::PlanRaidReturn(PveRunProposal const& proposal,
                                                                PveRaidStage const& stage, Milliseconds now)
{
    if (!proposal.Raid || proposal.Random || proposal.LeaderGuid != stage.Arrival.Leader || !now ||
        now > std::numeric_limits<Milliseconds>::max() - 600000)
        return std::nullopt;
    PveRaidReturn result;
    result.Deadline = now + 600000;
    // Keep the leader inside until all followers have returned. Require every item before starting.
    for (auto const& before : proposal.Actors)
    {
        auto exit = HearthAtSource(stage, before.Ticket.Actor);
        if (!exit)
            return std::nullopt;
        result.Order.push_back(*exit);
    }
    std::stable_partition(result.Order.begin(), result.Order.end(),
                          [&](auto const& exit) { return exit.Actor.Guid != proposal.LeaderGuid; });
    if (!result.Matches(stage, now))
        return std::nullopt;
    return result;
}

bool PveNativeRunBridge::DispatchRaidExit(PveRaidStage const& stage, PveRaidReturn& plan, Milliseconds lease)
{
    if (!plan.Matches(stage, MonotonicNow()) || plan.Confirmed >= plan.Order.size() || plan.Dispatched)
        return false;
    for (std::size_t i = 0; i < plan.Order.size(); ++i)
    {
        auto const& exit = plan.Order[i];
        if (i < plan.Confirmed ? !RaidOutside(stage, exit, false) : HearthAtSource(stage, exit.Actor) != exit)
            return false;
    }
    auto const& exit = plan.Order[plan.Confirmed];
    auto* player = RaidExitPlayer(stage, exit.Actor);
    auto* item = player ? player->GetItemByEntry(HearthItem) : nullptr;
    if (!item || item->GetGUID().GetRawValue() != exit.Item)
        return false;
    WorldPacket packet(CMSG_USE_ITEM);
    packet << item->GetBagSlot() << item->GetSlot() << std::uint8_t(1) << HearthSpell << item->GetGUID()
           << std::uint32_t(0) << std::uint8_t(0) << std::uint32_t(TARGET_FLAG_NONE);
    auto now = MonotonicNow();
    if (now >= lease || !plan.Consume(now))
        return false;
    player->GetSession()->HandleUseItemOpcode(packet);
    return true;  // A cast can fail or be interrupted. Never retry an entered call or infer arrival.
}

bool PveNativeRunBridge::ObserveRaidExit(PveRaidStage const& stage, PveRaidReturn const& plan)
{
    return plan.Matches(stage, MonotonicNow()) && plan.Dispatched && plan.Confirmed < plan.Order.size() &&
           RaidOutside(stage, plan.Order[plan.Confirmed], true);
}

std::optional<PveNativeGroupPersistenceSnapshot> PveNativeRunBridge::BeforeRaidCleanup(PveRaidStage const& stage,
                                                                                       PveRaidReturn const& plan,
                                                                                       PveOwnedRunFrame const& owner)
{
    if (!plan.Matches(stage, MonotonicNow()) || plan.Confirmed != plan.Order.size() || owner.Control != stage.Owner ||
        owner.Group != stage.Group || owner.GroupAuthority != stage.GroupAuthority ||
        owner.ProfileId != stage.Arrival.Map || owner.ProfileVersion != stage.ProfileVersion ||
        owner.Instance != stage.Arrival.DestinationInstance || owner.Difficulty != stage.Arrival.RequestedDifficulty ||
        owner.ReturnedActors.size() != plan.Order.size() || !MatchesPveNativeBindings(stage.Arrival))
        return std::nullopt;
    for (std::size_t i = 0; i < plan.Order.size(); ++i)
        if (owner.ReturnedActors[i] != plan.Order[i].Actor || !RaidOutside(stage, plan.Order[i], false))
            return std::nullopt;
    return Persistence().Before(owner, stage.Arrival.Leader, 0);
}

bool PveNativeRunBridge::CleanupRaid(PveRaidStage const& stage, PveRaidReturn const& plan,
                                     PveOwnedRunFrame const& owner, PveId const& operation)
{
    if (!operation.IsValid() || !BeforeRaidCleanup(stage, plan, owner))
        return false;
    auto* group = FindGroup(stage.Group);
    if (!group || !group->isRaidGroup() || group->isLFGGroup() || group->isRollLootActive())
        return false;
    // Paired Group::ForcedDisband resets temporary bindings. RaidOutside rejected all such saves.
    group->Disband();
    Persistence().Dispatched(stage.Owner, stage.Group, operation);
    return true;
}

bool HasPveRaidHearthstone(Player* player, PveActorIdentity const& actor)
{
    auto* session = player ? player->GetSession() : nullptr;
    auto* ai = player ? sPlayerbotsMgr.GetLifecycleAI(player) : nullptr;
    // The stone need not be off cooldown before entry. PlanRaidReturn separately proves castability.
    return session && ai && actor.IsValid() && !actor.Human && session->GetSessionOrigin() == SessionOrigin::Headless &&
           player->GetGUID().GetRawValue() == actor.Guid && session->GetSessionEpoch() == actor.SessionEpoch &&
           ai->GetInstanceEpoch() == actor.AiEpoch && !session->IsLoggingOut() && player->IsInWorld() &&
           !player->IsBeingTeleported() && !player->IsDuringRemoveFromWorld() &&
           InspectRaidHearthstone(player, actor, false).has_value();
}

PveNativeRunBridge::~PveNativeRunBridge() = default;

PveNativeCleanupPersistence& PveNativeRunBridge::Persistence()
{
    if (!_persistence)
        _persistence = std::make_unique<PveNativeCleanupPersistence>(
            sConfigMgr->GetOption<std::string>("CharacterDatabaseInfo", ""));
    return *_persistence;
}

void PveNativeRunBridge::Update(Milliseconds now)
{
    if (_persistence)
        _persistence->Update(now);
}

void PveNativeRunBridge::Retire(PveControlFence const& control)
{
    if (_persistence)
        _persistence->Retire(control);
}

void PveNativeRunBridge::StopPersistence()
{
    if (_persistence)
        _persistence->Stop();
}

PveRecoveryNativeProof PveNativeRunBridge::ObserveCleanupDatabaseAfter(PveStoredRun const& stopped,
                                                                       PveAuthorityWitness const& policy)
{
    return _persistence ? _persistence->After(stopped, policy) : PveRecoveryNativeProof{};
}
}  // namespace PlayerbotPve
