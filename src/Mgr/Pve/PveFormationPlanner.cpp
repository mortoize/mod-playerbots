/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveFormationPlanner.h"

#include <map>
#include <set>

#include "LFG.h"
#include "PveCombatStrategyConstraints.h"
#include "PveRoleEquipmentConstraints.h"
#include "PveRosterConstraints.h"

namespace PlayerbotPve
{
namespace
{
Readiness Observation(PveReadinessSnapshot const& actor, PveFormationRequest const& request, Milliseconds now)
{
    auto const& ticket = actor.Ticket;
    if (!ticket.Actor.IsValid() || ticket.Actor.Human || !actor.AiControlEpoch || !actor.AiSpatialEpoch ||
        actor.ControllerGuid || actor.GroupGuid || !actor.Alive || actor.Ghost || actor.InCombat || actor.OnTaxi ||
        actor.CharmerGuid || actor.VehicleGuid || actor.NativeBlocked || actor.Paused ||
        actor.CandidateRole == Role::Unknown || actor.TalentData != Readiness::Ready || !actor.ActiveTalentPoints ||
        !actor.Authority || !actor.Authority->load(std::memory_order_acquire) || !actor.ControlAuthority ||
        !actor.ControlAuthority->load(std::memory_order_acquire))
        return Readiness::NotReady;
    if (!ticket.Query.IsValid() || ticket.Query.ProfileId != request.ProfileId ||
        ticket.Query.ProfileVersion != request.ProfileVersion || !ticket.Generation || !ticket.Sequence ||
        !ticket.SampledAt || now < ticket.SampledAt || now - ticket.SampledAt > PveReadinessStore::MaximumAge)
        return Readiness::Unknown;
    auto behavior = EvaluatePveCombatStrategyConstraints(actor);
    return behavior == Readiness::Ready ? EvaluatePveRoleEquipmentConstraints(actor, actor.CandidateRole) : behavior;
}
}  // namespace

std::optional<PveFormationRequest> BuildPveRandomFormationRequest(PveRandomCategory category,
                                                                  std::vector<PveRandomMapReadiness> coverage)
{
    bool const normal = category.CategoryId == lfg::RANDOM_DUNGEON_NORMAL_WOTLK && category.Difficulty == 0;
    bool const heroic = category.CategoryId == lfg::RANDOM_DUNGEON_HEROIC_WOTLK && category.Difficulty == 1;
    constexpr std::size_t MaximumSlots = 64;
    if ((!normal && !heroic) || category.Slots.empty() || category.Slots.size() > MaximumSlots ||
        coverage.size() > MaximumSlots)
        return std::nullopt;
    std::map<std::uint32_t, std::uint32_t> maps;
    std::uint32_t previous = 0;
    Readiness content = Readiness::Ready;
    for (auto const& slot : category.Slots)
    {
        if (!slot.DungeonId || slot.DungeonId > 0x00ffffff || slot.DungeonId <= previous || !slot.MapId ||
            slot.Difficulty != category.Difficulty)
            return std::nullopt;
        previous = slot.DungeonId;
        auto [map, inserted] = maps.emplace(slot.MapId, slot.ProfileVersion);
        if (!inserted && map->second != slot.ProfileVersion)
            return std::nullopt;
        if (!slot.ProfileVersion || slot.Content == Readiness::NotReady)
            content = Readiness::NotReady;
        else if (content == Readiness::Ready && slot.Content != Readiness::Ready)
            content = Readiness::Unknown;
    }
    if (coverage.empty())
        for (auto const& [map, version] : maps)
            coverage.push_back({map, version, category.Difficulty, Readiness::Unknown});
    else
    {
        std::set<std::uint32_t> observed;
        for (auto const& plan : coverage)
        {
            auto map = maps.find(plan.MapId);
            if (map == maps.end() || plan.ProfileVersion != map->second || plan.Difficulty != category.Difficulty ||
                !observed.insert(plan.MapId).second)
                return std::nullopt;
        }
    }
    PveFormationRequest request;
    request.ProfileId = category.CategoryId;
    request.ProfileVersion = 1;  // Version of this random-activity request, separate from destination profiles.
    request.Profile = normal ? "random-normal-wotlk" : "random-heroic-wotlk";
    request.Difficulty = category.Difficulty;
    request.Content = content;
    for (std::uint16_t slot = 1; slot <= 5; ++slot)
        request.Roles.push_back({slot, slot == 1 ? Role::Tank : slot == 2 ? Role::Healer : Role::Damage, {}, 0});
    request.Random = PveRdfPlan{std::move(category), std::move(coverage)};
    return request;
}

Readiness EvaluatePveRandomCohortSource(PveRdfPlan const& plan, std::span<PveReadinessSnapshot const> actors,
                                        std::span<PveLeaseParticipant const> participants, std::uint32_t profileVersion,
                                        Milliseconds now)
{
    if (!now || !profileVersion || actors.size() != 5 || participants.size() != 5 || plan.Cohort.size() != 5)
        return Readiness::Unknown;
    auto coverage = EvaluatePveRandomCoverage(plan.Category, plan.Coverage);
    if (coverage != Readiness::Ready)
        return coverage;
    std::set<std::uint64_t> sources, members;
    std::size_t tanks = 0, healers = 0;
    for (auto const& source : plan.Cohort)
    {
        auto const& ticket = source.Ticket;
        if (!ticket.Actor.IsValid() || ticket.Actor.Human || !ticket.Query.IsValid() ||
            ticket.Query.ProfileId != plan.Category.CategoryId || ticket.Query.ProfileVersion != profileVersion ||
            !ticket.Generation || !ticket.Sequence || !ticket.SampledAt || now < ticket.SampledAt ||
            now - ticket.SampledAt > PveReadinessStore::MaximumAge || !source.ControlEpoch || !source.SpatialEpoch ||
            !source.Authority || !source.ControlAuthority || !sources.insert(ticket.Actor.Guid).second)
            return Readiness::Unknown;
        if (!source.Authority->load(std::memory_order_acquire) ||
            !source.ControlAuthority->load(std::memory_order_acquire))
            return Readiness::NotReady;
    }
    for (auto const& member : participants)
    {
        if (!members.insert(member.Guid).second || member.Subgroup)
            return Readiness::NotReady;
        auto source = std::find_if(plan.Cohort.begin(), plan.Cohort.end(),
                                   [&](auto const& value) { return value.Ticket.Actor.Guid == member.Guid; });
        auto actor = std::find_if(actors.begin(), actors.end(),
                                  [&](auto const& value) { return value.Ticket.Actor.Guid == member.Guid; });
        if (source == plan.Cohort.end() || actor == actors.end())
            return Readiness::NotReady;
        auto role = member.Role == PveMemberRole::Tank     ? Role::Tank
                    : member.Role == PveMemberRole::Healer ? Role::Healer
                    : member.Role == PveMemberRole::Damage ? Role::Damage
                                                           : Role::Unknown;
        tanks += role == Role::Tank;
        healers += role == Role::Healer;
        auto const& ticket = actor->Ticket;
        auto const& expected = source->Ticket;
        if (role == Role::Unknown || role != source->AssignedRole || role != actor->CandidateRole ||
            ticket.Actor != expected.Actor || ticket.Query != expected.Query ||
            ticket.Generation != expected.Generation || ticket.Sequence != expected.Sequence ||
            ticket.SampledAt != expected.SampledAt || actor->AiControlEpoch != source->ControlEpoch ||
            actor->AiSpatialEpoch != source->SpatialEpoch || actor->ActiveSpec != source->ActiveSpec ||
            actor->Authority != source->Authority || actor->ControlAuthority != source->ControlAuthority ||
            member.SessionEpoch != ticket.Actor.SessionEpoch || member.AiEpoch != ticket.Actor.AiEpoch ||
            member.ControlEpoch != source->ControlEpoch)
            return Readiness::NotReady;
    }
    return ValidPveBaseRoleCounts(false, participants.size(), tanks, healers) ? Readiness::Ready : Readiness::NotReady;
}

PveFormationDecision PlanPveFormation(PveFormationRequest const& request,
                                      std::span<PveFormationCandidate const> candidates, Milliseconds now)
{
    auto deny = [](Readiness state, SupportReason reason)
    { return PveFormationDecision{{state, reason, {}}, std::nullopt}; };
    auto count = request.Roles.size();
    if (!now || !request.ProfileId || !request.ProfileVersion || request.Profile.empty() ||
        request.Profile.size() > 64 || candidates.size() > 128 ||
        !ValidPveRunDifficulty(request.Raid, count, request.Difficulty) ||
        (request.Random ? request.Raid || request.Map || request.Random->Category.CategoryId != request.ProfileId ||
                              request.Random->Category.Difficulty != request.Difficulty
                        : !request.Map || request.Map != request.ProfileId))
        return deny(Readiness::NotReady, SupportReason::InvalidIdentity);
    if (request.Content != Readiness::Ready)
        return deny(request.Content, SupportReason::UnknownState);
    if (request.Random)
    {
        auto coverage = EvaluatePveRandomCoverage(request.Random->Category, request.Random->Coverage);
        if (coverage != Readiness::Ready)
            return deny(coverage, SupportReason::UnknownState);
    }
    std::size_t tanks = 0;
    std::size_t healers = 0;
    std::array<std::size_t, 5> subgroups{};
    for (auto const& role : request.Roles)
    {
        tanks += role.AssignedRole == Role::Tank;
        healers += role.AssignedRole == Role::Healer;
        if ((role.AssignedRole != Role::Tank && role.AssignedRole != Role::Healer &&
             role.AssignedRole != Role::Damage) ||
            role.Required.size() > 64 ||
            (role.Subgroup && (*role.Subgroup >= (request.Raid ? 5 : 1) || ++subgroups[*role.Subgroup] > 5)))
            return deny(Readiness::NotReady, SupportReason::NoCapacity);
    }
    if (!ValidPveBaseRoleCounts(request.Raid, count, tanks, healers))
        return deny(Readiness::NotReady, SupportReason::NoCapacity);
    std::vector<RosterCandidate> roster;
    std::set<std::uint64_t> identities;
    for (auto const& candidate : candidates)
    {
        auto const& actor = candidate.Actor;
        if (!actor.Ticket.Actor.Guid || !identities.insert(actor.Ticket.Actor.Guid).second ||
            actor.Spells.size() > 128 || actor.Talents.size() > 128 || actor.Items.size() > 32 ||
            (actor.Content && actor.Content->Values.size() > 128))
            return deny(Readiness::NotReady, SupportReason::InvalidIdentity);
        RosterCandidate member;
        member.Guid = actor.Ticket.Actor.Guid;
        member.Observation = Observation(actor, request, now);
        RoleLoadout loadout;
        loadout.Id = actor.ActiveSpec;
        loadout.AssignedRole = actor.CandidateRole;
        loadout.Gear = candidate.Capacity;
        for (auto const& spell : actor.Spells)
            if (spell.Knowledge == Readiness::Ready && spell.LearnedSpell)
            {
                if (spell.Family != AbilityFamily::Unknown)
                    loadout.Capabilities.insert(
                        {CapabilityKind::SupportAbility, static_cast<std::uint32_t>(spell.Family)});
                else if (spell.RequestedSpell)
                    loadout.Capabilities.insert({CapabilityKind::KnownSpell, spell.RequestedSpell});
            }
        member.Loadouts.push_back(std::move(loadout));
        roster.push_back(std::move(member));
    }
    // Formation assigns new subgroups; it must not pretend ungrouped actors already belong to them.
    auto composition = PlanRoles(std::move(roster), request.Roles, false, false, false);
    if (composition.State != Readiness::Ready)
        return {std::move(composition), std::nullopt};
    PveRunProposal proposal;
    proposal.ProfileId = request.ProfileId;
    proposal.Reservation.Run.Profile = request.Profile;
    proposal.Reservation.Run.ProfileVersion = request.ProfileVersion;
    proposal.Reservation.Run.Map = request.Map;
    proposal.Reservation.Run.Difficulty = request.Difficulty;
    proposal.Raid = request.Raid;
    proposal.Roles = request.Roles;
    proposal.Random = request.Random;
    proposal.Composition = composition;
    for (auto const& assignment : composition.Assignments)
    {
        auto candidate = std::find_if(candidates.begin(), candidates.end(), [&](auto const& value)
                                      { return value.Actor.Ticket.Actor.Guid == assignment.Guid; });
        auto requirement = std::find_if(request.Roles.begin(), request.Roles.end(),
                                        [&](auto const& role) { return role.Slot == assignment.Slot; });
        if (candidate == candidates.end() || requirement == request.Roles.end() || assignment.NeedsActivation)
            return deny(Readiness::Unknown, SupportReason::UnknownState);
        std::uint8_t subgroup = 0;
        if (requirement->Subgroup)
            subgroup = *requirement->Subgroup;
        else
        {
            auto available = std::find_if(subgroups.begin(), subgroups.end(), [](auto used) { return used < 5; });
            if (available == subgroups.end())
                return deny(Readiness::NotReady, SupportReason::NoCapacity);
            subgroup = static_cast<std::uint8_t>(std::distance(subgroups.begin(), available));
            ++subgroups[subgroup];
        }
        auto const& actor = candidate->Actor;
        PveLeaseParticipant member;
        member.Guid = actor.Ticket.Actor.Guid;
        member.SessionEpoch = actor.Ticket.Actor.SessionEpoch;
        member.AiEpoch = actor.Ticket.Actor.AiEpoch;
        member.ControlEpoch = actor.AiControlEpoch;
        member.Subgroup = subgroup;
        member.Role = assignment.AssignedRole == Role::Tank     ? PveMemberRole::Tank
                      : assignment.AssignedRole == Role::Healer ? PveMemberRole::Healer
                                                                : PveMemberRole::Damage;
        proposal.Reservation.Participants.push_back(member);
        proposal.Actors.push_back(actor);
        if (assignment.AssignedRole == Role::Tank && (!proposal.LeaderGuid || member.Guid < proposal.LeaderGuid))
            proposal.LeaderGuid = member.Guid;
    }
    if (proposal.Random)
    {
        auto source = EvaluatePveRandomCohortSource(*proposal.Random, proposal.Actors,
                                                    proposal.Reservation.Participants, request.ProfileVersion, now);
        if (source != Readiness::Ready)
            return deny(source, SupportReason::UnknownState);
    }
    return {std::move(composition), std::move(proposal)};
}
}  // namespace PlayerbotPve
