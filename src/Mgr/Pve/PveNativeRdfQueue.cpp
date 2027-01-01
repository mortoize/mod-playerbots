/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <set>
#include <tuple>

#include "Group.h"
#include "LFGMgr.h"
#include "LFGPackets.h"
#include "Log.h"
#include "ObjectAccessor.h"
#include "Opcodes.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotMgr.h"
#include "PveLfgProposal.h"
#include "PveNativeAdmission.h"
#include "PveNativeLfgState.h"
#include "PveNativeRunBridge.h"
#include "PveReadinessRuntime.h"
#include "Strategy.h"
#include "WorldPacket.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
std::uint8_t NativeRole(PveMemberRole role)
{
    switch (role)
    {
        case PveMemberRole::Tank:
            return lfg::PLAYER_ROLE_TANK;
        case PveMemberRole::Healer:
            return lfg::PLAYER_ROLE_HEALER;
        case PveMemberRole::Damage:
            return lfg::PLAYER_ROLE_DAMAGE;
        default:
            return lfg::PLAYER_ROLE_NONE;
    }
}

PveActorIdentity Actor(PveLeaseParticipant const& member)
{
    return {member.Guid, member.SessionEpoch, member.AiEpoch, false};
}

bool ExactRoleSource(PveRunProposal const& proposal, PveLfgRoleReceipt const& source, std::uint64_t group)
{
    if (source.GroupGuid != group || source.LeaderGuid != proposal.LeaderGuid || source.Members.size() != 5)
        return false;
    return std::all_of(source.Members.begin(), source.Members.end(),
                       [&](auto const& row)
                       {
                           return std::any_of(proposal.Reservation.Participants.begin(),
                                              proposal.Reservation.Participants.end(),
                                              [&](auto const& member) { return member.Guid == row.Guid; });
                       });
}

struct NativeSlotPreflight
{
    std::set<std::uint32_t> Maps;
    std::vector<std::pair<PveActorIdentity, std::uint8_t>> Actors;
    std::vector<std::tuple<std::uint64_t, std::uint32_t, std::uint32_t>> Exclusions;
    bool operator==(NativeSlotPreflight const&) const = default;
};

// LFGMgr::GetCompatibleDungeons removes a slot if any member has a native access lock.
// Never infer exclusion from RAID_LOCKED (CONFIG_LFG_ALLOW_COMPLETED), a missing row or an unknown reason.
// This never edits the conservative category or its required content/role coverage.
std::optional<NativeSlotPreflight> CaptureNativeSlotPreflight(PveRunProposal const& proposal)
{
    if (!proposal.Random || proposal.Reservation.Participants.size() != 5 || proposal.Random->Category.Slots.empty() ||
        proposal.Random->Category.Slots.size() > 64)
        return std::nullopt;
    NativeSlotPreflight result;
    for (auto const& member : proposal.Reservation.Participants)
    {
        auto* player = ObjectAccessor::FindConnectedPlayer(ObjectGuid(member.Guid));
        auto* ai = player ? sPlayerbotsMgr.GetLifecycleAI(player) : nullptr;
        if (!player || CapturePveActor(player, ai) != Actor(member))
            return std::nullopt;
        result.Actors.emplace_back(Actor(member), player->GetLevel());
    }
    for (auto const& slot : proposal.Random->Category.Slots)
    {
        auto const* native = sLFGMgr->GetLFGDungeon(slot.DungeonId);
        if (!native || native->map != slot.MapId || native->difficulty != slot.Difficulty)
            return std::nullopt;
        bool excluded = false;
        for (auto const& member : proposal.Reservation.Participants)
        {
            auto const& locks = sLFGMgr->GetLockedDungeons(ObjectGuid(member.Guid));
            auto lock = locks.find(native->Entry());
            if (lock != locks.end() && (lock->second == lfg::LFG_LOCKSTATUS_TOO_LOW_LEVEL ||
                                        lock->second == lfg::LFG_LOCKSTATUS_TOO_HIGH_LEVEL ||
                                        lock->second == lfg::LFG_LOCKSTATUS_QUEST_NOT_COMPLETED ||
                                        lock->second == lfg::LFG_LOCKSTATUS_MISSING_ITEM ||
                                        lock->second == lfg::LFG_LOCKSTATUS_TOO_LOW_GEAR_SCORE))
            {
                result.Exclusions.emplace_back(member.Guid, slot.DungeonId, lock->second);
                excluded = true;
            }
        }
        if (!excluded)
            result.Maps.insert(slot.MapId);
    }
    return result;
}

bool QueueObserved(PveRunProposal const& proposal, std::uint64_t group)
{
    if (!proposal.Random)
        return false;
    for (auto const& member : proposal.Reservation.Participants)
    {
        auto actor = Actor(member);
        auto current = CapturePveNativeLfgState(actor);
        PveNativeLfgQueueExpectation expected{actor, group, proposal.Random->Category.CategoryId,
                                              proposal.Random->Category.Difficulty, NativeRole(member.Role)};
        if (!current || !MatchesPveNativeLfgQueue(*current, expected, MonotonicNow()))
            return false;
    }
    return true;
}

// A previously observed owned queue can advance to an actual proposal while its DB ACK is in flight.
// This does not grant proposal-accept authority or infer a resolved destination.
bool SamePremadeProposal(PveRunProposal const& proposal, std::uint64_t group, Milliseconds now)
{
    std::uint32_t id = 0;
    for (auto const& member : proposal.Reservation.Participants)
    {
        auto current = CapturePveNativeLfgState(Actor(member));
        auto source = ReadLatestPveLfgProposal(Actor(member), now);
        if (!current || current->PlayerState != lfg::LFG_STATE_PROPOSAL ||
            current->GroupState != lfg::LFG_STATE_PROPOSAL || !source || source->GroupGuid != group ||
            source->SameGroupMembers != 5 || (id && id != source->Id) ||
            (source->Role & ~lfg::PLAYER_ROLE_LEADER) != NativeRole(member.Role))
            return false;
        id = source->Id;
    }
    return id != 0;
}
}  // namespace

std::optional<PveRdfOperation> PveNativeRunBridge::PlanRdfOperation(PveRunProposal const& proposal, std::uint64_t group,
                                                                    bool joined, bool queueObserved, std::uint64_t now)
{
    if (!proposal.Random || proposal.Raid || !group || !now || proposal.Reservation.Participants.size() != 5 ||
        !ValidPveFormationBaseline(proposal))
        return std::nullopt;
    PveRdfOperation operation;
    operation.Actor = proposal.LeaderGuid;
    operation.PlannedAt = now;
    auto leader = std::find_if(proposal.Reservation.Participants.begin(), proposal.Reservation.Participants.end(),
                               [&](auto const& member) { return member.Guid == proposal.LeaderGuid; });
    if (leader == proposal.Reservation.Participants.end())
        return std::nullopt;
    operation.Role = NativeRole(leader->Role);
    if (!joined)
    {
        auto current = CapturePveNativeLfgState(Actor(*leader));
        if (!current || current->PlayerState != lfg::LFG_STATE_NONE || current->GroupState != lfg::LFG_STATE_NONE)
            return std::nullopt;
        auto previous = ReadPveLfgRoleCheck(Actor(*leader), now);
        operation.PreviousRoleNonce = previous ? previous->Nonce : 0;
        return operation;
    }
    bool currentQueue = QueueObserved(proposal, group);
    if (currentQueue || (queueObserved && SamePremadeProposal(proposal, group, now)))
    {
        operation.Kind = PveRdfOperationKind::ConfirmQueue;
        operation.QueuePreviouslyObserved = queueObserved || currentQueue;
        return operation;
    }
    for (auto const& member : proposal.Reservation.Participants)
    {
        auto source = ReadPveLfgRoleCheck(Actor(member), now);
        auto role = NativeRole(member.Role);
        if (!source || !ExactRoleSource(proposal, *source, group) || source->State != lfg::LFG_ROLECHECK_INITIALITING ||
            (source->Ready && (source->Role & ~lfg::PLAYER_ROLE_LEADER) == role))
            continue;
        operation.Kind = PveRdfOperationKind::AnswerRole;
        operation.Actor = member.Guid;
        operation.Role = role;
        operation.RoleSource = std::move(source);
        return operation;
    }
    return std::nullopt;
}

PveRdfNativeResult PveNativeRunBridge::ApplyRdfOperation(PveRunProposal const& proposal,
                                                         PveRdfOperation const& operation, std::uint64_t group,
                                                         PveAuthorityWitness const& run, std::uint64_t now)
{
    if (!operation.Id.IsValid() || !operation.PlannedAt || now < operation.PlannedAt)
        return {};
    if (now - operation.PlannedAt > PveReadinessStore::MaximumAge)
    {
        // The controller dispatches each durable intent at most once. A slow intent write
        // requires a new native observation, never a retry of an attempted join.
        if (operation.Kind == PveRdfOperationKind::JoinQueue)
        {
            auto fresh = PlanRdfOperation(proposal, group, false, false, now);
            if (!fresh || fresh->Kind != operation.Kind || fresh->Actor != operation.Actor ||
                fresh->Role != operation.Role || fresh->PreviousRoleNonce != operation.PreviousRoleNonce ||
                operation.QueuePreviouslyObserved || operation.RoleSource || operation.ProposalSource ||
                !operation.CommittedAnswers.empty())
                return {};
            // ValidateRdf below requires all five actors and their group to still be idle.
        }
        else
        {
            if (operation.Kind != PveRdfOperationKind::AnswerProposal || !operation.ProposalSource ||
                operation.ProposalSource->ReceivedAt > operation.PlannedAt)
                return {};
            auto fresh = PlanRdfProposal(proposal, group, operation.CommittedAnswers, now);
            if (!fresh || fresh->Kind != operation.Kind || fresh->Actor != operation.Actor ||
                fresh->Role != operation.Role || fresh->ProposalSource != operation.ProposalSource ||
                fresh->CommittedAnswers != operation.CommittedAnswers)
                return {};
        }
        // Preserve the durable operation ID. The normal permit, readiness, ownership,
        // exact source and acknowledgement checks below are still mandatory.
    }
    auto permit = ValidateRdf(proposal, group, run, now, operation.Kind != PveRdfOperationKind::JoinQueue);
    if (!permit || !permit->IsValid())
        return {};
    auto const& claims = SharedPveActorClaims();
    for (auto const& participant : proposal.Reservation.Participants)
        if (!claims->Owns(proposal.Reservation.Run.Control, participant.Guid))
            return {};
    auto member = std::find_if(proposal.Reservation.Participants.begin(), proposal.Reservation.Participants.end(),
                               [&](auto const& value) { return value.Guid == operation.Actor; });
    if (member == proposal.Reservation.Participants.end() || operation.Role != NativeRole(member->Role))
        return {};
    auto* player = ObjectAccessor::FindConnectedPlayer(ObjectGuid(operation.Actor));
    auto* ai = player ? sPlayerbotsMgr.GetLifecycleAI(player) : nullptr;
    if (!player || !ai || !player->GetSession())
        return {};
    auto actual = SelectPveCombatRole(ai->ContainsStrategy(STRATEGY_TYPE_TANK, BOT_STATE_COMBAT),
                                      ai->ContainsStrategy(STRATEGY_TYPE_HEAL, BOT_STATE_COMBAT),
                                      ai->ContainsStrategy(STRATEGY_TYPE_DPS, BOT_STATE_COMBAT));
    auto expected = member->Role == PveMemberRole::Tank     ? Role::Tank
                    : member->Role == PveMemberRole::Healer ? Role::Healer
                                                            : Role::Damage;
    if (actual != expected)
        return {};
    if (operation.Kind == PveRdfOperationKind::AnswerProposal)
        return ApplyRdfProposalOperation(proposal, operation, group, run, now);
    if (operation.Kind == PveRdfOperationKind::ConfirmQueue)
    {
        bool queued = QueueObserved(proposal, group);
        return {queued || (operation.QueuePreviouslyObserved && SamePremadeProposal(proposal, group, now)), queued};
    }
    if (operation.Kind == PveRdfOperationKind::JoinQueue)
    {
        if (operation.Actor != proposal.LeaderGuid)
            return {};
        // Native lock data is GUID-keyed and normally refreshed at login/periodically. Recompute it for
        // the exact current sessions/gear before this intent's join; never inherit a prior session's cache.
        for (auto const& participant : proposal.Reservation.Participants)
        {
            permit = ValidateRdf(proposal, group, run, MonotonicNow(), false);
            if (!permit || !permit->IsValid())
                return {};
            auto* current = ObjectAccessor::FindConnectedPlayer(ObjectGuid(participant.Guid));
            if (!current || !current->GetGroup())
                return {};
            sLFGMgr->InitializeLockedDungeons(current, current->GetGroup());
        }
        auto slots = CaptureNativeSlotPreflight(proposal);
        if (!slots || slots->Maps.empty())
            return {};
        // Preflight every potentially selectable target, while preserving the original category,
        // full content coverage and all binding/progress fences in ValidateRdf.
        std::size_t preflighted = 0;
        for (auto const& binding : proposal.FormationBindings)
            if (slots->Maps.contains(binding.Map))
            {
                ++preflighted;
                auto const admission = CheckPveNativeAdmission(binding, group);
                if (admission.State != Readiness::Ready)
                {
                    LOG_WARN("playerbots", "PvE RDF preflight group={} map={} difficulty={} checked={} reason={}",
                             group, binding.Map, static_cast<unsigned>(binding.RequestedDifficulty),
                             admission.Members.size(), admission.Members.empty() ? -1 : admission.Members.back().NativeReason);
                    return {};
                }
            }
        auto currentSlots = CaptureNativeSlotPreflight(proposal);
        if (preflighted != slots->Maps.size() || !currentSlots || *currentSlots != *slots)
            return {};
        permit = ValidateRdf(proposal, group, run, MonotonicNow(), false);
        if (!permit || !permit->IsValid())
            return {};
        player = ObjectAccessor::FindConnectedPlayer(ObjectGuid(operation.Actor));
        if (!player || !player->GetSession())
            return {};
        WorldPackets::LFG::LFGJoin packet{WorldPacket(CMSG_LFG_JOIN)};
        packet.Roles = operation.Role;
        packet.Slots.push_back(proposal.Random->Category.CategoryId);
        player->GetSession()->HandleLfgJoinOpcode(packet);
        auto source = ReadPveLfgRoleCheck(Actor(*member), MonotonicNow());
        bool observed = source && source->Nonce != operation.PreviousRoleNonce &&
                        source->BegunAt >= operation.PlannedAt && ExactRoleSource(proposal, *source, group) &&
                        source->State == lfg::LFG_ROLECHECK_INITIALITING;
        return {observed, QueueObserved(proposal, group)};
    }
    if (operation.Kind != PveRdfOperationKind::AnswerRole || !operation.RoleSource ||
        operation.RoleSource->Actor != Actor(*member) || !ExactRoleSource(proposal, *operation.RoleSource, group) ||
        !IsCurrentPveLfgRoleCheck(*operation.RoleSource, now))
        return {};
    auto const& source = *operation.RoleSource;
    auto current = CapturePveNativeLfgState(Actor(*member));
    if (!current || current->PlayerState != lfg::LFG_STATE_ROLECHECK || current->ControlEpoch != source.ControlEpoch ||
        current->SpatialEpoch != source.SpatialEpoch || current->RosterRevision != source.RosterRevision ||
        current->GroupGuid != source.GroupGuid)
        return {};
    WorldPacket packet(CMSG_LFG_SET_ROLES);
    packet << operation.Role;
    player->GetSession()->HandleLfgSetRolesOpcode(packet);
    auto after = MonotonicNow();
    return {ObservePveLfgRoleAnswer(source, operation.Role, after), QueueObserved(proposal, group)};
}
}  // namespace PlayerbotPve
