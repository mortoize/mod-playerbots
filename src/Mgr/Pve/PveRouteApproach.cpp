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
#include "Map.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotMgr.h"
#include "PveMusterClearance.h"
#include "PveOpeningPackGoals.h"
#include "PveOpeningPull.h"
#include "PveOrderedPackGoals.h"
#include "PveReadinessRuntime.h"
#include "PveRoleEquipmentConstraints.h"
#include "PveRunMapRuntime.h"
#include "PveUkFirstFloor.h"
#include "PveUkHallProgress.h"
#include "SpellHistory.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "WaitForAttackStrategy.h"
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

struct Clearance
{
    Player& Observer;
    PveGroundPathObservation const& Path;
    std::uint64_t Group = 0;
    std::span<std::uint64_t const> IntendedGuards;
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
                float aggro = std::max(creature->GetAggroRange(&Observer), creature->GetAttackDistance(&Observer));
                float motionMargin = entryNpc ? 0.0f : creature->GetSpeed(MOVE_RUN);
                // The exact original entry NPC is proved stationary/unscripted; every other enemy
                // retains one second of its native run speed before the250ms recheck.
                float margin = aggro + motionMargin + creature->GetCombatReach() + Observer.GetCombatReach() + 2.0f;
                if (!std::isfinite(margin) || aggro < 0 || motionMargin < 0)
                    Stop("unknown-native-aggro", object, true);
                else if (distance <= margin)
                    Stop("native-aggro-clearance", object);
            }
            else if (creature && !entryNpc && creature->GetScriptId() && distance <= 50.0)
                Stop("friendly-scripted-actor", object);
        }
        else if (object.GetTypeId() == TYPEID_DYNAMICOBJECT)
            Stop("native-persistent-effect", object);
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
           PveRouteApproachDiagnostic* diagnostic, std::span<std::uint64_t const> intendedGuards = {})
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
    Clearance clearance{player, path, group, intendedGuards};
    Cell::VisitObjects(path.Start[0], path.Start[1], map, clearance, 80.0f);
    if (clearance.Blocked || clearance.Unknown)
        return fail(clearance.Reason, clearance.Blocker);
    return true;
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
                      PveReadinessSnapshot const& snapshot)
{
    auto const& expected = member.Actor;
    if (expected.Ticket.Actor != actual.Actor || actual.AssignedRole != member.Role ||
        snapshot.Ticket.Actor != actual.Actor || snapshot.PhaseMask != expected.PhaseMask || !expected.Alive ||
        expected.InCombat || expected.Ghost || expected.Paused || !player.IsAlive() || player.IsInCombat() ||
        player.GetVictim() || player.IsCrowdControlled() || player.HasUnitState(UNIT_STATE_NOT_MOVE) ||
        player.IsInFlight() || player.IsFlying() || player.isSwimming() || player.IsMounted() ||
        player.GetTransport() || player.GetVehicle() || player.GetCharmerGUID() || !player.IsStandState() ||
        player.IsNonMeleeSpellCast(false) || player.GetTradeData() ||
        (member.Role != Role::Tank && !player.IsStopped()) ||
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
                       PveGroundPathObservation const& path)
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
        return maximum && *maximum > 0.5f && player.IsWithinCombatRange(&target, *maximum - 0.5f);
    }
    auto const& healing = *estimate.Healing;
    if (member.Role != Role::Healer || healing.Caster != actor ||
        healing.Recipient.Guid != tank.GetGUID().GetRawValue() || player.getClass() != CLASS_PRIEST ||
        !player.IsValidAssistTarget(&tank) || !player.IsWithinLOSInMap(&tank))
        return false;
    auto const* heal = sSpellMgr->GetSpellInfo(healing.Spell);
    if (!heal || !heal->GetFirstRankSpell() || heal->GetFirstRankSpell()->Id != 2061 ||
        !player.HasActiveSpell(heal->Id))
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
    auto now = MonotonicNow();
    if (!sPlayerbotAIConfig.AutonomousPveEnabled || !frame.IsCurrent(now) || frame.ProfileId != 574 ||
        frame.ProfileVersion != 1 || frame.Difficulty != DUNGEON_DIFFICULTY_NORMAL || !frame.Entrance ||
        frame.Members.size() != 5 || map.GetId() != frame.ProfileId || map.GetInstanceId() != frame.Instance ||
        map.GetDifficulty() != frame.Difficulty || !blocker || blocker != estimate.Blocker || !estimate.SampledAt ||
        now < estimate.SampledAt || now - estimate.SampledAt > PveUkForgeProximityInput::MaximumAgeMs ||
        estimate.Bodies < 5 || estimate.Bodies > 10 || estimate.Spawns.size() != 1 || estimate.Helpers ||
        estimate.Direct || estimate.FirstPatrolContactMs || estimate.Budget.State != Readiness::Ready ||
        !estimate.Healing || !estimate.Damage || estimate.Damage->State != Readiness::Ready ||
        estimate.Damage->Damage.size() != 3 || !estimate.Damage->HorizonMs)
        return fail("budget-or-isolation");
    auto* native = map.ToInstanceMap();
    auto* instance = native ? native->GetInstanceScript() : nullptr;
    auto* target = map.GetCreature(ObjectGuid(blocker));
    if (!instance || instance->IsEncounterInProgress() || !target || target->GetSpawnId() != estimate.Spawns.front() ||
        target->GetHealth() != estimate.Damage->EnemyHealth || target->IsInCombat() || target->IsEngaged() ||
        target->GetVictim() || target->IsEvadingAttacks() || target->IsCrowdControlled() ||
        target->HasBreakableByDamageCrowdControlAura() || !target->HasReactState(REACT_AGGRESSIVE))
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
        !tank->IsWithinLOSInMap(target) || tank->IsWithinMeleeRange(target))
        return fail("contact");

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
    if (ranged)
    {
        path->Start = path->Destination = here;
        path->Points = {here};
        path->Length = 0.0f;
        contact = here;
        if (!onFloor(here) || !Clear(*tank, *path, frame.Group, nullptr, std::span{&blocker, 1}))
            return fail("stationary-tank");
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
        // The exact intended patrol is already checked for current party aggro and
        // predicted contact on its current leg. Keep a reach buffer for stationary ranged pulls.
        auto intended = ranged ? std::span<std::uint64_t const>{&blocker, 1} : std::span<std::uint64_t const>{};
        float aggro = std::max(target->GetAggroRange(player), target->GetAttackDistance(player));
        if (ranged && (!std::isfinite(aggro) || aggro < 0 ||
                       player->GetExactDist(target) <= aggro + player->GetCombatReach() + reach + 2.0f))
            return fail("support-proximity");
        if (!onFloor(point.Start) || !Clear(*player, point, frame.Group, nullptr, intended))
            return fail("support-clearance");
        if (!ForgeSupportReady(*player, frame.Members[i], *tank, *target, estimate, contact, *path))
            return fail("support");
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

std::optional<PveUkDrakeContact> ObserveDrakeContact(Map& map, PveStagedRunFrame const& frame,
                                                     PveRouteCapture const& capture, std::span<Player* const> party,
                                                     Player& tank, PveRouteApproachDiagnostic const& stop,
                                                     PveGroundPathObservation const& rejected)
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
            !player->IsAlive() || player->IsInCombat() || player->GetVictim() || !player->IsStopped() ||
            player->IsNonMeleeSpellCast(false) || player->GetVehicle() || player->GetTransport() ||
            player->GetCharmerGUID() ||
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
        auto const& location = report->Anchors.front().Position;
        auto path = ObservePveGroundPath(tank, location);
        if (path && path->Length <= 40 && UkFirstFloorPoint(path->Start) &&
            std::all_of(path->Points.begin(), path->Points.end(), UkFirstFloorPoint))
            result.TankPath = std::move(path);
    }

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
            actor.Direct |= player->GetExactDist(unit) <= margin;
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

std::optional<PveEntranceMusterObservation> ObservePveRouteApproach(
    Map& map, PveStagedRunFrame const& frame, std::optional<std::array<float, 3>> fixedDestination,
    PveRouteApproachDiagnostic* diagnostic, PveRouteCapture* capture)
{
    if (capture)
        *capture = {};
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
    if (!instance || instance->IsEncounterInProgress() || !readiness || readiness->Cohesion != Readiness::Ready)
        return fail("cohort-or-native-goal");
    std::uint16_t routeGoal = 0;
    std::optional<std::array<float, 3>> targetPosition;
    if (readiness->Encounter.State == PveObjectiveState::Pending && readiness->Encounter.Goal == 2)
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
    std::array<float, 3> center{};
    if (routeGoal == 2)
    {
        // A replay still belongs to the last observed party step. Once the tank arrives,
        // never advance the others to its next destination or demand clearance beyond it.
        auto hall = ObservePveUkHallProgress(*tank, diagnostic ? &diagnostic->Ground : nullptr);
        if (!hall)
            return fail("duo-native-hall");
        if (!fixedDestination)
        {
            if (!CanStagePveUkHall(*hall, tank->GetGUID().GetRawValue(), frame.Instance, MonotonicNow()))
                return fail("duo-blocked");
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
    if (routeGoal == 2)
    {
        if (!WithinPveUkHall(center))
            return fail("duo-volume");
    }
    else if (!Acore::IsValidMapCoord(center[0], center[1], center[2]) || center[2] < 0 || center[2] > 45 ||
             (routeGoal == 1 ? !inHall(center)
                             : std::hypot(center[0] - entry[0], center[1] - entry[1], center[2] - entry[2]) > 300))
        return fail("first-floor-volume");
    PveEntranceMusterObservation result;
    result.Source = frame;
    result.RouteGoal = routeGoal;
    auto clearStep = [&](Player& member, PveGroundPathObservation const& path)
    {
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
        bool clear = Clear(member, path, frame.Group, stop);
        stop->Goal = routeGoal;
        if (!clear && capture && routeGoal == 1 && stop->Reason == "native-aggro-clearance")
            capture->Drake = ObserveDrakeContact(map, frame, *capture, players, *tank, *stop, path);
        return clear;
    };
    for (std::size_t index = 0; index < players.size(); ++index)
    {
        auto* player = players[index];
        auto const& member = frame.Members[index];
        if (!player || !player->IsAlive() || player->IsInCombat() || player->IsInFlight() || player->IsFlying() ||
            player->isSwimming() || player->GetVehicle() || player->GetTransport() || player->GetCharmerGUID() ||
            player->GetPositionZ() < 0 || player->GetPositionZ() > (routeGoal == 2 ? 125 : 45) ||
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
}  // namespace PlayerbotPve
