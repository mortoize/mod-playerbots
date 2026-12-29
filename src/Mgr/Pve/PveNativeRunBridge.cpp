/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveNativeRunBridge.h"

#include <limits>

#include "Config.h"
#include "DatabaseEnv.h"
#include "Group.h"
#include "GroupMgr.h"
#include "GroupRosterRuntime.h"
#include "GroupRosterStore.h"
#include "LFGMgr.h"
#include "MotionMaster.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotAccess.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "PveNativeAdmission.h"
#include "PveNativeBindings.h"
#include "PveNativeCleanupPersistence.h"
#include "PveNativeLfgState.h"
#include "PveRunRecovery.h"
#include "RandomPlayerbotMgr.h"
#include "Strategy.h"
#include "World.h"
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

    return admission == Readiness::Ready;
}

std::optional<std::uint64_t> PveNativeRunBridge::CreateGroup(PveRunProposal const& proposal)
{
    Player* leader = ObjectAccessor::FindConnectedPlayer(ObjectGuid(proposal.LeaderGuid));
    if (!leader || leader->GetGroup() || leader->GetGroupInvite() || !CharacterDatabase.GetConnectionInfo())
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
    if (operation.Kind == PveGroupOperationKind::CreateGroup)
    {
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
            !group->AddMember(player, NativeRole(member->Role)))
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
