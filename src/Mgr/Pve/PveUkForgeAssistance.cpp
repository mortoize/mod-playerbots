/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveUkForgeAssistance.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

#include "BotActivityStore.h"
#include "CellImpl.h"
#include "Creature.h"
#include "GridNotifiers.h"
#include "Group.h"
#include "Map.h"
#include "MoveSpline.h"
#include "NativeMapParty.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PveContent.h"
#include "PveUkMetalworkerWindow.h"
#include "PveUkWeaponsmithWindow.h"
#include "ThreatManager.h"
#include "World.h"

namespace PlayerbotPve
{
namespace
{
std::uint32_t OriginalEntry(std::uint32_t spawn)
{
    if (spawn >= 125894 && spawn <= 125902)
        return 24078;
    if (spawn >= 125903 && spawn <= 125905)
        return 24079;
    return spawn >= 125906 && spawn <= 125909 ? 24080u : 0u;
}

bool FinitePosition(WorldObject const& unit)
{
    return std::isfinite(unit.GetPositionX()) && std::isfinite(unit.GetPositionY()) &&
           std::isfinite(unit.GetPositionZ());
}

std::optional<PveUkForgeAssistanceMember> CurrentMember(Creature& creature, std::uint32_t phase)
{
    auto entry = OriginalEntry(creature.GetSpawnId());
    auto const* data = sObjectMgr->GetCreatureData(creature.GetSpawnId());
    auto* map = creature.FindMap();
    if (!entry || creature.GetEntry() != entry || !creature.IsInWorld() || creature.IsDuringRemoveFromWorld() || !map ||
        map->GetId() != 574 || !map->GetInstanceId() || map->GetDifficulty() > 1 || !phase ||
        !(creature.GetPhaseMask() & phase) || !creature.IsAlive() || !creature.GetHealth() ||
        !creature.GetMaxHealth() || creature.GetHealth() > creature.GetMaxHealth() || !creature.GetLevel() ||
        creature.IsControlledByPlayer() || creature.GetCharmerOrOwnerGUID() || creature.GetSpellModOwner() ||
        creature.GetTransport() || creature.GetVehicle() || creature.GetVehicleKit() || !creature.IsAIEnabled ||
        !creature.AI() || !creature.GetCreatureTemplate() || !FinitePosition(creature) || !data || !data->dbData ||
        data->id != entry || data->mapid != 574 || creature.GetCreatureData() != data || !(data->phaseMask & phase) ||
        !(data->spawnMask & (1u << map->GetDifficulty())))
        return std::nullopt;
    if ((entry == 24079 && creature.GetScriptName() != "npc_dragonflayer_forge_master") ||
        (entry != 24079 && creature.GetAIName() != "SmartAI"))
        return std::nullopt;
    auto range = map->GetCreatureBySpawnIdStore().equal_range(creature.GetSpawnId());
    std::size_t visited = 0, matches = 0;
    for (auto it = range.first; it != range.second; ++it)
    {
        if (++visited > 8 || !it->second)
            return std::nullopt;
        auto* current = it->second;
        if (!current->IsInWorld() || current->FindMap() != map || !(current->GetPhaseMask() & phase))
            continue;
        if (current != &creature || ++matches > 1)
            return std::nullopt;
    }
    if (matches != 1)
        return std::nullopt;
    return PveUkForgeAssistanceMember{creature.GetGUID().GetRawValue(),
                                      creature.GetSpawnId(),
                                      entry,
                                      creature.GetPhaseMask(),
                                      creature.GetLevel(),
                                      creature.GetHealth(),
                                      creature.GetMaxHealth(),
                                      {creature.GetPositionX(), creature.GetPositionY(), creature.GetPositionZ()}};
}

struct AssistanceVisitor
{
    Creature& Caller;
    Acore::AnyAssistCreatureInRangeCheck Native;
    std::uint16_t Visited = 0;
    bool Unknown = false;
    std::vector<Creature*> Matches;

    void Visit(CreatureMapType& objects)
    {
        for (auto it = objects.begin(); it != objects.end() && !Unknown; ++it)
        {
            if (++Visited > PveUkForgeAssistanceInput::MaximumVisited)
            {
                Unknown = true;
                return;
            }
            auto* candidate = it->GetSource();
            if (!candidate || !candidate->IsInWorld() || candidate->FindMap() != Caller.FindMap() ||
                !FinitePosition(*candidate))
            {
                Unknown = true;
                return;
            }
            if (candidate->InSamePhase(Caller.GetPhaseMask()) && Native(candidate))
            {
                if (Matches.size() == PveUkForgeAssistanceInput::MaximumCandidates)
                {
                    Unknown = true;
                    return;
                }
                Matches.push_back(candidate);
            }
        }
    }

    template <class Ignored>
    void Visit(GridRefMgr<Ignored>&)
    {
    }
};
}  // namespace

std::optional<PveUkForgeTankWindow> ObservePveUkForgeTankWindow(std::span<Creature* const> sources, Player& tank,
                                                                std::uint32_t phase, std::uint32_t horizonMs)
{
    if (!phase || !horizonMs || horizonMs > 120000 || sources.empty() || sources.size() > 13 || !tank.IsAlive() ||
        !tank.IsInWorld() || tank.IsDuringRemoveFromWorld() || tank.IsBeingTeleported() ||
        !(tank.GetPhaseMask() & phase))
        return std::nullopt;
    std::vector<Creature*> workers;
    std::set<std::uint32_t> seen;
    for (auto* source : sources)
    {
        if (!source || source->FindMap() != tank.FindMap() || !source->InSamePhase(&tank) ||
            !CurrentMember(*source, phase) || !seen.insert(source->GetSpawnId()).second)
            return std::nullopt;
        if (source->GetEntry() == 24078)
            workers.push_back(source);
        else if (source->GetEntry() != 24080)
            return std::nullopt;
    }
    PveUkForgeTankWindow result;
    result.HorizonMs = horizonMs;
    result.MinimumArmor = tank.GetArmor();
    // Sunder is shared. Each worker contributes damage, but all weaponsmiths see the same armor floor.
    for (auto* worker : workers)
    {
        auto window = ObservePveUkMetalworkerCohortWindow(*worker, tank, workers, phase, horizonMs);
        if (!window)
            return std::nullopt;
        result.MinimumArmor = std::min(result.MinimumArmor, window->MinimumConditionalArmor);
        result.PhysicalStage += window->ConditionalPhysicalStageDamage;
        result.FireStageWithCritical += window->ConditionalFireStageDamageWithCritical;
    }
    for (auto* smith : sources)
    {
        if (smith->GetEntry() != 24080)
            continue;
        auto window = ObservePveUkWeaponsmithWindow(*smith, tank, phase, horizonMs, result.MinimumArmor);
        if (!window)
            return std::nullopt;
        result.PhysicalStage += window->ConditionalPhysicalStageDamage;
        result.ActionLostMs = std::min(horizonMs, result.ActionLostMs + window->MaximumActionLostMs);
        result.MainhandLostMs = std::min(horizonMs, result.MainhandLostMs + window->MaximumMainhandLostMs);
        result.SecondaryCleaveOpportunities += window->MaximumSecondaryCleaveOpportunities;
    }
    return result;
}

std::optional<std::vector<PveUkForgePatrolPoint>> ObservePveUkForgePatrolLeg(Creature const& creature)
{
    auto const* motion = creature.movespline;
    if (!creature.IsInWorld() || creature.IsDuringRemoveFromWorld() || !creature.IsAlive() ||
        creature.GetMapId() != 574 || creature.GetEntry() != 24080 || OriginalEntry(creature.GetSpawnId()) != 24080 ||
        creature.IsInCombat() || creature.IsEngaged() || !motion || !motion->Initialized() || motion->Finalized() ||
        motion->onTransport || motion->isCyclic() || motion->isFalling() || motion->isParabolic() ||
        motion->isBoarding() || motion->HasAnimation())
        return std::nullopt;
    auto const& spline = motion->_Spline();
    auto elapsed = motion->timePassed();
    if (spline.mode() != Movement::SplineBase::ModeLinear || spline.first() < 0 || spline.last() <= spline.first() ||
        spline.last() > 256 || elapsed < 0 || elapsed >= motion->Duration())
        return std::nullopt;
    auto start = motion->ComputePosition();
    std::vector<PveUkForgePatrolPoint> points{{{start.x, start.y, start.z}, 0, 0}};
    for (auto index = spline.first() + 1; index <= spline.last(); ++index)
    {
        auto arrival = spline.length(index);
        if (arrival <= elapsed)
            continue;
        auto at = static_cast<std::uint32_t>(arrival - elapsed);
        if (at <= points.back().DepartureMs || points.size() >= PveUkForgePatrolContact::MaximumPoints ||
            at > PveUkForgePatrolContact::MaximumHorizonMs)
            return std::nullopt;
        auto const& node = spline.getPoint(index);
        points.push_back({{node.x, node.y, node.z}, at, at});
    }
    if (points.size() < 2 || !UkForgePatrolDetail::Covers(points, points.back().ArrivalMs))
        return std::nullopt;
    return points;
}

std::optional<PveUkForgeProximityInput> ObservePveUkForgeInitialProximity(Unit& recipient, std::uint32_t phase)
{
    auto* map = recipient.FindMap();
    if (!IsPveContentCoreCurrent() || !map || map->GetId() != 574 || !map->GetInstanceId() ||
        map->GetDifficulty() > 1 || !phase || !(recipient.GetPhaseMask() & phase) || !recipient.IsInWorld() ||
        recipient.IsDuringRemoveFromWorld() || !recipient.IsAlive() || !recipient.GetLevel() ||
        !recipient.GetHealth() || !recipient.GetMaxHealth() || recipient.GetHealth() > recipient.GetMaxHealth() ||
        recipient.IsInCombat() || recipient.GetVictim() || !recipient.GetThreatMgr().GetThreatenedByMeList().empty() ||
        recipient.GetTransport() || recipient.GetVehicle() || recipient.GetVehicleKit() || !FinitePosition(recipient))
        return std::nullopt;
    bool isPlayer = recipient.IsPlayer();
    auto recipientOwner = recipient.GetOwnerGUID();
    if (recipient.GetCharmerGUID() || (isPlayer && recipientOwner) ||
        (!isPlayer && (!recipient.IsCreature() || !recipientOwner.IsPlayer())))
        return std::nullopt;
    float rate = sWorld->getRate(RATE_CREATURE_AGGRO);
    if (!std::isfinite(rate) || rate < 0.0f)
        return std::nullopt;
    PveUkForgeProximityInput result;
    result.SampledAt = MonotonicNow();
    result.Map = map->GetId();
    result.Instance = map->GetInstanceId();
    result.Phase = phase;
    result.Difficulty = map->GetDifficulty();
    result.Recipient = recipient.GetGUID().GetRawValue();
    result.RecipientOwner = recipientOwner.GetRawValue();
    result.RecipientIsPlayer = isPlayer;
    result.RecipientLevel = recipient.GetLevel();
    result.RecipientPhase = recipient.GetPhaseMask();
    result.RecipientPosition = {recipient.GetPositionX(), recipient.GetPositionY(), recipient.GetPositionZ()};
    result.AggroRate = rate;
    result.OriginalForge.reserve(PveUkForgeProximityInput::MaximumSources);
    for (std::uint32_t spawn = 125894; spawn <= 125909; ++spawn)
    {
        auto range = map->GetCreatureBySpawnIdStore().equal_range(spawn);
        Creature* creature = nullptr;
        std::size_t visited = 0;
        for (auto it = range.first; it != range.second; ++it)
        {
            if (++visited > 8 || !it->second)
                return std::nullopt;
            auto* candidate = it->second;
            if (!candidate->IsInWorld() || candidate->FindMap() != map || !(candidate->GetPhaseMask() & phase))
                continue;
            if (creature)
                return std::nullopt;
            creature = candidate;
        }
        auto copied = creature ? CurrentMember(*creature, phase) : std::nullopt;
        if (!copied || creature->IsInCombat() || creature->IsEngaged() || creature->GetVictim() ||
            creature->IsInEvadeMode() || creature->GetCurrentSpell(CURRENT_MELEE_SPELL) ||
            creature->GetCurrentSpell(CURRENT_GENERIC_SPELL) || creature->GetCurrentSpell(CURRENT_CHANNELED_SPELL) ||
            creature->GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL))
            return std::nullopt;
        float radius = creature->GetAggroRange(&recipient);
        float combatDistance = creature->m_CombatDistance;
        if (!std::isfinite(radius) || radius < 0.0f || !std::isfinite(combatDistance) || combatDistance < 0.0f ||
            radius + combatDistance > 100.0f)
            return std::nullopt;
        bool aggressive = creature->HasReactState(REACT_AGGRESSIVE);
        result.OriginalForge.push_back(
            {*copied, radius, combatDistance, aggressive, aggressive && creature->CanStartAttack(&recipient)});
    }
    // Keep the copied rate consistent with all native per-source calculations.
    if (sWorld->getRate(RATE_CREATURE_AGGRO) != rate)
        return std::nullopt;
    return result;
}

std::optional<PveUkForgePartyProximityInput> ObservePveUkForgePartyProximity(Player& observer, std::uint32_t phase)
{
    constexpr auto size = PveUkForgePartyProximityInput::PartySize;
    if (!phase || !observer.FindMap() || observer.GetMapId() != 574 || !observer.GetGroup())
        return std::nullopt;
    PveUkForgePartyProximityInput result;
    result.SampledAt = MonotonicNow();
    result.Group = observer.GetGroup()->GetGUID().GetRawValue();
    auto party = EncounterHelpers::ObserveCurrentMapParty(&observer, size);
    if (!result.Group || !party || party->size() != size)
        return std::nullopt;
    std::sort(party->begin(), party->end(), [](auto* a, auto* b) { return a->GetGUID() < b->GetGUID(); });
    result.Recipients.reserve(2 * size);
    std::array<bool, PveUkForgeProximityInput::MaximumSources> candidates{};
    auto observe = [&](Unit& body)
    {
        if (body.FindMap() != observer.FindMap() || !body.InSamePhase(&observer) || !body.GetGUID() ||
            std::any_of(result.Recipients.begin(), result.Recipients.end(),
                        [&](auto const& input) { return input.Recipient == body.GetGUID().GetRawValue(); }))
            return false;
        auto input = ObservePveUkForgeInitialProximity(body, phase);
        if (!input || input->OriginalForge.size() != candidates.size())
            return false;
        auto const& baseline = result.Recipients.empty() ? *input : result.Recipients.front();
        if (input->AggroRate != baseline.AggroRate)
            return false;
        for (std::size_t i = 0; i < candidates.size(); ++i)
        {
            auto const& member = input->OriginalForge[i];
            auto const& original = baseline.OriginalForge[i].Source;
            if (member.Source.Guid != original.Guid || member.Source.Spawn != original.Spawn ||
                !(body.GetPhaseMask() & member.Source.Phase & phase))
                return false;
            candidates[i] |= member.NativeProximityCandidate;
        }
        result.Recipients.push_back(std::move(*input));
        return true;
    };
    for (auto* member : *party)
    {
        auto pet = member->GetPetGUID();
        auto const& controlled = member->m_Controlled;
        if (controlled.size() != (pet ? 1u : 0u) || !observe(*member))
            return std::nullopt;
        if (!pet)
            continue;
        auto* guardian = EncounterHelpers::FindNativeMainGuardian(*member);
        if (!guardian || !guardian->m_Controlled.empty() || !observe(*guardian))
            return std::nullopt;
    }
    if (MonotonicNow() - result.SampledAt > PveUkForgeProximityInput::MaximumAgeMs)
        return std::nullopt;
    for (std::size_t i = 0; i < candidates.size(); ++i)
        if (candidates[i])
            result.CurrentCandidates.push_back(result.Recipients.front().OriginalForge[i].Source);
    return result;
}

std::optional<PveUkForgeAssistanceInput> ObservePveUkForgeInitialAssistance(Creature& caller, Player& recipient,
                                                                            std::uint32_t phase)
{
    auto source = CurrentMember(caller, phase);
    if (!IsPveContentCoreCurrent() || !source || caller.IsInCombat() || caller.IsEngaged() || caller.IsInEvadeMode() ||
        !caller.isTargetableForAttack() || !caller.IsHostileTo(&recipient) ||
        caller.GetCurrentSpell(CURRENT_MELEE_SPELL) || caller.GetCurrentSpell(CURRENT_GENERIC_SPELL) ||
        caller.GetCurrentSpell(CURRENT_CHANNELED_SPELL) || caller.GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL) ||
        !recipient.IsInWorld() || recipient.IsDuringRemoveFromWorld() || !recipient.IsAlive() ||
        !recipient.GetHealth() || !recipient.GetMaxHealth() || recipient.GetHealth() > recipient.GetMaxHealth() ||
        !recipient.GetLevel() || recipient.IsInCombat() || recipient.GetCharmerOrOwnerGUID() ||
        recipient.GetTransport() || recipient.GetVehicle() || recipient.GetVehicleKit() ||
        recipient.FindMap() != caller.FindMap() || !(recipient.GetPhaseMask() & phase) ||
        !caller.InSamePhase(&recipient) || !FinitePosition(recipient))
        return std::nullopt;
    float radius = sWorld->getFloatConfig(CONFIG_CREATURE_FAMILY_ASSISTANCE_RADIUS);
    auto delay = sWorld->getIntConfig(CONFIG_CREATURE_FAMILY_ASSISTANCE_DELAY);
    auto period = sWorld->getIntConfig(CONFIG_CREATURE_FAMILY_ASSISTANCE_PERIOD);
    if (!std::isfinite(radius) || radius < 0.0f || radius > 100.0f || delay > 120000 || period > 120000)
        return std::nullopt;
    PveUkForgeAssistanceInput result;
    result.SampledAt = MonotonicNow();
    result.Map = caller.GetMapId();
    result.Instance = caller.GetInstanceId();
    result.Phase = phase;
    result.Difficulty = caller.GetMap()->GetDifficulty();
    result.Caller = *source;
    result.Recipient = recipient.GetGUID().GetRawValue();
    result.RecipientLevel = recipient.GetLevel();
    result.RecipientPhase = recipient.GetPhaseMask();
    result.RecipientPosition = {recipient.GetPositionX(), recipient.GetPositionY(), recipient.GetPositionZ()};
    result.Radius = radius;
    result.DelayMs = delay;
    result.PeriodMs = period;
    result.CallerExtraFlags = caller.GetCreatureTemplate()->flags_extra;
    if (radius == 0.0f)
        return result;
    // At most four native object grids intersect this <=100m search square. Terrain creation
    // alone does not establish object-data completeness; never turn skipped grids into absence.
    for (float dx : {-radius, radius})
        for (float dy : {-radius, radius})
        {
            float x = caller.GetPositionX() + dx, y = caller.GetPositionY() + dy;
            if (!Acore::IsValidMapCoord(x, y, caller.GetPositionZ()) || !caller.GetMap()->IsGridLoaded(x, y))
                return std::nullopt;
        }
    AssistanceVisitor visitor{caller, Acore::AnyAssistCreatureInRangeCheck(&caller, &recipient, radius)};
    Cell::VisitObjects(&caller, visitor, radius);
    if (visitor.Unknown)
        return std::nullopt;
    result.Visited = visitor.Visited;
    std::set<std::uint64_t> guids;
    std::set<std::uint32_t> spawns;
    for (auto* candidate : visitor.Matches)
    {
        auto copied = CurrentMember(*candidate, phase);
        if (!copied || copied->Spawn == source->Spawn || !guids.insert(copied->Guid).second ||
            !spawns.insert(copied->Spawn).second)
            return std::nullopt;
        result.CurrentEligible.push_back(*copied);
    }
    std::sort(result.CurrentEligible.begin(), result.CurrentEligible.end(),
              [](auto const& left, auto const& right) { return left.Guid < right.Guid; });
    return result;
}
}  // namespace PlayerbotPve
