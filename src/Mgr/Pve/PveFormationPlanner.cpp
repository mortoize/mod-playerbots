/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveFormationPlanner.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <set>
#include <tuple>

#include "LFG.h"
#include "PveCandidateDiscovery.h"
#include "PveCombatStrategyConstraints.h"
#include "PveOnyxiaWorkload.h"
#include "PveRaidAssignments.h"
#include "PveRoleEquipmentConstraints.h"
#include "PveRosterConstraints.h"
#include "SharedDefines.h"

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

// Only for single-rank support spells. A duplicate observation is ambiguous even if one row is ready.
bool HasCanonicalFormationSpell(PveReadinessSnapshot const& actor, AbilityFamily family)
{
    auto spell = FindSupportAbility(family)->CanonicalSpell;
    bool seen = false;
    for (auto const& row : actor.Spells)
        if (row.Family == family)
        {
            if (seen || row.Knowledge != Readiness::Ready || row.RequestedSpell != spell || row.LearnedSpell != spell)
                return false;
            seen = true;
        }
    return seen;
}

std::set<CapabilityKey> FormationCapabilities(PveReadinessSnapshot const& actor)
{
    std::set<CapabilityKey> capabilities;
    for (auto const& spell : actor.Spells)
        if (spell.Knowledge == Readiness::Ready && spell.LearnedSpell)
        {
            if (spell.Family == AbilityFamily::ManaTide &&
                (actor.Class != CLASS_SHAMAN || !HasCanonicalFormationSpell(actor, spell.Family)))
                continue;
            if (spell.Family != AbilityFamily::Unknown)
                capabilities.insert({CapabilityKind::SupportAbility, static_cast<std::uint32_t>(spell.Family)});
            else if (spell.RequestedSpell)
                capabilities.insert({CapabilityKind::KnownSpell, spell.RequestedSpell});
        }
    return capabilities;
}

// CaptureSpell publishes one canonical row per support family. Only prefer a verified active spell,
// never infer readiness from class, a requested query root or a different actor's cooldown.
AbilityFamily RaidSupportFamily(PveReadinessSnapshot const& actor)
{
    // KnownSupportSpell checks the active 53530 talent before publishing the Guardian row.
    // 64205 alone can only attest to the party sacrifice. It is not a second cooldown.
    if (actor.Class == CLASS_PALADIN &&
        HasCanonicalFormationSpell(actor, AbilityFamily::DivineGuardian) &&
        HasCanonicalFormationSpell(actor, AbilityFamily::DivineSacrifice))
        return AbilityFamily::DivineGuardian;
    auto family = actor.Class == CLASS_HUNTER  ? AbilityFamily::Misdirection
                  : actor.Class == CLASS_ROGUE ? AbilityFamily::TricksOfTheTrade
                                               : AbilityFamily::Unknown;
    if (family == AbilityFamily::Unknown || actor.CandidateRole != Role::Damage)
        return AbilityFamily::Unknown;
    return HasCanonicalFormationSpell(actor, family) ? family : AbilityFamily::Unknown;
}

// PlanRoles has solved the hard constraints, including Tide subgroup placement.
// Exchange only generic slots for the same role. Tanks stay fixed. Prefer a primary
// per family before a second source in 25. This gives no authority to cast.
void PreferRaidSupport(std::span<PveFormationCandidate const> candidates, PveFormationRequest const& request,
                       std::span<RoleRequirement const> roles, Milliseconds now,
                       std::vector<RoleAssignment>& assignments)
{
    if (candidates.size() <= assignments.size() || assignments.size() != roles.size())
        return;

    std::map<std::uint64_t, PveFormationCandidate const*> byGuid;
    for (auto const& candidate : candidates)
        byGuid.emplace(candidate.Actor.Ticket.Actor.Guid, &candidate);

    std::set<std::uint64_t> selected;
    std::map<AbilityFamily, unsigned> represented;
    std::map<CapabilityKey, unsigned> coverage;
    std::map<std::uint64_t, std::set<CapabilityKey>> interchangeable;
    for (std::size_t i = 0; i < assignments.size(); ++i)
    {
        auto const& placed = assignments[i];
        auto const& slot = roles[i];
        auto member = byGuid.find(placed.Guid);
        if (member == byGuid.end() || placed.Slot != slot.Slot || placed.AssignedRole != slot.AssignedRole ||
            placed.NeedsActivation || placed.Loadout != member->second->Actor.ActiveSpec ||
            !selected.insert(placed.Guid).second)
            return;
        auto const& actor = member->second->Actor;
        auto capabilities = FormationCapabilities(actor);
        for (auto const& key : capabilities)
            ++coverage[key];
        auto family = RaidSupportFamily(actor);
        if (family != AbilityFamily::Unknown)
            ++represented[family];
        if ((slot.AssignedRole == Role::Damage || slot.AssignedRole == Role::Healer) && slot.Required.empty())
            interchangeable.emplace(placed.Guid, std::move(capabilities));
    }

    std::map<AbilityFamily, std::vector<PveReadinessSnapshot const*>> reserves;
    for (auto const& [guid, candidate] : byGuid)
    {
        auto const& actor = candidate->Actor;
        auto family = RaidSupportFamily(actor);
        if (family != AbilityFamily::Unknown && !selected.contains(guid) && candidate->Capacity == Readiness::Ready &&
            actor.FormationAvailability == Readiness::Ready && Observation(actor, request, now) == Readiness::Ready)
            reserves[family].push_back(&actor);
    }

    auto desired = assignments.size() == 25 ? 2u : 1u;
    for (unsigned round = 1; round <= desired; ++round)
        for (auto family : {AbilityFamily::Misdirection, AbilityFamily::TricksOfTheTrade, AbilityFamily::DivineGuardian})
        {
            auto& available = reserves[family];
            if (represented[family] >= round || available.empty())
                continue;
            // A surplus specialist must not crowd out another family.
            auto replacement = available.end();
            auto outgoing = interchangeable.rend();
            AbilityFamily removed = AbilityFamily::Unknown;
            for (auto it = interchangeable.rbegin(); it != interchangeable.rend(); ++it)
            {
                auto const& actor = byGuid.at(it->first)->Actor;
                auto other = RaidSupportFamily(actor);
                if (other != AbilityFamily::Unknown && (other == family || represented.at(other) <= round))
                    continue;
                if (std::any_of(it->second.begin(), it->second.end(),
                                [&](auto const& key) { return coverage.at(key) <= 1; }))
                    continue;
                auto match = std::find_if(available.begin(), available.end(), [&](auto* incoming)
                                          { return incoming->CandidateRole == actor.CandidateRole; });
                if (match == available.end())
                    continue;
                if (outgoing == interchangeable.rend() || other == AbilityFamily::Unknown)
                {
                    outgoing = it;
                    replacement = match;
                    removed = other;
                }
                if (other == AbilityFamily::Unknown)
                    break;
            }
            if (outgoing == interchangeable.rend())
                continue;
            if (removed != AbilityFamily::Unknown)
                --represented.at(removed);
            auto* incoming = *replacement;
            auto slot = std::find_if(assignments.begin(), assignments.end(),
                                     [&](auto const& placed) { return placed.Guid == outgoing->first; });
            if (slot == assignments.end())
                return;

            // Do not count new abilities as proof that another original specialist is replaceable.
            for (auto const& key : outgoing->second)
                --coverage.at(key);
            slot->Guid = incoming->Ticket.Actor.Guid;
            slot->Loadout = incoming->ActiveSpec;
            interchangeable.erase(outgoing->first);
            available.erase(replacement);
            ++represented[family];
        }
}

// Mana Tide is party-local. Specialize interchangeable healer slots only in a new raid.
// Prefer the subgroup with a second healer, then cover distinct groups. This is placement,
// not permission to cast or proof of range, mana need or cooldown availability.
void PlaceRaidManaTides(std::vector<RoleRequirement>& roles, std::vector<RosterCandidate> const& roster)
{
    constexpr CapabilityKey tide{CapabilityKind::SupportAbility, static_cast<std::uint32_t>(AbilityFamily::ManaTide)};
    std::array<unsigned, 5> healers{};
    std::vector<RoleRequirement*> slots;
    for (auto& role : roles)
    {
        if (role.AssignedRole != Role::Healer)
            continue;
        if (!role.Subgroup || !role.Required.empty())
            return;  // Keep customized healer constraints intact.
        if (!healers[*role.Subgroup]++)
            slots.push_back(&role);
    }
    std::stable_sort(slots.begin(), slots.end(),
                     [&](auto const* a, auto const* b) { return healers[*a->Subgroup] > healers[*b->Subgroup]; });
    std::size_t placed = 0;
    for (auto const& member : roster)
    {
        if (placed == slots.size())
            break;
        if (member.Observation != Readiness::Ready || member.Loadouts.size() != 1)
            continue;
        auto const& spec = member.Loadouts.front();
        if (spec.AssignedRole == Role::Healer && spec.Gear == Readiness::Ready && spec.Capabilities.contains(tide))
            slots[placed++]->Required.insert(tide);
    }
}
}  // namespace

PveFormationDecision PlanPveRaidEntry(PveFormationRequest const& request,
                                      std::span<PveFormationCandidate const> candidates,
                                      PveRaidEntryWindow const& window, std::span<PveRaidApplicant const> applicants,
                                      Milliseconds now, bool allowCrossFaction, PveOnyxiaEntryProbe const& probe)
{
    if (!now || !request.Raid || request.Random || request.Content != Readiness::Ready ||
        !ValidPveRunDifficulty(true, request.Roles.size(), request.Difficulty) ||
        request.Roles.size() != window.MaximumPlayers || window.Map != request.Map ||
        window.Difficulty != request.Difficulty || (window.MaximumLevel && window.MinimumLevel > window.MaximumLevel) ||
        candidates.size() > 128 || applicants.size() > 128)
        return {};
    if (probe && (request.Map != 249 || request.ProfileId != 249 || request.ProfileVersion != 1 ||
                  request.Profile != "ONY" || request.Difficulty > 1 ||
                  std::any_of(request.Roles.begin(), request.Roles.end(),
                              [](auto const& role) { return !role.Required.empty(); })))
        return {};
    std::map<std::uint64_t, PveRaidApplicant const*> observed;
    for (auto const& applicant : applicants)
        if (!applicant.Actor.IsValid() || !observed.emplace(applicant.Actor.Guid, &applicant).second)
            return {};

    struct Eligible
    {
        PveFormationCandidate const* Candidate;
        std::uint32_t Instance;
        std::uint8_t Team;
        std::uint32_t Trigger;
        PveOnyxiaRoleInput Warder;
        std::uint64_t DirectBase;
    };
    std::vector<Eligible> eligible;
    std::set<std::uint64_t> seen;
    // Map, trigger and one common phase bit are part of the destination. Fold redundant phase
    // bits before materializing snapshots, so 0xffffffff does not cause 32 identical roster searches.
    using Destination = std::tuple<std::uint32_t, std::uint8_t, std::uint32_t, std::uint32_t>;
    std::map<Destination, std::uint32_t> destinations;
    for (auto const& candidate : candidates)
    {
        auto const& actor = candidate.Actor;
        auto const& identity = actor.Ticket.Actor;
        if (!seen.insert(identity.Guid).second || actor.Spells.size() > 128 || actor.Talents.size() > 128 ||
            actor.Items.size() > 32 || (actor.Content && actor.Content->Values.size() > 128))
            return {};
        auto found = observed.find(identity.Guid);
        if (found == observed.end() ||
            (candidate.Capacity != Readiness::Ready && (!probe || candidate.Capacity != Readiness::Unknown)) ||
            actor.FormationAvailability != Readiness::Ready || Observation(actor, request, now) != Readiness::Ready)
            continue;
        auto const& applicant = *found->second;
        if (!applicant.EntranceTrigger || !actor.PhaseMask || actor.InstanceId || actor.MapId == request.Map ||
            applicant.Actor != identity || applicant.Difficulty != request.Difficulty ||
            (applicant.Team != TEAM_ALLIANCE && applicant.Team != TEAM_HORDE) ||
            applicant.Expansion < window.Expansion || !actor.Level || actor.Level < window.MinimumLevel ||
            (window.MaximumLevel && actor.Level > window.MaximumLevel) || !std::isfinite(applicant.AverageItemLevel) ||
            applicant.AverageItemLevel < window.MinimumItemLevel)
            continue;
        std::uint8_t team = allowCrossFaction ? 0 : applicant.Team;
        auto cast = probe ? MeasurePveOnyxiaCasts(actor) : std::nullopt;
        eligible.push_back({&candidate, applicant.Instance, team, applicant.EntranceTrigger,
                            probe ? ObservePveOnyxiaRoleInput(actor) : PveOnyxiaRoleInput::Unknown,
                            cast ? cast->BaseMinimum : 0});
        if (actor.CandidateRole == Role::Tank)
            destinations[{applicant.Instance, team, actor.MapId, applicant.EntranceTrigger}] |= actor.PhaseMask;
    }

    std::sort(eligible.begin(), eligible.end(),
              [](auto const& left, auto const& right)
              {
                  if (left.Candidate->Capacity != right.Candidate->Capacity)
                      return left.Candidate->Capacity == Readiness::Ready;
                  if (left.Warder != right.Warder)
                      return left.Warder > right.Warder;
                  if (left.DirectBase != right.DirectBase)
                      return left.DirectBase > right.DirectBase;
                  return left.Candidate->Actor.Ticket.Actor.Guid < right.Candidate->Actor.Ticket.Actor.Guid;
              });
    bool surveyed = false;
    auto tanks = std::count_if(request.Roles.begin(), request.Roles.end(),
                               [](auto const& role) { return role.AssignedRole == Role::Tank; });
    bool interchangeable = std::none_of(request.Roles.begin(), request.Roles.end(), [](auto const& role)
                                        { return role.AssignedRole == Role::Tank && !role.Required.empty(); });
    // Prefer a fresh run. InstanceSaveMgr::PlayerGetDestinationInstanceId uses the leader's
    // bind for unbound members. Never combine two different saves or adopt an unowned destination.
    for (auto const& [destination, phases] : destinations)
    {
        auto [instance, team, exterior, trigger] = destination;
        std::set<std::vector<std::size_t>> tried;
        for (auto remaining = phases; remaining; remaining &= remaining - 1)
        {
            auto phase = remaining & (0u - remaining);
            std::vector<std::size_t> matching;
            for (std::size_t i = 0; i < eligible.size(); ++i)
            {
                auto const& member = eligible[i];
                auto const& actor = member.Candidate->Actor;
                if (member.Team == team && (!member.Instance || member.Instance == instance) &&
                    member.Trigger == trigger && actor.MapId == exterior && (actor.PhaseMask & phase))
                    matching.push_back(i);
            }
            if (matching.size() < request.Roles.size() || !tried.insert(matching).second)
                continue;
            // The profile requires at least one usable direct heal and one ranged air response.
            // Reserve those witnesses before GUID-based assignment can hide a later responder.
            // No score comparison across roles. A Ready responder always precedes an unknown one.
            std::vector<std::size_t> chosen;
            if (probe)
            {
                for (auto role : {Role::Healer, Role::Damage})
                {
                    auto first = std::find_if(
                        matching.begin(), matching.end(), [&](auto i)
                        { return eligible[i].DirectBase && eligible[i].Candidate->Actor.CandidateRole == role; });
                    if (first != matching.end())
                        chosen.push_back(*first);
                }
                if (chosen.size() != 2)
                    continue;
            }
            auto freeTanks = tanks;
            for (auto index : matching)
            {
                auto const& member = eligible[index];
                // Reserve one interchangeable tank slot for the save owner, even if unbound tanks have
                // lower GUIDs. Never discard a capability-bearing tank option for a specialized fight.
                if (instance && interchangeable && !member.Instance &&
                    member.Candidate->Actor.CandidateRole == Role::Tank)
                {
                    if (freeTanks <= 1)
                        continue;
                    --freeTanks;
                }
                if (probe)
                {
                    auto role = member.Candidate->Actor.CandidateRole;
                    auto required = std::count_if(request.Roles.begin(), request.Roles.end(),
                                                  [&](auto const& slot) { return slot.AssignedRole == role; });
                    if (std::find(chosen.begin(), chosen.end(), index) != chosen.end() ||
                        std::count_if(chosen.begin(), chosen.end(), [&](auto i)
                                      { return eligible[i].Candidate->Actor.CandidateRole == role; }) >= required)
                        continue;
                }
                chosen.push_back(index);
            }
            if (chosen.size() < request.Roles.size())
                continue;
            if (probe)
            {
                bool partial = std::any_of(chosen.begin(), chosen.end(),
                                           [&](auto i) { return eligible[i].Candidate->Capacity != Readiness::Ready; });
                // At most one partial survey per scan. Keep searching for a fully measured destination.
                if (partial && surveyed)
                    continue;
                surveyed |= partial;
                std::vector<PveReadinessSnapshot> actors;
                actors.reserve(chosen.size());
                for (auto index : chosen)
                    actors.push_back(eligible[index].Candidate->Actor);
                if (!probe(actors) || partial)
                    continue;
            }
            std::vector<PveFormationCandidate> pool;
            pool.reserve(chosen.size());
            for (auto index : chosen)
                pool.push_back(*eligible[index].Candidate);
            auto plan = PlanPveFormation(request, pool, now);
            if (!plan.Proposal)
                continue;
            std::uint64_t leader = 0;
            for (auto const& member : plan.Proposal->Reservation.Participants)
                if (member.Role == PveMemberRole::Tank && observed.at(member.Guid)->Instance == instance &&
                    (!leader || member.Guid < leader))
                    leader = member.Guid;
            if (!leader)
                continue;
            plan.Proposal->LeaderGuid = leader;
            return plan;
        }
    }
    return {};
}

std::optional<PveFormationRequest> NextPveRaidFormationRequest(std::uint32_t map, std::uint32_t version,
                                                               std::uint8_t& nextDifficulty)
{
    auto const* profile = FindPveContentProfile(map);
    constexpr std::uint8_t modes = 4;
    if (!profile || !profile->Raid || profile->Version != version || nextDifficulty >= modes)
        return std::nullopt;
    // The catalog sorts selectors by name. Use encounter order from the raid role plan.
    auto first =
        std::find_if(RaidRoles.begin(), RaidRoles.end(),
                     [&](auto const& encounter)
                     {
                         return encounter.Map == map && std::any_of(profile->Selectors.begin(),
                                                                    profile->Selectors.end(), [&](auto const& selector)
                                                                    { return selector.Symbol == encounter.Selector; });
                     });
    if (first == RaidRoles.end())
        return std::nullopt;
    for (std::uint8_t offset = 0; offset < modes; ++offset)
    {
        auto difficulty = static_cast<std::uint8_t>((nextDifficulty + offset) % modes);
        if (!(profile->DifficultyMask & (1u << difficulty)))
            continue;
        bool large = difficulty == 1 || difficulty == 3;
        auto count = large ? 25u : 10u;
        auto roles = large ? first->TwentyFive : first->Ten;
        if (!ValidPveRunDifficulty(true, count, difficulty) ||
            !ValidPveBaseRoleCounts(true, count, roles.Tanks, roles.Healers))
            return std::nullopt;
        PveFormationRequest request;
        request.ProfileId = map;
        request.ProfileVersion = version;
        request.Profile = profile->Code;
        request.Map = static_cast<std::uint16_t>(map);
        request.Difficulty = difficulty;
        request.Raid = true;
        request.Content = profile->Status == PveContentStatus::Ready ? Readiness::Ready : Readiness::NotReady;
        request.Roles.reserve(count);
        auto groups = count / 5;
        auto firstDamage = static_cast<unsigned>(roles.Tanks + roles.Healers);
        // Reserve the largest simultaneous demand across the run. Razuvious 10 uses crystals.
        unsigned controllers = 0;
        if (large)
            for (auto const& selector : profile->Selectors)
                controllers = std::max(controllers, RaidControllerCount(selector.Symbol, large));
        if (firstDamage + controllers > count)
            return std::nullopt;
        for (unsigned index = 0; index < count; ++index)
        {
            auto role = index < roles.Tanks ? Role::Tank : index < firstDamage ? Role::Healer : Role::Damage;
            request.Roles.push_back(
                {static_cast<std::uint16_t>(index + 1), role, {}, static_cast<std::uint8_t>(index % groups)});
            if (index >= firstDamage && index < firstDamage + controllers)
                request.Roles.back().Required.insert(RaidMindControl);
        }
        nextDifficulty = static_cast<std::uint8_t>((difficulty + 1) % modes);
        return request;
    }
    return std::nullopt;
}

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

namespace
{
// Keep the selected spell, base floor, timing, slot and faction/access checks intact.
// Scan reserves at most twice. Only commit a joint change after every role
// can fund the same cycle. Do not mix actors across destinations.
template <class Iterator, class Accessible>
std::optional<bool> PreferFundedUkCycle(std::array<PveFormationCandidate const*, 5>& party,
                                        PveUkCastFloor const& heal,
                                        std::map<std::uint64_t, PveUkCastFloor> const& floors,
                                        std::map<std::uint64_t, PveUkCastFloor> const& healFloors, Iterator nextHealer,
                                        Iterator begin, Iterator end, Accessible accessible)
{
    std::array<PveUkCastFloor, 3> damage;
    for (std::size_t i = 0; i < damage.size(); ++i)
    {
        auto it = floors.find(party[i + 2]->Actor.Ticket.Actor.Guid);
        if (it == floors.end())
            return std::nullopt;
        damage[i] = it->second;
    }
    auto cycle = MeasurePveUkFirstCycle(damage, heal);
    if (!cycle)
        return std::nullopt;
    if (cycle->Funded())
        return true;

    // A faster equivalent healer may shorten the cycle enough for the
    // current mages, or leave fewer deficits for available replacements.
    auto* fastest = party[1];
    auto shortest = *cycle;
    if (party[1]->Capacity == Readiness::Unknown)
    {
        for (; nextHealer != end; ++nextHealer)
        {
            auto it = healFloors.find((*nextHealer)->Actor.Ticket.Actor.Guid);
            if (it == healFloors.end())
                continue;
            auto const& other = it->second;
            if (other.Learned != heal.Learned || other.BaseMinimum != heal.BaseMinimum ||
                other.IntervalMs > heal.IntervalMs || other.FirstCompletionMs > heal.FirstCompletionMs ||
                other.Cost > heal.Cost || !other.Fits(1) ||
                (heal.Fits(1) && other.Available - other.Reserve < heal.Available - heal.Reserve))
                continue;
            auto alternative = MeasurePveUkFirstCycle(damage, other);
            if (!alternative || (!alternative->Funded() && shortest.HealManaFits &&
                                 alternative->CompletionMs >= shortest.CompletionMs) ||
                !accessible(*nextHealer))
                continue;
            if (alternative->Funded())
            {
                party[1] = *nextHealer;
                return true;
            }
            shortest = *alternative;
            fastest = *nextHealer;
        }
    }

    auto repair = [&](PveRandomUkFirstCycle const& window, PveFormationCandidate const* healer)
    {
        if (!window.HealManaFits)
            return false;
        auto repaired = party;
        auto funded = window.BoltManaFits;
        for (auto current = begin; current != end; ++current)
        {
            auto* candidate = *current;
            auto it = floors.find(candidate->Actor.Ticket.Actor.Guid);
            if (it == floors.end())
                continue;
            auto const& other = it->second;
            // Equal timing means equal cast count within this cycle. A candidate
            // matching multiple deficits can therefore fill any one of them.
            for (std::size_t i = 0; i < damage.size(); ++i)
            {
                auto const& old = damage[i];
                if (funded[i] || other.Learned != old.Learned || other.BaseMinimum != old.BaseMinimum ||
                    other.FirstCompletionMs != old.FirstCompletionMs || other.IntervalMs != old.IntervalMs ||
                    !other.Fits(window.Bolts[i] + 1))
                    continue;
                if (!accessible(candidate))
                    break;
                repaired[i + 2] = candidate;
                funded[i] = true;
                if (std::all_of(funded.begin(), funded.end(), [](bool fits) { return fits; }))
                {
                    repaired[1] = healer;
                    party = repaired;
                    return true;
                }
                break;
            }
        }
        return false;
    };
    // Prefer keeping the original healer. With unchanged mage timing, a
    // shorter cycle never needs more casts, so one alternate pass suffices.
    return repair(*cycle, party[1]) || (fastest != party[1] && repair(shortest, fastest));
}
}  // namespace

std::vector<PveFormationCandidate> SelectPveRandomLevelCohort(PveFormationRequest const& request,
                                                              std::span<PveFormationCandidate const> candidates,
                                                              std::span<PveRandomLevelWindow const> windows,
                                                              Milliseconds now, bool allowCrossFaction,
                                                              PveRandomAccessProbe const& access)
{
    if (!request.Random || request.Raid || request.Content != Readiness::Ready || candidates.size() < 5 ||
        candidates.size() > 128 || windows.empty() || windows.size() > 64 ||
        windows.size() != request.Random->Category.Slots.size() || !now)
        return {};
    auto const& cohort = request.Random->Cohort;
    if (!cohort.empty() && cohort.size() != 5)
        return {};
    for (std::size_t i = 0; i < windows.size(); ++i)
        if (!windows[i].DungeonId || windows[i].DungeonId != request.Random->Category.Slots[i].DungeonId ||
            windows[i].Minimum > windows[i].Maximum || windows[i].Maximum > 255)
            return {};

    auto const& slots = request.Random->Category.Slots;
    bool requiresUk = std::any_of(slots.begin(), slots.end(),
                                  [](auto const& slot) { return slot.MapId == 574 && slot.ProfileVersion == 1; });
    std::map<std::uint64_t, PveUkCastFloor> damageFloors;
    std::map<std::uint64_t, PveUkCastFloor> healFloors;
    std::set<std::uint64_t> measured;
    std::vector<PveFormationCandidate const*> eligible;
    std::set<std::uint64_t> seen;
    for (auto const& candidate : candidates)
    {
        auto const& actor = candidate.Actor;
        if (!actor.Ticket.Actor.Guid || !seen.insert(actor.Ticket.Actor.Guid).second || actor.Spells.size() > 128 ||
            actor.Talents.size() > 128 || actor.Items.size() > 32 ||
            (actor.Content && actor.Content->Values.size() > 128))
            return {};
        auto const& applicant = candidate.Applicant;
        if (!applicant || applicant->Actor != actor.Ticket.Actor || applicant->Expansion < 2 ||
            (applicant->Team != TEAM_ALLIANCE && applicant->Team != TEAM_HORDE) ||
            !std::isfinite(applicant->AverageItemLevel) || applicant->AverageItemLevel < 0.0f ||
            (actor.CandidateRole == Role::Tank && applicant->DungeonDifficulty != request.Difficulty))
            continue;
        if (!actor.Level || actor.Level > 255 || actor.FormationAvailability != Readiness::Ready ||
            candidate.Capacity == Readiness::NotReady || Observation(actor, request, now) != Readiness::Ready)
            continue;
        if (!cohort.empty() && std::none_of(cohort.begin(), cohort.end(),
                                            [&](auto const& source) {
                                                return source.Ticket.Actor == actor.Ticket.Actor &&
                                                       source.AssignedRole == actor.CandidateRole;
                                            }))
            continue;
        // Prefer evidence for one heal or a completed and in-flight Frostbolt. A healer
        // may not need to cast. The exact party determines which mages complete first.
        if (requiresUk && candidate.Capacity == Readiness::Unknown)
        {
            if (actor.CandidateRole == Role::Tank)
            {
                auto actions = EvaluatePveRandomUkLoadout(actor);
                if (actions == Readiness::NotReady)
                    continue;
                if (actions == Readiness::Ready)
                    measured.insert(actor.Ticket.Actor.Guid);
            }
            auto floor = MeasurePveUkCastFloor(actor);
            if (actor.CandidateRole == Role::Damage && floor && !floor->Fits(1))
                continue;
            if (floor && actor.CandidateRole == Role::Damage)
                damageFloors.emplace(actor.Ticket.Actor.Guid, *floor);
            if (floor && actor.CandidateRole == Role::Healer)
                healFloors.emplace(actor.Ticket.Actor.Guid, *floor);
            if (floor && floor->Fits(actor.CandidateRole == Role::Damage ? 2 : 1))
                measured.insert(actor.Ticket.Actor.Guid);
        }
        eligible.push_back(&candidate);
    }
    std::sort(eligible.begin(), eligible.end(),
              [&](auto* left, auto* right)
              {
                  if (left->Capacity != right->Capacity)
                      return left->Capacity == Readiness::Ready;
                  bool observed = measured.contains(left->Actor.Ticket.Actor.Guid);
                  if (observed != measured.contains(right->Actor.Ticket.Actor.Guid))
                      return observed;
                  return left->Actor.Ticket.Actor.Guid < right->Actor.Ticket.Actor.Guid;
              });

    // Each actor has one active role. Count complete parties per destination without a search over actor tuples.
    std::array<PveFormationCandidate const*, 5> best{};
    // A common destination is necessary but does not repair a proven UK deficit.
    // Keep an unrepairable party for diagnosis only. A second faction or destination
    // may admit different casters. Never relax the full category coverage contract.
    bool bestDeficit = true;
    std::size_t bestUnknown = best.size() + 1;
    // Stop at the first optimum. Do not query further locks just to break a tie.
    auto ready = static_cast<std::size_t>(std::count_if(
        eligible.begin(), eligible.end(), [](auto* candidate) { return candidate->Capacity == Readiness::Ready; }));
    auto minimumUnknown = best.size() - std::min(best.size(), ready);
    // A locked destination can hide a better measured tank/healer on a later map.
    // Compare equally ready parties by evidence, without upgrading any actor's capacity.
    auto minimumUnmeasured = minimumUnknown - std::min(minimumUnknown, measured.size());
    std::size_t bestUnmeasured = best.size() + 1;
    std::optional<bool> bestCycleFunded;
    auto optimal = [&]
    {
        return !bestDeficit && bestUnknown == minimumUnknown && bestUnmeasured == minimumUnmeasured &&
               bestCycleFunded != false;
    };
    for (std::size_t index = 0; index < windows.size(); ++index)
    {
        auto const& window = windows[index];
        auto const& slot = request.Random->Category.Slots[index];
        if (!window.Enabled)
            continue;
        struct Party
        {
            std::array<PveFormationCandidate const*, 5> Members{};
            std::size_t Damage = 0;
            std::size_t Unknown = 0;
        };
        std::array<Party, 2> teams{};
        auto matches = [&](PveFormationCandidate const& candidate)
        {
            return candidate.Actor.Level >= window.Minimum && candidate.Actor.Level <= window.Maximum &&
                   candidate.Applicant->AverageItemLevel >= window.MinimumItemLevel;
        };
        // Discard level/item/faction pools with no complete role set before touching RBAC or bind data.
        struct Pool
        {
            bool Tank = false;
            bool Healer = false;
            std::size_t Damage = 0;
        };
        std::array<Pool, 2> pools{};
        for (auto* candidate : eligible)
        {
            if (!matches(*candidate))
                continue;
            auto& pool = pools[allowCrossFaction ? 0u : candidate->Applicant->Team];
            auto role = candidate->Actor.CandidateRole;
            pool.Tank |= role == Role::Tank;
            pool.Healer |= role == Role::Healer;
            pool.Damage += role == Role::Damage;
        }
        for (auto current = eligible.begin(); current != eligible.end(); ++current)
        {
            auto* candidate = *current;
            auto const& actor = candidate->Actor;
            auto team = allowCrossFaction ? 0u : candidate->Applicant->Team;
            auto const& pool = pools[team];
            if (!pool.Tank || !pool.Healer || pool.Damage < 3 || !matches(*candidate))
                continue;
            auto& [party, damage, unknown] = teams[team];
            bool const needed = (actor.CandidateRole == Role::Tank && !party[0]) ||
                                (actor.CandidateRole == Role::Healer && !party[1]) ||
                                (actor.CandidateRole == Role::Damage && damage < 3);
            if (!needed || (access && access(slot, *candidate) != Readiness::Ready))
                continue;
            if (actor.CandidateRole == Role::Tank)
                party[0] = candidate;
            else if (actor.CandidateRole == Role::Healer)
                party[1] = candidate;
            else
                party[2 + damage++] = candidate;
            unknown += candidate->Capacity != Readiness::Ready;
            if (party[0] && party[1] && damage == 3)
            {
                // A mage with mana for only one Frostbolt can be selected behind two
                // stronger peers yet finish first and invalidate the entire opening.
                // Repair only a measured deficit with an accessible later caster.
                // Keep the original tuple for diagnosis when no complete repair exists.
                auto const originalParty = party;
                bool deficit = false;
                if (!damageFloors.empty())
                {
                    auto floorFor = [&](auto* member) -> PveUkCastFloor const*
                    {
                        auto it = damageFloors.find(member->Actor.Ticket.Actor.Guid);
                        return it == damageFloors.end() ? nullptr : &it->second;
                    };
                    std::optional<std::uint32_t> earliestFunded;
                    bool complete = true;
                    for (std::size_t i = 2; i < 5; ++i)
                    {
                        auto* floor = floorFor(party[i]);
                        if (!floor)
                        {
                            complete = false;
                            break;
                        }
                        if (floor->Fits(2) && (!earliestFunded || floor->FirstCompletionMs < *earliestFunded))
                            earliestFunded = floor->FirstCompletionMs;
                    }
                    // With three measured casters and no funded first completion,
                    // every possible first caster fails the two-cost lower bound.
                    deficit = complete && !earliestFunded;
                    if (complete && earliestFunded)
                    {
                        auto repaired = party;
                        auto valid = [&](auto* member)
                        {
                            auto* floor = floorFor(member);
                            return floor && (floor->Fits(2) || floor->FirstCompletionMs > *earliestFunded);
                        };
                        // A late tank or healer can complete the group after unused DPS
                        // were skipped. Start after the third accepted DPS, preserving
                        // every earlier native lock rejection without probing it again.
                        auto next = std::find(eligible.begin(), current + 1, party[4]) + 1;
                        for (std::size_t i = 2; i < 5; ++i)
                        {
                            if (valid(repaired[i]))
                                continue;
                            next = std::find_if(next, eligible.end(),
                                                [&](auto* other)
                                                {
                                                    return other->Actor.CandidateRole == Role::Damage &&
                                                           (allowCrossFaction || other->Applicant->Team == team) &&
                                                           matches(*other) && valid(other) &&
                                                           std::find(repaired.begin(), repaired.end(), other) ==
                                                               repaired.end() &&
                                                           (!access || access(slot, *other) == Readiness::Ready);
                                                });
                            if (next == eligible.end())
                            {
                                complete = false;
                                break;
                            }
                            repaired[i] = *next++;
                        }
                        if (complete)
                            party = repaired;
                        else
                            deficit = true;
                    }
                }
                // Only an unmodified, measured party can take this optional upgrade. Keep capacity
                // Unknown. A shorter fight might never require all three first completions.
                std::optional<bool> cycleFunded;
                if (!deficit && party == originalParty && !damageFloors.empty())
                {
                    auto heal = MeasurePveUkCastFloor(party[1]->Actor);
                    if (heal)
                    {
                        auto next = std::find(eligible.begin(), current + 1, party[4]) + 1;
                        auto spare = std::find(eligible.begin(), current + 1, party[1]) + 1;
                        cycleFunded = PreferFundedUkCycle(
                            party, *heal, damageFloors, healFloors, spare, next, eligible.end(), [&](auto* other)
                            {
                                return (allowCrossFaction || other->Applicant->Team == team) && matches(*other) &&
                                       (!access || access(slot, *other) == Readiness::Ready);
                            });
                    }
                }
                std::size_t unmeasured = std::count_if(party.begin(), party.end(), [&](auto* member)
                {
                    return member->Capacity != Readiness::Ready && !measured.contains(member->Actor.Ticket.Actor.Guid);
                });
                // Two bolts per mage may not cover the whole first cycle. Another map or faction
                // can admit the exact spare. Break ties only with positive evidence of a funded cycle.
                auto score = std::tie(deficit, unknown, unmeasured);
                auto bestScore = std::tie(bestDeficit, bestUnknown, bestUnmeasured);
                if (score < bestScore || (score == bestScore && bestCycleFunded == false && cycleFunded == true))
                {
                    best = party;
                    bestCycleFunded = cycleFunded;
                    bestUnknown = unknown;
                    bestUnmeasured = unmeasured;
                    bestDeficit = deficit;
                }
                if (optimal() || allowCrossFaction)
                    break;
            }
        }
        if ((best.front() && eligible.size() == best.size()) || optimal())
            break;
    }
    std::vector<PveFormationCandidate> selected;
    if (best[0])
    {
        selected.reserve(best.size());
        for (auto* candidate : best)
            selected.push_back(*candidate);
    }
    return selected;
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
        loadout.Capabilities = FormationCapabilities(actor);
        member.Loadouts.push_back(std::move(loadout));
        roster.push_back(std::move(member));
    }
    // Formation assigns new subgroups; it must not pretend ungrouped actors already belong to them.
    auto roles = request.Roles;
    if (request.Raid)
        PlaceRaidManaTides(roles, roster);
    auto composition = PlanRoles(std::move(roster), roles, false, false, false);
    if (composition.State != Readiness::Ready)
        return {std::move(composition), std::nullopt};
    if (request.Raid)
        PreferRaidSupport(candidates, request, roles, now, composition.Assignments);
    PveRunProposal proposal;
    proposal.ProfileId = request.ProfileId;
    proposal.Reservation.Run.Profile = request.Profile;
    proposal.Reservation.Run.ProfileVersion = request.ProfileVersion;
    proposal.Reservation.Run.Map = request.Map;
    proposal.Reservation.Run.Difficulty = request.Difficulty;
    proposal.Raid = request.Raid;
    proposal.Roles = std::move(roles);
    proposal.Random = request.Random;
    proposal.Composition = composition;
    for (auto const& assignment : composition.Assignments)
    {
        auto candidate = std::find_if(candidates.begin(), candidates.end(), [&](auto const& value)
                                      { return value.Actor.Ticket.Actor.Guid == assignment.Guid; });
        auto requirement = std::find_if(proposal.Roles.begin(), proposal.Roles.end(),
                                        [&](auto const& role) { return role.Slot == assignment.Slot; });
        if (candidate == candidates.end() || requirement == proposal.Roles.end() || assignment.NeedsActivation)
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
