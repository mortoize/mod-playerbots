/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveUkForgeAssistance.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <set>
#include <utility>

#include "BotActivityStore.h"
#include "CellImpl.h"
#include "Creature.h"
#include "GameTime.h"
#include "GridNotifiers.h"
#include "Group.h"
#include "Map.h"
#include "MoveSpline.h"
#include "NativeMapParty.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PveContent.h"
#include "PveNpcCombatInput.h"
#include "PveOrderedPackGoals.h"
#include "PveUkMetalworkerWindow.h"
#include "PveUkWeaponsmithWindow.h"
#include "ScriptedCreature.h"
#include "SupportAttackInterval.h"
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
    return spawn >= 125906 && spawn <= 125910 ? 24080u : 0u;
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

std::optional<PveNativeRespawnObservation> PendingForgeRespawn(Map* map, Creature* creature, std::uint32_t spawn,
                                                               std::uint32_t phase, std::size_t visited,
                                                               Milliseconds sampledAt)
{
    // A corpse can remain loaded before its timer is persisted on the map. A
    // missing grid object alone never proves death. Reject duplicates and phase swaps.
    auto const* data = sObjectMgr->GetCreatureData(spawn);
    auto const entry = OriginalEntry(spawn);
    if (!data || !data->dbData || data->mapid != map->GetId() || data->id != entry || !(data->phaseMask & phase) ||
        !(data->spawnMask & (1u << map->GetDifficulty())) || visited != (creature ? 1u : 0u))
        return std::nullopt;
    auto deadline = map->GetCreatureRespawnTime(spawn);
    if (creature)
    {
        if (creature->GetSpawnId() != spawn || creature->GetEntry() != entry || creature->GetCreatureData() != data ||
            creature->IsDuringRemoveFromWorld() || creature->GetHealth() || creature->IsInCombat() ||
            creature->GetVictim() ||
            (creature->getDeathState() != DeathState::Corpse && creature->getDeathState() != DeathState::Dead))
            return std::nullopt;
        // CreatureAI::JustExitedCombat is a no-op. The engagement bit can survive death.
        // Creature::AllLootRemovedFromCorpse can shorten the local deadline after persistence.
        // Accept only that direction of skew and use the earlier deadline.
        auto local = creature->GetRespawnTime();
        if (local <= 0 || (deadline && local > deadline))
            return std::nullopt;
        deadline = local;
    }
    auto nativeNow = GameTime::GetGameTime().count();
    if (nativeNow <= 0 || deadline <= 0)
        return std::nullopt;
    PveNativeRespawnObservation dead{{entry, spawn},
                                     data->phaseMask,
                                     sampledAt,
                                     static_cast<std::uint64_t>(nativeNow),
                                     static_cast<std::uint64_t>(deadline)};
    if (!IsPveNativeRespawnPending(dead, MonotonicNow()))
        return std::nullopt;
    return dead;
}

// Paired db_world creature 125904, 125905, 125903 / creature_template 24079.
// UtgardeKeep/utgarde_keep.cpp binds each master's instance key from its home.
bool QuietMaster(Creature& source, std::uint32_t phase)
{
    if (!CurrentMember(source, phase))
        return false;
    auto const* ai = dynamic_cast<ScriptedAI*>(source.AI());
    return ai && ai->IsAutoAttackAllowed() && !ai->IsInvincible() && !source.IsInCombat() && !source.IsEngaged() &&
           !source.IsInEvadeMode() && !source.GetVictim() && source.isTargetableForAttack() &&
           !source.HasOffhandWeaponForAttack() && source.GetAppliedAuras().empty() &&
           !source.GetCurrentSpell(CURRENT_MELEE_SPELL) && !source.GetCurrentSpell(CURRENT_GENERIC_SPELL) &&
           !source.GetCurrentSpell(CURRENT_CHANNELED_SPELL) && !source.GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL);
}

// The paired script inherits ScriptedCreature.cpp ScriptedAI::UpdateAI (white attacks only).
// Use the same shared Sunder floor and parry-haste bound as the other forge enemies.
bool AddMasterSwings(Creature& source, Player& tank, PveUkForgeTankWindow& result)
{
    auto interval = ObserveSupportAttackInterval(source, BASE_ATTACK);
    auto taken = ObservePveNpcBasicMeleeDamageStage(source, tank);
    auto chance = ObservePveNpcPhysicalCriticalChance(source, tank);
    if (!interval || !interval->ResetIntervalMs || !taken || !chance)
        return false;
    auto minimum = interval->ResetIntervalMs;
    if (!source.GetCreatureTemplate()->HasFlagsExtra(CREATURE_FLAG_EXTRA_NO_PARRY_HASTEN))
    {
        float floor = static_cast<float>(interval->BaseIntervalMs) * 0.20f;
        if (!std::isfinite(floor) || floor < 1.0f ||
            static_cast<double>(floor) > std::numeric_limits<std::int32_t>::max())
            return false;
        minimum = std::min(minimum, static_cast<std::uint32_t>(floor));
    }
    PveNpcWeaponPercentStage input{taken->Minimum, taken->Maximum};
    auto current = ObservePveNpcArmorDamageStage(source, tank, input);
    if (!current || !current->ArmorApplied || current->Armor != tank.GetArmor())
        return false;
    auto armored = PreviewPveNpcArmorDamageStage(input, source.GetLevel(), result.MinimumArmor, true);
    if (!armored)
        return false;
    auto critical = ObservePveNpcPhysicalCriticalStage(source, tank, {armored->Minimum, armored->Maximum});
    if (!critical)
        return false;
    std::uint64_t upper = std::max(armored->Maximum, critical->Maximum);
    if (chance->CrushingPossible)
        upper = std::max(upper, std::uint64_t{2} * armored->Maximum);
    result.PhysicalStage += upper * (1u + result.HorizonMs / minimum);
    if (chance->CrushingPossible && !chance->RecipientSittingOrSleeping)
        result.Nominal.reset();
    if (result.Nominal)
    {
        double normal = armored->Maximum;
        double high = std::max(armored->Maximum, critical->Maximum);
        auto weighted = normal + (high - normal) * chance->UpperPercent / 100.0;
        result.Nominal->PhysicalStage += weighted * (1u + result.HorizonMs / interval->ResetIntervalMs);
    }
    return true;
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

bool IsPveUkForgeMember(Creature& source, std::uint32_t phase) { return CurrentMember(source, phase).has_value(); }

std::optional<std::uint16_t> SelectPveUkQuietForgeGoal(PveOrderedPackSnapshot const& snapshot, Milliseconds now)
{
    auto decision = SelectPveOrderedPackGoal(snapshot, now);
    if (snapshot.Difficulty != DUNGEON_DIFFICULTY_NORMAL || decision.State != PveObjectiveState::Pending ||
        decision.InProgress)
        return std::nullopt;
    // instance_utgarde_keep.cpp sets a bit for both IN_PROGRESS and DONE. Ordered selection
    // verifies previous deaths and their masks. Reject later engagement or out-of-order death too.
    auto const* profile = FindPveContentProfile(snapshot.Content.ProfileId);
    if (!profile)
        return std::nullopt;
    for (auto const& goal : FindPveOrderedPackGoals(snapshot.Content.ProfileId, snapshot.Content.ProfileVersion))
    {
        if (goal.Id < decision.Goal)
            continue;
        auto selector = std::find_if(profile->Selectors.begin(), profile->Selectors.end(),
                                     [&](auto const& row) { return row.Symbol == goal.Selector; });
        if (selector == profile->Selectors.end() ||
            snapshot.Content.Values[std::distance(profile->Selectors.begin(), selector)] != 0u)
            return std::nullopt;
        auto live = std::find_if(snapshot.Anchors.begin(), snapshot.Anchors.end(),
                                 [&](auto const& anchor) { return anchor.Source.Spawn == goal.Anchor.Spawn; });
        if (live == snapshot.Anchors.end() || !live->Alive || !live->Targetable)
            return std::nullopt;
    }
    return decision.Goal;
}

std::optional<std::uint16_t> ObservePveUkQuietForgeGoal(Map& map, std::uint32_t phase)
{
    auto snapshot = ObservePveOrderedPackGoals(map, 1, phase);
    if (!snapshot)
        return std::nullopt;
    auto selected = SelectPveUkQuietForgeGoal(*snapshot, MonotonicNow());
    if (!selected)
        return std::nullopt;
    for (auto const& goal : FindPveOrderedPackGoals(map.GetId(), 1))
    {
        auto spawn = goal.Anchor.Spawn;
        auto range = map.GetCreatureBySpawnIdStore().equal_range(spawn);
        if (range.first == range.second)
            continue;  // ObservePveOrderedPackGoals already required a pending native respawn.
        auto* master = range.first->second;
        if (std::next(range.first) != range.second || !master || !master->IsInWorld() || master->FindMap() != &map ||
            !(master->GetPhaseMask() & phase) || master->GetScriptName() != "npc_dragonflayer_forge_master")
            return std::nullopt;
        auto const& home = master->GetHomePosition();
        auto distance = std::hypot(home.GetPositionX() - goal.Home[0], home.GetPositionY() - goal.Home[1],
                                   home.GetPositionZ() - goal.Home[2]);
        if (!std::isfinite(distance) || distance > 0.1f)
            return std::nullopt;
        if (goal.Id < *selected)
        {
            if (master->IsAlive() || !PendingForgeRespawn(&map, master, spawn, phase, 1, snapshot->SampledAt))
                return std::nullopt;
        }
        else if (!QuietMaster(*master, phase))
            return std::nullopt;
    }
    return selected;
}

bool IsPveUkForgeDamageSource(Creature& source, std::uint32_t phase)
{
    if (!CurrentMember(source, phase))
        return false;
    if (source.GetEntry() != 24079)
        return true;
    auto selected = ObservePveUkQuietForgeGoal(*source.GetMap(), phase);
    if (!selected)
        return false;
    for (auto const& goal : FindPveOrderedPackGoals(574, 1))
        if (goal.Id == *selected)
            return goal.Anchor.Spawn == source.GetSpawnId();
    return false;
}

std::optional<PveUkForgeTankWindow> ObservePveUkForgeTankWindow(std::span<Creature* const> sources, Player& tank,
                                                                std::uint32_t phase, std::uint32_t horizonMs)
{
    if (!phase || !horizonMs || horizonMs > 120000 || sources.empty() ||
        sources.size() > MaximumPveUkForgeDamageSources || !tank.IsAlive() || !tank.IsInWorld() ||
        tank.IsDuringRemoveFromWorld() || tank.IsBeingTeleported() || !(tank.GetPhaseMask() & phase))
        return std::nullopt;
    std::vector<Creature*> workers;
    std::vector<Creature*> smiths;
    Creature* master = nullptr;
    std::set<std::uint32_t> seen;
    for (auto* source : sources)
    {
        if (!source || source->FindMap() != tank.FindMap() || !source->InSamePhase(&tank) ||
            !IsPveUkForgeDamageSource(*source, phase) || !seen.insert(source->GetSpawnId()).second)
            return std::nullopt;
        if (source->GetEntry() == 24078)
            workers.push_back(source);
        else if (source->GetEntry() == 24080)
            smiths.push_back(source);
        else if (source->GetEntry() == 24079 && !master)
            master = source;
        else
            return std::nullopt;
    }
    // Keep the floating-point sums independent of the native map traversal order.
    auto bySpawn = [](Creature* left, Creature* right) { return left->GetSpawnId() < right->GetSpawnId(); };
    std::sort(workers.begin(), workers.end(), bySpawn);
    std::sort(smiths.begin(), smiths.end(), bySpawn);
    PveUkForgeTankWindow result;
    result.Nominal.emplace();
    auto addNominal = [&](std::optional<double> physical, double fire)
    {
        if (!result.Nominal)
            return;
        if (!physical || !std::isfinite(*physical) || *physical < 0.0 || !std::isfinite(fire) || fire < 0.0)
        {
            result.Nominal.reset();
            return;
        }
        result.Nominal->PhysicalStage += *physical;
        result.Nominal->FireStageWithCritical += fire;
    };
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
        addNominal(window->NominalPhysicalStageDamage, window->NominalFireStageDamageWithCritical);
    }
    for (auto* smith : smiths)
    {
        auto window = ObservePveUkWeaponsmithWindow(*smith, tank, phase, horizonMs, result.MinimumArmor);
        if (!window)
            return std::nullopt;
        result.PhysicalStage += window->ConditionalPhysicalStageDamage;
        addNominal(window->NominalPhysicalStageDamage, 0.0);
        result.ActionLostMs = std::min(horizonMs, result.ActionLostMs + window->MaximumActionLostMs);
        result.MainhandLostMs = std::min(horizonMs, result.MainhandLostMs + window->MaximumMainhandLostMs);
        result.SecondaryCleaveOpportunities += window->MaximumSecondaryCleaveOpportunities;
    }
    if (master && !AddMasterSwings(*master, tank, result))
        return std::nullopt;
    return result;
}

std::optional<std::vector<PveUkForgePatrolPoint>> ObservePveUkForgePatrolLeg(Creature const& creature)
{
    auto const* motion = creature.movespline;
    if (!creature.IsInWorld() || creature.IsDuringRemoveFromWorld() || !creature.IsAlive() ||
        creature.GetMapId() != 574 || creature.GetEntry() != 24080 || creature.GetSpawnId() == 125910 ||
        OriginalEntry(creature.GetSpawnId()) != 24080 || creature.IsInCombat() || creature.IsEngaged() || !motion ||
        !motion->Initialized() || motion->Finalized() || motion->onTransport || motion->isCyclic() ||
        motion->isFalling() || motion->isParabolic() || motion->isBoarding() || motion->HasAnimation())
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
    for (std::uint32_t spawn = 125894; spawn <= 125910; ++spawn)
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
        if (!creature || !creature->IsAlive())
        {
            auto dead = PendingForgeRespawn(map, creature, spawn, phase, visited, result.SampledAt);
            if (!dead)
                return std::nullopt;
            result.Respawns.push_back(*dead);
            continue;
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
        if (!input || input->OriginalForge.size() + input->Respawns.size() != candidates.size())
            return false;
        auto const& baseline = result.Recipients.empty() ? *input : result.Recipients.front();
        if (input->AggroRate != baseline.AggroRate || input->Respawns.size() != baseline.Respawns.size() ||
            !std::equal(input->Respawns.begin(), input->Respawns.end(), baseline.Respawns.begin(),
                        [](auto const& a, auto const& b)
                        { return a.Source.Spawn == b.Source.Spawn && a.RespawnAtSeconds == b.RespawnAtSeconds; }))
            return false;
        for (std::size_t i = 0; i < input->OriginalForge.size(); ++i)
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
    for (std::size_t i = 0; i < result.Recipients.front().OriginalForge.size(); ++i)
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
