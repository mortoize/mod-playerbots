/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveRouteApproach.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <set>

#include "CellImpl.h"
#include "Creature.h"
#include "DynamicObject.h"
#include "GameObject.h"
#include "GameTime.h"
#include "GridNotifiers.h"
#include "Group.h"
#include "GroupRosterStore.h"
#include "InstanceScript.h"
#include "LFG.h"
#include "Map.h"
#include "MotionMaster.h"
#include "MoveSpline.h"
#include "ObjectMgr.h"
#include "PathGenerator.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotMgr.h"
#include "PveCombatStrategyConstraints.h"
#include "PveGroundMovement.h"
#include "PveMusterClearance.h"
#include "PveNexusSpheres.h"
#include "PveNpcCombatInput.h"
#include "PveOnyxiaRoute.h"
#include "PveOnyxiaWarderContact.h"
#include "PveOnyxiaWarderPolicy.h"
#include "PveOpeningPackGoals.h"
#include "PveOpeningPull.h"
#include "PveOrderedPackGoals.h"
#include "PveReadinessRuntime.h"
#include "PveRoleEquipmentConstraints.h"
#include "PveRunMapRuntime.h"
#include "PveUkFirstFloor.h"
#include "PveUkForgeChasePair.h"
#include "PveUkForgeDamage.h"
#include "PveUkForgeBudget.h"
#include "PveUkForgePatrol.h"
#include "PveUkGallery.h"
#include "PveUkHallProgress.h"
#include "PveUkPrince.h"
#include "SmartAI.h"
#include "SmartScript.h"
#include "SpellAuras.h"
#include "SpellHistory.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "SupportCriticalHealStage.h"
#include "SupportDirectHealTakenStage.h"
#include "SupportMageDamageDoneStage.h"
#include "SupportMageDamageTakenStage.h"
#include "SupportReservations.h"
#include "SupportSpellModifierEligibility.h"
#include "ThreatManager.h"
#include "WaitForAttackStrategy.h"
#include "WaypointMgr.h"
#include "World.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
double DistanceToPath(std::array<float, 3> const& point, PveGroundPathObservation const& path)
{
    double nearest = std::numeric_limits<double>::max();
    auto previous = path.Start;
    for (auto const& next : path.Points)
    {
        double dx = next[0] - previous[0], dy = next[1] - previous[1], dz = next[2] - previous[2];
        double length = dx * dx + dy * dy + dz * dz;
        double t = length > 0 ? std::clamp(((point[0] - previous[0]) * dx + (point[1] - previous[1]) * dy +
                                            (point[2] - previous[2]) * dz) /
                                               length,
                                           0.0, 1.0)
                              : 0;
        nearest = std::min(nearest, std::hypot(point[0] - (previous[0] + t * dx), point[1] - (previous[1] + t * dy),
                                               point[2] - (previous[2] + t * dz)));
        previous = next;
    }
    return nearest;
}

// Refine only the speed allowance for verified idle spawns or stationary throws. The
// native start-attack veto, full aggro radius, reaches and buffer stay in force.
bool ForgeMotionClear(Player& observer, Creature& enemy, PveGroundPathObservation const& path, float margin)
{
    // A verified idle worker has no independent travel to add to the
    // distance already measured against the entire member spline.
    if (observer.GetMap()->GetDifficulty() != DUNGEON_DIFFICULTY_NORMAL ||
        !IsPveUkForgeMember(enemy, observer.GetPhaseMask()) || enemy.IsEngaged() || enemy.GetVictim() ||
        enemy.IsInEvadeMode() || enemy.m_CombatDistance != 0.0f || enemy.CanStartAttack(&observer))
        return false;
    if (enemy.GetEntry() == 24080 && enemy.GetSpawnId() != 125910)
    {
        if (path.Length != 0 || path.Points.size() != 1 || path.Points.front() != path.Start || !observer.IsStopped() ||
            observer.GetExactDist(path.Start[0], path.Start[1], path.Start[2]) > 0.01f)
            return false;
        auto leg = ObservePveUkForgePatrolLeg(enemy);
        return leg && PveForgePatrolMissesStationary(*leg, path.Start, margin);
    }
    auto const* data = enemy.GetCreatureData();
    return (enemy.GetEntry() == 24078 || enemy.GetSpawnId() == 125910 ||
            (enemy.GetEntry() == 24079 && (enemy.GetSpawnId() == 125905 || enemy.GetSpawnId() == 125903))) &&
           data && data->movementType == IDLE_MOTION_TYPE && data->wander_distance == 0 &&
           enemy.GetWanderDistance() == 0 && enemy.GetDefaultMovementType() == IDLE_MOTION_TYPE &&
           !enemy.GetMotionMaster()->empty() &&
           enemy.GetMotionMaster()->GetCurrentMovementGeneratorType() == IDLE_MOTION_TYPE && enemy.IsStopped() &&
           enemy.movespline && enemy.movespline->Finalized() &&
           enemy.GetExactDist(data->posX, data->posY, data->posZ) <= 0.1f;
}

bool ForgeWalkClear(Creature& worker, PveGroundPathObservation const& path, float margin)
{
    auto const* walk = sWaypointMgr->GetPath(1259090);
    if (!walk || walk->Nodes.size() != 8 || worker.GetWaypointPath() != walk->Id ||
        worker.GetDefaultMovementType() != WAYPOINT_MOTION_TYPE)
        return false;
    std::array<std::array<float, 3>, 8> points{};
    for (unsigned i = 0; i < points.size(); ++i)
    {
        auto const& node = walk->Nodes[i];
        if (node.Id != i + 1 || node.EventId || node.SmoothTransition || !node.SplinePoints.empty() ||
            node.MoveType != WAYPOINT_MOVE_TYPE_WALK || !Acore::IsValidMapCoord(node.X, node.Y, node.Z))
            return false;
        points[i] = {node.X, node.Y, node.Z};
    }
    return PveForgeWalkSeparated(points, path.Points, margin);
}

struct Clearance
{
    Player& Observer;
    PveGroundPathObservation const& Path;
    std::uint64_t Group = 0;
    std::span<std::uint64_t const> IntendedGuards;
    bool ForgeMotion = false;
    bool Regroup = false;
    bool ForgeExit = false;
    std::uint64_t FrozenBoss = 0;
    PveOwnedRunFrame const* ReturningParty = nullptr;
    bool DrakeStaging = false;
    Creature* IncomingKeeper = nullptr;
    bool FollowingRegroup = false;
    std::size_t Visited = 0;
    bool Blocked = false;
    bool Unknown = false;
    std::string_view Reason = "clear";
    std::uint64_t Blocker = 0;

    void Stop(std::string_view reason, WorldObject& object, bool uncertain = false)
    {
        Reason = reason;
        Blocker = object.GetGUID().GetRawValue();
        Unknown = uncertain;
        Blocked = !uncertain;
    }

    void Check(WorldObject& object)
    {
        if (!object.IsInWorld() || !object.InSamePhase(&Observer))
            return;
        auto distance = DistanceToPath({object.GetPositionX(), object.GetPositionY(), object.GetPositionZ()}, Path);
        if (!std::isfinite(distance))
        {
            Stop("nonfinite-object-distance", object, true);
            return;
        }
        if (auto* unit = object.ToUnit())
        {
            if (!unit->IsAlive())
                return;
            if (unit->IsInCombat() && distance <= 50.0)
            {
                // Only a return during the exact ongoing fight may pass its
                // five current players and two known opponents. Never apply
                // this exception to a pre-pull route or a different combatant.
                if (IsUkReturnCombatant(ReturningParty, IntendedGuards, unit->GetGUID().GetRawValue(), unit->IsPlayer(),
                                        unit->IsCreature()))
                    return;
                Stop("nearby-native-combat", object);
                return;
            }
            if (auto* player = unit->ToPlayer())
            {
                if (!player->GetGroup() || player->GetGroup()->GetGUID().GetRawValue() != Group)
                    Stop("foreign-player", object);
                return;
            }
            auto* creature = unit->ToCreature();
            if (FrozenBoss && creature && Observer.GetMapId() == 576 &&
                creature->GetGUID().GetRawValue() == FrozenBoss && creature->GetEntry() == 26723 &&
                creature->HasUnitFlag(UNIT_FLAG_NON_ATTACKABLE) && creature->HasAura(47854) &&
                !creature->IsInCombat() && !creature->GetVictim() && creature->IsStopped())
                return;
            bool entryNpc = creature && IsPveCurrentUkEntryQuestGiver(Observer, *creature);
            // The original fixed entry NPC may be faction-hostile while its actual native
            // reaction is passive. Its unscripted, unowned, idle metadata is checked above.
            // Any combat, reaction, script, control, motion or source change restores normal clearance.
            if (entryNpc && creature->HasReactState(REACT_PASSIVE))
                return;
            if (unit->IsHostileTo(&Observer) || Observer.IsHostileTo(unit))
            {
                if (!creature)
                {
                    Stop("noncreature-hostile", object);
                    return;
                }
                // Only the separately checked contact may be excluded. A stationary ranged
                // group still checks its native proximity and the current patrol leg.
                if (std::find(IntendedGuards.begin(), IntendedGuards.end(), creature->GetGUID().GetRawValue()) !=
                    IntendedGuards.end())
                    return;
                // Only an enemy walks this prediction. Every player has a separate
                // stationary clearance check. Never use assistance for a player path.
                if (IncomingKeeper && IsPveUkIdleHallSource(Observer, *creature))
                {
                    float radius = sWorld->getFloatConfig(CONFIG_CREATURE_FAMILY_ASSISTANCE_RADIUS);
                    if (PveUkKeeperSeparated(IncomingKeeper->GetSpawnId(), creature->GetSpawnId(), radius, distance) &&
                        !Acore::AnyAssistCreatureInRangeCheck(IncomingKeeper, &Observer, radius)(creature))
                        return;
                }
                float aggro = std::max(creature->GetAggroRange(&Observer), creature->GetAttackDistance(&Observer));
                float motionMargin = entryNpc ? 0.0f : creature->GetSpeed(MOVE_RUN);
                float margin = aggro + creature->GetCombatReach() + Observer.GetCombatReach() + 2.0f;
                if (!std::isfinite(margin) || !std::isfinite(motionMargin) || aggro < 0 || motionMargin < 0)
                    Stop("unknown-native-aggro", object, true);
                else if (ForgeMotion && Path.Length > 0 && creature->GetEntry() == 24080 &&
                         creature->GetSpawnId() == 125909 && Observer.GetMapId() == 574 &&
                         Observer.GetMap()->GetDifficulty() == DUNGEON_DIFFICULTY_NORMAL &&
                         !ForgeWalkClear(*creature, Path, margin))
                    Stop("native-aggro-clearance", object);
                else if (Regroup && ForgeMotion && distance <= margin && creature->GetEntry() == 24078 &&
                         Observer.m_Controlled.empty() &&
                         (FollowingRegroup || (Observer.IsStopped() &&
                          Observer.GetExactDist(Path.Start[0], Path.Start[1], Path.Start[2]) <= 0.01f)) &&
                         ForgeMotionClear(Observer, *creature, Path, margin) &&
                         PveForgeOutwardRegroup(
                             {creature->GetPositionX(), creature->GetPositionY(), creature->GetPositionZ()}, aggro,
                             Path.Start, Path.Points, creature->GetSpawnId()))
                    return;
                else if (distance <= margin)
                    Stop("native-aggro-clearance", object);
                else if (distance <= margin + motionMargin)
                {
                    // Only the extra run-speed allowance is in question here.
                    // Never applies to the approach, combat return or other maps.
                    if (DrakeStaging && IsPveUkIdleHallSource(Observer, *creature))
                        return;
                    // After 125903 dies the route goal becomes Keleseth. Keep the
                    // same native idle proof for the four remaining exit workers.
                    // Neither the aggro margin above nor a moving patrol can be waived.
                    bool exitWorker =
                        ForgeExit && PveForgeExitWorker(creature->GetEntry(), creature->GetSpawnId(),
                                                        {creature->GetPositionX(), creature->GetPositionY(),
                                                         creature->GetPositionZ()});
                    if ((!ForgeMotion && !exitWorker) || !ForgeMotionClear(Observer, *creature, Path, margin))
                        Stop("native-aggro-clearance", object);
                }
            }
            else if (creature && !entryNpc && creature->GetScriptId() && distance <= 50.0)
                Stop("friendly-scripted-actor", object);
        }
        else if (object.GetTypeId() == TYPEID_DYNAMICOBJECT)
            Stop("native-persistent-effect", object);
        else if (auto* sphere = object.ToGameObject();
                 FrozenBoss && sphere && Observer.GetMapId() == 576 && sphere->GetGoType() == GAMEOBJECT_TYPE_GOOBER &&
                 sphere->GetSpawnId() >= 65547 && sphere->GetSpawnId() <= 65549 &&
                 sphere->GetEntry() == 188526 + (sphere->GetSpawnId() - 65547) && sphere->GetGameObjectData() &&
                 sphere->GetGameObjectData()->dbData && !sphere->GetOwnerGUID() && sphere->GetGOInfo() &&
                 sphere->GetGOInfo()->AIName == "SmartGameObjectAI")
            return;
        else if (auto* go = object.ToGameObject(); go && distance <= 15.0)
            switch (go->GetGoType())
            {
                case GAMEOBJECT_TYPE_DOOR:
                case GAMEOBJECT_TYPE_TRAP:
                case GAMEOBJECT_TYPE_TRANSPORT:
                case GAMEOBJECT_TYPE_MO_TRANSPORT:
                case GAMEOBJECT_TYPE_GOOBER:
                case GAMEOBJECT_TYPE_DESTRUCTIBLE_BUILDING:
                    Stop("native-interactive-object", object);
                    break;
                default:
                    break;
            }
    }

    template <class Container>
    void Scan(Container& objects)
    {
        for (auto it = objects.begin(); it != objects.end(); ++it)
        {
            if (Blocked || Unknown)
                return;
            if (++Visited > 256)
            {
                Unknown = true;
                Reason = "object-scan-limit";
                return;
            }
            if (auto* object = it->GetSource())
                Check(*object);
        }
    }
    void Visit(CreatureMapType& objects) { Scan(objects); }
    void Visit(PlayerMapType& objects) { Scan(objects); }
    void Visit(GameObjectMapType& objects) { Scan(objects); }
    void Visit(DynamicObjectMapType& objects) { Scan(objects); }
    template <class Ignored>
    void Visit(GridRefMgr<Ignored>&)
    {
    }
};

bool Clear(Player& player, PveGroundPathObservation const& path, std::uint64_t group,
           PveRouteApproachDiagnostic* diagnostic, std::span<std::uint64_t const> intendedGuards = {},
           bool forgeMotion = false, bool regroup = false, bool forgeExit = false, std::uint64_t frozenBoss = 0,
           PveOwnedRunFrame const* returningParty = nullptr, bool drakeStaging = false,
           Creature* incomingKeeper = nullptr, PveGroundMovementTask const* regroupMotion = nullptr)
{
    auto fail = [&](std::string_view reason, std::uint64_t blocker = 0)
    {
        if (diagnostic)
            *diagnostic = {reason, player.GetGUID().GetRawValue(), blocker};
        return false;
    };
    auto* map = player.FindMap();
    if (!map || path.Points.empty() || path.Length > 40.0f || intendedGuards.size() > 2)
        return fail("clearance-path-shape");
    for (auto const& point : path.Points)
        for (auto x : {-80.0f, 80.0f})
            for (auto y : {-80.0f, 80.0f})
                if (!map->IsGridLoaded(point[0] + x, point[1] + y))
                    return fail("object-grid-not-loaded");
    auto const& scripts = sObjectMgr->GetAllAreaTriggerScriptData();
    if (scripts.size() > 4096)
        return fail("area-trigger-scan-limit");
    for (auto const& [id, script] : scripts)
    {
        auto const* trigger = sObjectMgr->GetAreaTrigger(id);
        if (!trigger)
            return fail("area-trigger-metadata");
        if (trigger->map != map->GetId())
            continue;
        double radius =
            std::max<double>(trigger->radius, std::hypot(trigger->length, trigger->width, trigger->height) * 0.5);
        if (!std::isfinite(radius) || radius < 0 ||
            DistanceToPath({trigger->x, trigger->y, trigger->z}, path) <= radius + 3.0)
            return fail("scripted-area-trigger");
    }
    Clearance clearance{player,  path,      group,      intendedGuards, forgeMotion,
                        regroup, forgeExit, frozenBoss, returningParty, drakeStaging, incomingKeeper};
    if (regroupMotion)
    {
        // Keep checking the entire original path, including the tight start. Reapplying
        // the stationary launch predicate here revokes a legitimate escape on the next tick.
        std::array here{player.GetPositionX(), player.GetPositionY(), player.GetPositionZ()};
        if (!regroup || !forgeMotion || !FollowsPveRegroupPath(player, *regroupMotion, path) ||
            !(DistanceToPath(here, path) <= 0.25))
            return fail("regroup-spline");
        clearance.FollowingRegroup = true;
    }
    Cell::VisitObjects(path.Start[0], path.Start[1], map, clearance, 80.0f);
    if (clearance.Blocked || clearance.Unknown)
        return fail(clearance.Reason, clearance.Blocker);
    return true;
}

bool ClearDrakeStaging(Player& member, PveGroundPathObservation const& path, std::uint64_t group)
{
    return Clear(member, path, group, nullptr, {}, false, false, false, 0, nullptr, true);
}
}  // namespace

PveOpeningApproachObservation ObservePveUkOpeningApproachGeometry(Map& map, PveStagedRunFrame const& frame,
                                                                  PveRunMapReadiness const& report,
                                                                  std::span<Player* const> players,
                                                                  std::optional<std::array<float, 3>> fixedDestination)
{
    PveOpeningApproachObservation result;
    auto now = MonotonicNow();
    if (players.size() != 5 || frame.Members.size() != players.size() || !frame.Entrance ||
        map.GetId() != frame.ProfileId || map.GetInstanceId() != frame.Instance ||
        map.GetDifficulty() != frame.Difficulty || report.Cohesion != Readiness::Ready ||
        EvaluatePveUkOpeningEncounterGate(report, frame, now) != Readiness::Ready || !report.OpeningPartyEstimate ||
        !IsPveUkOpeningPartyEstimateCurrent(report, frame, now))
        return result;
    result.Reason = "estimate_sources";
    auto const& estimate = *report.OpeningPartyEstimate;
    if (estimate.Damage.size() != 3 || !estimate.HealingCaster.IsValid() || !estimate.HealingSpell)
        return result;
    auto blocked = [&]
    {
        result.State = Readiness::NotReady;
        return result;
    };
    result.Reason = "current_cohort";
    Player* tank = nullptr;
    Player* healer = nullptr;
    for (std::size_t index = 0; index < players.size(); ++index)
    {
        auto* player = players[index];
        auto const& member = frame.Members[index];
        auto* ai = player ? sPlayerbotsMgr.GetLifecycleAI(player) : nullptr;
        if (!player || !ai || CapturePveActor(player, ai) != member.Actor.Ticket.Actor || player->FindMap() != &map ||
            !player->GetGroup() || player->GetGroup()->GetGUID().GetRawValue() != frame.Group ||
            player->GetSubGroup() != member.Actor.Subgroup || !player->IsInWorld() ||
            player->IsDuringRemoveFromWorld() || player->IsBeingTeleported() || ai->GetMaster())
            return result;
        auto& state = ai->GetSupportState();
        if (state.ControlEpoch() != member.Actor.AiControlEpoch ||
            state.SpatialEpoch() != member.Actor.AiSpatialEpoch ||
            state.CaptureControlAuthority() != member.Actor.ControlAuthority ||
            state.CapturePveAuthority() != member.Actor.Authority)
            return result;
        if (!player->IsAlive() || player->IsInCombat() || player->GetVictim() || player->IsCrowdControlled() ||
            player->HasUnitState(UNIT_STATE_NOT_MOVE) || player->IsInFlight() || player->IsFlying() ||
            player->isSwimming() || player->IsMounted() || player->GetTransport() || player->GetVehicle() ||
            player->GetCharmerGUID() || !player->IsStandState())
            return blocked();
        auto reach = player->GetCombatReach();
        auto height = player->GetCollisionHeight();
        if (!std::isfinite(reach) || reach <= 0 || reach > 20 || !std::isfinite(height) || height <= 0 || height > 20)
            return result;
        if (member.Role == Role::Tank)
            tank = player;
        if (member.Role == Role::Healer && member.Actor.Ticket.Actor == estimate.HealingCaster)
            healer = player;
    }
    if (!tank || !healer)
        return result;
    result.Reason = "current_guard_pair";
    std::array<Creature*, 2> guards{};
    std::array<std::uint64_t, 2> guardGuids{};
    auto expectedGuards = FindPveOpeningPackMembers(frame.ProfileId, frame.ProfileVersion);
    if (expectedGuards.size() != guards.size())
        return result;
    for (std::size_t index = 0; index < guards.size(); ++index)
    {
        auto const& expected = expectedGuards[index];
        auto anchor = std::find_if(
            report.OpeningPackSource->Anchors.begin(), report.OpeningPackSource->Anchors.end(), [&](auto const& value)
            { return value.Source.Entry == expected.Source.Entry && value.Source.Spawn == expected.Source.Spawn; });
        if (anchor == report.OpeningPackSource->Anchors.end())
            return result;
        auto* guard = map.GetCreature(ObjectGuid(anchor->Guid));
        if (!guard || guard->GetEntry() != expected.Source.Entry || guard->GetSpawnId() != expected.Source.Spawn ||
            !guard->IsInWorld() || guard->FindMap() != &map || !guard->InSamePhase(tank) || !guard->IsAlive() ||
            guard->IsControlledByPlayer() || guard->GetOwnerGUID() || guard->GetCharmerGUID() || guard->GetVehicle() ||
            guard->GetTransport())
            return result;
        if (guard->IsInCombat() || guard->IsEvadingAttacks() || guard->IsCrowdControlled() ||
            guard->HasBreakableByDamageCrowdControlAura() || !guard->HasReactState(REACT_AGGRESSIVE) ||
            !guard->isTargetableForAttack(true, tank) || !tank->IsValidAttackTarget(guard))
            return blocked();
        auto reach = guard->GetCombatReach();
        if (!std::isfinite(reach) || reach <= 0 || reach > 20)
            return result;
        guards[index] = guard;
        guardGuids[index] = guard->GetGUID().GetRawValue();
    }
    result.Reason = "contact_endpoint";
    auto* target = guards.front();
    auto melee = tank->GetMeleeRange(target);
    auto angle = target->GetAngle(tank);
    if (!std::isfinite(melee) || melee <= 1 || melee > 40 || !std::isfinite(angle))
        return result;
    std::array<float, 3> destination{tank->GetPositionX(), tank->GetPositionY(), tank->GetPositionZ()};
    if (!tank->IsWithinMeleeRange(target))
    {
        auto distance = melee - 1.0f;
        destination = {target->GetPositionX() + std::cos(angle) * distance,
                       target->GetPositionY() + std::sin(angle) * distance, target->GetPositionZ()};
    }
    auto const& entry = frame.Entrance->Position;
    if (!Acore::IsValidMapCoord(destination[0], destination[1], destination[2]) || destination[2] < 0 ||
        destination[2] > 45 ||
        std::hypot(destination[0] - entry[0], destination[1] - entry[1], destination[2] - entry[2]) > 300)
        return result;
    result.Reason = "supporter_clearance_or_range";
    for (std::size_t index = 0; index < players.size(); ++index)
    {
        auto* player = players[index];
        auto const& member = frame.Members[index];
        if (member.Role == Role::Tank)
            continue;
        PveGroundPathObservation point;
        point.Start = {player->GetPositionX(), player->GetPositionY(), player->GetPositionZ()};
        point.Points.push_back(point.Start);
        result.DiagnosticActor = player->GetGUID().GetRawValue();
        PveRouteApproachDiagnostic clearance;
        if (!Clear(*player, point, frame.Group, &clearance))
        {
            result.Reason = clearance.Reason;
            result.DiagnosticTarget = clearance.Blocker;
            return blocked();
        }
        if (member.Role != Role::Damage)
            continue;
        auto contribution = std::find_if(estimate.Damage.begin(), estimate.Damage.end(),
                                         [&](auto const& value) { return value.Caster == member.Actor.Ticket.Actor; });
        if (contribution == estimate.Damage.end())
            return result;
        auto const* info = sSpellMgr->GetSpellInfo(contribution->LearnedSpell);
        if (!info || !player->HasActiveSpell(info->Id))
            return result;
        for (auto* guard : guards)
        {
            auto maximum = ObserveSupportSpellMaximumRange(*player, *guard, *info);
            if (!maximum || *maximum <= 0.5f)
                return result;
            result.DiagnosticTarget = guard->GetGUID().GetRawValue();
            result.DiagnosticRange = *maximum - 0.5f;
            result.DiagnosticDistance = player->GetExactDist(guard);
            result.Reason = "supporter-target-domain";
            if (!player->InSamePhase(guard) || !player->IsValidAttackTarget(guard))
                return blocked();
            result.Reason = "supporter-spell-range";
            if (!player->IsWithinCombatRange(guard, *maximum - 0.5f))
                return blocked();
            result.Reason = "supporter-target-los";
            if (!player->IsWithinLOSInMap(guard))
                return blocked();
        }
    }
    result.Reason = "healer_range_or_los";
    auto const* heal = sSpellMgr->GetSpellInfo(estimate.HealingSpell);
    if (!heal || !healer->HasActiveSpell(heal->Id))
        return result;
    auto maximum = ObserveSupportSpellMaximumRange(*healer, *tank, *heal);
    if (!maximum || *maximum <= 0.5f)
        return result;
    if (!healer->IsValidAssistTarget(tank) || !healer->IsWithinLOSInMap(tank) ||
        healer->GetExactDist(destination[0], destination[1], destination[2]) > *maximum - 0.5f ||
        !map.isInLineOfSight(healer->GetPositionX(), healer->GetPositionY(),
                             healer->GetPositionZ() + healer->GetCollisionHeight(), destination[0], destination[1],
                             destination[2] + tank->GetCollisionHeight(), healer->GetPhaseMask() & tank->GetPhaseMask(),
                             LINEOFSIGHT_ALL_CHECKS, VMAP::ModelIgnoreFlags::Nothing))
        return blocked();
    result.Reason = "tank_path_or_clearance";
    result.DiagnosticActor = tank->GetGUID().GetRawValue();
    result.DiagnosticTarget = target->GetGUID().GetRawValue();
    result.DiagnosticRange = 0;
    result.DiagnosticDistance = tank->GetExactDist(target);
    if (tank->IsWithinMeleeRange(target))
    {
        PveGroundPathObservation point;
        point.Start = {tank->GetPositionX(), tank->GetPositionY(), tank->GetPositionZ()};
        point.Points.push_back(point.Start);
        if (!Clear(*tank, point, frame.Group, nullptr, guardGuids))
            return blocked();
    }
    else
    {
        // A complete native corridor selects a bounded step, then the ordinary ground
        // observer independently validates that step. Long stairs need not fit one climb test.
        auto path = ObservePveLivingRouteStep(*tank, destination, &result.Ground);
        if (path && fixedDestination)
        {
            auto const& step = *fixedDestination;
            auto remaining = std::hypot(step[0] - target->GetPositionX(), step[1] - target->GetPositionY(),
                                        step[2] - target->GetPositionZ());
            // Revalidate only our immutable earlier step. It must remain bounded, in the
            // profile floor and toward the same original guard; the full contact goal above
            // still supplies healer range/LOS and the complete native corridor.
            if (!Acore::IsValidMapCoord(step[0], step[1], step[2]) || step[2] < 0 || step[2] > 45 ||
                std::hypot(step[0] - entry[0], step[1] - entry[1], step[2] - entry[2]) > 300 ||
                tank->GetExactDist(step[0], step[1], step[2]) > 6.0f || !std::isfinite(remaining) ||
                remaining + 0.25f > tank->GetExactDist(target))
            {
                result.Reason = "contact-fixed-step-domain";
                return blocked();
            }
            path = ObservePveGroundPath(*tank, step, &result.Ground);
        }
        if (!path)
        {
            result.Reason = result.Ground.Reason;
            return result;
        }
        if (path->Length < 1.0f || path->Length > 6.0f)
        {
            result.Reason = "contact-path-length";
            return result;
        }
        if (!Clear(*tank, *path, frame.Group, nullptr, guardGuids))
            return blocked();
        result.TankPath = std::move(path);
    }
    result.SampledAt = MonotonicNow();
    if (!frame.IsCurrent(result.SampledAt) || result.SampledAt < report.SampledAt ||
        result.SampledAt - report.SampledAt > 500)
        return PveOpeningApproachObservation{};
    result.Tank = CapturePveActor(tank, sPlayerbotsMgr.GetLifecycleAI(tank));
    result.Target = target->GetGUID().GetRawValue();
    result.State = Readiness::Ready;
    result.Reason = "ready";
    return result;
}

std::optional<PveEntranceMusterObservation> ObservePveOpeningContact(
    Map& map, PveStagedRunFrame const& frame, std::optional<std::array<float, 3>> fixedDestination)
{
    auto sampledNow = MonotonicNow();
    if (!sPlayerbotAIConfig.AutonomousPveEnabled || frame.ProfileId != 574 || frame.ProfileVersion != 1 ||
        frame.Difficulty > 1 || frame.Members.size() != 5 || !frame.Entrance || !frame.IsCurrent(sampledNow))
        return std::nullopt;
    // The map updater publishes before this planner. A cached negative avoids duplicate full
    // recapture; a cached Ready still grants nothing without the independent native capture below.
    auto cached = PveRunMapStore::Instance().ReadReadiness(frame.Control, sampledNow);
    if (!cached || cached->Publication != frame.Publication || cached->State != Readiness::Ready)
        return std::nullopt;
    PveOpeningApproachObservation geometry;
    auto report = ObservePveRunMapReadiness(map, frame, MonotonicNow(), &geometry, fixedDestination);
    auto now = MonotonicNow();
    if (!report || geometry.State != Readiness::Ready || !geometry.TankPath || !geometry.SampledAt ||
        now < geometry.SampledAt || now - geometry.SampledAt > 500)
        return std::nullopt;
    auto candidate = SelectPveOpeningPullCandidate(frame, *report, geometry.Tank, now);
    if (!candidate || candidate->Target != geometry.Target)
        return std::nullopt;
    std::set<std::uint64_t> seen;
    for (auto const& reference : map.GetPlayers())
        if (auto* player = reference.GetSource())
        {
            auto member = std::find_if(frame.Members.begin(), frame.Members.end(), [&](auto const& value)
                                       { return value.Actor.Ticket.Actor.Guid == player->GetGUID().GetRawValue(); });
            if (member == frame.Members.end())
                continue;
            if (member->Role == Role::Tank)
            {
                auto* ai = sPlayerbotsMgr.GetLifecycleAI(player);
                if (!ai || WaitForAttackStrategy::ShouldWait(ai))
                    return std::nullopt;
            }
            if (!seen.insert(player->GetGUID().GetRawValue()).second || !player->IsStandState() ||
                player->IsNonMeleeSpellCast(false) || player->GetTradeData() ||
                (member->Role != Role::Tank && !player->IsStopped()))
                return std::nullopt;
        }
    auto& rosters = GroupRosterStore::Instance();
    auto roster = rosters.Snapshot(frame.Group, now);
    if (seen.size() != 5 || !roster || !rosters.IsCurrent(frame.Group, roster->Revision, now, roster->Authority))
        return std::nullopt;
    PveEntranceMusterObservation result;
    result.Source = frame;
    result.SampledAt = std::max(report->SampledAt, geometry.SampledAt);
    result.RouteGoal = candidate->Goal;
    result.OpeningPull = true;
    result.OpeningRosterAuthority = roster->Authority;
    result.Members.push_back({geometry.Tank, std::move(*geometry.TankPath)});
    return result;
}

namespace
{
bool ForgeMemberReady(Player& player, PveRunMapMember const& member, PveRunMemberReadiness const& actual,
                      PveReadinessSnapshot const& snapshot, bool retainedKeeperMove = false)
{
    auto const& expected = member.Actor;
    if (expected.Ticket.Actor != actual.Actor || actual.AssignedRole != member.Role ||
        snapshot.Ticket.Actor != actual.Actor || snapshot.PhaseMask != expected.PhaseMask || !expected.Alive ||
        expected.InCombat || expected.Ghost || expected.Paused || !player.IsAlive() || player.IsInCombat() ||
        player.GetVictim() || player.IsCrowdControlled() || player.HasUnitState(UNIT_STATE_NOT_MOVE) ||
        player.IsInFlight() || player.IsFlying() || player.isSwimming() || player.IsMounted() ||
        player.GetTransport() || player.GetVehicle() || player.GetCharmerGUID() || !player.IsStandState() ||
        player.IsNonMeleeSpellCast(false) || player.GetTradeData() ||
        (member.Role != Role::Tank && !player.IsStopped() && !retainedKeeperMove) ||
        EvaluatePveRoleEquipmentConstraints(snapshot, member.Role) != Readiness::Ready)
        return false;
    auto height = player.GetCollisionHeight();
    auto reach = player.GetCombatReach();
    if (!std::isfinite(height) || height <= 0 || height > 20 || !std::isfinite(reach) || reach <= 0 || reach > 20)
        return false;
    // The map report still evaluates entry-guard gates after the guards die. The forge
    // has its own objective, path, budget, equipment and cooldown checks below.
    for (auto const& issue : actual.Report.Issues)
        switch (issue.Reason)
        {
            case PveReadinessReason::EncounterGate:
                break;
            case PveReadinessReason::SafeMuster:
            case PveReadinessReason::PerformanceBudget:
            case PveReadinessReason::GearConfiguration:
            case PveReadinessReason::CooldownSchedule:
                if (issue.State != Readiness::Unknown)
                    return false;
                break;
            default:
                return false;
        }
    return true;
}

bool ForgeSupportReady(Player& player, PveRunMapMember const& member, Player& tank, Creature& target,
                       PveForgeContactEstimate const& estimate, std::array<float, 3> const& contact,
                       PveGroundPathObservation const& path, bool* moveCaster = nullptr)
{
    auto const& actor = member.Actor.Ticket.Actor;
    if (member.Role == Role::Damage)
    {
        auto const& damage = estimate.Damage->Damage;
        auto found =
            std::find_if(damage.begin(), damage.end(), [&](auto const& value) { return value.Caster == actor; });
        if (found == damage.end() || !found->ManaFits || player.getClass() != CLASS_MAGE ||
            !player.IsValidAttackTarget(&target) || !player.InSamePhase(&target) || !player.IsWithinLOSInMap(&target))
            return false;
        auto const* bolt = sSpellMgr->GetSpellInfo(found->LearnedSpell);
        if (!bolt || !bolt->GetFirstRankSpell() || bolt->GetFirstRankSpell()->Id != 116 ||
            !player.HasActiveSpell(bolt->Id))
            return false;
        auto maximum = ObserveSupportSpellMaximumRange(player, target, *bolt);
        if (!maximum || *maximum <= 0.5f)
            return false;
        if (player.IsWithinCombatRange(&target, *maximum - 0.5f))
            return true;
        if (!moveCaster)
            return false;
        *moveCaster = true;  // Positioning only. Dispatch always rechecks actual combat range.
        return true;
    }
    auto const& healing = *estimate.Healing;
    if (member.Role != Role::Healer || healing.Caster != actor ||
        healing.Recipient.Guid != tank.GetGUID().GetRawValue() || !PveUkDirectHealRoot(player.getClass()) ||
        !player.IsValidAssistTarget(&tank) || !player.IsWithinLOSInMap(&tank))
        return false;
    auto const* heal = sSpellMgr->GetSpellInfo(healing.Spell);
    if (!heal || !heal->GetFirstRankSpell() ||
        heal->GetFirstRankSpell()->Id != PveUkDirectHealRoot(player.getClass()) || !player.HasActiveSpell(heal->Id))
        return false;
    auto maximum = ObserveSupportSpellMaximumRange(player, tank, *heal);
    if (!maximum || *maximum <= 0.5f || !player.IsWithinCombatRange(&tank, *maximum - 0.5f))
        return false;
    auto reachable = [&](auto const& point)
    {
        return player.GetExactDist(point[0], point[1], point[2]) <= *maximum - 0.5f &&
               player.GetMap()->isInLineOfSight(player.GetPositionX(), player.GetPositionY(),
                                                player.GetPositionZ() + player.GetCollisionHeight(), point[0], point[1],
                                                point[2] + tank.GetCollisionHeight(),
                                                player.GetPhaseMask() & tank.GetPhaseMask(), LINEOFSIGHT_ALL_CHECKS,
                                                VMAP::ModelIgnoreFlags::Nothing);
    };
    return reachable(contact) && reachable(path.Destination) &&
           std::all_of(path.Points.begin(), path.Points.end(), reachable);
}
}  // namespace

std::optional<std::vector<ForgeChasePoint>> ObservePveForgeChase(Creature& caller, ForgeChasePoint const& here)
{
    PathGenerator chase(&caller);
    chase.SetPathLengthLimit(80.0f);
    if (!chase.CalculatePath(here[0], here[1], here[2], false) || chase.GetPathType() != PATHFIND_NORMAL ||
        chase.GetPath().size() < 2 || chase.GetPath().size() > 64 || !std::isfinite(chase.getPathLength()) ||
        chase.getPathLength() > 80.0f)
        return std::nullopt;
    std::vector<std::array<float, 3>> points;
    points.reserve(chase.GetPath().size() + 2);
    points.push_back({caller.GetPositionX(), caller.GetPositionY(), caller.GetPositionZ()});
    for (auto const& point : chase.GetPath())
        points.push_back({point.x, point.y, point.z});
    points.push_back(here);
    return points;
}

std::optional<PveEntranceMusterObservation> ObservePveForgeStep(Map& map, PveStagedRunFrame const& frame,
                                                                std::uint64_t blocker,
                                                                std::optional<std::array<float, 3>> destination,
                                                                PveForgeContactEstimate& estimate,
                                                                PveRouteCapture const& capture)
{
    auto fail = [&](std::string_view reason) -> std::optional<PveEntranceMusterObservation>
    {
        estimate.Step = reason;
        return std::nullopt;
    };
    bool const projected = estimate.WorkerHelper && !estimate.Helpers && estimate.PeriodMs;
    bool const pair = estimate.WorkerHelper && (estimate.Helpers == 1 || projected) && estimate.Spawns.size() == 2;
    auto now = MonotonicNow();
    if (!sPlayerbotAIConfig.AutonomousPveEnabled || !frame.IsCurrent(now) || frame.ProfileId != 574 ||
        frame.ProfileVersion != 1 || frame.Difficulty != DUNGEON_DIFFICULTY_NORMAL || !frame.Entrance ||
        frame.Members.size() != 5 || map.GetId() != frame.ProfileId || map.GetInstanceId() != frame.Instance ||
        map.GetDifficulty() != frame.Difficulty || !blocker || blocker != estimate.Blocker || !estimate.SampledAt ||
        now < estimate.SampledAt || now - estimate.SampledAt > PveUkForgeProximityInput::MaximumAgeMs ||
        estimate.Bodies < 5 || estimate.Bodies > 10 || (!pair && (estimate.Spawns.size() != 1 || estimate.Helpers)) ||
        estimate.Direct || estimate.FirstPatrolContactMs || estimate.Budget.State != Readiness::Ready ||
        !estimate.Healing || !estimate.Damage || estimate.Damage->State != Readiness::Ready ||
        estimate.Damage->Damage.size() != 3 || !estimate.Damage->HorizonMs)
        return fail("budget-or-isolation");
    auto* native = map.ToInstanceMap();
    auto* instance = native ? native->GetInstanceScript() : nullptr;
    auto* target = map.GetCreature(ObjectGuid(blocker));
    auto* helper = pair ? map.GetCreature(ObjectGuid(estimate.WorkerHelper)) : nullptr;
    if (projected && (!pair || !target || !helper || target->GetSpawnId() != 125902 || target->GetEntry() != 24078 ||
                      !target->IsStopped() || helper->GetSpawnId() != 125901))
        return fail("projected-worker");
    if (pair && (!target || !helper || helper->GetEntry() != 24078 || !helper->IsStopped() ||
                 !IsPveForgeWorkerPair(target->GetSpawnId(), helper->GetSpawnId(), estimate.Spawns, {}) ||
                 helper->IsInCombat() || helper->IsEngaged() || helper->GetVictim() || helper->IsEvadingAttacks() ||
                 helper->IsCrowdControlled() || helper->HasBreakableByDamageCrowdControlAura() ||
                 !helper->HasReactState(REACT_AGGRESSIVE)))
        return fail("helper");
    if (!instance || instance->IsEncounterInProgress() || !target ||
        (!pair && target->GetSpawnId() != estimate.Spawns.front()) ||
        std::uint64_t{target->GetHealth()} + (helper ? helper->GetHealth() : 0) != estimate.Damage->EnemyHealth ||
        target->IsInCombat() || target->IsEngaged() || target->GetVictim() || target->IsEvadingAttacks() ||
        target->IsCrowdControlled() || target->HasBreakableByDamageCrowdControlAura() ||
        !target->HasReactState(REACT_AGGRESSIVE))
        return fail("source");

    // Recheck headless sessions, group membership, claims and AI epochs on every execution.
    // The tank may have left its original staging point since the first blocked group path.
    auto const& snapshots = capture.Members;
    auto const& report = capture.Report;
    if (!report || report->Cohesion != Readiness::Ready || report->OpeningActorControl != Readiness::Ready ||
        report->Members.size() != 5 || snapshots.size() != 5 || !report->OpeningPackSource ||
        report->OpeningPack.State != PveObjectiveState::Satisfied ||
        report->Encounter.State != PveObjectiveState::Pending || report->Encounter.Goal != 1 ||
        report->Encounter.InProgress || report->OrderedPacks.State != PveObjectiveState::Pending ||
        report->OrderedPacks.InProgress || !IsPveOpeningPackReportCurrent(*report, frame, now) ||
        !IsPveForgePullTarget(report->OrderedPacks.Goal, target->GetEntry(), target->GetSpawnId(),
                              estimate.FirstPatrolAlive) ||
        !IsPveUkForgeDamageSource(*target, report->OpeningPackSource->Phase) ||
        ObservePveUkQuietForgeGoal(map, report->OpeningPackSource->Phase) != report->OrderedPacks.Goal)
        return fail("objective");
    std::array<Player*, 5> players{};
    Player* tank = nullptr;
    std::size_t visited = 0;
    for (auto const& reference : map.GetPlayers())
    {
        if (++visited > 128)
            return fail("player-limit");
        auto* player = reference.GetSource();
        if (!player)
            continue;
        auto member = std::find_if(frame.Members.begin(), frame.Members.end(), [&](auto const& value)
                                   { return value.Actor.Ticket.Actor.Guid == player->GetGUID().GetRawValue(); });
        if (member == frame.Members.end())
            continue;
        auto index = member - frame.Members.begin();
        if (players[index] || !ForgeMemberReady(*player, *member, report->Members[index], snapshots[index]))
            return fail("readiness");
        players[index] = player;
        if (member->Role == Role::Tank)
        {
            auto* ai = sPlayerbotsMgr.GetLifecycleAI(player);
            if (!ai || WaitForAttackStrategy::ShouldWait(ai) || player->getClass() != CLASS_WARRIOR ||
                estimate.Healing->Recipient != member->Actor.Ticket.Actor)
                return fail("strategy");
            tank = player;
        }
    }
    if (!tank || std::find(players.begin(), players.end(), nullptr) != players.end() ||
        !target->isTargetableForAttack(true, tank) || !tank->IsValidAttackTarget(target) ||
        tank->IsWithinMeleeRange(target))
        return fail("contact");
    if (!tank->IsWithinLOSInMap(target))
        return fail("tank-los");

    auto reach = target->GetCombatReach();
    auto melee = tank->GetMeleeRange(target);
    auto angle = target->GetAngle(tank);
    if (!std::isfinite(reach) || reach <= 0 || reach > 20 || !std::isfinite(melee) || melee <= 1 || melee > 40 ||
        !std::isfinite(angle))
        return fail("reach");
    std::array<float, 3> contact{target->GetPositionX() + std::cos(angle) * (melee - 1.0f),
                                 target->GetPositionY() + std::sin(angle) * (melee - 1.0f), target->GetPositionZ()};
    auto const& entry = frame.Entrance->Position;
    auto onFloor = [&](auto const& point)
    {
        return Acore::IsValidMapCoord(point[0], point[1], point[2]) && point[2] >= 0 && point[2] <= 45 &&
               std::hypot(point[0] - entry[0], point[1] - entry[1], point[2] - entry[2]) <= 300;
    };
    if (!onFloor(contact))
        return fail("floor");
    auto path = ObservePveLivingRouteStep(*tank, contact);
    if (!path)
        return fail("route");
    // A real ranged pull needs no movement into the neighbours' aggro margin. Check
    // the stationary tank and all four support positions against every other hostile.
    auto const* info = sSpellMgr->GetSpellInfo(PveHeroicThrow);
    auto maximum = info ? ObserveSupportSpellMaximumRange(*tank, *target, *info) : std::nullopt;
    std::array<float, 3> here{tank->GetPositionX(), tank->GetPositionY(), tank->GetPositionZ()};
    bool ranged = tank->IsStopped() && (!destination || *destination == here) && tank->HasActiveSpell(PveHeroicThrow) &&
                  info && tank->GetSpellHistory()->IsReady(info) && !tank->GetSpellHistory()->HasGlobalCooldown(info) &&
                  maximum && *maximum > 0.5f && tank->IsWithinCombatRange(target, *maximum - 0.5f);
    if (info)
        estimate.ThrowCooldownMs = tank->GetSpellHistory()->GetRemainingCooldown(info);
    // Never trade the stationary opening for a walk into a moving patrol.
    if ((target->GetSpawnId() == 125906 || target->GetSpawnId() == 125909) && !ranged)
        return fail("patrol-await-throw");
    // A linked pull must be made from rest. Do not waive the secondary
    // contact's native clearance for the tank, supporters or their guardians.
    if (helper &&
        (!ranged || !IsPveUkForgeDamageSource(*helper, report->OpeningPackSource->Phase) ||
         !helper->isTargetableForAttack(true, tank) || !tank->IsValidAttackTarget(helper) ||
         !tank->IsWithinLOSInMap(helper) ||
         !ObservePveLivingRouteStep(*tank, {helper->GetPositionX(), helper->GetPositionY(), helper->GetPositionZ()})))
        return fail("helper-contact");
    // As in ChaseMovementGenerator, project toward the victim's centre. Keep the unshortened
    // path as an upper envelope. Never clear a possible future helper based on LOS at launch.
    bool const movingThrow = ranged && target->GetEntry() == 24080 && !target->IsStopped();
    if (ranged && (estimate.PeriodMs || movingThrow))
    {
        float radius = sWorld->getFloatConfig(CONFIG_CREATURE_FAMILY_ASSISTANCE_RADIUS);
        if (!std::isfinite(radius) || radius < 0 || radius > 100)
            return fail("assistance-radius");
        if (radius > 0)
        {
            auto scene = ObservePveUkForgeInitialProximity(*tank, report->OpeningPackSource->Phase);
            if (!scene)
                return fail("assistance-scene");
            // The first assistance call is made at impact, even with no
            // periodic repeats. Do not silently include new helpers in the budget.
            if (movingThrow)
            {
                auto leg = ObservePveUkForgePatrolLeg(*target);
                if (!leg || !info)
                    return fail("throw-patrol-unknown");
                for (auto const& candidate : scene->OriginalForge)
                {
                    if (candidate.Source.Entry != 24078)
                        continue;
                    auto* other = map.GetCreature(ObjectGuid(candidate.Source.Guid));
                    if (!other || other->GetSpawnId() != candidate.Source.Spawn)
                        return fail("assistance-scene");
                    if (other == helper || !other->CanAssistTo(target, tank))
                        continue;
                    if (!other->IsStopped() || !PveForgeThrowMissesHelper(*leg, candidate.Source.Position, radius,
                                                                          tank->GetExactDist(target), info->Speed))
                    {
                        estimate.SecondaryBlocker = candidate.Source.Guid;
                        return fail("throw-flight-assistance");
                    }
                }
            }
            for (auto* caller : {target, helper})
            {
                if (!caller || !estimate.PeriodMs)
                    continue;
                auto points = ObservePveForgeChase(*caller, here);
                if (!points)
                    return fail("assistance-chase-path");
                for (auto const& candidate : scene->OriginalForge)
                {
                    auto* other = map.GetCreature(ObjectGuid(candidate.Source.Guid));
                    if (!other || other->GetSpawnId() != candidate.Source.Spawn)
                        return fail("assistance-scene");
                    if (other == target || other == helper || !other->CanAssistTo(caller, tank))
                        continue;
                    if (!PveForgeChaseSeparated(*points, candidate.Source.Position, radius))
                    {
                        estimate.SecondaryBlocker = candidate.Source.Guid;
                        return fail("periodic-assistance");
                    }
                }
            }
        }
    }
    if (ranged)
    {
        path->Start = path->Destination = here;
        path->Points = {here};
        path->Length = 0.0f;
        contact = here;
        PveRouteApproachDiagnostic clearance;
        if (!onFloor(here) || !Clear(*tank, *path, frame.Group, &clearance, std::span{&blocker, 1}, true))
        {
            estimate.SecondaryBlocker = clearance.Blocker;
            return fail("stationary-tank");
        }
    }
    else
    {
        if (destination)
        {
            auto const& point = *destination;
            if (!onFloor(point) || tank->GetExactDist(point[0], point[1], point[2]) > 6.0f)
                return fail("distance");
            path = ObservePveGroundPath(*tank, point);
        }
        if (!path || path->Length < 1.0f || path->Length > 6.0f || !onFloor(path->Destination) ||
            !std::all_of(path->Points.begin(), path->Points.end(), onFloor) ||
            target->GetExactDist(path->Destination[0], path->Destination[1], path->Destination[2]) + 0.25f >
                tank->GetExactDist(target) ||
            !Clear(*tank, *path, frame.Group, nullptr, std::span{&blocker, 1}))
            return fail("clearance");
    }

    for (std::size_t i = 0; i < players.size(); ++i)
    {
        auto* player = players[i];
        if (player == tank)
            continue;
        PveGroundPathObservation point;
        point.Start = {player->GetPositionX(), player->GetPositionY(), player->GetPositionZ()};
        point.Points.push_back(point.Start);
        estimate.SupportBlocker = player->GetGUID().GetRawValue();
        // The exact intended patrol is already checked for current party aggro and
        // predicted contact on its current leg. Keep a reach buffer for stationary ranged pulls.
        auto intended = ranged ? std::span<std::uint64_t const>{&blocker, 1} : std::span<std::uint64_t const>{};
        float aggro = std::max(target->GetAggroRange(player), target->GetAttackDistance(player));
        if (ranged && (!std::isfinite(aggro) || aggro < 0 ||
                       player->GetExactDist(target) <= aggro + player->GetCombatReach() + reach + 2.0f))
            return fail("support-proximity");
        PveRouteApproachDiagnostic clearance;
        if (!onFloor(point.Start) || !Clear(*player, point, frame.Group, &clearance, intended, ranged))
        {
            estimate.SecondaryBlocker = clearance.Blocker;
            return fail("support-clearance");
        }
        if (helper && !ForgeSupportReady(*player, frame.Members[i], *tank, *helper, estimate, contact, *path))
            return fail("helper-support");
        if (!ForgeSupportReady(*player, frame.Members[i], *tank, *target, estimate, contact, *path))
            return fail("support");
        estimate.SupportBlocker = 0;
    }
    auto& rosters = GroupRosterStore::Instance();
    auto roster = rosters.Snapshot(frame.Group, MonotonicNow());
    if (!roster || ObserveOpeningCooldownSchedule(frame, players, MonotonicNow()) != Readiness::Ready)
        return fail("cooldown");
    now = MonotonicNow();
    if (!frame.IsCurrent(now) || !rosters.IsCurrent(frame.Group, roster->Revision, now, roster->Authority) ||
        !IsPveOpeningPackReportCurrent(*report, frame, now) || now < estimate.SampledAt ||
        now - estimate.SampledAt > PveUkForgeProximityInput::MaximumAgeMs)
        return fail("authority");
    PveEntranceMusterObservation result;
    result.Source = frame;
    result.SampledAt = estimate.SampledAt;
    result.RouteGoal = report->OrderedPacks.Goal;
    result.OpeningPull = true;
    result.OpeningRosterAuthority = roster->Authority;
    result.Members.push_back({estimate.Healing->Recipient, std::move(*path)});
    estimate.Step = ranged ? "heroic-throw" : "planned";
    result.PullSpell = ranged ? PveHeroicThrow : 0;
    return result;
}

namespace
{
bool UkFirstFloorPoint(std::array<float, 3> const& point)
{
    return point[0] >= 120 && point[0] <= 425 && point[1] >= -90 && point[1] <= 280 && point[2] >= 0 && point[2] <= 45;
}

std::optional<PveNativeRespawnObservation> FirstFloorRespawn(Map& map, PveNativeSpawnAnchor source, Creature* unit,
                                                             std::uint32_t phase, Milliseconds now)
{
    auto deadline = map.GetCreatureRespawnTime(source.Spawn);
    if (unit)
    {
        auto local = unit->GetRespawnTime();
        if (unit->IsAlive() || unit->GetHealth() || unit->IsInCombat() || unit->GetVictim() ||
            (unit->getDeathState() != DeathState::Corpse && unit->getDeathState() != DeathState::Dead) || local <= 0 ||
            (deadline && local > deadline))
            return std::nullopt;
        deadline = local;
    }
    auto seconds = GameTime::GetGameTime().count();
    if (deadline <= 0 || seconds <= 0)
        return std::nullopt;
    PveNativeRespawnObservation observation{source, phase, now, static_cast<std::uint64_t>(seconds),
                                            static_cast<std::uint64_t>(deadline)};
    return IsPveNativeRespawnPending(observation, now) ? std::optional{observation} : std::nullopt;
}

bool FirstDrakePairDown(Map& map, Player& observer)
{
    auto const stamp = MonotonicNow();
    for (auto source : {PveNativeSpawnAnchor{24083, 125953}, PveNativeSpawnAnchor{24082, 1971381}})
    {
        auto [first, last] = map.GetCreatureBySpawnIdStore().equal_range(source.Spawn);
        auto* unit = first == last ? nullptr : first->second;
        if (first != last && (!unit || std::next(first) != last || unit->FindMap() != &map ||
                              !unit->InSamePhase(&observer) || unit->GetEntry() != source.Entry))
            return false;
        auto respawn = FirstFloorRespawn(map, source, unit, observer.GetPhaseMask(), stamp);
        if (!respawn || respawn->RespawnAtSeconds <= respawn->NativeNowSeconds + 10)
            return false;
    }
    return true;
}

bool FirstFloorMastersDown(Map& map, PveRunMapReadiness const& report, Milliseconds now)
{
    if (!report.OpeningPackSource || report.OrderedPacks.State != PveObjectiveState::Satisfied ||
        report.OrderedPackAnchors.size() + report.OrderedPackRespawns.size() != 3)
        return false;
    auto phase = report.OpeningPackSource->Phase;
    auto goals = FindPveOrderedPackGoals(574, 1);
    if (goals.size() != 3)
        return false;
    // The mask is set on engagement too. The ordered observer already checks each original
    // DB home and mask. A living master or a loaded corpse about to respawn invalidates the route.
    for (auto const& goal : goals)
    {
        auto range = map.GetCreatureBySpawnIdStore().equal_range(goal.Anchor.Spawn);
        auto* master = range.first == range.second ? nullptr : range.first->second;
        if (range.first != range.second &&
            (std::next(range.first) != range.second || !master || !master->IsInWorld() ||
             master->IsDuringRemoveFromWorld() || master->FindMap() != &map || !(master->GetPhaseMask() & phase) ||
             master->GetSpawnId() != goal.Anchor.Spawn || master->GetEntry() != goal.Anchor.Entry ||
             master->GetScriptName() != "npc_dragonflayer_forge_master"))
            return false;
        if (!FirstFloorRespawn(map, goal.Anchor, master, phase, now))
            return false;
    }
    return true;
}

// Reuse the same native predicate as Creature::CallAssistance. Unknown helpers, including
// a creature outside the pinned hall set, must never disappear from the clearance result.
struct DrakeAssistScan
{
    Acore::AnyAssistCreatureInRangeCheck Native;
    Creature& Caller;
    std::set<std::uint64_t> Helpers;
    unsigned Visited = 0;
    bool Unknown = false;

    void Visit(CreatureMapType& objects)
    {
        for (auto it = objects.begin(); it != objects.end(); ++it)
        {
            auto* candidate = it->GetSource();
            if (++Visited > 256 || !candidate || !candidate->IsInWorld() || candidate->FindMap() != Caller.FindMap())
            {
                Unknown = true;
                return;
            }
            if (candidate->InSamePhase(&Caller) && Native(candidate))
                Helpers.insert(candidate->GetGUID().GetRawValue());
        }
    }

    template <class Ignored>
    void Visit(GridRefMgr<Ignored>&)
    {
    }
};

// Paired smart_scripts 24084/0, Spell.dbc 42702 and Creature::CallAssistance.
// No summoned, scripted or modified variant may inherit this normal-only model.
bool GalleryGhoulEvents(Creature& unit)
{
    auto* ai = dynamic_cast<SmartAI*>(unit.AI());
    auto const* script = ai ? ai->GetScript() : nullptr;
    auto const* data = unit.GetCreatureData();
    if (!data || unit.GetScriptId() || !script || script->GetEvents().size() != 1 ||
        !unit.HasReactState(REACT_AGGRESSIVE) || unit.HasOffhandWeaponForAttack() || !unit.GetAppliedAuras().empty() ||
        unit.m_CombatDistance != 0 || data->movementType != IDLE_MOTION_TYPE ||
        unit.GetDefaultMovementType() != IDLE_MOTION_TYPE || data->wander_distance != 0 ||
        unit.GetWanderDistance() != 0 || unit.GetMotionMaster()->empty() ||
        unit.GetMotionMaster()->GetCurrentMovementGeneratorType() != IDLE_MOTION_TYPE || !unit.movespline ||
        !unit.movespline->Finalized())
        return false;
    auto const& row = script->GetEvents().front();
    auto const& event = row.event;
    auto const& timer = event.minMaxRepeat;
    auto const& action = row.action;
    if (row.entryOrGuid != 24084 || row.source_type != SMART_SCRIPT_TYPE_CREATURE || row.link || row.event_id ||
        event.type != SMART_EVENT_UPDATE_IC || event.event_phase_mask || event.event_flags != 6 ||
        event.event_chance != 100 || timer.min != 1000 || timer.max != 2000 || timer.repeatMin != 8000 ||
        timer.repeatMax != 12000 || timer.rangeMin || timer.rangeMax || action.type != SMART_ACTION_CAST ||
        action.cast.spell != 42702 || action.cast.castFlags != SMARTCAST_INTERRUPT_PREVIOUS ||
        action.cast.triggerFlags || action.cast.targetsLimit || action.raw.param5 || action.raw.param6 ||
        row.target.type != SMART_TARGET_VICTIM || row.target.raw.param1 || row.target.raw.param2 ||
        row.target.raw.param3 || row.target.raw.param4 || row.target.x || row.target.y || row.target.z || row.target.o)
        return false;
    auto const* info = sSpellMgr->GetSpellInfo(42702);
    auto scripts = sObjectMgr->GetSpellScriptsBounds(42702);
    return info && scripts.first == scripts.second && sSpellMgr->GetSpellIdForDifficulty(42702, &unit) == 42702 &&
           info->GetDuration() == 10000 && info->Effects[0].IsEffect(SPELL_EFFECT_APPLY_AURA) &&
           info->Effects[0].ApplyAuraName == SPELL_AURA_MOD_STAT && info->Effects[0].MiscValue == STAT_STRENGTH &&
           info->Effects[0].BasePoints == -101 && info->Effects[1].IsEffect(SPELL_EFFECT_APPLY_AURA) &&
           info->Effects[1].ApplyAuraName == SPELL_AURA_MOD_DECREASE_SPEED && info->Effects[1].BasePoints == -31 &&
           !info->Effects[2].Effect;
}

bool GalleryPatrolSafe(Map& map, Creature& ghoul, std::span<Player* const> party, std::uint32_t phase, float assist,
                       std::uint32_t horizon)
{
    auto now = MonotonicNow();
    auto reserve = 2 + (horizon + PveUkOpeningPartyEstimate{}.ApproachAllowanceMs + 999) / 1000;
    Creature* overseer = nullptr;
    for (auto const& row : PveUkHallSources())
    {
        if (!IsPveUkGalleryGhoul(row.Source.Entry, row.Source.Spawn) && row.Source.Spawn != 125974)
            continue;
        auto [first, last] = map.GetCreatureBySpawnIdStore().equal_range(row.Source.Spawn);
        auto* unit = first != last ? first->second : nullptr;
        if (first != last && (!unit || std::next(first) != last || unit->FindMap() != &map ||
                              !(unit->GetPhaseMask() & phase) || unit->GetEntry() != row.Source.Entry))
            return false;
        if (!unit || !unit->IsAlive())
        {
            auto respawn = FirstFloorRespawn(map, row.Source, unit, phase, now);
            if (!respawn || respawn->RespawnAtSeconds <= respawn->NativeNowSeconds ||
                respawn->RespawnAtSeconds - respawn->NativeNowSeconds <= reserve)
                return false;
            continue;
        }
        if (unit->GetSpawnId() == 125974)
            overseer = unit;
        else if (!unit->IsStopped() || !unit->movespline || !unit->movespline->Finalized() ||
                 unit->GetDefaultMovementType() != IDLE_MOTION_TYPE || unit->GetWanderDistance() != 0 ||
                 unit->GetExactDist(row.Home[0], row.Home[1], row.Home[2]) > 0.1f)
            return false;
    }
    if (!overseer)
        return true;
    auto const* path = sWaypointMgr->GetPath(1259740);
    if (!path || path->Id != 1259740 || overseer->GetWaypointPath() != path->Id ||
        path->Nodes.size() != PveUkOverseerRoute.size() - 1 || overseer->GetFormation() ||
        overseer->GetDefaultMovementType() != WAYPOINT_MOTION_TYPE || overseer->GetMotionMaster()->empty() ||
        overseer->GetMotionMaster()->GetCurrentMovementGeneratorType() != WAYPOINT_MOTION_TYPE ||
        PveUkGalleryOutsidePatrol(overseer->GetPositionX(), overseer->GetPositionY(), 1.0f))
        return false;
    for (std::size_t i = 0; i < path->Nodes.size(); ++i)
    {
        auto const& node = path->Nodes[i];
        auto const& expected = PveUkOverseerRoute[i + 1];
        auto deviation = std::hypot(node.X - expected[0], node.Y - expected[1], node.Z - expected[2]);
        if (node.Id != i + 1 || node.EventId || node.Velocity != 0 || node.Delay || node.SmoothTransition ||
            node.MoveType != WAYPOINT_MOVE_TYPE_WALK || !node.SplinePoints.empty() || !std::isfinite(deviation) ||
            deviation > 0.1f)
            return false;
    }
    if (!PveUkGalleryOutsidePatrol(ghoul.GetPositionX(), ghoul.GetPositionY(),
                                   assist + ghoul.GetCombatReach() + overseer->GetCombatReach() + 2.0f))
        return false;
    for (auto* player : party)
    {
        float aggro = overseer->GetAggroRange(player), distance = overseer->GetAttackDistance(player);
        auto margin = std::max(aggro, distance) + player->GetCombatReach() + overseer->GetCombatReach() + 2.0f;
        if (!std::isfinite(aggro) || !std::isfinite(distance) || aggro < 0 || distance < 0 ||
            !PveUkGalleryOutsidePatrol(player->GetPositionX(), player->GetPositionY(), margin))
            return false;
    }
    return true;
}

std::optional<PveEntranceMusterObservation> ObserveGalleryThrow(Map& map, PveStagedRunFrame const& frame,
                                                                PveRouteCapture const& capture,
                                                                std::span<Player* const> party, Player& tank,
                                                                PveUkHallProgress const& hall)
{
    auto now = MonotonicNow();
    auto const& report = capture.Report;
    if (!report || frame.ProfileId != 574 || frame.ProfileVersion != 1 || !frame.IsCurrent(now) ||
        frame.Difficulty != DUNGEON_DIFFICULTY_NORMAL || map.GetDifficulty() != frame.Difficulty ||
        report->Publication != frame.Publication || report->Control != frame.Control ||
        report->Cohesion != Readiness::Ready || report->OpeningActorControl != Readiness::Ready ||
        report->Encounter.State != PveObjectiveState::Pending || report->Encounter.Goal != 2 ||
        report->Encounter.InProgress || !report->SampledAt || now < report->SampledAt ||
        now - report->SampledAt > 250 || party.size() != 5 || report->Members.size() != 5 ||
        capture.Members.size() != 5 || frame.Members.size() != 5 || !tank.IsStopped() ||
        tank.getClass() != CLASS_WARRIOR || !PlayerbotAI::IsTank(&tank) ||
        !PveUkGalleryContact(hall, tank.GetGUID().GetRawValue(), frame.Instance, now))
        return std::nullopt;
    auto const& contact = hall.Blockers.front();
    auto* target = map.GetCreature(ObjectGuid(contact.Guid));
    if (!target || target->GetEntry() != contact.Source.Entry || target->GetSpawnId() != contact.Source.Spawn ||
        !GalleryGhoulEvents(*target) || tank.IsWithinMeleeRange(target) || !tank.IsValidAttackTarget(target) ||
        !target->isTargetableForAttack(true, &tank) || !tank.IsWithinLOSInMap(target))
        return std::nullopt;

    auto ready = [](Player& player, SpellInfo const* info)
    {
        return info && player.HasActiveSpell(info->Id) && player.GetSpellHistory()->IsReady(info) &&
               !player.GetSpellHistory()->HasGlobalCooldown(info);
    };
    auto const* opening = sSpellMgr->GetSpellInfo(PveHeroicThrow);
    if (!ready(tank, opening) || !ready(tank, sSpellMgr->GetSpellInfo(355)))
        return std::nullopt;
    auto range = ObserveSupportSpellMaximumRange(tank, *target, *opening);
    if (!range || *range <= 0.5f || !tank.IsWithinCombatRange(target, *range - 0.5f))
        return std::nullopt;

    auto radius = sWorld->getFloatConfig(CONFIG_CREATURE_FAMILY_ASSISTANCE_RADIUS);
    if (!std::isfinite(radius) || radius < 0 || radius > 100)
        return std::nullopt;
    if (radius > 0)
    {
        for (auto dx : {-radius, radius})
            for (auto dy : {-radius, radius})
                if (!map.IsGridLoaded(target->GetPositionX() + dx, target->GetPositionY() + dy))
                    return std::nullopt;
        DrakeAssistScan scan{Acore::AnyAssistCreatureInRangeCheck(target, &tank, radius), *target, {}};
        Cell::VisitObjects(target, scan, radius);
        if (scan.Unknown || !scan.Helpers.empty())
            return std::nullopt;
    }

    auto phase = target->GetPhaseMask();
    for (std::size_t i = 0; i < party.size(); ++i)
    {
        auto* player = party[i];
        auto const& member = frame.Members[i];
        auto* ai = player ? sPlayerbotsMgr.GetLifecycleAI(player) : nullptr;
        if (!ai || ai->GetMaster() || !ai->HasStrategy("wotlk-uk", BOT_STATE_COMBAT) ||
            WaitForAttackStrategy::ShouldWait(ai) || member.Actor.Ticket.Actor.Human ||
            !ForgeMemberReady(*player, member, report->Members[i], capture.Members[i]) ||
            (member.Role == Role::Tank) != (player == &tank) || !player->IsStopped() || player->GetPetGUID() ||
            !player->m_Controlled.empty() || target->CanStartAttack(player) || !player->GetMaxHealth() ||
            std::uint64_t{player->GetHealth()} * 10 < std::uint64_t{player->GetMaxHealth()} * 9)
            return std::nullopt;
        phase &= player->GetPhaseMask();
        PveGroundPathObservation fixed;
        fixed.Start = {player->GetPositionX(), player->GetPositionY(), player->GetPositionZ()};
        fixed.Points = {fixed.Start};
        if (!WithinPveUkHall(fixed.Start) || !Clear(*player, fixed, frame.Group, nullptr))
            return std::nullopt;
    }
    if (!phase)
        return std::nullopt;
    // Confirm a native ground connection; this path is never dispatched.
    auto path = ObservePveGroundPath(tank, {target->GetPositionX(), target->GetPositionY(), target->GetPositionZ()});
    if (!path || path->Length <= 1 || path->Length > 40 ||
        !std::all_of(path->Points.begin(), path->Points.end(), WithinPveUkHall))
        return std::nullopt;

    PveForgeContactEstimate support;
    support.Damage = ObservePveUkGalleryDamage(*target, party, capture.Members, phase);
    if (!support.Damage || support.Damage->State != Readiness::Ready || support.Damage->Damage.size() != 3 ||
        support.Damage->EnemyHealth != target->GetHealth())
        return std::nullopt;
    auto horizon = support.Damage->HorizonMs;
    auto white = ObservePveNpcBasicMeleeDamageStage(*target, tank);
    auto swing = ObserveSupportAttackInterval(*target, BASE_ATTACK);
    support.Healing = ForecastPveUkForgeHealing(*report, frame, MonotonicNow(), horizon);
    if (!white || !swing || !support.Healing || !support.Healing->Casts ||
        support.Healing->Recipient.Guid != tank.GetGUID().GetRawValue() ||
        !GalleryPatrolSafe(map, *target, party, phase, radius, horizon))
        return std::nullopt;
    auto const& heal = *support.Healing;
    auto pressure = [&](auto ms)
    { return PveUkGhoulPressure(ms, swing->BaseIntervalMs, swing->ResetIntervalMs, white->Maximum); };
    auto prefix = pressure(std::min(horizon, heal.FirstHealAtMs));
    auto total = pressure(horizon);
    if (!prefix || !total)
        return std::nullopt;
    auto stationary = hall.Step;
    stationary.Destination = stationary.Start;
    stationary.Points = {stationary.Start};
    stationary.Length = 0;
    for (std::size_t i = 0; i < party.size(); ++i)
    {
        auto& player = *party[i];
        auto const& member = frame.Members[i];
        if (&player == &tank)
            continue;
        if (!ForgeSupportReady(player, member, tank, *target, support, stationary.Start, stationary))
            return std::nullopt;
        if (member.Role == Role::Healer)
        {
            if (!PlayerbotAI::IsHeal(&player) || !ready(player, sSpellMgr->GetSpellInfo(heal.Spell)))
                return std::nullopt;
        }
        else
        {
            auto const& rows = support.Damage->Damage;
            auto row = std::find_if(rows.begin(), rows.end(),
                                    [&](auto const& value) { return value.Caster == member.Actor.Ticket.Actor; });
            if (row == rows.end() || !ready(player, sSpellMgr->GetSpellInfo(row->LearnedSpell)))
                return std::nullopt;
        }
    }

    auto& store = GroupRosterStore::Instance();
    auto roster = store.Snapshot(frame.Group, MonotonicNow());
    if (!roster || ObserveOpeningCooldownSchedule(frame, party, MonotonicNow()) != Readiness::Ready)
        return std::nullopt;
    auto end = MonotonicNow();
    auto sample = std::min(report->SampledAt, hall.Step.SampledAt);
    if (end < now || end - sample > 250 || !frame.IsCurrent(end) ||
        !store.IsCurrent(frame.Group, roster->Revision, end, roster->Authority) ||
        EvaluatePveForgeBudget(tank.GetHealth(), tank.GetMaxHealth(), *prefix, *total, heal.PotentialHealingMinimum,
                               support.Damage->State, horizon, report->PartyAuraLifetimeMs, end - sample)
                .State != Readiness::Ready)
        return std::nullopt;
    PveEntranceMusterObservation result;
    result.Source = frame;
    result.SampledAt = sample;
    result.RouteGoal = 2;
    result.OpeningPull = true;
    result.OpeningRosterAuthority = roster->Authority;
    result.PullSpell = PveHeroicThrow;
    result.Members.push_back({heal.Recipient, std::move(stationary)});
    return result;
}

// SmartAI event 19 does not require the caster to be engaged. Its native
// FriendlyMissingBuffInRange checks combat on the prospective invoker.
// Reserve rage even for a lone drake while a hall handler is alive.
bool HallHandlerAlive(std::span<PveUkDrakePresence const> scene)
{
    return std::any_of(scene.begin(), scene.end(),
                       [](auto const& row) { return row.Guid && row.Source.Entry == 24082; });
}

Creature* MixedDrakeHelper(Map& map, Player& tank, PveUkDrakeContact const& contact,
                           std::span<PveUkDrakePresence const> scene, std::uint32_t phase)
{
    auto helper = PveUkMixedHelper(scene, contact.Blocker, phase, MonotonicNow());
    auto radius = sWorld->getFloatConfig(CONFIG_CREATURE_FAMILY_ASSISTANCE_RADIUS);
    if (!helper || contact.Blockers.size() != 2 || !std::isfinite(radius) || radius <= 0 || radius > 100 ||
        !IsPveUkRageTargetVerified())
        return nullptr;
    auto* unit = map.GetCreature(ObjectGuid(*helper));
    for (auto guid : {contact.Blocker, *helper})
    {
        auto* source = map.GetCreature(ObjectGuid(guid));
        auto const* data = source ? source->GetCreatureData() : nullptr;
        if (!data || !IsPveUkDrakeDamageSource(*source, phase) || source->GetFormation() ||
            source->GetHealth() != source->GetMaxHealth() || source->IsFlying() || !source->IsStopped() ||
            source->IsCrowdControlled() || source->HasBreakableByDamageCrowdControlAura() ||
            !source->HasReactState(REACT_AGGRESSIVE) || source->IsEvadingAttacks() || source->HasAura(43664) ||
            source->IsNonMeleeSpellCast(false) || !source->isTargetableForAttack(true, &tank) ||
            !tank.IsValidAttackTarget(source) || !source->IsValidAttackTarget(&tank) ||
            !tank.IsWithinLOSInMap(source) || source->GetExactDist(data->posX, data->posY, data->posZ) > 0.1f ||
            std::count(contact.Blockers.begin(), contact.Blockers.end(), guid) != 1)
            return nullptr;
    }
    if (!unit)
        return nullptr;
    // The first scan is around the actual caller. Recheck the other
    // direction too, refusing additional or unloaded assistance.
    for (float dx : {-radius, radius})
        for (float dy : {-radius, radius})
            if (!map.IsGridLoaded(unit->GetPositionX() + dx, unit->GetPositionY() + dy))
                return nullptr;
    DrakeAssistScan scan{Acore::AnyAssistCreatureInRangeCheck(unit, &tank, radius), *unit, {}};
    Cell::VisitObjects(unit, scan, radius);
    scan.Helpers.erase(contact.Blocker);
    return scan.Unknown || !scan.Helpers.empty() ? nullptr : unit;
}

// No movement or pull authority. One current rejected step, one exact blocker first,
// with native assist and direct contacts already collected by ObserveDrakeContact.
std::optional<PveUkDrakePull> ObserveDrakePull(Map& map, PveStagedRunFrame const& frame, PveRouteCapture const& capture,
                                               std::span<Player* const> party, Player& tank,
                                               PveUkDrakeContact const& contact, std::uint32_t phase,
                                               bool handlerPresent)
{
    if (!capture.Report || contact.Blockers.empty() || contact.Blockers.size() > 10 ||
        contact.Blocker == contact.Prince)
        return std::nullopt;
    PveUkDrakePull result;
    std::vector<Creature*> targets;
    for (auto guid : contact.Blockers)
    {
        auto* source = map.GetCreature(ObjectGuid(guid));
        if (!source || !IsPveUkDrakeDamageSource(*source, phase) || !tank.IsValidAttackTarget(source) ||
            !source->isTargetableForAttack() || source->IsCrowdControlled() ||
            source->HasBreakableByDamageCrowdControlAura())
            return std::nullopt;
        targets.push_back(source);
        handlerPresent |= source->GetEntry() == 24082;
    }
    auto caller = std::find_if(targets.begin(), targets.end(),
                               [&](auto* source) { return source->GetGUID().GetRawValue() == contact.Blocker; });
    if (caller == targets.end())
        return std::nullopt;
    std::rotate(targets.begin(), caller, caller + 1);
    for (auto* source : targets)
        result.Focus.push_back(source->GetSpawnId());

    // Current radius exposure only. BreathReach intentionally includes every facing:
    // the drake can turn toward the tank, and Knock Away can displace an ally later.
    for (std::size_t i = 0; i < party.size(); ++i)
    {
        auto* member = party[i];
        if (member == &tank)
            continue;
        auto exposed = [&](float radius)
        {
            return std::any_of(targets.begin(), targets.end(), [&](auto* source)
                               { return source->GetEntry() == 24083 && source->IsWithinDistInMap(member, radius); });
        };
        if (exposed(10.0f))
            result.RadialExposure.push_back(frame.Members[i].Actor.Ticket.Actor);
        if (exposed(15.0f))
            result.BreathReach.push_back(frame.Members[i].Actor.Ticket.Actor);
    }
    result.Damage = ObservePveUkDrakeDamage(targets, party, capture.Members, phase);
    auto horizon = result.Damage ? result.Damage->HorizonMs : 35000u;
    result.Healing = ForecastPveUkForgeHealing(*capture.Report, frame, MonotonicNow(), horizon);
    // Keep distinct stages rather than conflating independent maximum opportunities with
    // post-mitigation HP loss. No credit for mitigation, defensive CDs or future dispels.
    for (auto* source : targets)
    {
        auto stage = ObservePveUkDrakeStage(*source, tank, phase, horizon, handlerPresent);
        if (!stage)
        {
            result.Stages.clear();
            result.Reason = "drake-stage-unknown";
            return result;
        }
        result.Knocks = std::max(result.Knocks, stage->Events.Knocks);
        result.Stages.push_back(*stage);
    }
    if (!result.Damage || !result.Healing || !result.Healing->Casts || result.Damage->State != Readiness::Ready ||
        result.Healing->Recipient != contact.Tank)
    {
        result.Reason = !result.Damage                             ? "drake-damage-unknown"
                        : result.Damage->State != Readiness::Ready ? "drake-damage-budget"
                        : !result.Healing                          ? "drake-healing-unknown"
                        : !result.Healing->Casts                   ? "drake-no-heals"
                                                                   : "drake-heal-recipient";
        return result;
    }
    // A hypothetical tank path only. All other targets, persistent effects, interaction
    // objects and stationary party members retain their original clearance checks.
    auto* primary = targets.front();
    auto& path = result.ContactPath;
    PveGroundPathDiagnostic ground;
    PveRouteApproachDiagnostic clearance;
    path = ObservePveGroundPath(tank, {primary->GetPositionX(), primary->GetPositionY(), primary->GetPositionZ()},
                                &ground);
    if (!path && ground.Reason == "ground-endpoint" && targets.size() == 1 && primary->GetSpawnId() == 125949)
        path = ObserveUkDrakeLane(tank, *primary, ground);
    std::optional<std::string_view> rejected;
    if (!path)
        rejected = ground.Reason;
    else if (path->Length > 40 || !UkFirstFloorPoint(path->Start) ||
             !std::all_of(path->Points.begin(), path->Points.end(), UkFirstFloorPoint))
        rejected = "drake-path-bounds";
    else if (!tank.IsWithinLOSInMap(primary))
        rejected = "drake-path-los";
    else if (targets.size() > 2)
        rejected = "drake-path-target-count";
    else if (!Clear(tank, *path, frame.Group, &clearance, contact.Blockers, false, false, false, 0, nullptr, false,
                    targets.size() == 1 && PveUkExitKeeper(primary->GetSpawnId()) &&
                            frame.Difficulty == DUNGEON_DIFFICULTY_NORMAL && IsPveUkIdleHallSource(tank, *primary)
                        ? primary
                        : nullptr))
        rejected = clearance.Reason;
    if (rejected)
    {
        result.Reason = *rejected;
        path.reset();
        return result;
    }
    PveForgeContactEstimate support;
    support.Damage = result.Damage;
    support.Healing = result.Healing;
    result.SupportGeometry = Readiness::NotReady;
    bool needsMove = false;
    result.Reason = "drake-support";
    for (std::size_t i = 0; i < party.size(); ++i)
    {
        auto* player = party[i];
        if (player == &tank)
            continue;
        PveGroundPathObservation stationary;
        stationary.Start = {player->GetPositionX(), player->GetPositionY(), player->GetPositionZ()};
        stationary.Points = {stationary.Start};
        if (!ClearDrakeStaging(*player, stationary, frame.Group))
            return result;
        // The tank throws from here. The incoming path is the creature's,
        // not a movement order for the tank. The full displacement and return
        // lane is checked below before authorizing any action.
        PveGroundPathObservation launch;
        launch.Start = launch.Destination = {tank.GetPositionX(), tank.GetPositionY(), tank.GetPositionZ()};
        launch.Points = {launch.Start};
        for (auto* target : targets)
            if (!ForgeSupportReady(*player, frame.Members[i], tank, *target, support, launch.Start, launch,
                                   targets.size() == 2 ? &needsMove : nullptr))
                return result;
    }
    result.RequiresCasterMove = needsMove;
    result.SupportGeometry = needsMove ? Readiness::NotReady : Readiness::Ready;
    result.Reason = result.BreathReach.empty() && result.RadialExposure.empty() ? "drake-stages" : "drake-area-risk";
    return result;
}

// Plan all four slots before moving one supporter. Re-evaluate the whole
// formation after each arrival. No exemption for the drake on a support path.
bool CoversUkReturns(Player& member, Player& tank, Creature& drake, bool healer, SpellInfo const& info,
                     std::array<float, 3> const& position, std::span<PveGroundPathObservation const> lanes)
{
    if (lanes.empty())
        return true;
    Unit& target = healer ? static_cast<Unit&>(tank) : static_cast<Unit&>(drake);
    auto range = ObserveSupportSpellMaximumRange(member, target, info);
    if (!range || lanes.size() != 30)
        return false;
    for (auto const& lane : lanes)
    {
        if (DistanceToPath(position, lane) <= 16.0f + drake.GetCombatReach() + member.GetCombatReach())
            return false;
        for (auto const& point : lane.Points)
        {
            auto gap = std::hypot(point[0] - position[0], point[1] - position[1], point[2] - position[2]);
            if (healer ? gap > *range - 0.5f
                       : !PveUkBoltRange(gap, *range, member.GetCombatReach(), drake.GetCombatReach()))
                return false;
            if (!member.GetMap()->isInLineOfSight(position[0], position[1], position[2] + member.GetCollisionHeight(),
                                                  point[0], point[1], point[2] + target.GetCollisionHeight(),
                                                  member.GetPhaseMask() & target.GetPhaseMask(), LINEOFSIGHT_ALL_CHECKS,
                                                  VMAP::ModelIgnoreFlags::Nothing))
                return false;
        }
    }
    return true;
}

template <class Verify>
std::optional<PveUkDrakeSpread> ObserveDrakeSpread(Map& map, PveStagedRunFrame const& frame,
                                                   std::span<Player* const> party, Player& tank, Creature& target,
                                                   PveUkDrakeContact const& contact, std::array<float, 3> const& rear,
                                                   PveGroundPathObservation const& space,
                                                   PveGroundPathObservation const& incoming, Creature* partner,
                                                   Creature* handler, PveGroundPathObservation const* handlerPath,
                                                   PveUkReturnProbe const& probe, Verify verify)
{
    auto const& pull = *contact.Pull;
    std::array here{tank.GetPositionX(), tank.GetPositionY(), tank.GetPositionZ()};
    std::array source{target.GetPositionX(), target.GetPositionY(), target.GetPositionZ()};
    float reach = 0;
    for (auto* player : party)
        if (player != &tank)
            reach = std::max(reach, player->GetCombatReach() + target.GetCombatReach() +
                                        ((pull.Wall.Rear || probe.Required) ? PveUkDrakeWall::Lateral : 0.0f));
    bool const second = !partner && target.GetSpawnId() == 125949;
    auto plan = [&](int side, unsigned layout) -> std::optional<PveUkDrakeSpread>
    {
        if (party.size() != 5 || frame.Members.size() != 5)
            return std::nullopt;
        std::array<SpellInfo const*, 5> spells{};
        std::array<std::array<float, 3>, 5> slots{};
        std::array<PveUkSpreadLegs, 5> plans{};
        std::array<std::array<float, 3>, 5> positions{};
        unsigned slot = 0, damage = 0;
        bool assignedHealer = false;
        for (std::size_t i = 0; i < party.size(); ++i)
        {
            auto& player = *party[i];
            positions[i] = {player.GetPositionX(), player.GetPositionY(), player.GetPositionZ()};
            if (&player == &tank)
                continue;
            auto const& actor = frame.Members[i].Actor.Ticket.Actor;
            bool const healing = frame.Members[i].Role == Role::Healer;
            if ((healing && assignedHealer) || (!healing && frame.Members[i].Role != Role::Damage))
                return std::nullopt;
            assignedHealer |= healing;
            unsigned position = healing ? 0 : ++damage;
            auto point = second ? PveUkSecondDrakeSlot(source, rear, reach, position)
                                : PveUkDrakeSpreadSlot(source, rear, reach, layout ? position : slot, side, layout);
            if (point && layout >= 4)
                point = ObserveUkSpreadFloor(player, *point);
            ++slot;
            if (!point || !UkFirstFloorPoint(*point) || !PveUkDrakeSupportOutside(source, rear, *point, reach))
                return std::nullopt;
            auto const& dest = *point;
            bool healer = frame.Members[i].Role == Role::Healer;
            auto const& rows = pull.Damage->Damage;
            auto row = std::find_if(rows.begin(), rows.end(), [&](auto const& entry) { return entry.Caster == actor; });
            auto* spell = sSpellMgr->GetSpellInfo(healer              ? pull.Healing->Spell
                                                  : row == rows.end() ? 0u
                                                                      : row->LearnedSpell);
            if (!spell || !player.HasActiveSpell(spell->Id) || !player.GetSpellHistory()->IsReady(spell) ||
                player.GetSpellHistory()->HasGlobalCooldown(spell))
                return std::nullopt;
            Unit& recipient = healer ? static_cast<Unit&>(tank) : static_cast<Unit&>(target);
            auto range = ObserveSupportSpellMaximumRange(player, recipient, *spell);
            auto reaches = [&](auto const& p)
            {
                auto distance = std::hypot(p[0] - dest[0], p[1] - dest[1], p[2] - dest[2]);
                return range &&
                       (healer
                            ? distance <= *range - 0.5f
                            : PveUkBoltRange(distance, *range, player.GetCombatReach(), recipient.GetCombatReach())) &&
                       map.isInLineOfSight(dest[0], dest[1], dest[2] + player.GetCollisionHeight(), p[0], p[1],
                                           p[2] + recipient.GetCollisionHeight(),
                                           player.GetPhaseMask() & recipient.GetPhaseMask(), LINEOFSIGHT_ALL_CHECKS,
                                           VMAP::ModelIgnoreFlags::Nothing);
            };
            if (!PveUkDrakeCoversLane(healer, here, rear, space.Points, source, incoming.Points, reaches))
                return std::nullopt;
            if (handler && !healer)
            {
                auto otherRange = ObserveSupportSpellMaximumRange(player, *handler, *spell);
                auto reachesHandler = [&](auto const& p)
                {
                    return otherRange &&
                           PveUkBoltRange(std::hypot(p[0] - dest[0], p[1] - dest[1], p[2] - dest[2]), *otherRange,
                                          player.GetCombatReach(), handler->GetCombatReach()) &&
                           map.isInLineOfSight(dest[0], dest[1], dest[2] + player.GetCollisionHeight(), p[0], p[1],
                                               p[2] + handler->GetCollisionHeight(),
                                               player.GetPhaseMask() & handler->GetPhaseMask(), LINEOFSIGHT_ALL_CHECKS,
                                               VMAP::ModelIgnoreFlags::Nothing);
                };
                if (!handlerPath ||
                    !std::all_of(handlerPath->Points.begin(), handlerPath->Points.end(), reachesHandler) ||
                    !std::all_of(space.Points.begin(), space.Points.end(), reachesHandler))
                    return std::nullopt;
            }
            // Keep the intended position even when the member is within
            // arrival tolerance. Every supporter still needs full coverage.
            spells[i] = spell;
            slots[i] = dest;
            if (player.GetExactDist(dest[0], dest[1], dest[2]) <= 1.0f)
                continue;
            auto path = ObservePveGroundPath(player, dest);
            if (!path || !std::all_of(path->Points.begin(), path->Points.end(), UkFirstFloorPoint) ||
                !ClearDrakeStaging(player, *path, frame.Group))
                return std::nullopt;
            auto legs = ObserveUkSpreadLegs(player, target, rear, std::move(*path));
            if (!legs)
                return std::nullopt;
            if (auto const& first = legs->Prefix)
            {
                if (!partner || !handler || handler->GetSpawnId() != 1971381 ||
                    !std::all_of(first->Points.begin(), first->Points.end(), UkFirstFloorPoint) ||
                    !ClearDrakeStaging(player, *first, frame.Group))
                    return std::nullopt;
                auto const& stop = first->Points.back();
                auto coversStop = [&](Unit& unit, auto const& p)
                {
                    auto maximum = ObserveSupportSpellMaximumRange(player, unit, *spell);
                    auto distance = std::hypot(p[0] - stop[0], p[1] - stop[1], p[2] - stop[2]);
                    return maximum &&
                           (healer
                                ? distance <= *maximum - 0.5f
                                : PveUkBoltRange(distance, *maximum, player.GetCombatReach(), unit.GetCombatReach())) &&
                           map.isInLineOfSight(stop[0], stop[1], stop[2] + player.GetCollisionHeight(), p[0], p[1],
                                               p[2] + unit.GetCollisionHeight(),
                                               player.GetPhaseMask() & unit.GetPhaseMask(), LINEOFSIGHT_ALL_CHECKS,
                                               VMAP::ModelIgnoreFlags::Nothing);
                };
                std::array other{handler->GetPositionX(), handler->GetPositionY(), handler->GetPositionZ()};
                if ((healer && !coversStop(tank, here)) ||
                    (!healer && (!coversStop(target, source) || !coversStop(*handler, other))))
                    return std::nullopt;
            }
            plans[i] = std::move(*legs);
        }
        auto visible = [&](std::size_t j, auto const& a, std::size_t i, auto const& b)
        {
            return map.isInLineOfSight(a[0], a[1], a[2] + party[j]->GetCollisionHeight(), b[0], b[1],
                                       b[2] + party[i]->GetCollisionHeight(),
                                       party[j]->GetPhaseMask() & party[i]->GetPhaseMask(), LINEOFSIGHT_ALL_CHECKS,
                                       VMAP::ModelIgnoreFlags::Nothing);
        };
        auto next = PveUkSpreadNext(plans, positions, visible);
        if (!next || slot != 4 || !assignedHealer || damage != 3)
            return std::nullopt;
        // A missing fourth slot, bad walk or broken cohesion needs no
        // projected knockback paths and no per-point spell LOS queries.
        if (!verify())
            return std::nullopt;
        if (probe.Required)
            for (std::size_t i = 0; i < party.size(); ++i)
                if (party[i] != &tank &&
                    (!spells[i] || !CoversUkReturns(*party[i], tank, target, frame.Members[i].Role == Role::Healer,
                                                    *spells[i], slots[i], probe.Paths)))
                    return std::nullopt;
        auto& move = plans[*next];
        auto& path = move.Prefix ? *move.Prefix : *move.Complete;
        PveUkDrakeSpread first{
            contact.Blocker, source, here, {frame.Members[*next].Actor.Ticket.Actor, std::move(path)}};
        if (partner && handler)
        {
            first.Helper = partner->GetGUID().GetRawValue();
            first.HandlerPosition = {handler->GetPositionX(), handler->GetPositionY(), handler->GetPositionZ()};
        }
        return first;
    };
    if (second)
        return plan(-1, 4);
    for (unsigned layout = 0; layout < PveUkDrakeLayouts; ++layout)
        for (int side : {1, -1})
        {
            if (auto spread = plan(side, layout))
                return spread;
            if (probe.Attempted && !probe.Ready)
                return std::nullopt;  // The same tank lanes are required for every layout.
        }
    return std::nullopt;
}

std::optional<PveEntranceMusterObservation> ObserveDrakeThrow(Map& map, PveStagedRunFrame const& frame,
                                                              PveRouteCapture const& capture,
                                                              std::span<Player* const> party, Player& tank,
                                                              Creature& target, PveUkDrakeContact& contact,
                                                              std::span<PveUkDrakePresence const> scene)
{
    if (!contact.Pull)
        return std::nullopt;
    auto& pull = *contact.Pull;
    pull.Admission = "drake-source";
    auto const& report = *capture.Report;
    bool const handler = IsPveUkHandler(contact.Source.Entry, contact.Source.Spawn);
    if (handler)
    {
        auto const* data = target.GetCreatureData();
        if (!data || target.GetFormation() || target.GetEntry() != contact.Source.Entry ||
            target.GetSpawnId() != contact.Source.Spawn || target.GetHealth() != target.GetMaxHealth() ||
            target.GetExactDist(data->posX, data->posY, data->posZ) > 0.1f || !target.IsValidAttackTarget(&tank))
            return std::nullopt;
    }
    auto phase = report.OpeningPackSource->Phase;
    auto* partner = contact.Blockers.size() == 2 ? MixedDrakeHelper(map, tank, contact, scene, phase) : nullptr;
    bool const rage = HallHandlerAlive(scene);
    if ((pull.SupportGeometry != Readiness::Ready &&
         !(partner && pull.RequiresCasterMove && pull.SupportGeometry == Readiness::NotReady)) ||
        !pull.ContactPath || !pull.RadialExposure.empty() || !pull.BreathReach.empty())
    {
        pull.Admission = pull.Reason;
        return std::nullopt;
    }
    if (rage && !IsPveUkRageTargetVerified())
    {
        pull.Admission = "drake-rage-target";
        return std::nullopt;
    }
    pull.Admission = "drake-helper-or-actor";
    if ((!handler && contact.Source.Entry != 24083) ||
        (!partner && (contact.Blockers.size() != 1 || contact.Blockers.front() != contact.Blocker)) ||
        report.Cohesion != Readiness::Ready || target.HasAura(43664) || !target.IsStopped() || target.IsFlying() ||
        target.IsEvadingAttacks() || !target.HasReactState(REACT_AGGRESSIVE) || target.IsNonMeleeSpellCast(false) ||
        !target.isTargetableForAttack(true, &tank) || tank.getClass() != CLASS_WARRIOR ||
        tank.IsWithinMeleeRange(&target))
        return std::nullopt;
    pull.Admission = "drake-incomplete-window";
    if (pull.Stages.size() != contact.Blockers.size() || !pull.Damage || !pull.Healing || !pull.Healing->Casts ||
        pull.Damage->Damage.size() != 3 || pull.Damage->State != Readiness::Ready ||
        std::uint64_t{target.GetHealth()} + (partner ? partner->GetHealth() : 0) != pull.Damage->EnemyHealth ||
        (partner && pull.Stages.back().Guid != partner->GetGUID().GetRawValue()) ||
        pull.Healing->Recipient != contact.Tank || pull.Stages.front().Guid != contact.Blocker ||
        pull.Stages.front().HorizonMs != pull.Damage->HorizonMs)
        return std::nullopt;
    auto const& full = pull.Stages.front();
    auto const& heal = *pull.Healing;
    auto window = full.HorizonMs;
    auto safeSeconds = 2 + (window + PveUkOpeningPartyEstimate{}.ApproachAllowanceMs + 999) / 1000;
    auto tooSoon = [&](PveNativeRespawnObservation const& value)
    {
        return value.RespawnAtSeconds <= value.NativeNowSeconds ||
               value.RespawnAtSeconds - value.NativeNowSeconds <= safeSeconds;
    };
    pull.Admission = "drake-respawn";
    if (std::any_of(report.OrderedPackRespawns.begin(), report.OrderedPackRespawns.end(), tooSoon) ||
        std::any_of(scene.begin(), scene.end(),
                    [&](auto const& actor) { return actor.Respawn && tooSoon(*actor.Respawn); }))
        return std::nullopt;
    if (full.ExpiredExitRage)
    {
        pull.Admission = "drake-exit-rage-respawn";
        if (!rage || partner || target.GetSpawnId() != 125948 ||
            std::count_if(scene.begin(), scene.end(),
                          [](auto const& row) { return row.Guid && row.Source.Entry == 24082; }) > 2)
            return std::nullopt;
        for (auto spawn : {1971384u, 1971385u})
            if (std::none_of(scene.begin(), scene.end(), [&](auto const& row)
                             {
                                 return row.Source.Entry == 24082 && row.Source.Spawn == spawn && !row.Guid &&
                                        row.Respawn && !tooSoon(*row.Respawn) &&
                                        IsPveNativeRespawnPending(*row.Respawn, MonotonicNow());
                             }))
                return std::nullopt;
    }
    pull.Admission = "drake-prefix-or-helper-path";
    auto firstWindow = std::min(window, heal.FirstHealAtMs);
    auto initial = ObservePveUkDrakeStage(target, tank, phase, firstWindow, rage);
    auto pressure = handler ? PveUkHandlerIncoming : rage ? PveUkRageIncoming : PveUkDrakeIncoming;
    auto prefix = initial ? pressure(*initial) : std::nullopt;
    auto total = pressure(full);
    std::optional<PveUkDrakeStage> partnerPrefix;
    std::optional<PveGroundPathObservation> otherPath;
    if (partner)
    {
        partnerPrefix = ObservePveUkDrakeStage(*partner, tank, phase, firstWindow, true);
        auto const& other = partnerPrefix;
        if (!other || !initial || tank.IsWithinMeleeRange(partner))
            return std::nullopt;
        prefix = PveUkMixedIncoming(*initial, *other);
        total = PveUkMixedIncoming(full, pull.Stages.back());
        otherPath =
            ObservePveGroundPath(tank, {partner->GetPositionX(), partner->GetPositionY(), partner->GetPositionZ()});
        if (!otherPath || otherPath->Length > 40 || !Clear(tank, *otherPath, frame.Group, nullptr, contact.Blockers) ||
            !std::all_of(otherPath->Points.begin(), otherPath->Points.end(), UkFirstFloorPoint))
            return std::nullopt;
    }
    auto now = MonotonicNow();
    if (prefix && total && initial && tank.IsStandState())
    {
        auto adjust = [&](Creature& source, PveUkDrakeStage const& shortStage, PveUkDrakeStage const& longStage)
        {
            *prefix -= ObservePveUkPressureCorrection(source, tank, shortStage);
            *total -= ObservePveUkPressureCorrection(source, tank, longStage);
        };
        adjust(target, *initial, full);
        if (partner && partnerPrefix)
            adjust(*partner, *partnerPrefix, pull.Stages.back());
    }
    pull.IncomingBeforeHeal = prefix;
    pull.IncomingTotal = total;
    auto const firstPair = frame.Difficulty == DUNGEON_DIFFICULTY_NORMAL && partner && !handler &&
                           target.GetSpawnId() == 125953 && partner->GetSpawnId() == 1971381 && rage &&
                           IsPveUkRageTargetVerified();
    auto const lifetime = firstPair ? report.NormalForgeOrFirstDrakeWindow.LifetimeMs : report.PartyAuraLifetimeMs;
    pull.AuraMs = lifetime.value_or(0);
    pull.AuraSpell = firstPair ? report.NormalForgeOrFirstDrakeWindow.Spell : report.LimitingAuraSpell;
    pull.Admission = "drake-pressure-missing";
    if (!prefix || !total)
        return std::nullopt;
    pull.Admission = "drake-stale-window";
    if (now < report.SampledAt || now < contact.SampledAt)
        return std::nullopt;
    auto age = now - std::min(report.SampledAt, contact.SampledAt);
    auto budget = EvaluatePveForgeBudget(tank.GetHealth(), tank.GetMaxHealth(), *prefix, *total,
                                         heal.PotentialHealingMinimum, pull.Damage->State, window, lifetime, age);
    if (budget.State == Readiness::Unknown)
    {
        if (age <= 500)
            pull.Admission = !lifetime || pull.AuraMs < age + window + PveUkOpeningPartyEstimate{}.ApproachAllowanceMs
                                 ? "drake-aura-window"
                                 : "drake-unknown-budget";
        return std::nullopt;
    }
    pull.HealthBeforeHeal = budget.BeforeFirstHeal;
    pull.HealthAfterReserve = budget.AfterReserve;
    if (budget.State != Readiness::Ready)
    {
        pull.Admission = budget.BeforeFirstHeal <= 0 ? "drake-before-heal" : "drake-reserve";
        return std::nullopt;
    }
    pull.Admission = "drake-throw";
    auto* ai = sPlayerbotsMgr.GetLifecycleAI(&tank);
    auto const* info = sSpellMgr->GetSpellInfo(PveHeroicThrow);
    auto ready = [](Player& player, SpellInfo const* spell)
    {
        return spell && player.HasActiveSpell(spell->Id) && player.GetSpellHistory()->IsReady(spell) &&
               !player.GetSpellHistory()->HasGlobalCooldown(spell);
    };
    auto maximum = info ? ObserveSupportSpellMaximumRange(tank, target, *info) : std::nullopt;
    if (!ai || WaitForAttackStrategy::ShouldWait(ai) || !ready(tank, info) || !maximum || *maximum <= 0.5f ||
        !tank.IsWithinCombatRange(&target, *maximum - 0.5f))
        return std::nullopt;
    std::array here{tank.GetPositionX(), tank.GetPositionY(), tank.GetPositionZ()};
    // The failed caller remains the only throw target. A helping drake,
    // not the ranged handler, defines the swept breath and knock axis.
    pull.Admission = "drake-taunt";
    auto& axis = partner && handler ? *partner : target;
    auto* ranged = partner ? (handler ? &target : partner) : nullptr;
    auto const* handlerPath = partner ? (handler ? &*pull.ContactPath : &*otherPath) : nullptr;
    auto knocks = partner && handler ? pull.Stages.back().Events.Knocks : full.Events.Knocks;
    std::array source{axis.GetPositionX(), axis.GetPositionY(), axis.GetPositionZ()};
    if (partner)
    {
        auto const* taunt = sSpellMgr->GetSpellInfo(355);
        auto rescue = taunt ? ObserveSupportSpellMaximumRange(tank, *partner, *taunt) : std::nullopt;
        if (!ready(tank, taunt) || !taunt->HasEffect(SPELL_EFFECT_ATTACK_ME) || !taunt->HasAura(SPELL_AURA_MOD_TAUNT) ||
            !rescue || *rescue <= 0.5f || !tank.IsWithinCombatRange(partner, *rescue - 0.5f))
            return std::nullopt;
    }
    pull.Admission = "drake-rear";
    PveUkReturnProbe probe;
    auto verify = [&]()
    {
        auto observe = [&]() { return ObserveUkReturnLanes(tank, axis); };
        auto clear = [&](PveGroundPathObservation const& lane)
        {
            return std::all_of(lane.Points.begin(), lane.Points.end(), UkFirstFloorPoint) &&
                   Clear(tank, lane, frame.Group, nullptr, contact.Blockers);
        };
        if (probe.Check(observe, clear))
            return true;
        pull.Admission = "drake-return-lanes";
        return false;
    };
    auto rear = PveUkDrakeRearPoint(here, source, knocks);
    if (knocks > 2)
    {
        pull.Wall = ObservePveUkDrakeWall(tank, axis, partner && handler ? pull.Stages.back() : full);
        rear = pull.Wall.Rear;
        if (!rear && firstPair && knocks == 3 && full.HorizonMs <= 22416 && !tank.HasUnitState(UNIT_STATE_ROOT))
        {
            pull.Admission = "drake-return-lanes";
            probe.Required = true;
            rear = PveUkDrakeRearPoint(here, source, 1);
        }
        if (!rear)
        {
            pull.Admission = pull.Wall.Reason;
            return std::nullopt;
        }
    }
    auto lateral = (pull.Wall.Rear || probe.Required) ? PveUkDrakeWall::Lateral : 0.0f;
    if (!rear || !UkFirstFloorPoint(*rear))
        return std::nullopt;
    auto const& incoming = partner && handler ? *otherPath : *pull.ContactPath;
    auto stationary = incoming;
    stationary.Start = stationary.Destination = here;
    stationary.Points = {here};
    stationary.Length = 0;
    pull.Admission = "drake-rear-ground";
    auto space = knocks ? ObservePveGroundPath(tank, *rear) : std::optional{stationary};
    if (!space ||
        ((pull.Wall.Rear || probe.Required) &&
         (space->Points.empty() ||
          std::hypot(space->Points.back()[0] - (*rear)[0], space->Points.back()[1] - (*rear)[1],
                     space->Points.back()[2] - (*rear)[2]) > 0.5f)) ||
        !Clear(tank, *space, frame.Group, nullptr, contact.Blockers) ||
        ((handler || partner) && !ClearDrakeStaging(tank, stationary, frame.Group)))
        return std::nullopt;
    // Refuse bent, obstructed or multi-level corridors. Ground paths are evidence,
    // never a command to walk to the drake or follow the knockback trajectory.
    PveGroundPathObservation line;
    line.Start = source;
    line.Points = {source, *rear};
    auto straight = [&](auto const& point)
    { return UkFirstFloorPoint(point) && std::abs(point[2] - here[2]) <= 1 && DistanceToPath(point, line) <= 1; };
    pull.Admission = "drake-bent-corridor";
    if (!std::all_of(incoming.Points.begin(), incoming.Points.end(), straight) ||
        !std::all_of(space->Points.begin(), space->Points.end(), straight))
        return std::nullopt;
    pull.Admission = "drake-roster";
    bool spread = pull.RequiresCasterMove;
    for (std::size_t i = 0; i < party.size(); ++i)
    {
        auto& player = *party[i];
        auto const& member = frame.Members[i];
        if (!ForgeMemberReady(player, member, report.Members[i], capture.Members[i]) || player.GetPetGUID() ||
            !player.GetMaxHealth() ||
            std::uint64_t{player.GetHealth()} * 100 <
                std::uint64_t{player.GetMaxHealth()} * (member.Role == Role::Damage ? 80 : 90))
            return std::nullopt;
        if ((!handler || partner) && &player != &tank)
            spread |= !PveUkDrakeSupportOutside(source, *rear,
                                                {player.GetPositionX(), player.GetPositionY(), player.GetPositionZ()},
                                                player.GetCombatReach() + axis.GetCombatReach() + lateral);
    }
    if (spread)
    {
        pull.Admission = "drake-spread-unavailable";
        contact.Spread = ObserveDrakeSpread(map, frame, party, tank, axis, contact, *rear, *space, incoming, partner,
                                            ranged, handlerPath, probe, verify);
        if (contact.Spread)
            pull.Admission = "drake-spreading";
        return std::nullopt;
    }
    if (!verify())
        return std::nullopt;
    auto const& lanes = probe.Paths;
    pull.Admission = "drake-support-los-or-range";
    PveForgeContactEstimate support;
    support.Damage = pull.Damage;
    support.Healing = pull.Healing;
    for (std::size_t i = 0; i < party.size(); ++i)
    {
        auto& player = *party[i];
        auto const& member = frame.Members[i];
        if (&player == &tank)
            continue;
        std::array ally{player.GetPositionX(), player.GetPositionY(), player.GetPositionZ()};
        if (((!handler || partner) &&
             !PveUkDrakeSupportOutside(source, *rear, ally,
                                       player.GetCombatReach() + axis.GetCombatReach() + lateral)) ||
            !ForgeSupportReady(player, member, tank, axis, support, *rear, *space) ||
            (ranged && !ForgeSupportReady(player, member, tank, *ranged, support, *rear, *space)))
            return std::nullopt;
        if (member.Role == Role::Healer)
        {
            auto* healing = sSpellMgr->GetSpellInfo(heal.Spell);
            if (!ready(player, healing) || !CoversUkReturns(player, tank, axis, true, *healing, ally, lanes))
                return std::nullopt;
            continue;
        }
        auto const& rows = pull.Damage->Damage;
        auto row = std::find_if(rows.begin(), rows.end(),
                                [&](auto const& entry) { return entry.Caster == member.Actor.Ticket.Actor; });
        auto const* bolt = row == rows.end() ? nullptr : sSpellMgr->GetSpellInfo(row->LearnedSpell);
        if (!ready(player, bolt) || !CoversUkReturns(player, tank, axis, false, *bolt, ally, lanes))
            return std::nullopt;
        auto covered = [&](Creature& enemy, PveGroundPathObservation const& path)
        {
            auto range = ObserveSupportSpellMaximumRange(player, enemy, *bolt);
            auto reaches = [&](auto const& point)
            {
                return range &&
                       PveUkBoltRange(player.GetExactDist(point[0], point[1], point[2]), *range,
                                      player.GetCombatReach(), enemy.GetCombatReach()) &&
                       map.isInLineOfSight(ally[0], ally[1], ally[2] + player.GetCollisionHeight(), point[0], point[1],
                                           point[2] + enemy.GetCollisionHeight(),
                                           player.GetPhaseMask() & enemy.GetPhaseMask(), LINEOFSIGHT_ALL_CHECKS,
                                           VMAP::ModelIgnoreFlags::Nothing);
            };
            return reaches(here) && reaches(*rear) && std::all_of(path.Points.begin(), path.Points.end(), reaches) &&
                   std::all_of(space->Points.begin(), space->Points.end(), reaches);
        };
        if (!covered(axis, incoming) || (ranged && !covered(*ranged, *handlerPath)))
            return std::nullopt;
    }
    pull.Admission = "drake-cooldowns";
    if (ObserveOpeningCooldownSchedule(frame, party, MonotonicNow()) != Readiness::Ready)
        return std::nullopt;
    pull.Admission = "drake-ready";
    PveEntranceMusterObservation result;
    result.Source = frame;
    result.SampledAt = contact.SampledAt;
    result.RouteGoal = 1;
    result.OpeningPull = true;
    result.OpeningRosterAuthority = contact.RosterAuthority;
    result.PullSpell = PveHeroicThrow;
    result.Members.push_back({contact.Tank, std::move(stationary)});
    return result;
}

// Paired boss_keleseth.cpp, Creature::SelectLevel, StatSystem.cpp and
// creature_template rows 23965/23970. No speculative summons, AI mutation,
// random damage rolls, partial-cleared formation or reserve cooldown credit.
std::optional<PveEntranceMusterObservation> ObservePrinceThrow(PveStagedRunFrame const& frame,
                                                               PveRouteCapture const& capture,
                                                               std::span<Player* const> party, Player& tank,
                                                               Creature& boss, PveUkDrakeContact const& contact,
                                                               std::span<PveUkDrakePresence const> scene)
{
    auto const& report = *capture.Report;
    auto phase = report.OpeningPackSource->Phase;
    // Normal templates only. Heroic uses 31672/31635 and custom 2000-point ticks.
    if (frame.Difficulty != DUNGEON_DIFFICULTY_NORMAL || !boss.FindMap() || boss.FindMap()->IsHeroic() ||
        contact.PrinceClearance != Readiness::Ready || !contact.TankPath || contact.Blocker != contact.Prince ||
        report.Cohesion != Readiness::Ready || tank.getClass() != CLASS_WARRIOR || !IsPveUkPrinceSource(boss, phase) ||
        !boss.isTargetableForAttack(true, &tank) || tank.IsWithinMeleeRange(&boss) || !tank.IsWithinLOSInMap(&boss))
        return std::nullopt;
    auto const* tomb = sObjectMgr->GetCreatureTemplate(23965);
    auto const* skeleton = sObjectMgr->GetCreatureTemplate(23970);
    auto const* freeze = sSpellMgr->GetSpellInfo(42672);
    auto const* summon = sSpellMgr->GetSpellInfo(42714);
    auto const* aura = sSpellMgr->GetSpellInfo(48400);
    auto const* stats = sObjectMgr->GetCreatureBaseStats(70, CLASS_WARRIOR);
    auto const* taunt = sSpellMgr->GetSpellInfo(355);
    auto const* opening = sSpellMgr->GetSpellInfo(PveHeroicThrow);
    if (!tomb || !skeleton || !stats || !freeze || !summon || !aura || !taunt || !opening ||
        sObjectMgr->GetScriptName(tomb->ScriptID) != "npc_frost_tomb" ||
        sObjectMgr->GetScriptName(skeleton->ScriptID) != "npc_vrykul_skeleton" ||
        !freeze->HasAura(SPELL_AURA_MOD_STUN) || freeze->GetDuration() != 2000 ||
        freeze->Effects[1].ApplyAuraName != SPELL_AURA_PERIODIC_DUMMY || freeze->Effects[1].Amplitude != 1000 ||
        !summon->Effects[0].IsEffect(SPELL_EFFECT_SUMMON) || summon->Effects[0].MiscValue != 23965 ||
        !aura->HasAura(SPELL_AURA_MOD_STUN) || aura->Effects[1].ApplyAuraName != SPELL_AURA_PERIODIC_DAMAGE ||
        aura->Effects[1].Amplitude != 1000 || aura->Effects[1].BasePoints != 399 || aura->Effects[1].DieSides != 1 ||
        aura->GetDuration() != 20000 || !taunt->HasEffect(SPELL_EFFECT_ATTACK_ME) ||
        !taunt->HasAura(SPELL_AURA_MOD_TAUNT) || skeleton->BaseAttackTime != 2400 || skeleton->BaseVariance != 1)
        return std::nullopt;
    for (auto const* unit : {tomb, skeleton})
        if (unit->minlevel != 70 || unit->maxlevel != 70 || unit->unit_class != CLASS_WARRIOR ||
            unit->rank != CREATURE_ELITE_NORMAL || unit->expansion != 2 || !std::isfinite(unit->ModHealth) ||
            unit->ModHealth <= 0 || unit->ModHealth > 1)
            return std::nullopt;
    auto healthRate = sWorld->getRate(RATE_CREATURE_NORMAL_HP);
    double tombHealth = double(stats->GenerateHealth(tomb)) * healthRate;
    double add =
        (1.5 * stats->GenerateBaseDamage(skeleton) + stats->AttackPower / 14.0) * skeleton->DamageModifier * 2.4;
    if (!std::isfinite(tombHealth) || tombHealth < 1 || tombHealth > 1000000 || !std::isfinite(add) || add < 1 ||
        add > 1000000)
        return std::nullopt;

    auto ready = [](Player& player, SpellInfo const* info)
    {
        return info && player.HasActiveSpell(info->Id) && player.GetSpellHistory()->IsReady(info) &&
               !player.GetSpellHistory()->HasGlobalCooldown(info);
    };
    auto range = ObserveSupportSpellMaximumRange(tank, boss, *opening);
    if (!ready(tank, opening) || !ready(tank, taunt) || !range || *range <= 0.5f ||
        !tank.IsWithinCombatRange(&boss, *range - 0.5f))
        return std::nullopt;

    auto outgoing = ObservePveUkPrinceDamage(boss, party, capture.Members, phase);
    if (!outgoing || outgoing->State != Readiness::Ready || outgoing->Damage.size() != 3)
        return std::nullopt;
    std::uint32_t interval = 0, minimum = std::numeric_limits<std::uint32_t>::max();
    for (auto const& row : outgoing->Damage)
    {
        interval = std::max(interval, row.IntervalMs);
        minimum = std::min(minimum, row.MinimumDamage);
    }
    auto window = PlanPveUkPrinceWindow(outgoing->HorizonMs, interval, minimum,
                                        static_cast<std::uint32_t>(std::ceil(tombHealth)));
    if (!window || !PveUkPrinceRoomClear(scene, phase, MonotonicNow(), window->HorizonMs))
        return std::nullopt;
    auto horizon = window->HorizonMs;
    for (auto const& row : outgoing->Damage)
    {
        auto const& input = row.Input;
        auto extra = std::uint64_t{window->Tombs} * (window->RescueCasts + 1);
        auto reserve = (std::uint64_t{input.MaximumMana} * 20 + 99) / 100;
        if (!row.ManaFits || !input.SingleCastMana || !input.PendingMana ||
            row.PlannedMana + extra * *input.SingleCastMana + *input.PendingMana + reserve > input.Mana)
            return std::nullopt;
    }
    auto healing = ForecastPveUkForgeHealing(report, frame, MonotonicNow(), horizon);
    auto white = ObservePveNpcBasicMeleeDamageStage(boss, tank);
    auto swing = ObserveSupportAttackInterval(boss, BASE_ATTACK);
    auto bolt = ObservePveUkPrinceBolt(boss, tank);
    if (!healing || !healing->Casts || !healing->CadenceMs || healing->Recipient != contact.Tank || !white || !swing ||
        !bolt)
        return std::nullopt;
    auto armor = ObservePveNpcArmorDamageStage(boss, tank, {white->Minimum, white->Maximum});
    if (!armor || !armor->ArmorApplied)
        return std::nullopt;
    PveUkPrincePressure pressure{swing->ResetIntervalMs, armor->Maximum, bolt->Taken[1],
                                 static_cast<std::uint32_t>(std::ceil(add))};
    auto const& heal = *healing;
    auto interrupted = window->Tombs * (1 + (window->RescueMs + heal.CadenceMs - 1) / heal.CadenceMs);
    if (interrupted >= heal.Casts)
        return std::nullopt;
    auto prefix = pressure.Damage(std::min(horizon, heal.FirstHealAtMs));
    auto full = pressure.Damage(horizon);
    auto gap = pressure.Damage(window->RescueMs + heal.CadenceMs, true);
    auto now = MonotonicNow();
    auto available = std::uint64_t{heal.Casts - interrupted} * heal.HealingPerCastMinimum;
    if (!prefix || !full || !gap || now < report.SampledAt || now < contact.SampledAt ||
        (window->Tombs && PveUkOpeningPartyEstimate{}.IncomingFactor * *gap >= tank.GetHealth()) ||
        EvaluatePveForgeBudget(tank.GetHealth(), tank.GetMaxHealth(), *prefix, *full, available, outgoing->State,
                               horizon, report.PartyAuraLifetimeMs, now - std::min(report.SampledAt, contact.SampledAt))
                .State != Readiness::Ready)
        return std::nullopt;

    // The budget above charges every prison to the healer. Check the other
    // extreme separately: all prisons on the tank, no healer interruptions.
    // Each event costs either lost healing or periodic damage. Charging both
    // simultaneously would require two victims for a single cast.
    if (window->Tombs)
    {
        auto tankPrefix = *prefix + window->NormalPrisonDamage(heal.FirstHealAtMs);
        auto tankFull = *full + window->NormalPrisonDamage(horizon);
        auto uninterrupted = std::uint64_t{heal.Casts} * heal.HealingPerCastMinimum;
        auto age = now - std::min(report.SampledAt, contact.SampledAt);
        if (EvaluatePveForgeBudget(tank.GetHealth(), tank.GetMaxHealth(), tankPrefix, tankFull, uninterrupted,
                                   outgoing->State, horizon, report.PartyAuraLifetimeMs, age)
                .State != Readiness::Ready)
            return std::nullopt;
    }

    PveForgeContactEstimate support;
    support.Damage = std::move(outgoing);
    support.Healing = healing;
    auto const& path = *contact.TankPath;
    // The existing UK strategy gives loose skeleton pickup to this tank, and
    // urgent tomb rescue to all non-frozen damage players. Check both fallbacks
    // for every possible prisoner; the assigned healer keeps healing.
    for (std::size_t i = 0; i < party.size(); ++i)
    {
        auto& player = *party[i];
        auto const& member = frame.Members[i];
        auto* ai = sPlayerbotsMgr.GetLifecycleAI(&player);
        if (!ai || !ai->HasStrategy("wotlk-uk", BOT_STATE_COMBAT) || WaitForAttackStrategy::ShouldWait(ai) ||
            !ForgeMemberReady(player, member, report.Members[i], capture.Members[i]) || player.GetPetGUID() ||
            !player.GetMaxHealth() ||
            std::uint64_t{player.GetHealth()} * 100 < std::uint64_t{player.GetMaxHealth()} * 90 ||
            !window->SurvivesNormalPrisons(player.GetHealth()))
            return std::nullopt;
        if (&player == &tank)
        {
            if (!PlayerbotAI::IsTank(&player))
                return std::nullopt;
            continue;
        }
        if (!ForgeSupportReady(player, member, tank, boss, support, path.Destination, path))
            return std::nullopt;
        if (member.Role == Role::Healer)
        {
            if (!PlayerbotAI::IsHeal(&player) || !ready(player, sSpellMgr->GetSpellInfo(heal.Spell)))
                return std::nullopt;
            continue;
        }
        auto const& rows = support.Damage->Damage;
        auto row = std::find_if(rows.begin(), rows.end(),
                                [&](auto const& entry) { return entry.Caster == member.Actor.Ticket.Actor; });
        auto const* frost = row == rows.end() ? nullptr : sSpellMgr->GetSpellInfo(row->LearnedSpell);
        if (PlayerbotAI::IsTank(&player) || PlayerbotAI::IsHeal(&player) || !ready(player, frost))
            return std::nullopt;
        auto distance = ObserveSupportSpellMaximumRange(player, boss, *frost);
        for (auto* ally : party)
            if (ally != &player &&
                (!distance || player.GetExactDist(ally) > *distance - 0.5f || !player.IsWithinLOSInMap(ally)))
                return std::nullopt;
    }
    if (ObserveOpeningCooldownSchedule(frame, party, MonotonicNow()) != Readiness::Ready)
        return std::nullopt;
    PveEntranceMusterObservation result;
    result.Source = frame;
    result.RouteGoal = 1;
    result.SampledAt = contact.SampledAt;
    result.OpeningPull = true;
    result.OpeningRosterAuthority = contact.RosterAuthority;
    result.PullSpell = PveHeroicThrow;
    auto stationary = path;
    stationary.Start = stationary.Destination = {tank.GetPositionX(), tank.GetPositionY(), tank.GetPositionZ()};
    stationary.Points = {stationary.Start};
    stationary.Length = 0;
    result.Members.push_back({contact.Tank, std::move(stationary)});
    return result;
}

// Paired db_world.smart_scripts normal cast rows. Reject additional or
// modified casts rather than accepting a template name as proof of cadence.
bool RoomGuardScript(Creature& source)
{
    auto* ai = dynamic_cast<SmartAI*>(source.AI());
    auto const* script = ai ? ai->GetScript() : nullptr;
    if (!script || script->GetEvents().size() > 21)
        return false;
    unsigned seen = 0;
    for (auto const& row : script->GetEvents())
    {
        if (row.action.type != SMART_ACTION_CAST)
            continue;
        if (row.entryOrGuid != static_cast<std::int32_t>(source.GetEntry()) ||
            row.source_type != SMART_SCRIPT_TYPE_CREATURE || row.event.event_chance != 100 ||
            row.event.event_phase_mask || !(row.event.event_flags & SMART_EVENT_FLAG_DIFFICULTY_0) ||
            row.action.cast.triggerFlags || row.action.cast.targetsLimit)
            return false;
        auto const& timer = row.event.minMaxRepeat;
        auto cast = row.action.cast.spell;
        auto target = row.target.type;
        auto timed = [&](unsigned id, unsigned spell, unsigned first, unsigned latest, unsigned repeat, unsigned last,
                         unsigned kind, unsigned flags)
        {
            return row.event_id == id && cast == spell && target == kind && row.action.cast.castFlags == flags &&
                   row.event.type == SMART_EVENT_UPDATE_IC &&
                   !(row.event.event_flags & SMART_EVENT_FLAG_NOT_REPEATABLE) && timer.min == first &&
                   timer.max == latest && timer.repeatMin == repeat && timer.repeatMax == last;
        };
        unsigned bit = 0;
        if (source.GetEntry() == 23956)
        {
            if (row.event_id == 2 && cast == 42772 && target == SMART_TARGET_VICTIM &&
                row.event.type == SMART_EVENT_AGGRO && (row.event.event_flags & SMART_EVENT_FLAG_NOT_REPEATABLE))
                bit = 1;
            if (row.event_id == 4 && cast == 42772 && target == SMART_TARGET_VICTIM &&
                row.event.type == SMART_EVENT_RANGE && timer.rangeMin == 5 && timer.rangeMax == 30 &&
                timer.repeatMin == 2300 && timer.repeatMax == 5000)
                bit = 2;
            if (timed(17, 54962, 4500, 5000, 11000, 16000, SMART_TARGET_HOSTILE_RANDOM, 1))
                bit = 4;
            if (timed(19, 42972, 7500, 9000, 13000, 15000, SMART_TARGET_HOSTILE_RANDOM, 1))
                bit = 8;
        }
        else if (source.GetEntry() == 23960)
        {
            if (timed(1, 42740, 5000, 7000, 14000, 17000, SMART_TARGET_CLOSEST_FRIENDLY, 0) &&
                row.target.raw.param1 == 30 && !row.target.raw.param2)
                bit = 1;
            if (timed(3, 54965, 1000, 2000, 15000, 18000, SMART_TARGET_SELF, 0))
                bit = 2;
        }
        else if (source.GetEntry() == 23961)
        {
            if (timed(0, 57846, 2000, 2000, 7000, 7000, SMART_TARGET_VICTIM, 1))
                bit = 1;
            if (timed(2, 42780, 4500, 5000, 8500, 10000, SMART_TARGET_VICTIM, 1))
                bit = 2;
        }
        if (!bit || (seen & bit))
            return false;
        seen |= bit;
    }
    return seen == (source.GetEntry() == 23956 ? 15u : 3u);
}

std::optional<PveUkRoomPressure> RoomPressure(Creature& source, Player& tank)
{
    if (!RoomGuardScript(source))
        return std::nullopt;
    auto interval = ObserveSupportAttackInterval(source, BASE_ATTACK);
    auto hit = ObservePveNpcBasicMeleeDamageStage(source, tank);
    if (!interval || !interval->ResetIntervalMs || !hit)
        return std::nullopt;
    auto armor = ObservePveNpcArmorDamageStage(source, tank, {hit->Minimum, hit->Maximum});
    if (!armor || !armor->ArmorApplied || !armor->Maximum)
        return std::nullopt;
    PveUkRoomPressure result{{source.GetEntry(), source.GetSpawnId()}, interval->ResetIntervalMs, armor->Maximum};
    if (source.GetEntry() == 23960)
    {
        auto const* shield = sSpellMgr->GetSpellInfo(42740);
        auto const* rune = sSpellMgr->GetSpellInfo(54965);
        auto const* pulse = sSpellMgr->GetSpellInfo(54966);
        if (!shield || !rune || !pulse || shield->GetDuration() != 8000 ||
            shield->Effects[0].ApplyAuraName != SPELL_AURA_SCHOOL_ABSORB || shield->Effects[0].BasePoints != 49999 ||
            rune->GetDuration() != 8000 || rune->Effects[0].TriggerSpell != 54966 ||
            rune->Effects[0].Amplitude != 2000 || pulse->Effects[0].CalcRadius(&source) != 10)
            return std::nullopt;
        auto fire = ObservePveNpcFireSpellDamageStage(source, tank, *pulse, EFFECT_0);
        if (!fire)
            return std::nullopt;
        result.Direct = fire->Bonus.Taken[1];
        return result;
    }
    bool leader = source.GetEntry() == 23956;
    auto const* direct = sSpellMgr->GetSpellInfo(leader ? 42772 : 42780);
    auto amount = direct ? ObservePveNpcDirectSpellDamageStage(source, tank, *direct, EFFECT_0) : std::nullopt;
    if (!amount)
        return std::nullopt;
    result.Direct = amount->Taken[1];
    if (!leader)
    {
        auto const* strike = sSpellMgr->GetSpellInfo(57846);
        if (!strike || !strike->Effects[0].IsEffect(SPELL_EFFECT_WEAPON_PERCENT_DAMAGE) ||
            strike->Effects[0].BasePoints != 109 || strike->Effects[0].DieSides != 1 ||
            !direct->Effects[1].IsEffect(SPELL_EFFECT_INTERRUPT_CAST))
            return std::nullopt;
        return result;
    }
    // Normal 54962 summons 29684. Its SmartAI casts dummy 54955 and
    // despawns after 5500ms in combat. Only heroic 59686 is bound to
    // spell_ticking_time_bomb_aura. Do not mix 59687 into normal mode.
    auto const* blind = sSpellMgr->GetSpellInfo(42972);
    auto const* summon = sSpellMgr->GetSpellInfo(54962);
    auto const* dummy = sSpellMgr->GetSpellInfo(54955);
    auto const* bomb = sObjectMgr->GetCreatureTemplate(29684);
    auto const* stats = sObjectMgr->GetCreatureBaseStats(73, CLASS_WARRIOR);
    auto scripts = sObjectMgr->GetSpellScriptsBounds(54955);
    if (!blind || !summon || !dummy || !bomb || !stats || blind->GetDuration() != 3000 ||
        !blind->HasAura(SPELL_AURA_MOD_CONFUSE) || !summon->Effects[0].IsEffect(SPELL_EFFECT_SUMMON) ||
        summon->Effects[0].MiscValue != 29684 || scripts.first != scripts.second ||
        dummy->Effects[0].ApplyAuraName != SPELL_AURA_PERIODIC_DUMMY || dummy->Effects[0].TriggerSpell ||
        bomb->minlevel != 73 || bomb->maxlevel != 73 || bomb->unit_class != CLASS_WARRIOR || bomb->expansion != 2 ||
        bomb->BaseAttackTime != 2000 || bomb->BaseVariance != 1)
        return std::nullopt;
    double melee = (1.5 * stats->GenerateBaseDamage(bomb) + stats->AttackPower / 14.0) * bomb->DamageModifier * 2.0;
    if (!std::isfinite(melee) || melee < 1 || melee > 1000000)
        return std::nullopt;
    result.BombWhite = static_cast<std::uint32_t>(std::ceil(melee));
    return result;
}

// Verify native WaypointMovementGenerator input. The original path is a
// linear walk with neither spline addons nor waypoint events. This check is
// independent of the immediate directional assistance scan at guard contact.
bool PrincePatrolMatches(Creature& boss)
{
    auto* data = boss.GetCreatureData();
    auto const* path = sWaypointMgr->GetPath(1260250);
    if (!data || !Acore::IsValidMapCoord(data->posX, data->posY, data->posZ) || !path || path->Id != 1260250 ||
        path->Nodes.size() != PveUkPrinceWalk.size() || boss.GetWaypointPath() != path->Id ||
        boss.GetDefaultMovementType() != WAYPOINT_MOTION_TYPE || boss.GetMotionMaster()->empty() ||
        boss.GetMotionMaster()->GetCurrentMovementGeneratorType() != WAYPOINT_MOTION_TYPE ||
        std::hypot(data->posX - PveUkPrinceSpawn[0], data->posY - PveUkPrinceSpawn[1],
                   data->posZ - PveUkPrinceSpawn[2]) > 0.05f)
        return false;
    for (std::size_t i = 0; i < path->Nodes.size(); ++i)
    {
        auto const& node = path->Nodes[i];
        auto const& expected = PveUkPrinceWalk[i];
        auto error = std::hypot(node.X - expected[0], node.Y - expected[1], node.Z - expected[2]);
        if (node.Id != i + 1 || !std::isfinite(error) || error > 0.05f || node.EventId || node.Velocity != 0 ||
            node.Delay != (i == 1 || i == 4 ? 5000u : 0u) || node.SmoothTransition ||
            node.MoveType != WAYPOINT_MOVE_TYPE_WALK || !node.SplinePoints.empty())
            return false;
    }
    auto deviation = PveUkPrincePatrolDistance({boss.GetPositionX(), boss.GetPositionY(), boss.GetPositionZ()});
    return deviation && *deviation <= 1.0f;
}

std::optional<PveEntranceMusterObservation> ObserveRoomThrow(Map& map, PveStagedRunFrame const& frame,
                                                             PveRouteCapture const& capture,
                                                             std::span<Player* const> party, Player& tank,
                                                             PveUkDrakeContact& contact,
                                                             std::span<PveUkDrakePresence const> scene, float radius)
{
    auto const& report = *capture.Report;
    auto phase = report.OpeningPackSource->Phase;
    bool const stairs = IsPveUkStairGuard(contact.Source.Entry, contact.Source.Spawn);
    auto selected = stairs ? PveUkStairContacts(scene, contact.Blocker, phase, MonotonicNow())
                           : PveUkRoomContacts(scene, contact.Blocker, phase, MonotonicNow());
    if (!selected || selected->empty() || selected->size() > 4 || report.Cohesion != Readiness::Ready)
        return std::nullopt;
    if (!IsPveUkStairGuard(contact.Source.Entry, contact.Source.Spawn))
    {
        // A split candidate retains the original report, not the leader's contact.
        if (report.Anchors.size() != 1)
            return std::nullopt;
        auto* prince = map.GetCreature(ObjectGuid(report.Anchors.front().Guid));
        if (!prince || !IsPveUkPrinceSource(*prince, phase) || !PrincePatrolMatches(*prince))
            return std::nullopt;
        for (auto* member : party)
        {
            auto aggro = prince->GetAggroRange(member);
            auto attack = prince->GetAttackDistance(member);
            auto margin = std::max(aggro, attack) + prince->GetCombatReach() + member->GetCombatReach() + 2.0f;
            auto distance =
                PveUkPrincePatrolDistance({member->GetPositionX(), member->GetPositionY(), member->GetPositionZ()});
            if (!distance || !std::isfinite(aggro) || !std::isfinite(attack) || aggro < 0 || attack < 0 ||
                !std::isfinite(margin) || margin <= 0 || *distance <= margin)
                return std::nullopt;
        }
    }
    auto& forecast = contact.Room.emplace();
    forecast.Targets = *selected;
    std::vector<Creature*> targets;
    unsigned casters = 0;
    unsigned strategists = 0;
    for (auto guid : *selected)
    {
        auto* unit = map.GetCreature(ObjectGuid(guid));
        if (!unit || !IsPveUkRoomSource(*unit, phase) || !unit->isTargetableForAttack(true, &tank) ||
            !tank.IsValidAttackTarget(unit) || !unit->IsValidAttackTarget(&tank) ||
            (!targets.empty() && unit->GetFormation() != targets.front()->GetFormation()))
            return std::nullopt;
        auto stage = RoomPressure(*unit, tank);
        if (!stage)
            return std::nullopt;
        forecast.Incoming.push_back(*stage);
        targets.push_back(unit);
        casters += unit->GetEntry() == 23960;
        strategists += unit->GetEntry() == 23956;
    }
    forecast.Outgoing = ObservePveUkRoomDamage(targets, party, capture.Members, phase);
    if (!forecast.Outgoing || forecast.Outgoing->State != Readiness::Ready || forecast.Outgoing->Damage.size() != 3)
        return std::nullopt;
    auto const& outgoing = *forecast.Outgoing;
    unsigned interval = 0;
    for (auto const& row : outgoing.Damage)
        interval = std::max(interval, row.IntervalMs);
    forecast.HorizonMs =
        PveUkRoomHorizon(outgoing.HorizonMs, interval, static_cast<unsigned>(targets.size()), casters, strategists);
    if (!forecast.HorizonMs)
        return std::nullopt;
    auto horizon = *forecast.HorizonMs;
    auto allowance = 2 + (horizon + PveUkOpeningPartyEstimate{}.ApproachAllowanceMs + 999) / 1000;
    for (auto const& actor : scene)
        if (actor.Respawn && (actor.Respawn->RespawnAtSeconds <= actor.Respawn->NativeNowSeconds ||
                              actor.Respawn->RespawnAtSeconds - actor.Respawn->NativeNowSeconds <= allowance))
            return std::nullopt;
    for (auto const& row : outgoing.Damage)
    {
        auto const& input = row.Input;
        if (!row.IntervalMs || !row.ManaFits || !input.SingleCastMana || !input.PendingMana)
            return std::nullopt;
        auto extra = (horizon - outgoing.HorizonMs + row.IntervalMs - 1) / row.IntervalMs;
        auto reserve = (std::uint64_t{input.MaximumMana} * 20 + 99) / 100;
        if (row.PlannedMana + std::uint64_t{extra} * *input.SingleCastMana + *input.PendingMana + reserve > input.Mana)
            return std::nullopt;
    }
    auto healing = ForecastPveUkForgeHealing(report, frame, MonotonicNow(), horizon);
    if (!healing || !healing->Casts || !healing->CadenceMs || healing->Recipient != contact.Tank)
        return std::nullopt;
    auto const& heal = *healing;
    auto blinds = strategists * PveUkRoomCadence(23956, horizon)->Blinds;
    auto lost = blinds * (1 + (3000 + heal.CadenceMs - 1) / heal.CadenceMs);
    if (lost >= heal.Casts)
        return std::nullopt;
    double initial = 0, total = 0;
    for (auto const& stage : forecast.Incoming)
    {
        auto before = stage.Damage(std::min(horizon, heal.FirstHealAtMs));
        auto full = stage.Damage(horizon);
        if (!before || !full)
            return std::nullopt;
        initial += *before;
        total += *full;
    }
    auto now = MonotonicNow();
    if (now < report.SampledAt || now < contact.SampledAt)
        return std::nullopt;
    forecast.Budget =
        EvaluatePveForgeBudget(tank.GetHealth(), tank.GetMaxHealth(), initial, total,
                               std::uint64_t{heal.Casts - lost} * heal.HealingPerCastMinimum, outgoing.State, horizon,
                               report.PartyAuraLifetimeMs, now - std::min(report.SampledAt, contact.SampledAt));
    if (forecast.Budget.State != Readiness::Ready)
        return std::nullopt;
    auto* primary = targets.front();
    auto const* opening = sSpellMgr->GetSpellInfo(PveHeroicThrow);
    auto ready = [](Player& player, SpellInfo const* info)
    {
        return info && player.HasActiveSpell(info->Id) && player.GetSpellHistory()->IsReady(info) &&
               !player.GetSpellHistory()->HasGlobalCooldown(info);
    };
    auto range = opening ? ObserveSupportSpellMaximumRange(tank, *primary, *opening) : std::nullopt;
    if (tank.getClass() != CLASS_WARRIOR || !ready(tank, opening) || !range || *range <= 0.5f ||
        tank.IsWithinMeleeRange(primary) || !tank.IsWithinCombatRange(primary, *range - 0.5f) ||
        !tank.IsWithinLOSInMap(primary))
        return std::nullopt;
    // Assistance is directional. Check every engaged source for a fifth
    // helper, especially the patrolling Prince. No caller exclusion on
    // any stationary party point or trigger/door exemption.
    for (auto* source : targets)
    {
        if (radius > 0)
        {
            for (float dx : {-radius, radius})
                for (float dy : {-radius, radius})
                    if (!map.IsGridLoaded(source->GetPositionX() + dx, source->GetPositionY() + dy))
                        return std::nullopt;
            DrakeAssistScan scan{Acore::AnyAssistCreatureInRangeCheck(source, &tank, radius), *source, {}};
            Cell::VisitObjects(source, scan, radius);
            if (scan.Unknown ||
                std::any_of(scan.Helpers.begin(), scan.Helpers.end(), [&](auto guid)
                            { return std::find(selected->begin(), selected->end(), guid) == selected->end(); }))
                return std::nullopt;
        }
    }
    auto path = ObservePveGroundPath(tank, {primary->GetPositionX(), primary->GetPositionY(), primary->GetPositionZ()});
    if (!path || path->Length > 40 || !std::all_of(path->Points.begin(), path->Points.end(), UkFirstFloorPoint))
        return std::nullopt;
    PveForgeContactEstimate support;
    support.Damage = outgoing;
    support.Healing = healing;
    for (std::size_t i = 0; i < party.size(); ++i)
    {
        auto& player = *party[i];
        auto const& member = frame.Members[i];
        auto* ai = sPlayerbotsMgr.GetLifecycleAI(&player);
        PveGroundPathObservation stationary;
        stationary.Start = {player.GetPositionX(), player.GetPositionY(), player.GetPositionZ()};
        stationary.Points = {stationary.Start};
        if (!ai || WaitForAttackStrategy::ShouldWait(ai) || player.GetPetGUID() ||
            !ForgeMemberReady(player, member, report.Members[i], capture.Members[i]) || !player.GetMaxHealth() ||
            std::uint64_t{player.GetHealth()} * 100 < std::uint64_t{player.GetMaxHealth()} * 90 ||
            !Clear(player, stationary, frame.Group, nullptr))
            return std::nullopt;
        if (&player == &tank)
            continue;
        if (!ForgeSupportReady(player, member, tank, *primary, support, path->Destination, *path))
            return std::nullopt;
        auto row = std::find_if(outgoing.Damage.begin(), outgoing.Damage.end(),
                                [&](auto const& value) { return value.Caster == member.Actor.Ticket.Actor; });
        auto spell = member.Role == Role::Healer ? heal.Spell : row == outgoing.Damage.end() ? 0u : row->LearnedSpell;
        if (!ready(player, sSpellMgr->GetSpellInfo(spell)))
            return std::nullopt;
        std::uint64_t exposure = 0;
        for (auto* unit : targets)
        {
            if (unit->GetEntry() == 23960)
            {
                auto const* pulse = sSpellMgr->GetSpellInfo(54966);
                auto fire = pulse ? ObservePveNpcFireSpellDamageStage(*unit, player, *pulse, EFFECT_0) : std::nullopt;
                if (!fire)
                    return std::nullopt;
                exposure += std::uint64_t{fire->Bonus.Taken[1]} * PveUkRoomCadence(23960, horizon)->Pulses;
            }
            if (!ForgeSupportReady(player, member, tank, *unit, support, path->Destination, *path))
                return std::nullopt;
        }
        if (PveUkOpeningPartyEstimate{}.IncomingFactor * exposure + player.GetMaxHealth() * 0.2 >= player.GetHealth())
            return std::nullopt;
    }
    if (ObserveOpeningCooldownSchedule(frame, party, MonotonicNow()) != Readiness::Ready)
        return std::nullopt;
    PveEntranceMusterObservation result;
    result.Source = frame;
    result.RouteGoal = 1;
    result.SampledAt = contact.SampledAt;
    result.OpeningPull = true;
    result.OpeningRosterAuthority = contact.RosterAuthority;
    result.PullSpell = PveHeroicThrow;
    path->Start = path->Destination = {tank.GetPositionX(), tank.GetPositionY(), tank.GetPositionZ()};
    path->Points = {path->Start};
    path->Length = 0;
    result.Members.push_back({contact.Tank, std::move(*path)});
    return result;
}

// Only move the warrior to a measured receiving site. Resolve the pair
// again at dispatch and while its exact spline is active. No throw, aggro
// exemption or forecast credit is attached to this movement.
std::optional<PveUkDrakeSpread> ObserveDrakeTankStage(Map& map, PveStagedRunFrame const& frame,
                                                      PveRouteCapture const& capture, std::span<Player* const> party,
                                                      Player& tank, Creature& drake, PveUkDrakeContact const& contact,
                                                      std::span<PveUkDrakePresence const> scene,
                                                      PveUkDrakeSpread const* moving)
{
    auto const& report = *capture.Report;
    bool const single = drake.GetSpawnId() == 125949 && contact.Blockers.size() == 1 &&
                        contact.Blockers.front() == drake.GetGUID().GetRawValue() && FirstDrakePairDown(map, tank);
    if (frame.Difficulty != DUNGEON_DIFFICULTY_NORMAL ||
        (!single && (contact.Blockers.size() != 2 || drake.GetSpawnId() != 125953)) ||
        drake.GetEntry() != 24083 || tank.getClass() != CLASS_WARRIOR || report.Cohesion != Readiness::Ready ||
        !contact.RosterAuthority || !contact.RosterAuthority->load(std::memory_order_acquire) ||
        (!moving && !tank.IsStopped()))
        return std::nullopt;
    std::array here{tank.GetPositionX(), tank.GetPositionY(), tank.GetPositionZ()};
    auto hint = PveUkTankStageTarget(moving ? moving->Tank : here, drake.GetSpawnId());
    if (!hint)
        return std::nullopt;
    auto* helper = single ? nullptr : MixedDrakeHelper(map, tank, contact, scene, report.OpeningPackSource->Phase);
    if (!IsPveUkIdleHallSource(tank, drake) ||
        (!single && (!helper || helper->GetEntry() != 24082 || helper->GetSpawnId() != 1971381 ||
                     !IsPveUkIdleHallSource(tank, *helper))))
        return std::nullopt;
    auto const helperGuid = helper ? helper->GetGUID().GetRawValue() : 0;
    auto dest = ObserveUkSpreadFloor(tank, *hint);
    if (!dest)
        return std::nullopt;
    std::array source{drake.GetPositionX(), drake.GetPositionY(), drake.GetPositionZ()};
    std::array<float, 3> handler{};
    if (helper)
        handler = {helper->GetPositionX(), helper->GetPositionY(), helper->GetPositionZ()};
    if (moving && (moving->Blocker != contact.Blocker || moving->Move.Actor != contact.Tank ||
                   moving->Helper != helperGuid || moving->HandlerPosition != handler ||
                   moving->Source != source || moving->Move.Path.Start != moving->Tank ||
                   moving->Move.Path.Destination != *dest || DistanceToPath(here, moving->Move.Path) > 1.0))
        return std::nullopt;
    auto path = moving ? std::optional{moving->Move.Path} : ObservePveGroundPath(tank, *dest);
    if (!path || !PveUkTankStagePath(*path, tank.GetSpeed(MOVE_RUN), drake.GetSpawnId()) || path->Actor != contact.Tank.Guid ||
        path->Instance != frame.Instance || path->Phase != tank.GetPhaseMask() ||
        !std::all_of(path->Points.begin(), path->Points.end(), UkFirstFloorPoint) ||
        !ClearDrakeStaging(tank, *path, frame.Group))
        return std::nullopt;
    auto sight = [&](Unit& unit, auto const& p)
    {
        return map.isInLineOfSight(p[0], p[1], p[2] + tank.GetCollisionHeight(), unit.GetPositionX(),
                                   unit.GetPositionY(), unit.GetPositionZ() + unit.GetCollisionHeight(),
                                   tank.GetPhaseMask() & unit.GetPhaseMask(), LINEOFSIGHT_ALL_CHECKS,
                                   VMAP::ModelIgnoreFlags::Nothing);
    };
    auto works = [&](Creature& unit, std::uint32_t spell)
    {
        auto const* info = sSpellMgr->GetSpellInfo(spell);
        auto maximum = info ? ObserveSupportSpellMaximumRange(tank, unit, *info) : std::nullopt;
        if (!maximum || !std::isfinite(*maximum) || *maximum <= 0.5f || !tank.HasActiveSpell(spell) ||
            !tank.GetSpellHistory()->IsReady(info) || tank.GetSpellHistory()->HasGlobalCooldown(info) ||
            (spell == 355 && (!info->HasEffect(SPELL_EFFECT_ATTACK_ME) || !info->HasAura(SPELL_AURA_MOD_TAUNT))))
            return false;
        auto limit = *maximum - 0.5f + tank.GetCombatReach() + unit.GetCombatReach();
        auto inRange = [&](auto const& p) { return unit.GetExactDist(p[0], p[1], p[2]) < limit && sight(unit, p); };
        return inRange(*dest) && inRange(path->Points.back()) &&
               std::all_of(path->Points.begin(), path->Points.end(), [&](auto const& p) { return sight(unit, p); });
    };
    if (!works(drake, PveHeroicThrow) || (helper && !works(*helper, 355)))
        return std::nullopt;
    unsigned healers = 0, damage = 0;
    for (std::size_t i = 0; i < party.size(); ++i)
    {
        auto& player = *party[i];
        auto const& member = frame.Members[i];
        auto* ai = sPlayerbotsMgr.GetLifecycleAI(&player);
        if (!ai || ai->GetMaster() || ai->GetSupportState().IsPaused() || ai->GetSupportState().Intent() ||
            ai->GetSupportState().DueIntent() || WaitForAttackStrategy::ShouldWait(ai) ||
            member.Actor.Ticket.Actor.Human || player.GetPetGUID() || !player.m_Controlled.empty() ||
            !ForgeMemberReady(player, member, report.Members[i], capture.Members[i]) || !player.GetMaxHealth() ||
            std::uint64_t{player.GetHealth()} * 100 <
                std::uint64_t{player.GetMaxHealth()} * (member.Role == Role::Damage ? 80 : 90) ||
            drake.CanStartAttack(&player) || (helper && helper->CanStartAttack(&player)))
            return std::nullopt;
        if (&player == &tank)
            continue;
        healers += member.Role == Role::Healer;
        damage += member.Role == Role::Damage;
        PveGroundPathObservation point;
        point.Start = {player.GetPositionX(), player.GetPositionY(), player.GetPositionZ()};
        point.Points = {point.Start};
        if (!player.IsStopped() || !ClearDrakeStaging(player, point, frame.Group))
            return std::nullopt;
        for (auto const& p : path->Points)
            if (player.GetExactDist(p[0], p[1], p[2]) > 30 || !sight(player, p) ||
                !map.isInLineOfSight(point.Start[0], point.Start[1], point.Start[2] + player.GetCollisionHeight(), p[0],
                                     p[1], p[2] + tank.GetCollisionHeight(),
                                     player.GetPhaseMask() & tank.GetPhaseMask(), LINEOFSIGHT_ALL_CHECKS,
                                     VMAP::ModelIgnoreFlags::Nothing))
                return std::nullopt;
    }
    if (healers != 1 || damage != 3 || !frame.IsCurrent(MonotonicNow()) ||
        !contact.RosterAuthority->load(std::memory_order_acquire))
        return std::nullopt;
    return PveUkDrakeSpread{
        contact.Blocker, source, path->Start, {contact.Tank, std::move(*path)}, helperGuid,
        handler};
}

}  // namespace

std::optional<PveGroundPathObservation> ObserveUkKeeperProjection(Player& tank, Creature& keeper,
                                                                 std::array<float, 3> const& launch);

std::optional<PveUkKeeperSite> ObserveUkKeeperSite(std::array<Player*, 5> const& party, Creature& keeper,
                                                  unsigned index, PveGroundPathObservation const* active)
{
    using Point = std::array<float, 3>;
    if (index >= PveUkKeeperSites || keeper.GetSpawnId() != 1971385 ||
        std::any_of(party.begin(), party.end(), [](auto* player) { return !player; }))
        return {};
    auto& tank = *party[0];
    auto distance = [](Point const& a, Point const& b)
    { return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]); };
    auto here = [](Unit& unit)
    { return Point{unit.GetPositionX(), unit.GetPositionY(), unit.GetPositionZ()}; };
    auto los = [&](Player& member, Point const& a, Unit& unit, Point const& b)
    {
        return tank.GetMap()->isInLineOfSight(a[0], a[1], a[2] + member.GetCollisionHeight(), b[0], b[1],
                                               b[2] + unit.GetCollisionHeight(),
                                               member.GetPhaseMask() & unit.GetPhaseMask(), LINEOFSIGHT_ALL_CHECKS,
                                               VMAP::ModelIgnoreFlags::Nothing);
    };
    constexpr std::array<float, 4> offsets{0, -3, 3, 6};
    Point hint = PveUkKeeperOrigin;
    hint[0] += (index % 2 ? 1 : -1) * (3.0f + 2.0f * ((index % 10) / 2));
    hint[1] += offsets[index / 10];
    if (active && (active->Destination[0] != hint[0] || active->Destination[1] != hint[1]))
        return {};
    auto dest = ObserveUkSpreadFloor(tank, hint);
    if (!dest || (active && active->Destination != *dest) || !los(tank, *dest, keeper, here(keeper)))
        return {};
    auto lane = ObserveUkKeeperProjection(tank, keeper, *dest);
    if (!lane || lane->Length > 40)
        return {};
    PveGroundPathObservation line;
    line.Start = here(keeper);
    line.Points = {line.Start, *dest};
    for (auto const& point : lane->Points)
        if (!UkFirstFloorPoint(point) || std::abs(point[2] - (*dest)[2]) > 1 || DistanceToPath(point, line) > 1)
            return {};

    PveUkKeeperSite site;
    site.Incoming = std::move(*lane);
    bool retained = false;
    for (unsigned i = 0; i < party.size(); ++i)
    {
        auto& player = *party[i];
        auto pos = here(player);
        auto& path = site.Paths[i];
        bool running = active && active->Actor == player.GetGUID().GetRawValue();
        bool arrived = i != 1 && !running && distance(pos, *dest) <= 1;
        if (!player.IsInMap(&keeper) || !player.InSamePhase(&keeper) || !player.IsAlive() || player.IsInCombat() ||
            (!running && !player.IsStopped()) || (running && i == 1) ||
            (!arrived && distance(running ? active->Start : pos, PveUkKeeperOrigin) > 1.25f))
            return {};
        if (i == 1 || arrived)
        {
            path.Start = path.Destination = pos;
            path.Points = {pos};
        }
        else
        {
            auto step = running ? std::optional{*active} : ObservePveGroundPath(player, *dest);
            if (!step || step->Actor != player.GetGUID().GetRawValue() || step->Instance != player.GetInstanceId() ||
                step->Phase != player.GetPhaseMask() || step->Map != 574 || step->Points.size() < 2 ||
                step->Points.size() > 32 || step->Length > 16 || !PveUkSpreadLegFits(step->Length, player.GetSpeed(MOVE_RUN)) ||
                distance(step->Points.back(), *dest) > 0.5f || DistanceToPath(pos, *step) > 1)
                return {};
            path = std::move(*step);
            retained |= running;
        }
        for (auto const& p : path.Points)
        {
            if (!UkFirstFloorPoint(p))
                return {};
            for (auto* peer : party)
                if (peer != &player && (distance(here(*peer), p) > 30 || !los(player, p, *peer, here(*peer)) ||
                                        !los(*peer, here(*peer), player, p)))
                    return {};
        }
        if (i == 1)
            continue;
        auto const* spell = sSpellMgr->GetSpellInfo(i ? 42842u : PveHeroicThrow);
        auto range = spell ? ObserveSupportSpellMaximumRange(player, keeper, *spell) : std::nullopt;
        auto covers = [&](Point const& p)
        {
            return range && PveUkBoltRange(distance(path.Destination, p), *range, player.GetCombatReach(),
                                            keeper.GetCombatReach()) &&
                   los(player, path.Destination, keeper, p);
        };
        if (!covers(here(keeper)) || (arrived && !player.IsWithinLOSInMap(&keeper)) ||
            (i && !std::all_of(site.Incoming.Points.begin(), site.Incoming.Points.end(), covers)))
            return {};
    }
    if (active && !retained)
        return {};
    return site;
}

namespace
{
// World144 owned-prince.tsv 336954 ms. The surviving handler is behind
// cover for all four attackers. Move one mage at a time, warrior last.
// The original failed approach is never used as a movement command.
std::optional<PveUkDrakeSpread> ObserveKeeperStage(Map& map, PveStagedRunFrame const& frame,
                                                  PveRouteCapture const& capture, std::span<Player* const> party,
                                                  Player& tank, Creature& keeper, PveUkDrakeContact const& contact,
                                                  std::span<PveUkDrakePresence const> scene,
                                                  PveGroundPathObservation const& rejected,
                                                  PveUkDrakeSpread const* moving)
{
    auto const& report = *capture.Report;
    if (keeper.GetSpawnId() != 1971385 || keeper.GetEntry() != 24082 || keeper.GetFormation() ||
        keeper.GetHealth() != keeper.GetMaxHealth() || !IsPveUkIdleHallSource(tank, keeper) ||
        contact.Blockers.size() != 1 || contact.Blockers.front() != contact.Blocker ||
        contact.Blocker != keeper.GetGUID().GetRawValue() || !FirstDrakePairDown(map, tank) ||
        !contact.RosterAuthority || !contact.RosterAuthority->load(std::memory_order_acquire) ||
        report.Cohesion != Readiness::Ready || tank.getClass() != CLASS_WARRIOR ||
        (!moving && (!contact.Pull || contact.Pull->Reason != "drake-path-los")) ||
        rejected.Actor != contact.Actor || rejected.Map != 574 || rejected.Instance != frame.Instance)
        return {};
    for (auto id : {125949u, 1971384u})
        if (std::none_of(scene.begin(), scene.end(), [&](auto const& row)
                         {
                             return row.Source.Spawn == id && row.Respawn &&
                                    row.Respawn->RespawnAtSeconds > row.Respawn->NativeNowSeconds + 10;
                         }))
            return {};
    std::array source{keeper.GetPositionX(), keeper.GetPositionY(), keeper.GetPositionZ()};
    std::array here{tank.GetPositionX(), tank.GetPositionY(), tank.GetPositionZ()};
    if (moving && (!moving->DeniedApproach || moving->Blocker != contact.Blocker || moving->Source != source ||
                   moving->Helper || moving->HandlerPosition != std::array<float, 3>{} ||
                   moving->Tank != (moving->Move.Actor == contact.Tank ? moving->Move.Path.Start : here)))
        return {};

    std::array<Player*, 5> ordered{&tank};
    std::array<PveActorIdentity, 5> actors{contact.Tank};
    unsigned slot = 2;
    for (unsigned i = 0; i < party.size(); ++i)
    {
        auto& player = *party[i];
        auto const& member = frame.Members[i];
        auto const& actor = member.Actor.Ticket.Actor;
        auto* ai = sPlayerbotsMgr.GetLifecycleAI(&player);
        bool running = moving && moving->Move.Actor == actor;
        if (!ai || ai->GetMaster() || ai->GetSupportState().IsPaused() || ai->GetSupportState().Intent() ||
            ai->GetSupportState().DueIntent() || WaitForAttackStrategy::ShouldWait(ai) || actor.Human ||
            player.GetPetGUID() || !player.m_Controlled.empty() || !player.GetMaxHealth() ||
            !ForgeMemberReady(player, member, report.Members[i], capture.Members[i], running) ||
            std::uint64_t{player.GetHealth()} * 100 <
                std::uint64_t{player.GetMaxHealth()} * (member.Role == Role::Damage ? 80 : 90) ||
            keeper.CanStartAttack(&player))
            return {};
        if (&player == &tank)
            continue;
        if (member.Role == Role::Healer && !ordered[1] && PveUkDirectHealRoot(player.getClass()))
            ordered[1] = &player;
        else if (member.Role == Role::Damage && player.getClass() == CLASS_MAGE && slot < ordered.size() &&
                 player.HasActiveSpell(42842))
        {
            ordered[slot] = &player;
            actors[slot++] = actor;
        }
        else
            return {};
    }
    auto const* info = sSpellMgr->GetSpellInfo(PveHeroicThrow);
    if (!ordered[1] || slot != ordered.size() || !info || !tank.HasActiveSpell(PveHeroicThrow) ||
        !tank.GetSpellHistory()->IsReady(info) || tank.GetSpellHistory()->HasGlobalCooldown(info))
        return {};
    for (unsigned index = 0; index < PveUkKeeperSites; ++index)
    {
        auto site = ObserveUkKeeperSite(ordered, keeper, index, moving ? &moving->Move.Path : nullptr);
        if (!site || !Clear(tank, site->Incoming, frame.Group, nullptr, contact.Blockers, false, false, false,
                            0, nullptr, false, &keeper))
            continue;
        unsigned next = 5;
        bool clear = true;
        for (auto i : {2u, 3u, 4u, 0u, 1u})
        {
            auto const& path = site->Paths[i];
            if (!ClearDrakeStaging(*ordered[i], path, frame.Group) ||
                !Clear(*ordered[i], path, frame.Group, nullptr, contact.Blockers))
            {
                clear = false;
                break;
            }
            if (next == 5 && path.Length > 0)
                next = i;
        }
        if (!clear || next == 5)
            continue;
        if (!frame.IsCurrent(MonotonicNow()) || !contact.RosterAuthority->load(std::memory_order_acquire) ||
            (moving && moving->Move.Actor != actors[next]))
            return {};
        if (moving)
            return *moving;
        return PveUkDrakeSpread{contact.Blocker, source, here, {actors[next], std::move(site->Paths[next])},
                                0, {}, rejected};
    }
    return {};
}

std::optional<PveUkDrakeContact> ObserveDrakeContact(Map& map, PveStagedRunFrame const& frame,
                                                     PveRouteCapture const& capture, std::span<Player* const> party,
                                                     Player& tank, PveRouteApproachDiagnostic const& stop,
                                                     PveGroundPathObservation const& rejected,
                                                     PveUkDrakeSpread const* moving)
{
    auto now = MonotonicNow();
    auto const& report = capture.Report;
    if (!report || !frame.IsCurrent(now) || frame.Difficulty != DUNGEON_DIFFICULTY_NORMAL || stop.Goal != 1 ||
        !stop.Blocker || stop.Reason != "native-aggro-clearance" || frame.Members.size() != 5 ||
        report->Members.size() != 5 || party.size() != 5 || capture.Members.size() != 5 ||
        report->Control != frame.Control || report->Publication != frame.Publication || !report->OpeningPackSource ||
        !IsPveOpeningPackReportCurrent(*report, frame, now) || report->OpeningActorControl != Readiness::Ready ||
        !PveUkPrinceDestination(*report, now))
        return std::nullopt;
    auto& rosters = GroupRosterStore::Instance();
    auto roster = rosters.Snapshot(frame.Group, now);
    if (!roster || roster->Raid || roster->Members.size() != 5)
        return std::nullopt;
    PveUkDrakeContact result;
    result.SampledAt = now;
    result.Actor = stop.Actor;
    result.Blocker = stop.Blocker;
    result.Prince = report->Anchors.front().Guid;
    result.RosterAuthority = roster->Authority;
    bool blockedMember = false;
    for (std::size_t i = 0; i < party.size(); ++i)
    {
        auto* player = party[i];
        auto const& member = frame.Members[i];
        auto const& actor = member.Actor.Ticket.Actor;
        if (!player || actor.Guid != player->GetGUID().GetRawValue() || report->Members[i].Actor != actor ||
            report->Members[i].AssignedRole != member.Role || capture.Members[i].Ticket.Actor != actor ||
            !player->IsAlive() || player->IsInCombat() || player->GetVictim() ||
            (!player->IsStopped() && (!moving || moving->Move.Actor != actor)) || player->IsNonMeleeSpellCast(false) ||
            player->GetVehicle() || player->GetTransport() || player->GetCharmerGUID() ||
            !UkFirstFloorPoint({player->GetPositionX(), player->GetPositionY(), player->GetPositionZ()}) ||
            std::none_of(roster->Members.begin(), roster->Members.end(),
                         [&](auto const& entry)
                         {
                             return entry.Guid == actor.Guid && entry.SessionEpoch == actor.SessionEpoch &&
                                    entry.Kind == RosterMemberKind::Bot && entry.Subgroup == member.Actor.Subgroup;
                         }))
            return std::nullopt;
        if (member.Role == Role::Tank)
        {
            if (player != &tank || result.Tank.Guid)
                return std::nullopt;
            result.Tank = actor;
        }
        blockedMember |= actor.Guid == stop.Actor;
    }
    auto phase = report->OpeningPackSource->Phase;
    auto* caller = map.GetCreature(ObjectGuid(stop.Blocker));
    auto* boss = map.GetCreature(ObjectGuid(result.Prince));
    if (!blockedMember || !result.Tank.Guid || !caller || !boss || boss->GetScriptName() != "boss_keleseth" ||
        boss->GetSpawnId() != 126025 || boss->GetEntry() != 23953 || !boss->IsAIEnabled || !boss->AI() ||
        boss->IsEngaged() || boss->IsInCombat() || boss->IsInEvadeMode() || boss->GetVictim() ||
        boss->GetCharmerOrOwnerGUID() || !tank.IsValidAttackTarget(boss) || !boss->InSamePhase(&tank) ||
        !caller->IsAlive() || !caller->InSamePhase(&tank) || !tank.IsValidAttackTarget(caller))
        return std::nullopt;
    result.Source = {caller->GetEntry(), caller->GetSpawnId()};
    auto radius = sWorld->getFloatConfig(CONFIG_CREATURE_FAMILY_ASSISTANCE_RADIUS);
    if (!std::isfinite(radius) || radius < 0 || radius > 100)
        return std::nullopt;
    DrakeAssistScan scan{Acore::AnyAssistCreatureInRangeCheck(caller, &tank, radius), *caller, {}};
    if (radius > 0)
    {
        for (auto dx : {-radius, radius})
            for (auto dy : {-radius, radius})
                if (!map.IsGridLoaded(caller->GetPositionX() + dx, caller->GetPositionY() + dy))
                    return std::nullopt;
        Cell::VisitObjects(caller, scan, radius);
        if (scan.Unknown)
            return std::nullopt;
    }

    // Only simulate the final tank corridor when the exact original patrol was the blocker.
    // The failed group step stays rejected regardless of the observation below.
    if (boss == caller && tank.IsWithinLOSInMap(boss))
    {
        auto const& sampledPosition = report->Anchors.front().Position;
        if (!PrincePatrolMatches(*boss) ||
            boss->GetExactDist(sampledPosition[0], sampledPosition[1], sampledPosition[2]) > 2.0f)
            return std::nullopt;
        // A recent report may still predate part of a walk. Rebuild the
        // clearance corridor to the observed unit at each admission.
        std::array location{boss->GetPositionX(), boss->GetPositionY(), boss->GetPositionZ()};
        auto path = ObservePveGroundPath(tank, location);
        if (path && path->Length <= 40 && UkFirstFloorPoint(path->Start) &&
            std::all_of(path->Points.begin(), path->Points.end(), UkFirstFloorPoint))
            result.TankPath = std::move(path);
    }

    PveUkStagingClearance staging;
    float const anchorDistance = tank.GetExactDist(355.6f, 133.0f, 30.745f);
    std::array<PveUkDrakePresence, PveUkDrakeSources.size()> scene{};
    for (std::size_t i = 0; i < scene.size(); ++i)
    {
        auto const& row = PveUkDrakeSources[i];
        auto& actor = scene[i];
        actor.Source = row.Source;
        auto const* data = sObjectMgr->GetCreatureData(row.Source.Spawn);
        if (!data || !data->dbData || data->mapid != 574 || !(data->phaseMask & phase) || !(data->spawnMask & 1u) ||
            data->id != row.Source.Entry || !Acore::IsValidMapCoord(data->posX, data->posY, data->posZ) ||
            std::hypot(data->posX - row.Home[0], data->posY - row.Home[1], data->posZ - row.Home[2]) > 0.1f)
            return std::nullopt;
        auto range = map.GetCreatureBySpawnIdStore().equal_range(row.Source.Spawn);
        auto* unit = range.first == range.second ? nullptr : range.first->second;
        if (range.first != range.second && (std::next(range.first) != range.second || !unit || !unit->IsInWorld() ||
                                            unit->FindMap() != &map || unit->GetSpawnId() != row.Source.Spawn ||
                                            unit->GetCreatureData() != data || unit->GetEntry() != row.Source.Entry ||
                                            unit->IsDuringRemoveFromWorld() || !(unit->GetPhaseMask() & phase)))
            return std::nullopt;
        if (!unit || !unit->IsAlive())
        {
            actor.Respawn = FirstFloorRespawn(map, row.Source, unit, data->phaseMask, now);
            if (!actor.Respawn)
                return std::nullopt;
            continue;
        }
        if (!unit->GetHealth() || !unit->IsAIEnabled || !unit->AI() || unit->IsInEvadeMode() ||
            unit->GetCharmerOrOwnerGUID() || unit->IsControlledByPlayer() ||
            (row.Source.Entry == 24083 ? unit->GetScriptName() != "npc_enslaved_proto_drake"
                                       : unit->GetAIName() != "SmartAI"))
            return std::nullopt;
        actor.Guid = unit->GetGUID().GetRawValue();
        actor.Helper = scan.Helpers.erase(actor.Guid) != 0;
        actor.Direct = unit == caller;
        std::array position{unit->GetPositionX(), unit->GetPositionY(), unit->GetPositionZ()};
        if (!Acore::IsValidMapCoord(position[0], position[1], position[2]))
            return std::nullopt;
        for (auto* player : party)
        {
            float aggro = unit->GetAggroRange(player), distance = unit->GetAttackDistance(player);
            float margin = std::max(aggro, distance) + unit->GetSpeed(MOVE_RUN) + unit->GetCombatReach() +
                           player->GetCombatReach() + 2.0f;
            if (!std::isfinite(aggro) || !std::isfinite(distance) || !std::isfinite(margin) || aggro < 0 ||
                distance < 0 || margin <= 0)
                return std::nullopt;
            // The helper scan and every actually rejected corridor below
            // still use their original full envelope.
            if (player->GetExactDist(unit) <= margin &&
                !staging.Allows(caller->GetSpawnId(), unit->GetSpawnId(), frame.Difficulty == DUNGEON_DIFFICULTY_NORMAL,
                                anchorDistance, [&] { return IsPveUkIdleHallSource(*player, *unit); }))
                actor.Direct = true;
            if (player->GetGUID().GetRawValue() == stop.Actor)
                actor.Direct |= DistanceToPath(position, rejected) <= margin;
            if (player == &tank && result.TankPath)
                actor.Direct |= DistanceToPath(position, *result.TankPath) <= margin;
        }
    }
    auto sampled = MonotonicNow();
    auto blockers = SelectPveUkDrakeBlockers(scene, phase, sampled);
    if (!blockers || (boss != caller && std::find(blockers->begin(), blockers->end(), stop.Blocker) == blockers->end()))
        return std::nullopt;
    result.Blockers = std::move(*blockers);
    result.Blockers.insert(result.Blockers.end(), scan.Helpers.begin(), scan.Helpers.end());
    // World130: the denied party walk intersects both handlers. A throw
    // from rest need only engage the caller if neither is an actual helper.
    // The full path and support checks still run before committing the cast.
    if (!moving && frame.Difficulty == DUNGEON_DIFFICULTY_NORMAL && PveUkExitKeeper(result.Source.Spawn) &&
        result.Blockers.size() == 2 && scan.Helpers.empty() && FirstDrakePairDown(map, tank) &&
        std::all_of(scene.begin(), scene.end(), [](auto const& row) { return !row.Helper; }) &&
        std::all_of(result.Blockers.begin(), result.Blockers.end(), [&](auto guid)
        {
            auto* unit = map.GetCreature(ObjectGuid(guid));
            return unit && unit->GetEntry() == 24082 && PveUkExitKeeper(unit->GetSpawnId()) &&
                   IsPveUkIdleHallSource(tank, *unit);
        }))
        result.Blockers = {result.Blocker};

    if (result.Source.Spawn == 1971381 && result.Blockers.size() == 2 && (!moving || moving->Move.Actor != result.Tank))
    {
        // MixedDrakeHelper scans both native assistance neighbourhoods and excludes
        // unknown or additional helpers. Recheck even while retaining a caster move.
        auto* drake = MixedDrakeHelper(map, tank, result, scene, phase);
        if (drake && PveUkPreferStagedDrake(scene, stop.Blocker, drake->GetGUID().GetRawValue(), phase, MonotonicNow(),
                                           tank.GetExactDist(355.6f, 133.0f, 30.745f),
                                           Acore::AnyAssistCreatureInRangeCheck(drake, &tank, radius)(caller)))
        {
            caller = drake;
            result.Blocker = caller->GetGUID().GetRawValue();
            result.Source = {caller->GetEntry(), caller->GetSpawnId()};
        }
    }
    if (!staging.Confirmed(result.Source.Spawn))
        return std::nullopt;
    if (moving && result.Source.Spawn == 1971385)
    {
        result.Spread = ObserveKeeperStage(map, frame, capture, party, tank, *caller, result, scene, rejected, moving);
        if (!result.Spread)
            return std::nullopt;
    }
    else if (moving && moving->Move.Actor == result.Tank)
    {
        result.Spread = ObserveDrakeTankStage(map, frame, capture, party, tank, *caller, result, scene, moving);
        if (!result.Spread)
            return std::nullopt;
    }
    else if (moving)
    {
        // Only retain the board's original spline, never propose a new destination
        // or a throw during motion. Recheck its entire corridor against live hazards.
        auto* partner = moving->Helper ? MixedDrakeHelper(map, tank, result, scene, phase) : nullptr;
        auto* axis = caller->GetEntry() == 24083 ? caller : partner;
        auto* ranged = axis == caller ? partner : caller;
        if (moving->Blocker != result.Blocker || !axis || axis->GetEntry() != 24083 ||
            (moving->Helper && (!partner || partner->GetGUID().GetRawValue() != moving->Helper)) ||
            (!moving->Helper && (result.Blockers.size() != 1 || result.Blockers.front() != moving->Blocker)) ||
            (ranged && moving->HandlerPosition !=
                           std::array{ranged->GetPositionX(), ranged->GetPositionY(), ranged->GetPositionZ()}) ||
            !IsPveUkDrakeDamageSource(*axis, phase) || !axis->IsStopped() || axis->HasAura(43664) ||
            moving->Source != std::array{axis->GetPositionX(), axis->GetPositionY(), axis->GetPositionZ()} ||
            moving->Tank != std::array{tank.GetPositionX(), tank.GetPositionY(), tank.GetPositionZ()})
            return std::nullopt;
        for (std::size_t i = 0; i < party.size(); ++i)
        {
            auto& player = *party[i];
            if (player.GetPetGUID() || player.IsCrowdControlled() || player.GetTradeData() || player.IsMounted() ||
                player.IsFlying() || player.isSwimming() || player.IsInFlight() || !player.IsStandState())
                return std::nullopt;
            if (frame.Members[i].Actor.Ticket.Actor == moving->Move.Actor)
            {
                if (&player == &tank || !ClearDrakeStaging(player, moving->Move.Path, frame.Group))
                    return std::nullopt;
                result.Spread = *moving;
            }
            else
            {
                PveGroundPathObservation point;
                point.Start = {player.GetPositionX(), player.GetPositionY(), player.GetPositionZ()};
                point.Points = {point.Start};
                if (!ClearDrakeStaging(player, point, frame.Group))
                    return std::nullopt;
            }
        }
        if (!result.Spread)
            return std::nullopt;
    }
    else if (IsPveUkFirstFloorGuard(result.Source.Entry, result.Source.Spawn))
    {
        result.Throw = ObserveRoomThrow(map, frame, capture, party, tank, result, scene, radius);
        // The entire formation must be gone for the Prince. If the leader
        // is not safe, try a verified member-only pull. Preserve the rejected
        // route identity and the group's full forecast independently.
        if (!result.Throw && result.Source.Spawn == 126032)
        {
            auto split = scene;
            // These flags were observed around the leader. Each candidate
            // gets its own fresh native scan in ObserveRoomThrow.
            for (auto& actor : split)
                actor.Helper = false;
            for (auto const& actor : split)
            {
                if (!actor.Guid || actor.Guid == result.Blocker ||
                    !IsPveUkRoomGuard(actor.Source.Entry, actor.Source.Spawn))
                    continue;
                PveUkDrakeContact candidate;
                candidate.Blocker = actor.Guid;
                candidate.Tank = result.Tank;
                candidate.SampledAt = result.SampledAt;
                candidate.RosterAuthority = result.RosterAuthority;
                if (auto step = ObserveRoomThrow(map, frame, capture, party, tank, candidate, split, radius))
                {
                    result.Split = std::move(candidate.Room);
                    result.Throw = std::move(step);
                    break;
                }
            }
        }
    }
    else if (result.Source.Entry == 24082 || result.Source.Entry == 24083)
    {
        result.Pull = ObserveDrakePull(map, frame, capture, party, tank, result, phase, HallHandlerAlive(scene));
        if (result.Source.Spawn == 1971385)
            result.Spread = ObserveKeeperStage(map, frame, capture, party, tank, *caller, result, scene, rejected, nullptr);
        else
            result.Spread = ObserveDrakeTankStage(map, frame, capture, party, tank, *caller, result, scene, nullptr);
        if (!result.Spread)
            result.Throw = ObserveDrakeThrow(map, frame, capture, party, tank, *caller, result, scene);
        else if (result.Pull)
            result.Pull->Admission = result.Spread->DeniedApproach ? "keeper-staging" : "drake-tank-staging";
    }
    result.PrinceClearance = Readiness::NotReady;
    if (!result.Blockers.empty())
        result.Reason = "hall-contacts";
    else if (!result.TankPath)
        result.Reason = "prince-ground-or-los";
    else
    {
        result.Reason = "party-clearance";
        bool clear = true;
        for (auto* player : party)
        {
            PveGroundPathObservation point;
            point.Start = {player->GetPositionX(), player->GetPositionY(), player->GetPositionZ()};
            point.Points.push_back(point.Start);
            if (!Clear(*player, point, frame.Group, nullptr))
                clear = false;
        }
        if (clear && Clear(tank, *result.TankPath, frame.Group, nullptr, std::span{&result.Prince, 1}))
        {
            result.PrinceClearance = Readiness::Ready;
            result.Throw = ObservePrinceThrow(frame, capture, party, tank, *boss, result, scene);
            result.Reason = "prince-only";
        }
    }
    auto end = MonotonicNow();
    if (end < now || end - now > 250 || !frame.IsCurrent(end) || !IsPveOpeningPackReportCurrent(*report, frame, end) ||
        !PveUkPrinceDestination(*report, end) ||
        !rosters.IsCurrent(frame.Group, roster->Revision, end, roster->Authority))
        return std::nullopt;
    return result;
}
}  // namespace

bool IsPveOnyxiaWarderMotion(Creature& unit, unsigned mode)
{
    if (!unit.IsInWorld() || unit.IsDuringRemoveFromWorld() || !unit.FindMap() || unit.GetMapId() != 249 ||
        !unit.GetInstanceId() || unit.GetMap()->GetSpawnMode() != mode)
        return false;
    auto* info = unit.GetCreatureTemplate();
    auto id = unit.GetWaypointPath();
    auto* path = id ? sWaypointMgr->GetPath(id) : nullptr;
    if (!info || unit.GetFormation() || !unit.IsAIEnabled || !unit.AI() || unit.GetAIName() != "SmartAI" ||
        unit.GetMotionMaster()->empty() || (id && (!path || path->Id != id)) ||
        !OnyxiaWarder::Layout(unit.GetSpawnId(), unit.GetEntry(), mode, info->Entry, id, path ? path->Nodes.size() : 0))
        return false;
    auto movement = unit.GetMotionMaster()->GetCurrentMovementGeneratorType();
    auto const* data = unit.GetCreatureData();
    if (!data || unit.GetDefaultMovementType() != movement)
        return false;
    if (!path)
        return movement == IDLE_MOTION_TYPE && unit.IsStopped() &&
               unit.GetExactDist(data->posX, data->posY, data->posZ) <= 1;
    if (movement != WAYPOINT_MOTION_TYPE)
        return false;

    PveGroundPathObservation loop;
    loop.Start = {data->posX, data->posY, data->posZ};
    for (auto const& node : path->Nodes)
    {
        std::array point{node.X, node.Y, node.Z};
        if (node.Id != loop.Points.size() + 1 || !WithinOnyxiaRoute(point) || node.EventId || node.Velocity ||
            node.Delay || node.SmoothTransition || node.MoveType != WAYPOINT_MOVE_TYPE_WALK ||
            !node.SplinePoints.empty())
            return false;
        loop.Points.push_back(point);
    }
    loop.Points.push_back(loop.Points.front());
    return DistanceToPath({unit.GetPositionX(), unit.GetPositionY(), unit.GetPositionZ()}, loop) <= 3;
}

std::optional<PveGroundPathObservation> ObservePveWarderStep(Player& tank, Creature& target,
                                                             PveGroundPathDiagnostic* diagnostic)
{
    if (!tank.IsInWorld() || tank.IsDuringRemoveFromWorld() || tank.IsBeingTeleported() || !tank.IsAlive() ||
        !tank.FindMap() || tank.GetMapId() != 249 || tank.FindMap() != target.FindMap() || !tank.InSamePhase(&target) ||
        !target.IsAlive() || target.IsInCombat() || target.IsEngaged() || target.GetCharmerOrOwnerGUID() ||
        target.IsInEvadeMode() || !IsPveOnyxiaWarderMotion(target, tank.GetMap()->GetSpawnMode()))
        return {};
    std::array goal{target.GetPositionX(), target.GetPositionY(), target.GetPositionZ()};
    if (!WithinOnyxiaRoute(goal) || !WithinOnyxiaRoute({tank.GetPositionX(), tank.GetPositionY(), tank.GetPositionZ()}))
        return {};
    // Never use the static spawn home when the original patrol is loaded.
    auto step = ObservePveLivingRouteStep(tank, goal, diagnostic);
    if (!step || step->Length < 1 || step->Length > 6 || !WithinOnyxiaRoute(step->Destination) ||
        !std::all_of(step->Points.begin(), step->Points.end(), WithinOnyxiaRoute))
        return {};
    return step;
}

PveWarderThrowObservation ObservePveWarderThrow(Player& tank, Creature& target)
{
    PveWarderThrowObservation sample;
    auto const* info = sSpellMgr->GetSpellInfo(PveHeroicThrow);
    if (!info || tank.getClass() != CLASS_WARRIOR || !tank.IsAlive() || !tank.IsInWorld() ||
        tank.IsDuringRemoveFromWorld() || tank.IsBeingTeleported() || !tank.FindMap() || tank.GetMapId() != 249 ||
        tank.FindMap() != target.FindMap() || !tank.InSamePhase(&target) || !target.IsAlive() ||
        !IsPveOnyxiaWarderMotion(target, tank.GetMap()->GetSpawnMode()))
        return sample;
    sample.Facing = tank.HasInArc(float(M_PI), &target);
    auto range = ObserveSupportSpellMaximumRange(tank, target, *info);
    if (range && std::isfinite(*range) && *range > 0.5f)
    {
        sample.Range = *range;
        sample.InRange = !tank.IsWithinMeleeRange(&target) && tank.IsWithinCombatRange(&target, *range - 0.5f) &&
                         tank.IsWithinLOSInMap(&target);
    }
    sample.Available = tank.HasActiveSpell(info->Id) && tank.GetSpellHistory()->IsReady(info) &&
                       !tank.GetSpellHistory()->HasGlobalCooldown(info) && tank.IsValidAttackTarget(&target, info) &&
                       !tank.HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_DISARMED) && tank.HasMainhandWeaponForAttack() &&
                       ObserveSupportItems(tank, *info).IsReady() &&
                       !static_cast<Unit&>(target).IsImmunedToSpell(info, &tank) &&
                       !target.IsImmunedToDamage(&tank, info);
    return sample;
}

std::optional<PveWarderExposure> ObservePveWarderExposure(Player& tank, Creature& unit, std::span<Player* const> party,
                                                          unsigned delay)
{
    auto* map = tank.FindMap();
    auto* group = tank.GetGroup();
    if (!map || !group || !group->isRaidGroup() || group->isLFGGroup() || map->GetId() != 249 ||
        !map->GetInstanceId() || map->GetSpawnMode() > 1 || group->GetRaidDifficulty() != map->GetDifficulty() ||
        party.size() != (map->Is25ManRaid() ? 25u : 10u) || party.size() != group->GetMembersCount() ||
        map->GetPlayers().getSize() != party.size() || std::find(party.begin(), party.end(), &tank) == party.end() ||
        !unit.IsAlive() || unit.FindMap() != map || unit.IsInCombat() || unit.IsEngaged() ||
        unit.GetCharmerOrOwnerGUID() || unit.IsInEvadeMode() || !IsPveOnyxiaWarderMotion(unit, map->GetSpawnMode()))
        return {};
    PveWarderExposure row;
    row.Guid = unit.GetGUID().GetRawValue();
    row.Spawn = unit.GetSpawnId();
    row.Waypoint = unit.GetWaypointPath();
    row.Position = {unit.GetPositionX(), unit.GetPositionY(), unit.GetPositionZ()};
    if (!WithinOnyxiaRoute(row.Position))
        return {};
    row.TankRange = tank.GetExactDist(&unit);
    row.TankLos = tank.IsWithinLOSInMap(&unit);
    row.Spacing.reserve(party.size());
    auto speed = unit.GetWaypointPath() ? unit.GetSpeed(MOVE_RUN) : 0.0f;
    for (auto* member : party)
    {
        if (!member || !member->IsInWorld() || member->FindMap() != map || member->GetGroup() != group ||
            member->IsDuringRemoveFromWorld() || member->IsBeingTeleported() || !member->IsAlive() ||
            !member->IsStopped() || member->isMoving() || member->IsFalling() || member->IsInCombat() ||
            !member->InSamePhase(&unit) || (member != &tank && !member->IsWithinDistInMap(&tank, 30)))
            return {};
        auto guid = member->GetGUID().GetRawValue();
        std::array pos{member->GetPositionX(), member->GetPositionY(), member->GetPositionZ()};
        if (!guid || !WithinOnyxiaRoute(pos) ||
            std::any_of(row.Spacing.begin(), row.Spacing.end(), [&](auto const& point) { return point.Guid == guid; }))
            return {};
        auto aggro = unit.GetAggroRange(member);
        auto attack = unit.GetAttackDistance(member);
        if (!std::isfinite(aggro) || !std::isfinite(attack) || aggro < 0 || attack < 0)
            return {};
        auto distance = member->GetExactDist(&unit);
        auto range = std::max(aggro, attack) + unit.GetCombatReach() + member->GetCombatReach() + 2;
        auto near = OnyxiaWarder::Sweep(distance, range, speed, delay);
        if (!near)
            return {};
        if (unit.CanStartAttack(member))
            row.NativeAttack.push_back(guid);
        if (*near)
            row.PatrolProximity.push_back(guid);
        row.Spacing.push_back({guid, pos, member->GetExactDist(&tank), distance, aggro, member->IsWithinLOSInMap(&unit),
                               member == &tank || member->IsWithinLOSInMap(&tank)});
    }
    return row;
}

namespace
{
bool WarderSpellAvailable(Player& actor, SpellInfo const& spell)
{
    return actor.HasActiveSpell(spell.Id) && actor.GetSpellHistory()->IsReady(&spell) &&
           !actor.GetSpellHistory()->HasGlobalCooldown(&spell);
}

OnyxiaWarder::Cast WarderCast(Player& actor, Unit& target, SpellInfo const& spell, PveCastWorkInput const& input,
                              unsigned minimum)
{
    if (!input.IsValid() || input.Availability != Readiness::Ready || !input.SingleCastMana || !input.PendingMana ||
        !input.CastOccupancyMs || !input.GlobalCooldownMs || !input.StartDelayMs || spell.GetRecoveryTime() ||
        !WarderSpellAvailable(actor, spell) || !std::isfinite(spell.Speed) || spell.Speed < 0)
        return {};
    auto distance = actor.GetDistance(target.GetPositionX(), target.GetPositionY(), target.GetPositionZ());
    // Spell.cpp unit target timeDelay uses a 5-yard minimum. Round up for planning.
    auto flight = spell.Speed > 0 ? std::ceil(1000.0 * std::max(5.0f, distance) / spell.Speed) : 0;
    if (!std::isfinite(distance) || !std::isfinite(flight) || flight > OnyxiaWarder::WindowMs)
        return {};
    return OnyxiaWarder::Project(actor.GetGUID().GetRawValue(), target.GetGUID().GetRawValue(), spell.Id, input.Mana,
                                 *input.PendingMana, *input.SingleCastMana, *input.StartDelayMs, *input.CastOccupancyMs,
                                 *input.GlobalCooldownMs, static_cast<unsigned>(flight), minimum);
}

OnyxiaWarder::Cast WarderBolt(Player& player, Creature& target, PveReadinessSnapshot const& actor)
{
    if (actor.Class != CLASS_MAGE || player.getClass() != CLASS_MAGE ||
        !OnyxiaWarder::Uses(actor.CombatStrategies, 116))
        return {};
    for (auto const& spell : actor.Spells)
    {
        if (spell.RequestedSpell != 116 || !IsPveMageDirectSpellFact(spell))
            continue;
        auto const* info = sSpellMgr->GetSpellInfo(spell.LearnedSpell);
        if (!info || !info->GetFirstRankSpell() || info->GetFirstRankSpell()->Id != 116 ||
            !info->Effects[1].IsEffect(SPELL_EFFECT_SCHOOL_DAMAGE) ||
            info->GetSchoolMask() != SPELL_SCHOOL_MASK_FROST || !player.IsValidAttackTarget(&target, info) ||
            static_cast<Unit&>(target).IsImmunedToSpell(info, &player) || target.IsImmunedToDamage(&player, info) ||
            target.IsImmunedToSpellEffect(info, 1, &player) ||
            ObservePveUkFrostboltTarget(player, target, *info, actor) != Readiness::Ready)
            continue;
        if (!OnyxiaWarder::ObserveSpellReach(player, target, *info, false))
            continue;
        auto input = BuildPveCastWorkInput(actor, spell);
        auto done = ObserveSupportMageDamageDoneStage(player, target, *info, 1);
        if (!input || !done)
            continue;
        auto taken = ObserveSupportMageDamageTakenStage(player, target, *info, *done);
        if (taken && taken->IsConsistent())
            return WarderCast(player, target, *info, *input, taken->Minimum);
    }
    return {};
}

unsigned WarderFire(Creature& source, Player& recipient, unsigned root)
{
    auto const* spell = sSpellMgr->GetSpellInfo(sSpellMgr->GetSpellIdForDifficulty(root, &source));
    auto stage = spell ? ObservePveNpcFireSpellDamageStage(source, recipient, *spell, EFFECT_0) : std::nullopt;
    return stage ? stage->Bonus.Taken[1] : 0u;
}

void WarderLoad(Player& tank, Creature& target, std::array<Creature*, 2> const& enemies, OnyxiaWarder::Load& load)
{
    load.Tank = tank.GetGUID().GetRawValue();
    load.Warder = target.GetGUID().GetRawValue();
    load.Health = tank.GetHealth();
    load.MaximumHealth = tank.GetMaxHealth();
    load.TargetHealth = target.GetHealth();
    auto const shot = ObservePveWarderThrow(tank, target);
    load.Range = shot.Range;
    load.InRange = shot.InRange;
    load.ThrowAvailable = shot.Available;
    load.Facing = shot.Facing;
    auto speed = target.m_modAttackSpeedPct[BASE_ATTACK];
    auto field = target.GetFloatValue(UNIT_FIELD_BASEATTACKTIME);
    if (std::isfinite(speed) && speed > 0 && std::isfinite(field) && field >= 1 && field <= 60000 &&
        field / speed <= 60000)
    {
        auto interval = target.GetAttackTime(BASE_ATTACK) * speed;
        if (std::isfinite(interval) && interval >= 1 && interval <= 60000)
            load.SwingMs = static_cast<unsigned>(interval);
    }
    if (auto melee = ObservePveNpcBasicMeleeDamageStage(target, tank))
        load.Swing = melee->Maximum;
    load.Lash = WarderFire(target, tank, 18958);
    std::uint64_t total = 0;
    for (auto* enemy : enemies)
        if (enemy)
        {
            auto pulse = WarderFire(*enemy, tank, 20203);
            if (!pulse)
                return;
            total += pulse;
        }
    if (total <= std::numeric_limits<unsigned>::max())
        load.Novas = static_cast<unsigned>(total);
    load.Pressure = OnyxiaWarder::Pressure(load);
}

std::optional<OnyxiaWarder::Plan> PlanWarders(Map& map, PveOnyxiaWarderContact const& contact,
                                              std::span<Player* const> party, std::array<Player*, 2> const& tanks,
                                              std::span<Creature* const> live)
{
    auto const& frame = contact.Source;
    std::vector<PveReadinessSnapshot> snapshots;
    auto report = ObservePveRunMapReadiness(map, frame, MonotonicNow(), nullptr, std::nullopt, &snapshots);
    if (!report || snapshots.size() != party.size() || report->Members.size() != party.size())
        return {};
    OnyxiaWarder::Plan plan;
    plan.Cohesive = report->Cohesion == Readiness::Ready;
    plan.UnassignedRisk = contact.UnassignedRisk;
    std::array<Creature*, 2> enemies{live.front(), nullptr};
    for (unsigned i = 1; i < live.size(); ++i)
        if (contact.Warders[i].ProposedTank == contact.Tanks[1])
            enemies[1] = live[i];
    for (unsigned t = 0; t < 2; ++t)
        if (enemies[t])
            WarderLoad(*tanks[t], *enemies[t], enemies, plan.Loads[t]);

    std::vector<std::array<OnyxiaWarder::Cast, 2>> options;
    for (unsigned i = 0; i < party.size(); ++i)
    {
        auto& player = *party[i];
        auto const& member = frame.Members[i];
        auto const& expected = member.Actor;
        auto const& actor = snapshots[i];
        auto id = player.GetGUID().GetRawValue();
        if (actor.Ticket.Actor != expected.Ticket.Actor || actor.Ticket.Actor.Guid != id ||
            actor.Authority != expected.Authority || actor.ControlAuthority != expected.ControlAuthority ||
            actor.AiControlEpoch != expected.AiControlEpoch || actor.AiSpatialEpoch != expected.AiSpatialEpoch ||
            actor.PhaseMask != expected.PhaseMask || actor.CandidateRole != member.Role ||
            actor.GroupGuid != frame.Group || actor.InstanceId != frame.Instance || actor.MapId != frame.ProfileId ||
            actor.Difficulty != frame.Difficulty)
            return {};
        auto* ai = sPlayerbotsMgr.GetLifecycleAI(&player);
        PveGroundPathObservation stationary;
        stationary.Start = {player.GetPositionX(), player.GetPositionY(), player.GetPositionZ()};
        stationary.Points = {stationary.Start};
        // Treat every selected enemy as in range at its Nova. A present
        // distance beyond 20 yards is not evidence about the next second.
        std::uint64_t exposure = 0;
        for (auto* enemy : enemies)
            if (enemy)
            {
                auto pulse = WarderFire(*enemy, player, 20203);
                if (!pulse)
                {
                    exposure = 0;
                    break;
                }
                exposure += pulse;
            }
        plan.Party.push_back({id, player.GetHealth(), exposure});
        if (report->Members[i].Report.State == Readiness::NotReady)
            plan.ReportVeto.push_back(id);
        if (!ai || !actor.Alive || actor.Ghost || actor.Paused || actor.NativeBlocked || actor.InCombat ||
            player.GetPetGUID() || player.IsCrowdControlled() || player.IsNonMeleeSpellCast(false) ||
            player.HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_PACIFIED | UNIT_FLAG_SILENCED) ||
            WaitForAttackStrategy::ShouldWait(ai) || !Clear(player, stationary, frame.Group, nullptr) ||
            EvaluatePveRoleEquipmentConstraints(actor, member.Role) != Readiness::Ready)
        {
            plan.Blocked.push_back(id);
            continue;
        }
        if (EvaluatePveCombatStrategyConstraints(actor) != Readiness::Ready ||
            (member.Role == Role::Tank && (id == plan.Loads[0].Tank || id == plan.Loads[1].Tank) &&
             (actor.Class != CLASS_WARRIOR || !OnyxiaWarder::Uses(actor.CombatStrategies, PveHeroicThrow))))
        {
            plan.NoStrategy.push_back(id);
            continue;
        }
        if (member.Role == Role::Damage)
        {
            auto bolt = WarderBolt(player, *enemies[0], actor);
            if (!bolt.Actor)
                plan.Unmeasured.push_back(id);
            else
            {
                plan.PrimaryDamage.push_back(bolt);
                plan.PrimaryPotential += bolt.Potential;
            }
        }
        if (member.Role != Role::Healer)
            continue;
        auto& choices = options.emplace_back();
        if (report->HealingTargets)
            for (auto const& fact : *report->HealingTargets)
            {
                if (fact.Source.Caster != actor.Ticket.Actor || !fact.CastInput || !fact.IfTakenUnchanged ||
                    fact.Source.Effect != 0 || fact.Source.RequestedSpell != fact.CanonicalRoot ||
                    !OnyxiaWarder::Uses(actor.CombatStrategies, fact.CanonicalRoot))
                    continue;
                auto const* info = sSpellMgr->GetSpellInfo(fact.Source.LearnedSpell);
                for (unsigned t = 0; t < 2; ++t)
                    if (info && enemies[t] && fact.Source.Recipient == contact.Tanks[t])
                    {
                        auto cast = WarderCast(player, *tanks[t], *info, *fact.CastInput,
                                               fact.IfTakenUnchanged->AfterAbsorb.Minimum);
                        if (cast.Potential > choices[t].Potential)
                            choices[t] = cast;
                    }
            }
        if (!choices[0].Actor && !choices[1].Actor)
            plan.Unmeasured.push_back(id);
    }
    auto split = OnyxiaWarder::Split(plan.Loads, options);
    if (!split)
        return {};
    plan.Healing = std::move(*split);
    return plan;
}

// As in ObserveOpeningCooldownSchedule, inspect the existing shared ledger.
// Do not bind a new ledger, refresh a task, or cancel another support assignment.
void WarderSchedule(OnyxiaWarder::Review& review, PveStagedRunFrame const& frame, GroupRosterSnapshot const& roster,
                    std::span<Player* const> party)
{
    if (!sPlayerbotAIConfig.GroupSupportEnabled || !roster.Raid || roster.GroupGuid != frame.Group ||
        roster.RaidDifficulty != frame.Difficulty || roster.Members.size() != party.size() ||
        party.size() != frame.Members.size() || !frame.IsCurrent(MonotonicNow()))
        return;
    std::shared_ptr<SupportReservations> ledger;
    for (unsigned i = 0; i < party.size(); ++i)
    {
        auto* ai = sPlayerbotsMgr.GetLifecycleAI(party[i]);
        auto const& expected = frame.Members[i].Actor;
        if (!ai || CapturePveActor(party[i], ai) != expected.Ticket.Actor)
            return;
        auto& state = ai->GetSupportState();
        auto const& current = state.Reservations();
        if (!current || (ledger && current != ledger) || state.ControlEpoch() != expected.AiControlEpoch ||
            state.SpatialEpoch() != expected.AiSpatialEpoch ||
            state.CaptureControlAuthority() != expected.ControlAuthority ||
            state.CapturePveAuthority() != expected.Authority)
            return;
        if (state.Intent() || state.DueIntent())
        {
            review.Cooldowns = OnyxiaWarder::Schedule::Busy;
            review.ReservedActor = expected.Ticket.Actor.Guid;
            return;
        }
        ledger = current;
    }
    if (!ledger || ledger->Size() > SupportReservations::MaximumTasks)
        return;
    auto const& context = ledger->Context();
    if (!context.IsValid() || context.GroupGuid != frame.Group || context.MapId != frame.ProfileId ||
        context.InstanceId != frame.Instance || context.WorldRosterRevision != roster.Revision)
        return;
    for (auto const& task : ledger->Snapshot())
        switch (task.State)
        {
            case TaskState::Completed:
            case TaskState::Cancelled:
            case TaskState::Expired:
                break;
            case TaskState::Proposed:
            case TaskState::Reserved:
            case TaskState::Armed:
            case TaskState::Due:
            case TaskState::Executing:
            case TaskState::Observed:
            case TaskState::Blocked:
                review.Cooldowns = OnyxiaWarder::Schedule::Busy;
                review.ReservedActor = task.Token.Actor.Guid;
                review.ReservedFamily = static_cast<unsigned>(task.Family);
                return;
            default:
                return;
        }
    review.Cooldowns = OnyxiaWarder::Schedule::Idle;
}

// ThreatManager::CalculateModifiedThreat, Player::ApplySpellMod and
// Spell::HandleThreatSpells. Do not call ApplySpellMod: it can consume charges.
std::optional<OnyxiaWarder::Coefficients> WarderCoefficients(Player& player, unsigned id, bool heal,
                                                             bool requireReady = true)
{
    auto const* info = sSpellMgr->GetSpellInfo(id);
    if (!info || info->IsPositive() != heal || (requireReady && !WarderSpellAvailable(player, *info)) ||
        info->HasAttribute(SPELL_ATTR1_NO_THREAT) || info->HasAttribute(SPELL_ATTR3_SUPPRESS_TARGET_PROCS) ||
        player.GetSpellModOwner() != &player || !info->SchoolMask || (info->SchoolMask & (info->SchoolMask - 1)))
        return {};
    OnyxiaWarder::Coefficients coeff;
    coeff.School = player.GetTotalAuraMultiplierByMiscMask(SPELL_AURA_MOD_THREAT, info->SchoolMask);
    if (auto const* entry = sSpellMgr->GetSpellThreatEntry(id))
    {
        if (entry->apPctMod != 0.0f)
            return {};
        coeff.Spell = entry->pctMod;
        coeff.Initial = static_cast<float>(entry->flatMod);
    }
    else if (!info->HasAttribute(SPELL_ATTR0_CU_NO_INITIAL_THREAT))
        coeff.Initial = static_cast<float>(info->SpellLevel);
    auto const& modifiers = player.GetSpellModList(SPELLMOD_THREAT);
    if (modifiers.size() > 256)
        return {};
    for (auto const* mod : modifiers)
    {
        if (!mod || mod->op != SPELLMOD_THREAT)
            return {};
        auto affected = ObserveSupportSpellModifierEligibility(*info, *mod);
        if (!affected)
            return {};
        if (!*affected)
            continue;
        if ((mod->ownerAura && mod->ownerAura->IsUsingCharges()) || mod->type != SPELLMOD_PCT)
            return {};
        coeff.Modifier += static_cast<float>(mod->value) / 100.0f;
        if (!std::isfinite(coeff.Modifier) || coeff.Modifier <= 0)
            return {};
    }
    return coeff.Valid() ? std::optional{coeff} : std::nullopt;
}

void WarderThreat(OnyxiaWarder::Review& review, OnyxiaWarder::Plan const& plan, std::span<Player* const> party,
                  std::array<Player*, 2> const& tanks, std::span<Creature* const> live)
{
    using OnyxiaWarder::Threat;
    if (plan.UnassignedRisk)
        return;
    for (auto* player : party)
    {
        auto const& mgr = player->GetThreatMgr();
        // AutomaticThreatSupport::ThreatOpenerAvailable and SupportEffectObserver::ActiveRedirect
        // require live caster redirection. Inspect all party members, including the two tanks.
        if (mgr.HasRedirects() || player->HasAura(57933) || player->HasAura(34477) || player->HasAura(57934))
        {
            review.Situation = Threat::Redirect;
            review.ConflictActor = player->GetGUID().GetRawValue();
            return;
        }
        if (mgr.IsThreateningAnyone(true) || player->HasAuraType(SPELL_AURA_MOD_TOTAL_THREAT))
        {
            review.Situation = Threat::Occupied;
            review.ConflictActor = player->GetGUID().GetRawValue();
            return;
        }
    }
    for (unsigned t = 0; t < 2; ++t)
    {
        auto const& load = plan.Loads[t];
        if (!load.Tank)
            continue;
        auto enemy = std::find_if(live.begin(), live.end(),
                                  [&](auto* unit) { return unit->GetGUID().GetRawValue() == load.Warder; });
        if (enemy == live.end() || load.Tank != tanks[t]->GetGUID().GetRawValue())
            return;
        auto const& mgr = (*enemy)->GetThreatMgr();
        if (!mgr.CanHaveThreatList() || !mgr.IsThreatListEmpty(true) || mgr.GetFixateTarget() ||
            (*enemy)->HasAuraType(SPELL_AURA_MOD_TAUNT) || (*enemy)->GetVictim() || (*enemy)->IsEngaged())
        {
            review.Situation = Threat::Occupied;
            review.ConflictActor = load.Warder;
            return;
        }
        auto& tank = *tanks[t];
        if (tank.getClass() != CLASS_WARRIOR || tank.GetShapeshiftForm() != FORM_DEFENSIVESTANCE)
        {
            review.Situation = Threat::Stance;
            review.ConflictActor = load.Tank;
            return;
        }
        auto coeff = WarderCoefficients(tank, PveHeroicThrow, false);
        if (!coeff || coeff->Initial != 0 || !load.ThrowAvailable)
            return;
        auto& row = review.Targets[t];
        row.Tank = load.Tank;
        row.Enemy = load.Warder;
        row.ThreatPerThrowDamage = coeff->Modified(1.0f);
    }
    auto project = [&](OnyxiaWarder::Cast const& cast, bool heal)
    {
        auto found = std::find_if(party.begin(), party.end(),
                                  [&](auto* actor) { return actor->GetGUID().GetRawValue() == cast.Actor; });
        if (found == party.end() || !OnyxiaWarder::Timed(cast))
            return false;
        auto coeff = WarderCoefficients(**found, cast.Spell, heal);
        if (!coeff)
            return false;
        auto row = OnyxiaWarder::ProjectThreat(cast, *coeff, heal, heal && (*found)->getClass() == CLASS_PALADIN);
        if (!row)
            return false;
        review.Targets[0].Include(*row);
        if (heal && plan.Loads[1].Tank)
            review.Targets[1].Include(*row);
        return true;
    };
    for (auto const& row : plan.Healing.Assignments)
        if (!project(row, true))
            return;
    for (auto const& row : plan.PrimaryDamage)
        if (!project(row, false))
            return;
    if (plan.Blocked.empty() && plan.NoStrategy.empty() && plan.Unmeasured.empty() &&
        plan.Healing.Assignments.size() + plan.PrimaryDamage.size() + 2 == party.size() &&
        review.Targets[0].RequiredThrowDamage() && (!plan.Loads[1].Tank || review.Targets[1].RequiredThrowDamage()))
        review.Situation = Threat::MeasuredDemand;
}

std::optional<PveOnyxiaWarderContact> InspectWarders(Map& map, PveStagedRunFrame const& frame,
                                                     std::span<Player* const> party, std::uint32_t phase,
                                                     PveRouteApproachDiagnostic const& stop,
                                                     GroupRosterSnapshot const& roster,
                                                     std::array<std::uint64_t, 2> const& tankIds, Milliseconds started,
                                                     bool measure)
{
    if (stop.Reason != "native-aggro-clearance" || !stop.Blocker || !stop.Actor || party.size() != frame.Members.size())
        return {};
    PveOnyxiaWarderContact out;
    out.Source = frame;
    out.Actor = stop.Actor;
    out.Target = stop.Blocker;
    out.RosterAuthority = roster.Authority;
    std::array<Player*, 2> tanks{};
    for (std::size_t i = 0; i < party.size(); ++i)
    {
        auto* p = party[i];
        auto* ai = p ? sPlayerbotsMgr.GetLifecycleAI(p) : nullptr;
        if (!p || !ai || !p->IsStopped() || p->isMoving() || p->IsFalling() || ai->GetSupportState().Intent() ||
            ai->GetSupportState().DueIntent() ||
            !WithinOnyxiaRoute({p->GetPositionX(), p->GetPositionY(), p->GetPositionZ()}))
            return {};
        for (unsigned j = 0; j < tanks.size(); ++j)
            if (tankIds[j] == p->GetGUID().GetRawValue())
            {
                tanks[j] = p;
                out.Tanks[j] = frame.Members[i].Actor.Ticket.Actor;
            }
    }
    auto* caller = map.GetCreature(ObjectGuid(stop.Blocker));
    if (!tanks[0] || !tanks[1] || !caller || caller->GetEntry() != 12129 || caller->GetSpawnId() < 12550 ||
        caller->GetSpawnId() > 12553)
        return {};
    for (auto* p : party)
        if (p != tanks[0] && (!p->IsWithinDistInMap(tanks[0], 30) || !p->IsWithinLOSInMap(tanks[0])))
            return {};
    out.TargetSpawn = caller->GetSpawnId();
    out.Goal = FirstOnyxiaRouteGoal + out.TargetSpawn - 12550;
    auto radius = sWorld->getFloatConfig(CONFIG_CREATURE_FAMILY_ASSISTANCE_RADIUS);
    auto delay = sWorld->getIntConfig(CONFIG_CREATURE_FAMILY_ASSISTANCE_DELAY);
    if (!std::isfinite(radius) || radius < 0 || radius > 100 || delay > 10000)
        return {};
    out.AssistanceRadius = radius;
    out.AssistanceDelayMs = delay;

    // Creature::CallAssistance + AnyAssistCreatureInRangeCheck. Check both
    // directions independently, including unexpected non-warder helpers.
    auto const& store = map.GetCreatureBySpawnIdStore();
    std::vector<Creature*> live;
    for (unsigned i = 0; i < 4; ++i)
    {
        auto const& row = OnyxiaRoute[i];
        auto const* data = sObjectMgr->GetCreatureData(row.Spawn);
        if (!data || !data->dbData || data->mapid != 249 || data->id != row.Entry || !(data->phaseMask & phase) ||
            !(data->spawnMask & (1u << frame.Difficulty)) || !WithinOnyxiaRoute({data->posX, data->posY, data->posZ}) ||
            std::hypot(data->posX - row.Home[0], data->posY - row.Home[1], data->posZ - row.Home[2]) > 0.1f)
            return {};
        auto [first, end] = store.equal_range(row.Spawn);
        auto respawn = map.GetCreatureRespawnTime(row.Spawn);
        if (first == end)
        {
            if (!respawn && map.IsGridLoaded(row.Home[0], row.Home[1]))
                return {};
            if (respawn <= GameTime::GetGameTime().count() + 15)
                out.UnobservedPatrol = true;
            continue;
        }
        auto* unit = first->second;
        if (std::next(first) != end || !unit || unit->FindMap() != &map || unit->GetSpawnId() != row.Spawn ||
            unit->GetCreatureData() != data || !unit->IsInWorld() || unit->IsDuringRemoveFromWorld() ||
            unit->GetEntry() != row.Entry || !(unit->GetPhaseMask() & phase))
            return {};
        if (!unit->IsAlive())
        {
            if (unit->GetHealth() || (respawn && respawn != unit->GetRespawnTime()))
                return {};
            if (unit->GetRespawnTime() <= GameTime::GetGameTime().count() + 15)
                out.UnobservedPatrol = true;
            continue;
        }
        if (respawn || !unit->GetHealth() || !unit->GetMaxHealth() || unit->IsInCombat() || unit->GetVictim() ||
            unit->IsEngaged() || unit->IsInEvadeMode() || unit->GetCharmerOrOwnerGUID() || unit->IsCrowdControlled() ||
            unit->HasBreakableByDamageCrowdControlAura() || !unit->isTargetableForAttack() ||
            !tanks[0]->IsValidAttackTarget(unit) || !tanks[1]->IsValidAttackTarget(unit) ||
            !unit->HasReactState(REACT_AGGRESSIVE) || unit->m_CombatDistance != 0 ||
            !IsPveOnyxiaWarderMotion(*unit, frame.Difficulty))
            return {};
        live.push_back(unit);
    }
    auto first = std::find(live.begin(), live.end(), caller);
    if (first == live.end())
        return {};
    std::rotate(live.begin(), first, first + 1);
    auto speed = [](Creature* u) { return u->GetWaypointPath() ? u->GetSpeed(MOVE_RUN) : 0.0f; };
    for (auto* unit : live)
    {
        auto exposure = ObservePveWarderExposure(*tanks[0], *unit, party, delay);
        // Preserve occlusion as a measurable observation on bends, but never
        // approve contact until the entire formation can see the lead tank.
        if (!exposure || std::any_of(exposure->Spacing.begin(), exposure->Spacing.end(),
                                     [](auto const& row) { return !row.TankLos; }))
            return {};
        out.Warders.push_back(std::move(*exposure));
    }
    std::array<bool, 4> selected{};
    selected[0] = true;
    for (unsigned i = 1; i < live.size(); ++i)
        selected[i] = !out.Warders[i].NativeAttack.empty() || !out.Warders[i].PatrolProximity.empty();

    // Delayed assistance suppresses recursive calls. Traverse possible extra
    // callers conservatively as risk only, never as guaranteed attackers.
    std::array<bool, 4> visited{};
    std::set<std::uint64_t> unknown;
    for (unsigned pass = 0; pass < live.size() && radius > 0; ++pass)
    {
        unsigned i = 0;
        while (i < live.size() && (!selected[i] || visited[i]))
            ++i;
        if (i == live.size())
            break;
        visited[i] = true;
        auto* source = live[i];
        for (auto dx : {-radius, radius})
            for (auto dy : {-radius, radius})
                if (!map.IsGridLoaded(source->GetPositionX() + dx, source->GetPositionY() + dy))
                    return {};
        for (auto* tank : tanks)
        {
            DrakeAssistScan scan{Acore::AnyAssistCreatureInRangeCheck(source, tank, radius), *source, {}};
            Cell::VisitObjects(source, scan, radius);
            if (scan.Unknown)
                return {};
            for (auto guid : scan.Helpers)
            {
                auto it = std::find_if(out.Warders.begin(), out.Warders.end(),
                                       [&](auto const& row) { return row.Guid == guid; });
                if (it == out.Warders.end())
                    unknown.insert(guid);
                else
                {
                    it->NativeAssist = true;
                    selected[it - out.Warders.begin()] = true;
                }
            }
        }
        for (unsigned j = 0; j < live.size(); ++j)
        {
            if (i == j)
                continue;
            auto* other = live[j];
            if (!other->CanAssistTo(source, tanks[0]) && !other->CanAssistTo(source, tanks[1]))
                continue;
            auto risk = OnyxiaWarder::Sweep(source->GetExactDist(other), radius, speed(source) + speed(other), delay);
            if (!risk)
                return {};
            if (*risk)
            {
                out.Warders[j].PatrolAssistRisk = true;
                selected[j] = true;
            }
        }
    }
    out.OtherHelpers.assign(unknown.begin(), unknown.end());
    out.UnassignedRisk = !unknown.empty() || out.UnobservedPatrol;
    out.Warders.front().ProposedTank = out.Tanks[0];
    std::array<unsigned, 4> risks{};
    for (unsigned i = 1; i < live.size(); ++i)
    {
        auto const& row = out.Warders[i];
        risks[i] = OnyxiaWarder::Risk(!row.NativeAttack.empty(), row.NativeAssist, !row.PatrolProximity.empty(),
                                      row.PatrolAssistRisk);
    }
    auto reserve = OnyxiaWarder::Reserve(risks);
    for (unsigned i = 1; i < live.size(); ++i)
        if (selected[i])
        {
            if (reserve && *reserve == i)
                out.Warders[i].ProposedTank = out.Tanks[1];
            else
                out.UnassignedRisk = true;
        }

    if (measure)
    {
        out.Opening = PlanWarders(map, out, party, tanks, live);
        if (out.Opening)
        {
            out.Evaluation = OnyxiaWarder::Decide(*out.Opening, frame.Difficulty);
            OnyxiaWarder::Review review;
            WarderSchedule(review, frame, roster, party);
            WarderThreat(review, *out.Opening, party, tanks, live);
            OnyxiaWarder::ApplyReview(out.Evaluation, review);
        }
    }
    out.SampledAt = MonotonicNow();
    if (out.SampledAt < started || out.SampledAt - started > 250 ||
        !GroupRosterStore::Instance().IsCurrent(frame.Group, roster.Revision, out.SampledAt, roster.Authority))
        return {};
    auto owner = PveRunOwnershipStore::Instance().Read(frame.Group, out.Tanks[0], out.SampledAt);
    if (!owner || !frame.IsCurrent(out.SampledAt) || !MatchesPveRaidMapOwner(*owner, frame, out.SampledAt))
        return {};
    return out;
}

std::optional<PveEntranceMusterObservation> ObserveNexusChamber(Map& map, PveStagedRunFrame const& frame,
                                                                std::optional<std::array<float, 3>> fixed,
                                                                PveRouteApproachDiagnostic* stop)
{
    auto now = MonotonicNow();
    if (!frame.IsCurrent(now) || frame.ProfileId != 576 || frame.ProfileVersion != 1 || map.GetId() != 576 ||
        !map.GetInstanceId() || map.GetInstanceId() != frame.Instance || frame.Difficulty > 1 ||
        frame.Difficulty != map.GetDifficulty() || frame.Members.size() != 5 || map.GetPlayers().getSize() != 5 ||
        !sPlayerbotAIConfig.AutonomousPveEnabled)
        return {};
    std::array<Player*, 5> party{};
    PlayerbotAI* leader = nullptr;
    for (auto const& ref : map.GetPlayers())
    {
        auto* p = ref.GetSource();
        if (!p || !p->IsAlive() || p->IsInCombat() || p->GetVictim() || !p->IsStandState() || p->GetTradeData() ||
            p->IsMounted() || p->IsFalling() || p->IsCrowdControlled() ||
            !InNexusChamber({p->GetPositionX(), p->GetPositionY(), p->GetPositionZ()}))
            return {};
        auto* ai = sPlayerbotsMgr.GetLifecycleAI(p);
        if (!ai || ai->GetMaster() || ai->GetSupportState().DueIntent())
            return {};
        auto id = CapturePveActor(p, ai);
        auto it = std::find_if(frame.Members.begin(), frame.Members.end(),
                               [&](auto const& m) { return m.Actor.Ticket.Actor == id; });
        if (it == frame.Members.end() || id.Human || party[it - frame.Members.begin()])
            return {};
        if (it->Role == Role::Tank)
        {
            if (leader)
                return {};
            leader = ai;
        }
        party[it - frame.Members.begin()] = p;
    }
    if (!leader || !leader->GetBot())
        return {};
    auto& tank = *leader->GetBot();
    auto owner = PveRunOwnershipStore::Instance().Read(frame.Group, CapturePveActor(&tank, leader), now);
    if (!owner || (owner->State != PveRunState::Staging && owner->State != PveRunState::Running) ||
        owner->Control != frame.Control || owner->DatabaseRevision != frame.DatabaseRevision ||
        owner->ProfileId != 576 || owner->ProfileVersion != 1 || owner->Instance != frame.Instance ||
        owner->Difficulty != frame.Difficulty || owner->RunAuthority != frame.RunAuthority ||
        owner->Policy != frame.Policy || owner->GroupAuthority != frame.GroupAuthority)
        return {};
    auto goal = ObserveNexusApproach(*leader);
    if (!goal || !IsNexusSphereRoute(goal->Route))
        return {};
    auto destination = goal->Destination;
    if (fixed)
        destination = *fixed;
    else if (goal->InReach)
        destination = {tank.GetPositionX(), tank.GetPositionY(), tank.GetPositionZ()};
    else
    {
        auto ground = map.GetHeight(tank.GetPhaseMask(), destination[0], destination[1], destination[2] + 1, true, 3);
        if (!std::isfinite(ground) || std::abs(ground - destination[2]) > 1.5f)
            return {};
        destination[2] = ground;
        auto step = ObservePveLivingRouteStep(tank, destination);
        if (!step || step->Length > 6 || step->Length <= 1 ||
            !std::all_of(step->Points.begin(), step->Points.end(), InNexusChamber))
            return {};
        destination = step->Destination;
    }
    if (!InNexusChamber(destination) || tank.GetExactDist(destination[0], destination[1], destination[2]) > 6.1f)
        return {};
    PveEntranceMusterObservation result;
    result.Source = frame;
    result.RouteGoal = goal->Route;
    for (std::size_t i = 0; i < party.size(); ++i)
    {
        auto* p = party[i];
        if (!p || (p != &tank && (p->GetExactDist(&tank) > 12 || !p->IsWithinLOSInMap(&tank))))
            return {};
        bool arrived = p->GetExactDist(destination[0], destination[1], destination[2]) <= 1;
        PveGroundPathObservation path;
        if (arrived)
            path.Points.push_back(path.Start = {p->GetPositionX(), p->GetPositionY(), p->GetPositionZ()});
        else
        {
            auto leg = ObservePveGroundPath(*p, destination);
            if (!leg || leg->Length > 12 || !std::all_of(leg->Points.begin(), leg->Points.end(), InNexusChamber))
                return {};
            path = std::move(*leg);
        }
        if (!Clear(*p, path, frame.Group, stop, {}, false, false, false, goal->FrozenBoss))
            return {};
        if (!arrived)
            result.Members.push_back({frame.Members[i].Actor.Ticket.Actor, std::move(path)});
    }
    result.SampledAt = MonotonicNow();
    if (result.SampledAt < now || result.SampledAt - now > 250 || !frame.IsCurrent(result.SampledAt) ||
        !owner->IsCurrent(result.SampledAt))
        return {};
    return result;
}

std::optional<PveEntranceMusterObservation> ObserveOnyxiaStage(Map& map, PveStagedRunFrame const& frame,
                                                               std::optional<std::array<float, 3>> fixed,
                                                               PveRouteApproachDiagnostic* diagnostic,
                                                               std::optional<PveOnyxiaWarderContact>* contact = nullptr)
{
    auto now = MonotonicNow();
    if (!sPlayerbotAIConfig.AutonomousPveEnabled || !frame.IsCurrent(now) || frame.ProfileId != 249 ||
        frame.ProfileVersion != 1 || frame.Entrance || frame.Difficulty > 1 || map.GetId() != 249 || !map.IsRaid() ||
        map.GetInstanceId() != frame.Instance || map.GetDifficulty() != frame.Difficulty ||
        frame.Members.size() != (frame.Difficulty ? 25u : 10u))
        return std::nullopt;
    auto owner = PveRunOwnershipStore::Instance().Read(frame.Group, frame.Members.front().Actor.Ticket.Actor, now);
    auto* native = map.ToInstanceMap();
    auto* script = native ? native->GetInstanceScript() : nullptr;
    if (!owner || !MatchesPveRaidMapOwner(*owner, frame, now) || !script || script->IsEncounterInProgress() ||
        script->GetBossState(0) != NOT_STARTED || map.GetPlayers().getSize() != frame.Members.size())
        return std::nullopt;

    auto roster = GroupRosterStore::Instance().Snapshot(frame.Group, now);
    if (!roster || !roster->Raid || roster->RaidDifficulty != frame.Difficulty ||
        roster->Members.size() != frame.Members.size() ||
        !GroupRosterStore::Instance().IsCurrent(frame.Group, roster->Revision, now, roster->Authority))
        return std::nullopt;
    std::vector<OnyxiaWarder::Slot> roles;
    std::array<Player*, 25> players{};
    Player* tank = nullptr;
    std::uint32_t phase = ~0u;
    for (auto const& ref : map.GetPlayers())
    {
        auto* p = ref.GetSource();
        if (!p || !p->IsAlive() || !p->IsInWorld() || p->IsDuringRemoveFromWorld() || p->IsInCombat() ||
            p->GetVictim() || p->IsBeingTeleported() || p->IsCrowdControlled() || p->IsNonMeleeSpellCast(false) ||
            p->GetCharmerOrOwnerGUID() || p->GetVehicle() || p->GetTransport() || p->IsMounted() || p->isSwimming() ||
            p->IsFlying() || !p->IsStandState() || !p->GetGroup() || !p->GetGroup()->isRaidGroup() ||
            p->GetGroup()->GetGUID().GetRawValue() != frame.Group ||
            p->GetGroup()->GetMembersCount() != frame.Members.size() ||
            p->GetGroup()->GetRaidDifficulty() != frame.Difficulty || !p->GetMaxHealth() ||
            std::uint64_t{p->GetHealth()} * 10 < std::uint64_t{p->GetMaxHealth()} * 9)
            return std::nullopt;
        auto* ai = sPlayerbotsMgr.GetLifecycleAI(p);
        if (!ai || ai->GetMaster() || ai->GetSupportState().IsPaused())
            return std::nullopt;
        auto actor = CapturePveActor(p, ai);
        auto it = std::find_if(frame.Members.begin(), frame.Members.end(),
                               [&](auto const& m) { return m.Actor.Ticket.Actor == actor; });
        if (it == frame.Members.end() || actor.Human || it->Actor.PhaseMask != p->GetPhaseMask() ||
            it->Actor.InCombat || it->Actor.Authority != ai->GetSupportState().CapturePveAuthority() ||
            it->Actor.ControlAuthority != ai->GetSupportState().CaptureControlAuthority())
            return std::nullopt;
        auto slot = std::find_if(roster->Members.begin(), roster->Members.end(),
                                 [&](auto const& value) { return value.Guid == actor.Guid; });
        auto expected = it->Role == Role::Tank     ? lfg::PLAYER_ROLE_TANK
                        : it->Role == Role::Healer ? lfg::PLAYER_ROLE_HEALER
                                                   : lfg::PLAYER_ROLE_DAMAGE;
        if ((it->Role != Role::Tank && it->Role != Role::Healer && it->Role != Role::Damage) ||
            slot == roster->Members.end() || slot->Kind != RosterMemberKind::Bot ||
            slot->SessionEpoch != actor.SessionEpoch || slot->Subgroup != it->Actor.Subgroup ||
            (slot->Roles & ~lfg::PLAYER_ROLE_LEADER) != expected || players[it - frame.Members.begin()])
            return std::nullopt;
        bool main = slot->Flags & MEMBER_FLAG_MAINTANK;
        roles.push_back({actor.Guid, it->Role == Role::Tank, it->Role == Role::Healer, main});
        players[it - frame.Members.begin()] = p;
        phase &= p->GetPhaseMask();
        if (main)
            tank = p;
    }
    auto tankIds = OnyxiaWarder::Tanks(frame.Difficulty, roles);
    if (!tank || !phase || !tankIds || (*tankIds)[0] != tank->GetGUID().GetRawValue())
        return std::nullopt;
    auto const& store = map.GetCreatureBySpawnIdStore();
    PveEntranceMusterObservation result;
    result.Source = frame;
    std::array<float, 3> destination{};
    Creature* activeWarder = nullptr;
    for (std::size_t i = 0; i < OnyxiaRoute.size(); ++i)
    {
        auto const& row = OnyxiaRoute[i];
        auto const* data = sObjectMgr->GetCreatureData(row.Spawn);
        if (!data || !data->dbData || data->mapid != 249 || data->id != row.Entry || !(data->phaseMask & phase) ||
            !(data->spawnMask & (1u << frame.Difficulty)) || !WithinOnyxiaRoute({data->posX, data->posY, data->posZ}) ||
            std::hypot(data->posX - row.Home[0], data->posY - row.Home[1], data->posZ - row.Home[2]) > 0.1f)
            return std::nullopt;
        auto [first, last] = store.equal_range(row.Spawn);
        auto* enemy = first == last ? nullptr : first->second;
        if (first != last &&
            (std::next(first) != last || !enemy || enemy->FindMap() != &map || enemy->GetCreatureData() != data ||
             enemy->GetSpawnId() != row.Spawn || enemy->GetEntry() != row.Entry || !(enemy->GetPhaseMask() & phase) ||
             !enemy->IsInWorld() || enemy->IsDuringRemoveFromWorld()))
            return std::nullopt;
        auto respawn = map.GetCreatureRespawnTime(row.Spawn);
        if (enemy && !enemy->IsAlive())
        {
            if (enemy->GetHealth() || (respawn && respawn != enemy->GetRespawnTime()))
                return std::nullopt;
            respawn = enemy->GetRespawnTime();
        }
        if (respawn > 0)
        {
            if (row.Entry == 10184 || (enemy && enemy->IsAlive()) || respawn <= GameTime::GetGameTime().count() + 10)
                return std::nullopt;
            continue;
        }
        if (!enemy && map.IsGridLoaded(row.Home[0], row.Home[1]))
            return std::nullopt;
        destination = row.Home;
        if (enemy)
        {
            if (!enemy->IsAlive() || !enemy->GetHealth() || enemy->IsInCombat() || enemy->IsEngaged() ||
                enemy->GetCharmerOrOwnerGUID() || enemy->IsInEvadeMode() ||
                (row.Entry == 10184 && script->GetCreature(0) != enemy))
                return std::nullopt;
            destination = {enemy->GetPositionX(), enemy->GetPositionY(), enemy->GetPositionZ()};
        }
        if (row.Entry == 12129)
            activeWarder = enemy;
        result.RouteGoal = FirstOnyxiaRouteGoal + i;
        break;
    }
    if (!IsOnyxiaRouteGoal(result.RouteGoal) || !WithinOnyxiaRoute(destination))
        return std::nullopt;
    float rear = 0;
    for (std::size_t i = 0; i < frame.Members.size(); ++i)
    {
        if (!players[i])
            return std::nullopt;
        float gap = tank->GetExactDist(players[i]);
        if (!std::isfinite(gap))
            return std::nullopt;
        rear = std::max(rear, gap);
    }
    if (fixed)
        destination = *fixed;
    else if (activeWarder && OnyxiaWarder::RallyAtTank(ObservePveWarderThrow(*tank, *activeWarder).InRange, rear))
        destination = {tank->GetPositionX(), tank->GetPositionY(), tank->GetPositionZ()};
    else if (auto step = activeWarder ? ObservePveWarderStep(*tank, *activeWarder)
                                      : ObservePveLivingRouteStep(*tank, destination))
        destination = step->Destination;
    else
        return std::nullopt;
    if (!WithinOnyxiaRoute(destination) || tank->GetExactDist(destination[0], destination[1], destination[2]) > 7)
        return std::nullopt;
    for (std::size_t i = 0; i < frame.Members.size(); ++i)
    {
        auto* p = players[i];
        if (!p || !WithinOnyxiaRoute({p->GetPositionX(), p->GetPositionY(), p->GetPositionZ()}) ||
            (p != tank && (!p->IsWithinDistInMap(tank, 30) || !p->IsWithinLOSInMap(tank))))
            return std::nullopt;
        PveGroundPathObservation path;
        bool arrived = p->GetExactDist(destination[0], destination[1], destination[2]) <= 1;
        if (arrived)
        {
            path.Start = {p->GetPositionX(), p->GetPositionY(), p->GetPositionZ()};
            path.Points.push_back(path.Start);
        }
        else
        {
            auto step = ObservePveGroundPath(*p, destination);
            if (!step || step->Length > 12)
                return std::nullopt;
            path = std::move(*step);
        }
        if (!std::all_of(path.Points.begin(), path.Points.end(), WithinOnyxiaRoute))
            return std::nullopt;
        PveRouteApproachDiagnostic stop;
        if (!Clear(*p, path, frame.Group, &stop))
        {
            stop.Goal = result.RouteGoal;
            if (!fixed && (contact || diagnostic) && stop.Reason == "native-aggro-clearance")
            {
                auto observed = InspectWarders(map, frame, {players.data(), frame.Members.size()}, phase, stop, *roster,
                                               *tankIds, now, contact != nullptr);
                if (observed)
                {
                    stop.Goal = observed->Goal;
                    if (contact)
                        *contact = std::move(observed);
                }
            }
            if (diagnostic)
                *diagnostic = stop;
            return std::nullopt;
        }
        if (!arrived)
            result.Members.push_back({frame.Members[i].Actor.Ticket.Actor, std::move(path)});
    }
    result.SampledAt = MonotonicNow();
    if (result.SampledAt < now || result.SampledAt - now > 250 ||
        !MatchesPveRaidMapOwner(*owner, frame, result.SampledAt) ||
        !GroupRosterStore::Instance().IsCurrent(frame.Group, roster->Revision, result.SampledAt, roster->Authority))
        return std::nullopt;
    return result;
}
}  // namespace

bool HasWarderHealBudget(Player& priest, Player& tank, Creature& enemy)
{
    auto const* info = sSpellMgr->GetSpellInfo(48071);
    auto& ledger = enemy.GetThreatMgr();
    auto const* creature = enemy.GetCreatureTemplate();
    if (!tank.FindMap())
        return false;
    auto const mode = tank.GetMap()->GetSpawnMode();
    auto spawn = enemy.GetSpawnId();
    if (!tank.IsInWorld() || !priest.IsInWorld() || !tank.IsAlive() || !priest.IsAlive() ||
        tank.GetHealth() >= tank.GetMaxHealth() || tank.GetMapId() != 249 || !tank.GetInstanceId() ||
        priest.FindMap() != tank.FindMap() || enemy.FindMap() != tank.FindMap() || !creature || mode > 1 ||
        spawn < 12550 || spawn > 12553 || enemy.GetEntry() != 12129 || creature->Entry != (mode ? 36572u : 12129u) ||
        !enemy.IsAlive() || enemy.IsEvadingAttacks() || !enemy.IsInCombatWith(&tank) || enemy.GetVictim() != &tank ||
        ledger.GetLastVictim() != &tank || ledger.GetFixateTarget() || enemy.HasAuraType(SPELL_AURA_MOD_TAUNT) ||
        priest.getClass() != CLASS_PRIEST || priest.GetThreatMgr().HasRedirects() ||
        priest.HasAuraType(SPELL_AURA_MOD_TOTAL_THREAT) || tank.HasAuraType(SPELL_AURA_MOD_TOTAL_THREAT) || !info ||
        !info->GetFirstRankSpell() || info->GetFirstRankSpell()->Id != 2061 ||
        !OnyxiaWarder::ObserveSpellReach(priest, tank, *info, true))
        return false;

    auto coeff = WarderCoefficients(priest, info->Id, true);
    auto done = ObserveSupportDirectHealStage(priest, tank, *info, EFFECT_0);
    if (!coeff || !done)
        return false;
    auto taken = ObserveSupportDirectHealTakenStage(priest, tank, *info, *done);
    if (!taken || !taken->Minimum || tank.GetMaxHealth() - tank.GetHealth() < taken->Minimum)
        return false;
    auto crit = ObserveSupportCriticalHealStage(priest, *info, *taken);
    if (!crit)
        return false;

    // Spell.cpp forwards positive initial threat and half the priest's effective heal.
    // Count the full critical roll without credit for overheal, range or a later tank hit.
    auto upper = std::max(taken->Maximum, crit->Maximum);
    auto personal = ledger.GetThreat(&priest);
    auto current = ledger.GetThreat(&tank);
    float projected = personal + coeff->Modified(coeff->Initial) + coeff->Modified(0.5f * upper);
    return std::isfinite(current) && personal >= 0 && std::isfinite(projected) && projected < current;
}

std::optional<bool> ObserveWarderBoltBudget(Player& actor, Creature& enemy, std::uint32_t spell)
{
    auto const* info = sSpellMgr->GetSpellInfo(spell);
    auto& ledger = enemy.GetThreatMgr();
    auto* victim = ledger.GetLastVictim();
    if (!info || !info->GetFirstRankSpell() || info->GetFirstRankSpell()->Id != 116 || !victim ||
        victim != enemy.GetVictim() || !victim->IsPlayer() || !enemy.IsInCombatWith(victim))
        return std::nullopt;
    auto coeff = WarderCoefficients(actor, spell, false, false);
    auto done = ObserveSupportMageDamageDoneStage(actor, enemy, *info, 1);
    if (!coeff || !done)
        return std::nullopt;
    auto taken = ObserveSupportMageDamageTakenStage(actor, enemy, *info, *done);
    if (!taken || !taken->IsConsistent() || !taken->Maximum)
        return std::nullopt;
    auto const lead = ledger.GetThreat(victim);
    auto const personal = ledger.GetThreat(&actor);
    if (!std::isfinite(lead) || !std::isfinite(personal) || personal < 0)
        return std::nullopt;
    return OnyxiaWarder::BoltBudget(lead, personal, *coeff, taken->Maximum);
}

bool HasWarderBoltBudget(Player& actor, Creature& enemy, std::uint32_t spell)
{
    return ObserveWarderBoltBudget(actor, enemy, spell).value_or(false);
}

std::optional<PveOnyxiaWarderContact> ObservePveOnyxiaWarderContact(Map& map, PveStagedRunFrame const& frame,
                                                                    PveRouteApproachDiagnostic* diagnostic)
{
    std::optional<PveOnyxiaWarderContact> result;
    if (diagnostic)
        *diagnostic = {};
    ObserveOnyxiaStage(map, frame, std::nullopt, diagnostic, &result);
    return result;
}

bool CanContinuePveForgeRegroup(Map& map, PveStagedRunFrame const& frame, PveEntranceMusterMember const& move,
                                PveGroundMovementTask const& movement)
{
    auto now = MonotonicNow();
    if (!sPlayerbotAIConfig.AutonomousPveEnabled || !frame.IsCurrent(now) || frame.ProfileId != 574 ||
        frame.ProfileVersion != 1 || frame.Difficulty != DUNGEON_DIFFICULTY_NORMAL || frame.Members.size() != 5 ||
        move.Path.Length <= 1 || move.Path.Length > 6 || move.Actor.Human || !map.ToInstanceMap() ||
        !map.ToInstanceMap()->GetInstanceScript() || map.ToInstanceMap()->GetInstanceScript()->IsEncounterInProgress())
        return false;
    auto report = ObservePveRunMapReadiness(map, frame, now);
    if (!report || report->OpeningPack.State != PveObjectiveState::Satisfied || report->OrderedPacks.InProgress ||
        report->Encounter.Goal != 1 || report->Encounter.InProgress ||
        report->Encounter.State != PveObjectiveState::Pending)
        return false;
    bool postForge = report->OrderedPacks.State == PveObjectiveState::Satisfied;
    if (postForge
            ? (!FirstFloorMastersDown(map, *report, MonotonicNow()) || !PveUkPrinceDestination(*report, MonotonicNow()))
            : (report->OrderedPacks.State != PveObjectiveState::Pending || !IsPveForgeGoal(report->OrderedPacks.Goal)))
        return false;
    Player* actor = nullptr;
    uint32 phases = std::numeric_limits<uint32>::max();
    for (auto const& member : frame.Members)
    {
        auto const& id = member.Actor.Ticket.Actor;
        Player* p = nullptr;
        for (auto const& ref : map.GetPlayers())
            if (auto* found = ref.GetSource(); found && found->GetGUID().GetRawValue() == id.Guid)
                p = found;
        if (!p || id.Human || !p->IsAlive() || p->IsInCombat() || p->GetVictim() || member.Actor.Paused ||
            (member.Role == Role::Tank && !p->IsStopped()))
            return false;
        phases &= p->GetPhaseMask();
        if (id == move.Actor && member.Role != Role::Tank)
            actor = p;
    }
    if (!phases || !actor)
        return false;
    if (postForge && PveUkFirstDrakeRegroupPoint(move.Path.Start))
        return PveUkFirstDrakeRegroupPoint(move.Path.Destination) &&
               std::all_of(move.Path.Points.begin(), move.Path.Points.end(), PveUkFirstDrakeRegroupPoint) &&
               FirstDrakePairDown(map, *actor) && ClearDrakeStaging(*actor, move.Path, frame.Group);
    return Clear(*actor, move.Path, frame.Group, nullptr, {}, true, true, false, 0, nullptr, false, nullptr, &movement);
}

std::optional<PveEntranceMusterObservation> ObservePveRouteApproach(
    Map& map, PveStagedRunFrame const& frame, std::optional<std::array<float, 3>> fixedDestination,
    PveRouteApproachDiagnostic* diagnostic, PveRouteCapture* capture, PveUkDrakeSpread const* moving)
{
    if (capture)
        *capture = {};
    if (frame.ProfileId == 576)
        return ObserveNexusChamber(map, frame, fixedDestination, diagnostic);
    if (frame.ProfileId == 249)
    {
        std::optional<PveOnyxiaWarderContact> contact;
        auto step = ObserveOnyxiaStage(map, frame, fixedDestination, diagnostic, capture ? &contact : nullptr);
        if (capture)
        {
            capture->Warder.reset();
            capture->WarderThrow.reset();
        }
        if (capture && contact)
        {
            auto const& sight = *contact;
            capture->Warder = sight.Evaluation;
            // Do not start a second tank or walk into an unobserved patrol.
            auto const tankId = sight.Tanks[0].Guid;
            bool extra = sight.UnassignedRisk || sight.UnobservedPatrol || !sight.OtherHelpers.empty() ||
                         !sight.Opening || sight.Opening->Loads[1].Tank;
            auto* target = map.GetCreature(ObjectGuid(sight.Target));
            Player* tank = nullptr;
            for (auto const& ref : map.GetPlayers())
                if (auto* p = ref.GetSource(); p && p->GetGUID().GetRawValue() == tankId)
                    tank = p;
            if (!step && !fixedDestination && tank && target && target->GetEntry() == 12129 &&
                target->GetSpawnId() == sight.TargetSpawn &&
                sight.Goal == FirstOnyxiaRouteGoal + sight.TargetSpawn - 12550 && sight.RosterAuthority &&
                sight.RosterAuthority->load(std::memory_order_acquire))
            {
                auto cast = ObservePveWarderThrow(*tank, *target);
                auto now = MonotonicNow();
                if (now >= sight.SampledAt && now - sight.SampledAt <= 250 && frame.IsCurrent(now) &&
                    OnyxiaWarder::SingleOpening(sight.Evaluation, tankId, sight.Target, extra,
                                                cast.InRange && cast.Available && cast.Facing))
                {
                    PveEntranceMusterObservation proposal;
                    proposal.Source = frame;
                    proposal.SampledAt = sight.SampledAt;
                    proposal.RouteGoal = sight.Goal;
                    proposal.OpeningPull = true;
                    proposal.PullSpell = PveHeroicThrow;
                    proposal.OpeningRosterAuthority = sight.RosterAuthority;
                    PveGroundPathObservation stationary;
                    stationary.Actor = tankId;
                    stationary.Map = map.GetId();
                    stationary.Instance = map.GetInstanceId();
                    stationary.Phase = tank->GetPhaseMask();
                    stationary.SampledAt = sight.SampledAt;
                    stationary.Start =
                        stationary.Destination = {tank->GetPositionX(), tank->GetPositionY(), tank->GetPositionZ()};
                    stationary.Points.push_back(stationary.Start);
                    proposal.Members.push_back({sight.Tanks[0], std::move(stationary)});
                    capture->WarderThrow = std::move(proposal);
                }
            }
        }
        return step;
    }
    auto fail = [&](std::string_view reason, std::uint64_t actor = 0)
    {
        if (diagnostic)
        {
            diagnostic->Reason = reason;
            diagnostic->Actor = actor;
            diagnostic->Blocker = 0;
        }
        return std::optional<PveEntranceMusterObservation>{};
    };
    if (diagnostic)
        *diagnostic = {"ready", 0};
    auto now = MonotonicNow();
    if (!sPlayerbotAIConfig.AutonomousPveEnabled || !frame.IsCurrent(now) || frame.ProfileId != 574 ||
        frame.ProfileVersion != 1 || !frame.Entrance || map.GetId() != 574 || map.GetInstanceId() != frame.Instance ||
        map.GetDifficulty() != frame.Difficulty)
        return fail("source-or-autonomy");
    auto* native = map.ToInstanceMap();
    auto* instance = native ? native->GetInstanceScript() : nullptr;
    std::optional<PveRunMapReadiness> local;
    auto& readiness = capture ? capture->Report : local;
    readiness =
        ObservePveRunMapReadiness(map, frame, now, nullptr, std::nullopt, capture ? &capture->Members : nullptr);
    if (!instance || instance->IsEncounterInProgress() || !readiness || frame.Members.size() != 5)
        return fail("cohort-or-native-goal");
    // A fight can end with two nearby casters on opposite sides of a forge.
    // Only the single-member regroup below may run without all pairwise sight lines.
    bool const repair = readiness->Cohesion != Readiness::Ready;
    if (repair && (readiness->Cohesion != Readiness::NotReady || fixedDestination ||
                   frame.Difficulty != DUNGEON_DIFFICULTY_NORMAL ||
                   readiness->OpeningPack.State != PveObjectiveState::Satisfied ||
                   (readiness->OrderedPacks.State != PveObjectiveState::Satisfied &&
                    (readiness->OrderedPacks.State != PveObjectiveState::Pending ||
                     !IsPveForgeGoal(readiness->OrderedPacks.Goal))) ||
                   readiness->OrderedPacks.InProgress || readiness->Encounter.State != PveObjectiveState::Pending ||
                   readiness->Encounter.Goal != 1 || readiness->Encounter.InProgress))
        return fail("cohort-or-native-goal");
    std::uint16_t routeGoal = 0;
    std::optional<std::array<float, 3>> targetPosition;
    if (readiness->Encounter.State == PveObjectiveState::Pending && readiness->Encounter.Goal == 3)
    {
        std::uint32_t phase = std::numeric_limits<std::uint32_t>::max();
        for (auto const& member : frame.Members)
            phase &= member.Actor.PhaseMask;
        targetPosition = ObservePveUkIngvarDestination(map, phase);
        if (!targetPosition)
            return fail("ingvar-native-stage");
        routeGoal = 3;
    }
    else if (readiness->Encounter.State == PveObjectiveState::Pending && readiness->Encounter.Goal == 2)
    {
        if (frame.Difficulty != DUNGEON_DIFFICULTY_NORMAL || readiness->Encounter.InProgress)
            return fail("duo-mode-or-combat");
        routeGoal = 2;
    }
    else if (readiness->OpeningPack.State == PveObjectiveState::Pending)
    {
        if (readiness->OpeningPack.InProgress)
            return fail("opening-pack-engaged");
        if (!readiness->OpeningPackSource)
            return fail("opening-pack-no-source");
        auto const& anchors = readiness->OpeningPackSource->Anchors;
        auto target = std::find_if(anchors.begin(), anchors.end(),
                                   [](auto const& value) { return value.Alive && value.Targetable; });
        if (target == anchors.end())
            return fail("opening-pack-no-target");
        routeGoal = readiness->OpeningPack.Goal;
        targetPosition = target->Position;
    }
    else if (readiness->OpeningPack.State == PveObjectiveState::Satisfied &&
             readiness->OrderedPacks.State == PveObjectiveState::Satisfied)
    {
        if (frame.Difficulty != DUNGEON_DIFFICULTY_NORMAL)
            return fail("prince-mode");
        if (!FirstFloorMastersDown(map, *readiness, MonotonicNow()))
            return fail("prince-master-respawn");
        targetPosition = PveUkPrinceDestination(*readiness, MonotonicNow());
        if (!targetPosition)
            return fail("prince-anchor");
        routeGoal = 1;
    }
    else if (readiness->OpeningPack.State == PveObjectiveState::Satisfied)
    {
        if (readiness->OrderedPacks.State != PveObjectiveState::Pending || readiness->OrderedPacks.InProgress)
            return fail("forge-goal-not-quiet");
        auto goals = FindPveOrderedPackGoals(frame.ProfileId, frame.ProfileVersion);
        auto goal = std::find_if(goals.begin(), goals.end(),
                                 [&](auto const& value) { return value.Id == readiness->OrderedPacks.Goal; });
        if (goal == goals.end())
            return fail("goal-adapter");
        auto target = std::find_if(
            readiness->OrderedPackAnchors.begin(), readiness->OrderedPackAnchors.end(), [&](auto const& value)
            { return value.Source.Spawn == goal->Anchor.Spawn && value.Source.Entry == goal->Anchor.Entry; });
        if (target == readiness->OrderedPackAnchors.end() || !target->Alive || !target->Targetable)
            return fail("target-not-current");
        routeGoal = goal->Id;
        targetPosition = target->Position;
    }
    else
        return fail("opening-pack-unknown");
    std::array<Player*, 5> players{};
    Player* tank = nullptr;
    for (auto const& reference : map.GetPlayers())
        if (auto* player = reference.GetSource())
            for (std::size_t index = 0; index < frame.Members.size(); ++index)
                if (frame.Members[index].Actor.Ticket.Actor.Guid == player->GetGUID().GetRawValue())
                {
                    players[index] = player;
                    if (frame.Members[index].Role == Role::Tank)
                        tank = player;
                }
    if (!tank)
        return fail("tank-missing");
    if (moving && moving->DeniedApproach)
    {
        auto const& denied = *moving->DeniedApproach;
        PveRouteApproachDiagnostic stop;
        auto* blocker = map.GetCreature(ObjectGuid(moving->Blocker));
        auto actor = std::find_if(players.begin(), players.end(),
                                  [&](auto* p) { return p && p->GetGUID().GetRawValue() == denied.Actor; });
        if (!capture || routeGoal != 1 || repair || !blocker || blocker->GetSpawnId() != 1971385 ||
            actor == players.end() || denied.Phase != (*actor)->GetPhaseMask() ||
            Clear(**actor, denied, frame.Group, &stop) || stop.Blocker != moving->Blocker ||
            stop.Reason != "native-aggro-clearance")
            return fail("keeper-stage-changed");
        stop.Goal = 1;
        if (diagnostic)
            *diagnostic = stop;
        capture->Drake = ObserveDrakeContact(map, frame, *capture, players, *tank, stop, denied, moving);
        return std::nullopt;
    }
    if (moving && moving->Move.Actor.Guid == tank->GetGUID().GetRawValue())
    {
        // The ordinary route advances with the tank. During this noncombat
        // move recheck the original blocked corridor, not an unrelated next step.
        PveRouteApproachDiagnostic stop;
        auto* blocker = map.GetCreature(ObjectGuid(moving->Blocker));
        if (!capture || routeGoal != 1 || repair || !blocker ||
            !PveUkTankStagePath(moving->Move.Path, tank->GetSpeed(MOVE_RUN), blocker->GetSpawnId()) ||
            Clear(*tank, moving->Move.Path, frame.Group, &stop) || stop.Blocker != moving->Blocker ||
            stop.Reason != "native-aggro-clearance")
            return fail("drake-tank-stage-changed");
        stop.Goal = 1;
        if (diagnostic)
            *diagnostic = stop;
        capture->Drake = ObserveDrakeContact(map, frame, *capture, players, *tank, stop, moving->Move.Path, moving);
        return std::nullopt;
    }
    // A ranged bot can remain at its last casting position after combat. Resume
    // only its own ground movement, with full hostile clearance and no pull target.
    // After 125903, two casters can remain behind the last corner while the goal
    // has already changed to Keleseth. Require native kill/respawn checks above
    // and confine the wider rescue radius to this cleared part of the workshop.
    auto inLastForge = [](auto const& pos)
    { return pos[0] >= 340 && pos[0] <= 390 && pos[1] >= -18 && pos[1] <= 18 && pos[2] >= 21 && pos[2] <= 27; };
    bool const postForge = routeGoal == 1 && readiness->OrderedPacks.State == PveObjectiveState::Satisfied &&
                           inLastForge(std::array{tank->GetPositionX(), tank->GetPositionY(), tank->GetPositionZ()});
    bool const postDrake = !fixedDestination && routeGoal == 1 && players.size() == 5 &&
                           std::all_of(players.begin(), players.end(), [](Player* p)
                                       {
                                           return p && PveUkFirstDrakeRegroupPoint(
                                                           {p->GetPositionX(), p->GetPositionY(), p->GetPositionZ()});
                                       }) &&
                           FirstDrakePairDown(map, *tank);
    if (!fixedDestination && (IsPveForgeGoal(routeGoal) || postForge || postDrake) &&
        frame.Difficulty == DUNGEON_DIFFICULTY_NORMAL && readiness->Encounter.State == PveObjectiveState::Pending &&
        readiness->Encounter.Goal == 1 && !readiness->Encounter.InProgress && tank->IsStopped() && tank->IsAlive() &&
        !tank->IsInCombat() && targetPosition && players.size() == frame.Members.size())
    {
        auto const& goal = *targetPosition;
        auto distance = [&](Player& p) { return p.GetExactDist(goal[0], goal[1], goal[2]); };
        auto const& origin = frame.Entrance->Position;
        auto inside = [&](auto const& point)
        {
            if (postDrake)
                return PveUkFirstDrakeRegroupPoint(point);
            return Acore::IsValidMapCoord(point[0], point[1], point[2]) && point[2] >= 0 && point[2] <= 45 &&
                   std::hypot(point[0] - origin[0], point[1] - origin[1], point[2] - origin[2]) <= 300;
        };
        std::array<float, 3> rally{tank->GetPositionX(), tank->GetPositionY(), tank->GetPositionZ()};
        bool const secondArch =
            repair && PveSecondForgeArch(routeGoal, rally) &&
            std::all_of(players.begin(), players.end(),
                        [&](Player* p) {
                            return p && PveSecondForgeArch(routeGoal,
                                                           {p->GetPositionX(), p->GetPositionY(), p->GetPositionZ()});
                        });
        std::array<bool, 5> occluded{};
        if (repair)
        {
            uint32 phases = tank->GetPhaseMask();
            for (auto* p : players)
            {
                if (!p || !p->IsStopped() || p->GetExactDist(tank) > (postDrake ? 42.0f : (postForge || secondArch) ? 25.0f : 16.0f) ||
                    !p->InSamePhase(tank) || !p->IsAlive() || p->IsInCombat() || p->GetVictim() || p->GetTransport() ||
                    p->GetVehicle() || p->IsBeingTeleported() || p->IsFlying() || p->IsInFlight())
                    return fail("regroup-party");
                phases &= p->GetPhaseMask();
            }
            if (!phases)
                return fail("regroup-phase");
            for (std::size_t i = 0; i < players.size(); ++i)
                for (std::size_t j = i + 1; j < players.size(); ++j)
                    if (!players[i]->IsWithinLOSInMap(players[j]) || !players[j]->IsWithinLOSInMap(players[i]))
                        occluded[i] = occluded[j] = true;
        }
        std::size_t trailing = players.size();
        float farthest = 0;
        for (std::size_t i = 0; i < players.size(); ++i)
        {
            auto* p = players[i];
            auto const& m = frame.Members[i];
            if (!p || !p->IsAlive() || p->IsInCombat() || p->GetVictim() || m.Actor.Ticket.Actor.Human ||
                m.Actor.Paused || m.Actor.Ghost || !m.Actor.Alive || m.Actor.InCombat)
                return fail("regroup-party");
            float gap = p->GetExactDist(tank);
            if (m.Role != Role::Tank && gap > farthest &&
                (postDrake ? PveUkFirstDrakeRegroupGap(gap, repair && occluded[i])
                            : repair ? (occluded[i] && gap > 1.0f)
                        : (routeGoal == 4 &&
                           (PveFirstForgeCorner(rally, gap, distance(*tank), distance(*p)) ||
                            PveFirstForgeSouthReturn(rally, {p->GetPositionX(), p->GetPositionY(), p->GetPositionZ()}))) ||
                              PveForgeTrailingSupport(gap, distance(*tank), distance(*p),
                                                      routeGoal == 4 ? p->GetPositionZ() - rally[2] : 0.0f)))
            {
                farthest = gap;
                trailing = i;
            }
        }
        if (trailing < players.size() && inside(rally))
        {
            auto& member = *players[trailing];
            if (member.IsCrowdControlled() || member.HasUnitState(UNIT_STATE_NOT_MOVE) || member.GetVehicle() ||
                member.GetTransport() || member.GetCharmerGUID() || member.IsInFlight() || member.IsFlying() ||
                member.isSwimming() || member.IsMounted() || member.GetTradeData() || !member.IsStandState() ||
                member.IsNonMeleeSpellCast(false) || !member.GetMaxHealth() ||
                std::uint64_t{member.GetHealth()} * 10 < std::uint64_t{member.GetMaxHealth()} * 9)
                return fail("regroup-state");
            auto attempt = [&](std::array<float, 3> const& point)
            {
                auto step = ObservePveLivingRouteStep(member, point, postDrake && diagnostic ? &diagnostic->Ground : nullptr);
                if (step && step->Length > 1 && step->Length <= 6 && inside(step->Start) && inside(step->Destination) &&
                    (!postForge || (inLastForge(step->Start) && inLastForge(step->Destination) &&
                                    std::all_of(step->Points.begin(), step->Points.end(), inLastForge))) &&
                    (!secondArch || std::all_of(step->Points.begin(), step->Points.end(),
                                                [&](auto const& pos) { return PveSecondForgeArch(routeGoal, pos); })) &&
                    std::all_of(step->Points.begin(), step->Points.end(), inside) &&
                    tank->GetExactDist(step->Destination[0], step->Destination[1], step->Destination[2]) + 0.25f <
                        farthest &&
                    (postDrake ? Clear(member, *step, frame.Group, diagnostic, {}, false, false, false, 0, nullptr, true)
                               : Clear(member, *step, frame.Group, nullptr, {}, true, true)))
                {
                    return step;
                }
                return decltype(step){};
            };
            auto step = attempt(rally);
            if (postDrake && !step)
            {
                if (diagnostic)
                {
                    diagnostic->Actor = member.GetGUID().GetRawValue();
                    if (!diagnostic->Blocker)
                        diagnostic->Reason = "drake-regroup-path";
                }
                return std::nullopt;
            }
            if (!step && routeGoal == 4 && !repair)
            {
                std::array start{member.GetPositionX(), member.GetPositionY(), member.GetPositionZ()};
                for (unsigned side = 0; side < PveForgeOffsets.size() && !step && frame.IsCurrent(MonotonicNow());
                     ++side)
                    if (auto q = PveForgeSideStep(start, rally, side))
                    {
                        (*q)[2] = map.GetHeight(member.GetPhaseMask(), (*q)[0], (*q)[1], start[2] + 2, true, 4);
                        if (std::isfinite((*q)[2]) && std::abs((*q)[2] - start[2]) <= 0.75f && inside(*q))
                            step = attempt(*q);
                    }
            }
            if (step)
            {
                PveEntranceMusterObservation regroup;
                regroup.Source = frame;
                regroup.RouteGoal = PveForgeRegroupGoal;
                regroup.Members.push_back({frame.Members[trailing].Actor.Ticket.Actor, std::move(*step)});
                regroup.SampledAt = MonotonicNow();
                if (frame.IsCurrent(regroup.SampledAt))
                    return regroup;
                return fail("regroup-expired");
            }
        }
    }
    if (repair)
        return fail("regroup-sight");
    std::array<float, 3> center{};
    if (routeGoal == 2)
    {
        // A replay still belongs to the last observed party step. Once the tank arrives,
        // never advance the others to its next destination or demand clearance beyond it.
        auto hall = ObservePveUkHallProgress(*tank, diagnostic ? &diagnostic->Ground : nullptr, !fixedDestination);
        if (!hall)
            return fail("duo-native-hall");
        if (!fixedDestination)
        {
            if (!CanStagePveUkHall(*hall, tank->GetGUID().GetRawValue(), frame.Instance, MonotonicNow()))
            {
                if (capture && !moving)
                {
                    capture->GalleryThrow = ObserveGalleryThrow(map, frame, *capture, players, *tank, *hall);
                    if (capture->GalleryThrow)
                        capture->GalleryTarget = hall->Blockers.front().Guid;
                }
                if (diagnostic)
                {
                    diagnostic->Reason = "duo-blocked";
                    diagnostic->Actor = tank->GetGUID().GetRawValue();
                    diagnostic->Goal = routeGoal;
                    diagnostic->Blocker = hall->Blockers.empty() ? 0 : hall->Blockers.front().Guid;
                }
                return std::nullopt;
            }
            center = hall->Step.Destination;
        }
        else
            center = *fixedDestination;
    }
    else if (fixedDestination)
        center = *fixedDestination;
    else if (auto step = ObservePveLivingRouteStep(*tank, *targetPosition, diagnostic ? &diagnostic->Ground : nullptr))
        center = step->Destination;
    else
        return fail("long-corridor-or-ground-step");
    auto const& entry = frame.Entrance->Position;
    // After the third forge the route turns north through the drake hall. Preserve
    // the floor boundary, and keep every native clearance check on the new corridor.
    auto inHall = UkFirstFloorPoint;
    if (routeGoal == 3)
    {
        if (!WithinPveUkUpperRoute(center))
            return fail("ingvar-volume");
    }
    else if (routeGoal == 2)
    {
        if (!WithinPveUkHall(center))
            return fail("duo-volume");
    }
    else if (!Acore::IsValidMapCoord(center[0], center[1], center[2]) || center[2] < 0 || center[2] > 45 ||
             (routeGoal == 1 ? !inHall(center)
                             : std::hypot(center[0] - entry[0], center[1] - entry[1], center[2] - entry[2]) > 300))
        return fail("first-floor-volume");
    // Apply the same patrol boundary on a fresh proposal and a fixed destination
    // (including dispatch after an expired throw). A missing grid entry is not a kill.
    if (frame.Difficulty == DUNGEON_DIFFICULTY_NORMAL &&
        PveFirstForgePatrolStage(routeGoal, {tank->GetPositionX(), tank->GetPositionY(), tank->GetPositionZ()}, center))
    {
        constexpr PveNativeSpawnAnchor patrol{24080, 125906};
        auto [first, last] = map.GetCreatureBySpawnIdStore().equal_range(patrol.Spawn);
        auto* unit = first == last ? nullptr : first->second;
        if (first != last && (!unit || std::next(first) != last || unit->FindMap() != &map ||
                              !unit->InSamePhase(tank) || unit->GetEntry() != patrol.Entry))
            return fail("first-patrol-source");
        if (unit && unit->IsAlive())
        {
            if (diagnostic)
                *diagnostic = {"first-patrol-stage", tank->GetGUID().GetRawValue(), unit->GetGUID().GetRawValue(),
                               routeGoal};
            return std::nullopt;
        }
        auto respawn = FirstFloorRespawn(map, patrol, unit, tank->GetPhaseMask(), now);
        if (!respawn || respawn->RespawnAtSeconds <= respawn->NativeNowSeconds + 10)
            return fail("first-patrol-respawn");
    }
    PveEntranceMusterObservation result;
    result.Source = frame;
    result.RouteGoal = routeGoal;
    auto clearStep = [&](Player& member, PveGroundPathObservation const& path)
    {
        if (routeGoal == 3 && (!WithinPveUkUpperRoute(path.Start) ||
                               !std::all_of(path.Points.begin(), path.Points.end(), WithinPveUkUpperRoute)))
        {
            if (diagnostic)
                *diagnostic = {"ingvar-volume", member.GetGUID().GetRawValue(), 0, routeGoal};
            return false;
        }
        if (routeGoal == 2 &&
            (!WithinPveUkHall(path.Start) || !std::all_of(path.Points.begin(), path.Points.end(), WithinPveUkHall)))
        {
            if (diagnostic)
                *diagnostic = {"duo-hall-volume", member.GetGUID().GetRawValue(), 0, routeGoal};
            return false;
        }
        if (routeGoal == 1 && (!inHall(path.Start) || !std::all_of(path.Points.begin(), path.Points.end(), inHall)))
        {
            if (diagnostic)
                *diagnostic = {"drake-hall-volume", member.GetGUID().GetRawValue(), 0, routeGoal};
            return false;
        }
        PveRouteApproachDiagnostic localStop;
        auto* stop = diagnostic ? diagnostic : &localStop;
        bool const exitStep =
            fixedDestination && IsPveForgeGoal(routeGoal) && &member == tank &&
            frame.Difficulty == DUNGEON_DIFFICULTY_NORMAL && path.Length > 1 && path.Length <= 6 && targetPosition &&
            tank->GetExactDist((*targetPosition)[0], (*targetPosition)[1], (*targetPosition)[2]) >
                std::hypot(path.Destination[0] - (*targetPosition)[0], path.Destination[1] - (*targetPosition)[1],
                           path.Destination[2] - (*targetPosition)[2]) +
                    0.5f;
        // Use the member's own start, including when a fixed step is replayed
        // after the tank has already left the last forge. Goal 1 above requires
        // fresh native proof of all three deaths and a live Keleseth anchor.
        bool forgeExit = routeGoal == 1 && inLastForge(path.Start);
        bool clear = Clear(member, path, frame.Group, stop, {}, IsPveForgeGoal(routeGoal), exitStep, forgeExit);
        stop->Goal = routeGoal;
        if (!clear && capture && routeGoal == 1 && stop->Reason == "native-aggro-clearance")
            capture->Drake = ObserveDrakeContact(map, frame, *capture, players, *tank, *stop, path, moving);
        return clear;
    };
    for (std::size_t index = 0; index < players.size(); ++index)
    {
        auto* player = players[index];
        auto const& member = frame.Members[index];
        if (!player || !player->IsAlive() || player->IsInCombat() || player->IsInFlight() || player->IsFlying() ||
            player->isSwimming() || player->GetVehicle() || player->GetTransport() || player->GetCharmerGUID() ||
            player->GetPositionZ() < 0 ||
            player->GetPositionZ() > (routeGoal == 3   ? 205
                                      : routeGoal == 2 ? 125
                                                       : 45) ||
            player->IsNonMeleeSpellCast(false) || !player->GetMaxHealth() ||
            static_cast<std::uint64_t>(player->GetHealth()) * 100 <
                static_cast<std::uint64_t>(player->GetMaxHealth()) * (member.Role == Role::Damage ? 80u : 90u))
            return fail("member-state-or-health", member.Actor.Ticket.Actor.Guid);
        // A cleared noncombat staging step does not grant a pull. Native per-member pull
        // readiness retains its healer/caster mana, gear, performance and cooldown requirements.
        // Match native ground movement arrival. A valid one/two-yard fallback step must
        // remain actionable instead of being swallowed by a wider staging tolerance.
        if (player->GetExactDist(center[0], center[1], center[2]) <= 1.0f)
        {
            // Point-only hazard observation for a member already at the step; no path or task is issued.
            PveGroundPathObservation point;
            point.Start = {player->GetPositionX(), player->GetPositionY(), player->GetPositionZ()};
            point.Points.push_back(point.Start);
            if (!clearStep(*player, point))
                return std::nullopt;
            continue;
        }
        auto path = ObservePveGroundPath(*player, center, diagnostic ? &diagnostic->Ground : nullptr);
        if (!path || path->Length > 40)
            return fail("ground-path", member.Actor.Ticket.Actor.Guid);
        if (!clearStep(*player, *path))
            return std::nullopt;
        result.Members.push_back({member.Actor.Ticket.Actor, std::move(*path)});
    }
    result.SampledAt = MonotonicNow();
    return frame.IsCurrent(result.SampledAt) ? std::optional{std::move(result)} : std::nullopt;
}

bool ClearUkDrakeReturn(Player& tank, PveGroundPathObservation const& path, PveOwnedRunFrame const& owner,
                        std::uint64_t drake, std::uint64_t handler)
{
    std::array intended{drake, handler};
    return owner.ProfileId == 574 && !owner.Difficulty && owner.Instance == tank.GetInstanceId() && owner.Group &&
           owner.Members.size() == 5 && tank.GetGroup() && tank.GetGroup()->GetGUID().GetRawValue() == owner.Group &&
           tank.IsInCombat() && drake && handler && drake != handler &&
           std::all_of(path.Points.begin(), path.Points.end(), UkFirstFloorPoint) &&
           Clear(tank, path, owner.Group, nullptr, intended, false, false, false, 0, &owner);
}
}  // namespace PlayerbotPve
