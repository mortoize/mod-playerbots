/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <algorithm>
#include <map>
#include <set>

#include "LFG.h"
#include "PveCandidateDiscovery.h"
#include "PveLfgCategory.h"
#include "PveResourceTargets.h"
#include "SharedDefines.h"

namespace PlayerbotPve
{
namespace
{
Readiness RequireBoth(Readiness a, Readiness b)
{
    if (a == Readiness::NotReady || b == Readiness::NotReady)
        return Readiness::NotReady;
    return a == Readiness::Ready && b == Readiness::Ready ? Readiness::Ready : Readiness::Unknown;
}

Readiness ResourceFloor(std::uint32_t current, std::uint32_t maximum, std::uint8_t percent)
{
    if (!maximum)
        return Readiness::Unknown;
    return current <= maximum &&
                   static_cast<std::uint64_t>(current) * 100 >= static_cast<std::uint64_t>(maximum) * percent
               ? Readiness::Ready
               : Readiness::NotReady;
}
}  // namespace

Readiness EvaluatePveRandomPrerequisites(PveReadinessSnapshot const& actor)
{
    auto role = actor.CandidateRole;
    auto cls = actor.Class;
    if ((role == Role::Tank && cls != CLASS_WARRIOR && cls != CLASS_PALADIN && cls != CLASS_DRUID &&
         cls != CLASS_DEATH_KNIGHT) ||
        (role == Role::Healer && cls != CLASS_PALADIN && cls != CLASS_PRIEST && cls != CLASS_SHAMAN &&
         cls != CLASS_DRUID))
        return Readiness::NotReady;
    // Match the owner-map preparation requirements before a group is formed.
    auto state = EvaluatePveRoleEquipmentConstraints(actor, role);
    constexpr std::array required{0, 1, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
    for (auto index : required)
        if (!actor.Equipment[index].Guid || !actor.Equipment[index].Entry)
            return Readiness::NotReady;
    state = RequireBoth(
        state, ResourceFloor(actor.Health, actor.MaximumHealth,
                             role == Role::Damage ? DefaultDamageHealthPercent : DefaultTankHealerHealthPercent));
    bool manaDamage = role == Role::Damage &&
                      (cls == CLASS_PALADIN || cls == CLASS_HUNTER || cls == CLASS_PRIEST || cls == CLASS_SHAMAN ||
                       cls == CLASS_MAGE || cls == CLASS_WARLOCK || cls == CLASS_DRUID);
    if (role == Role::Healer || manaDamage)
    {
        if (actor.PendingCastMana && *actor.PendingCastMana > actor.Mana)
            return Readiness::NotReady;
        auto freeMana = actor.Mana - actor.PendingCastMana.value_or(0);
        state = RequireBoth(state, ResourceFloor(freeMana, actor.MaximumMana,
                                                 manaDamage ? DefaultManaDamagePercent : DefaultHealerManaPercent));
        if (!actor.PendingCastMana)
            state = RequireBoth(state, Readiness::Unknown);
    }
    return state;
}

std::optional<PveFormationRequest> AssessPveRandomFormation(PveRandomCategory const& category,
                                                            std::span<PveFormationCandidate> selected,
                                                            std::span<PveRandomLevelWindow const> windows,
                                                            PveRandomAccessProbe const& access, Milliseconds now,
                                                            PveRandomSlotEvaluator evaluate)
{
    if (selected.size() != 5 || !now || !access || category.Slots.size() > 64 ||
        windows.size() != category.Slots.size())
        return std::nullopt;
    auto request = BuildPveRandomFormationRequest(category);
    if (!request || request->Content != Readiness::Ready)
        return std::nullopt;
    auto& plan = *request->Random;
    std::set<std::uint64_t> seen;
    std::array<Readiness, 5> preparation;
    for (std::size_t i = 0; i < selected.size(); ++i)
    {
        auto const& actor = selected[i].Actor;
        auto const& ticket = actor.Ticket;
        if (actor.CandidateRole != request->Roles[i].AssignedRole || !ticket.Actor.IsValid() || ticket.Actor.Human ||
            !seen.insert(ticket.Actor.Guid).second || !ticket.Query.IsValid() ||
            ticket.Query.ProfileId != category.CategoryId || ticket.Query.ProfileVersion != request->ProfileVersion ||
            !ticket.Generation || !ticket.Sequence || !ticket.SampledAt || now < ticket.SampledAt ||
            now - ticket.SampledAt > PveReadinessStore::MaximumAge || !actor.AiControlEpoch || !actor.AiSpatialEpoch ||
            !actor.Authority || !actor.ControlAuthority || !actor.Authority->load(std::memory_order_acquire) ||
            !actor.ControlAuthority->load(std::memory_order_acquire) ||
            actor.FormationAvailability != Readiness::Ready || selected[i].Capacity == Readiness::NotReady)
            return std::nullopt;
        preparation[i] = EvaluatePveRandomPrerequisites(actor);
        plan.Cohort.push_back({ticket, actor.CandidateRole, actor.AiControlEpoch, actor.AiSpatialEpoch,
                               actor.ActiveSpec, actor.Authority, actor.ControlAuthority});
    }

    auto capacity = preparation;
    std::set<std::uint32_t> visited;
    bool commonAccess = false;
    for (std::size_t index = 0; index < windows.size(); ++index)
    {
        auto const& slot = category.Slots[index];
        auto const& window = windows[index];
        if (window.DungeonId != slot.DungeonId || window.Minimum > window.Maximum || window.Maximum > 255)
            return std::nullopt;
        if (!commonAccess && window.Enabled)
            commonAccess = std::all_of(selected.begin(), selected.end(),
                                       [&](auto const& candidate)
                                       {
                                           auto const& applicant = candidate.Applicant;
                                           return applicant && applicant->Actor == candidate.Actor.Ticket.Actor &&
                                                  candidate.Actor.Level >= window.Minimum &&
                                                  candidate.Actor.Level <= window.Maximum &&
                                                  applicant->AverageItemLevel >= window.MinimumItemLevel &&
                                                  access(slot, candidate) == Readiness::Ready;
                                       });

        // A lock on one destination does not remove its profile from the coverage contract.
        auto assessment = evaluate ? evaluate(slot, selected) : PveRandomSlotAssessment{};
        auto state = assessment.Mechanics;
        for (std::size_t i = 0; i < selected.size(); ++i)
        {
            auto member = RequireBoth(preparation[i], assessment.Capacity[i]);
            capacity[i] = RequireBoth(capacity[i], member);
            state = RequireBoth(state, member);
        }
        auto map = std::find_if(plan.Coverage.begin(), plan.Coverage.end(),
                                [&](auto const& value) { return value.MapId == slot.MapId; });
        if (map == plan.Coverage.end())
            return std::nullopt;
        // Several native dungeon IDs may resolve to the same map. None may erase another failure.
        map->Cohort = visited.insert(slot.MapId).second ? state : RequireBoth(map->Cohort, state);
    }
    if (!commonAccess)
        return std::nullopt;
    for (std::size_t i = 0; i < selected.size(); ++i)
        selected[i].Capacity = capacity[i];
    return request;
}

Readiness EvaluatePveRandomCoverage(PveRandomCategory const& category, std::span<PveRandomMapReadiness const> cohort)
{
    constexpr std::size_t maximumSlots = 64;
    if (!((category.CategoryId == lfg::RANDOM_DUNGEON_NORMAL_WOTLK && category.Difficulty == 0) ||
          (category.CategoryId == lfg::RANDOM_DUNGEON_HEROIC_WOTLK && category.Difficulty == 1)) ||
        category.Slots.empty() || category.Slots.size() > maximumSlots || cohort.size() > maximumSlots)
        return Readiness::Unknown;
    std::set<std::uint32_t> slots;
    std::map<std::uint32_t, PveRandomMapReadiness const*> maps;
    for (auto const& plan : cohort)
        if (!plan.MapId || !plan.ProfileVersion || plan.Difficulty != category.Difficulty ||
            !maps.emplace(plan.MapId, &plan).second)
            return Readiness::Unknown;
    bool unknown = false;
    bool blocked = false;
    for (auto const& slot : category.Slots)
    {
        if (!slot.DungeonId || slot.DungeonId > 0x00ffffff || !slot.MapId || slot.Difficulty != category.Difficulty ||
            !slots.insert(slot.DungeonId).second)
            return Readiness::Unknown;
        auto plan = maps.find(slot.MapId);
        if (!slot.ProfileVersion || slot.Content == Readiness::NotReady)
            blocked = true;
        else if (slot.Content != Readiness::Ready)
            unknown = true;
        if (plan == maps.end() || plan->second->ProfileVersion != slot.ProfileVersion)
            unknown = true;
        else if (plan->second->Cohort == Readiness::NotReady)
            blocked = true;
        else if (plan->second->Cohort != Readiness::Ready)
            unknown = true;
    }
    return blocked ? Readiness::NotReady : unknown ? Readiness::Unknown : Readiness::Ready;
}
}  // namespace PlayerbotPve
