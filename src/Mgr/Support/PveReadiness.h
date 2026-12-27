/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_READINESS_H
#define PLAYERBOTS_PVE_READINESS_H

#include <functional>
#include <optional>
#include <set>

#include "GroupSupportModel.h"

namespace PlayerbotPve
{
enum class Readiness : std::uint8_t
{
    Ready,
    NotReady,
    Unknown
};

inline Role SelectPveCombatRole(bool tank, bool healer, bool damage)
{
    if (tank && healer)
        return Role::Unknown;
    if (tank)
        return Role::Tank;
    if (healer)
        return Role::Healer;
    return damage ? Role::Damage : Role::Unknown;
}

enum class CapabilityKind : std::uint8_t
{
    SupportAbility,
    KnownSpell,
    Interaction,
    Dispel,
    Interrupt,
    Vehicle
};

struct CapabilityKey
{
    CapabilityKind Kind = CapabilityKind::KnownSpell;
    std::uint32_t Value = 0;
    bool operator<(CapabilityKey const& other) const
    {
        return std::tie(Kind, Value) < std::tie(other.Kind, other.Value);
    }
};

struct RoleLoadout
{
    std::uint8_t Id = 0;
    Role AssignedRole = Role::Unknown;
    std::set<CapabilityKey> Capabilities;
    bool Active = true;
    bool CanActivate = false;
    Readiness Gear = Readiness::Unknown;
};

struct RosterCandidate
{
    std::uint64_t Guid = 0;
    bool Human = false;
    bool ReadyConfirmed = false;
    std::uint8_t Subgroup = 0;
    Readiness Observation = Readiness::Unknown;
    std::vector<RoleLoadout> Loadouts;
};

struct RoleRequirement
{
    std::uint16_t Slot = 0;
    Role AssignedRole = Role::Unknown;
    std::set<CapabilityKey> Required;
    std::optional<std::uint8_t> Subgroup;
};

struct RoleAssignment
{
    std::uint16_t Slot = 0;
    std::uint64_t Guid = 0;
    std::uint8_t Loadout = 0;
    Role AssignedRole = Role::Unknown;
    bool NeedsActivation = false;
};

struct ReadinessReport
{
    Readiness State = Readiness::Unknown;
    SupportReason Reason = SupportReason::UnknownState;
    std::vector<RoleAssignment> Assignments;
};

inline ReadinessReport PlanRoles(std::vector<RosterCandidate> candidates, std::vector<RoleRequirement> requirements,
                                 bool requireHumanReady, bool allowLoadoutActivation, bool preserveSubgroups = true)
{
    if (requirements.empty() || requirements.size() > 25)
        return {Readiness::NotReady, SupportReason::NoCapacity, {}};
    std::sort(candidates.begin(), candidates.end(),
              [](auto const& left, auto const& right) { return left.Guid < right.Guid; });
    if (std::any_of(candidates.begin(), candidates.end(), [](auto const& candidate) { return !candidate.Guid; }) ||
        std::adjacent_find(candidates.begin(), candidates.end(),
                           [](auto const& a, auto const& b) { return a.Guid == b.Guid; }) != candidates.end())
        return {Readiness::NotReady, SupportReason::InvalidIdentity, {}};
    std::set<std::uint16_t> slots;
    for (auto const& requirement : requirements)
        if (!requirement.Slot || requirement.AssignedRole == Role::Unknown || !slots.insert(requirement.Slot).second)
            return {Readiness::NotReady, SupportReason::UnknownState, {}};
    for (auto& candidate : candidates)
        std::stable_sort(candidate.Loadouts.begin(), candidate.Loadouts.end(),
                         [](auto const& a, auto const& b)
                         {
                             if (a.Active != b.Active)
                                 return a.Active;
                             return a.Id < b.Id;
                         });

    auto match = [&](bool includeUnknown) -> std::optional<std::vector<RoleAssignment>>
    {
        struct Edge
        {
            std::size_t Candidate;
            std::size_t Loadout;
        };
        std::vector<std::vector<Edge>> edges(requirements.size());
        for (std::size_t slot = 0; slot < requirements.size(); ++slot)
        {
            auto const& requirement = requirements[slot];
            for (std::size_t actor = 0; actor < candidates.size(); ++actor)
            {
                auto const& candidate = candidates[actor];
                if (candidate.Observation == Readiness::NotReady ||
                    (!includeUnknown && candidate.Observation != Readiness::Ready) ||
                    (requireHumanReady && candidate.Human && !candidate.ReadyConfirmed && !includeUnknown) ||
                    (preserveSubgroups && requirement.Subgroup && candidate.Subgroup != *requirement.Subgroup))
                    continue;
                for (std::size_t option = 0; option < candidate.Loadouts.size(); ++option)
                {
                    auto const& loadout = candidate.Loadouts[option];
                    if (loadout.AssignedRole != requirement.AssignedRole || loadout.Gear == Readiness::NotReady ||
                        (!includeUnknown && loadout.Gear != Readiness::Ready) ||
                        (!loadout.Active && (!allowLoadoutActivation || !loadout.CanActivate || candidate.Human)))
                        continue;
                    if (!std::includes(loadout.Capabilities.begin(), loadout.Capabilities.end(),
                                       requirement.Required.begin(), requirement.Required.end()))
                        continue;
                    edges[slot].push_back({actor, option});
                }
            }
            if (edges[slot].empty())
                return std::nullopt;
        }
        std::vector<std::size_t> order(requirements.size());
        for (std::size_t i = 0; i < order.size(); ++i)
            order[i] = i;
        std::stable_sort(order.begin(), order.end(), [&](auto a, auto b) { return edges[a].size() < edges[b].size(); });
        std::vector<std::optional<std::size_t>> occupied(candidates.size());
        std::vector<std::optional<Edge>> selected(requirements.size());
        std::function<bool(std::size_t, std::vector<bool>&)> assign = [&](std::size_t slot, std::vector<bool>& visited)
        {
            for (auto const& edge : edges[slot])
            {
                if (visited[edge.Candidate])
                    continue;
                visited[edge.Candidate] = true;
                if (occupied[edge.Candidate] && !assign(*occupied[edge.Candidate], visited))
                    continue;
                occupied[edge.Candidate] = slot;
                selected[slot] = edge;
                return true;
            }
            return false;
        };
        for (auto slot : order)
        {
            std::vector<bool> visited(candidates.size(), false);
            if (!assign(slot, visited))
                return std::nullopt;
        }
        std::vector<RoleAssignment> result;
        for (std::size_t slot = 0; slot < selected.size(); ++slot)
        {
            auto const& edge = *selected[slot];
            auto const& candidate = candidates[edge.Candidate];
            auto const& loadout = candidate.Loadouts[edge.Loadout];
            result.push_back(
                {requirements[slot].Slot, candidate.Guid, loadout.Id, loadout.AssignedRole, !loadout.Active});
        }
        return result;
    };
    auto ready = match(false);
    if (ready)
    {
        bool const activate = std::any_of(ready->begin(), ready->end(),
                                          [](auto const& assignment) { return assignment.NeedsActivation; });
        return {activate ? Readiness::NotReady : Readiness::Ready,
                activate ? SupportReason::NativeUnavailable : SupportReason::None, std::move(*ready)};
    }
    if (match(true))
        return {Readiness::Unknown, SupportReason::UnknownState, {}};
    return {Readiness::NotReady, SupportReason::NoCapacity, {}};
}
}  // namespace PlayerbotPve

#endif
