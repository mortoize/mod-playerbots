/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_RAID_ASSIGNMENTS_H
#define PLAYERBOTS_PVE_RAID_ASSIGNMENTS_H

#include <set>

#include "PveContentCatalog.h"
#include "PveReadiness.h"

namespace PlayerbotPve
{
struct RaidRoleCounts
{
    std::uint8_t Tanks;
    std::uint8_t Healers;
};

struct RaidEncounterRoles
{
    std::uint32_t Map;
    std::string_view Selector;
    RaidRoleCounts Ten;
    RaidRoleCounts TwentyFive;
};

// Accepted 2026-12-22 raids.json, keyed by paired core instance selectors.
// Encounter roles can differ from the formation minimum (e.g. Faction Champions).
inline constexpr std::array<RaidEncounterRoles, 63> RaidRoles{{
    {533, "BOSS_ANUB", {2, 3}, {3, 6}},
    {533, "BOSS_FAERLINA", {2, 3}, {2, 6}},
    {533, "BOSS_MAEXXNA", {2, 3}, {2, 6}},
    {533, "BOSS_NOTH", {2, 3}, {2, 6}},
    {533, "BOSS_HEIGAN", {1, 3}, {1, 6}},
    {533, "BOSS_LOATHEB", {1, 3}, {1, 6}},
    {533, "BOSS_RAZUVIOUS", {2, 3}, {2, 6}},
    {533, "BOSS_GOTHIK", {2, 3}, {2, 6}},
    {533, "BOSS_HORSEMAN", {2, 3}, {2, 6}},
    {533, "BOSS_PATCHWERK", {2, 3}, {3, 6}},
    {533, "BOSS_GROBBULUS", {2, 3}, {2, 6}},
    {533, "BOSS_GLUTH", {2, 3}, {2, 6}},
    {533, "BOSS_THADDIUS", {2, 3}, {2, 6}},
    {533, "BOSS_SAPPHIRON", {1, 3}, {1, 6}},
    {533, "BOSS_KELTHUZAD", {2, 3}, {3, 6}},
    {615, "DATA_TENEBRON", {2, 3}, {2, 6}},
    {615, "DATA_SHADRON", {2, 3}, {2, 6}},
    {615, "DATA_VESPERON", {2, 3}, {2, 6}},
    {615, "DATA_SARTHARION", {2, 3}, {3, 6}},
    {616, "DATA_MALYGOS", {2, 3}, {2, 6}},
    {624, "EVENT_ARCHAVON", {2, 3}, {2, 6}},
    {624, "EVENT_EMALON", {2, 3}, {2, 6}},
    {624, "EVENT_KORALON", {2, 3}, {2, 6}},
    {624, "EVENT_TORAVON", {2, 3}, {2, 6}},
    {603, "BOSS_LEVIATHAN", {2, 3}, {2, 6}},
    {603, "BOSS_IGNIS", {2, 3}, {2, 6}},
    {603, "BOSS_RAZORSCALE", {2, 3}, {2, 6}},
    {603, "BOSS_XT002", {2, 3}, {2, 6}},
    {603, "BOSS_ASSEMBLY", {2, 3}, {3, 6}},
    {603, "BOSS_KOLOGARN", {2, 3}, {2, 6}},
    {603, "BOSS_AURIAYA", {2, 3}, {3, 6}},
    {603, "BOSS_HODIR", {1, 3}, {1, 6}},
    {603, "BOSS_THORIM", {2, 3}, {2, 6}},
    {603, "BOSS_FREYA", {2, 3}, {3, 6}},
    {603, "BOSS_MIMIRON", {2, 3}, {2, 6}},
    {603, "BOSS_VEZAX", {2, 3}, {2, 6}},
    {603, "BOSS_YOGGSARON", {2, 3}, {3, 6}},
    {603, "BOSS_ALGALON", {2, 3}, {2, 6}},
    {649, "BOSS_NORTHREND_BEASTS", {2, 3}, {3, 6}},
    {649, "BOSS_JARAXXUS", {2, 3}, {2, 6}},
    {649, "BOSS_FACTION_CHAMPIONS", {0, 3}, {0, 6}},
    {649, "BOSS_TWIN_VALKYR", {2, 3}, {2, 6}},
    {649, "BOSS_ANUBARAK", {2, 3}, {3, 6}},
    {249, "DATA_ONYXIA", {2, 3}, {2, 6}},
    {631, "DATA_LORD_MARROWGAR", {2, 3}, {3, 6}},
    {631, "DATA_LADY_DEATHWHISPER", {2, 3}, {3, 6}},
    {631, "DATA_ICECROWN_GUNSHIP_BATTLE", {2, 3}, {2, 6}},
    {631, "DATA_DEATHBRINGER_SAURFANG", {2, 3}, {2, 6}},
    {631, "DATA_FESTERGUT", {2, 3}, {2, 6}},
    {631, "DATA_ROTFACE", {2, 3}, {2, 6}},
    {631, "DATA_PROFESSOR_PUTRICIDE", {2, 3}, {3, 6}},
    {631, "DATA_BLOOD_PRINCE_COUNCIL", {3, 3}, {3, 6}},
    {631, "DATA_BLOOD_QUEEN_LANA_THEL", {2, 3}, {2, 6}},
    {631, "DATA_VALITHRIA_DREAMWALKER", {2, 4}, {2, 7}},
    {631, "DATA_SINDRAGOSA", {2, 3}, {2, 6}},
    {631, "DATA_THE_LICH_KING", {2, 3}, {2, 6}},
    {631, "DATA_SISTER_SVALNA", {2, 3}, {2, 6}},
    {631, "DATA_SINDRAGOSA_GAUNTLET", {2, 3}, {2, 6}},
    {631, "DATA_BLOOD_PRINCE_TRASH", {2, 3}, {2, 6}},
    {724, "DATA_BALTHARUS_THE_WARBORN", {2, 3}, {2, 6}},
    {724, "DATA_SAVIANA_RAGEFIRE", {2, 3}, {2, 6}},
    {724, "DATA_GENERAL_ZARITHRIAN", {2, 3}, {2, 6}},
    {724, "DATA_HALION", {2, 3}, {2, 6}},
}};

inline constexpr CapabilityKey RaidMindControl{CapabilityKind::KnownSpell, 605};

inline constexpr unsigned RaidControllerCount(std::string_view selector, bool large)
{
    return selector == "BOSS_RAZUVIOUS" ? 2u : large && selector == "BOSS_FAERLINA" ? 1u : 0u;
}

// Support families are always sampled by PveReadinessRuntime. Explicit spell roots use
// KnownRank and must occur only once in the sorted discovery query, even for multiple slots.
inline std::vector<std::uint32_t> RaidRequiredSpells(std::vector<RoleRequirement> const& roles)
{
    std::set<std::uint32_t> roots;
    for (auto const& role : roles)
        for (auto const& capability : role.Required)
            if (capability.Kind == CapabilityKind::KnownSpell)
                roots.insert(capability.Value);
    return {roots.begin(), roots.end()};
}

struct RaidEncounterAssignments
{
    ReadinessReport Composition;
    std::vector<std::uint64_t> Controllers;
    std::vector<std::uint64_t> PortalHealers;
    std::vector<std::uint64_t> OutsideHealers;
};

// Composition only. Native availability of crystals, portals, seats and encounter phases
// remains a separate execution check. Never change a human loadout.
inline RaidEncounterAssignments PlanRaidEncounterRoles(std::uint32_t map, std::uint32_t version,
                                                       std::uint8_t difficulty, std::string_view selector,
                                                       std::vector<RosterCandidate> const& roster)
{
    auto* profile = FindPveContentProfile(map);
    if (!profile || !profile->Raid || profile->Version != version || difficulty > 3 ||
        !(profile->DifficultyMask & (1u << difficulty)) ||
        std::none_of(profile->Selectors.begin(), profile->Selectors.end(),
                     [&](auto const& source) { return source.Symbol == selector; }))
        return {};
    auto encounter = std::find_if(RaidRoles.begin(), RaidRoles.end(),
                                  [&](auto const& row) { return row.Map == map && row.Selector == selector; });
    if (encounter == RaidRoles.end())
        return {};
    bool large = difficulty == 1 || difficulty == 3;
    auto count = large ? 25u : 10u;
    if (roster.size() != count)
        return {};
    for (auto const& actor : roster)
        if (actor.Loadouts.size() > 2 || std::any_of(actor.Loadouts.begin(), actor.Loadouts.end(),
                                                     [](auto const& spec) { return spec.Capabilities.size() > 128; }))
            return {};
    auto roles = large ? encounter->TwentyFive : encounter->Ten;
    auto controllers = RaidControllerCount(selector, large);
    auto portals = selector == "DATA_VALITHRIA_DREAMWALKER" ? (large ? 4u : 2u) : 0u;
    std::vector<RoleRequirement> slots;
    slots.reserve(count);
    auto firstOther = static_cast<unsigned>(roles.Tanks + roles.Healers);
    for (unsigned i = 0; i < count; ++i)
    {
        RoleRequirement slot;
        slot.Slot = static_cast<std::uint16_t>(i + 1);
        slot.AssignedRole = i < roles.Tanks ? Role::Tank : i < firstOther ? Role::Healer : Role::Damage;
        if (large && i >= firstOther && i < firstOther + controllers)
            slot.Required.insert(RaidMindControl);
        slots.push_back(std::move(slot));
    }
    RaidEncounterAssignments result;
    result.Composition = PlanRoles(roster, slots, true, false);
    if (result.Composition.State != Readiness::Ready)
    {
        auto flex = PlanRoles(roster, std::move(slots), true, true);
        if (!flex.Assignments.empty())
            result.Composition = std::move(flex);
        return result;
    }
    for (auto const& assignment : result.Composition.Assignments)
    {
        auto index = assignment.Slot - 1u;
        // Razuvious 10: the two tanks operate the crystals. Large raids
        // reserve independent damage slots with an active Mind Control rank.
        if (large ? index >= firstOther && index < firstOther + controllers : index < controllers)
            result.Controllers.push_back(assignment.Guid);
        if (portals && assignment.AssignedRole == Role::Healer)
        {
            auto& target = index < roles.Tanks + portals ? result.PortalHealers : result.OutsideHealers;
            target.push_back(assignment.Guid);
        }
    }
    return result;
}
}  // namespace PlayerbotPve

#endif
