/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveRouteApproach.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "CellImpl.h"
#include "Creature.h"
#include "DynamicObject.h"
#include "GameObject.h"
#include "Group.h"
#include "InstanceScript.h"
#include "Map.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PlayerbotAIConfig.h"
#include "PveMusterClearance.h"
#include "PveOpeningPackGoals.h"
#include "PveOrderedPackGoals.h"
#include "PveRunMapRuntime.h"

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
           PveRouteApproachDiagnostic* diagnostic)
{
    auto fail = [&](std::string_view reason, std::uint64_t blocker = 0)
    {
        if (diagnostic)
            *diagnostic = {reason, player.GetGUID().GetRawValue(), blocker};
        return false;
    };
    auto* map = player.FindMap();
    if (!map || path.Points.empty() || path.Length > 40.0f)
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
    Clearance clearance{player, path, group};
    Cell::VisitObjects(path.Start[0], path.Start[1], map, clearance, 80.0f);
    if (clearance.Blocked || clearance.Unknown)
        return fail(clearance.Reason, clearance.Blocker);
    return true;
}
}  // namespace

std::optional<PveEntranceMusterObservation> ObservePveRouteApproach(
    Map& map, PveStagedRunFrame const& frame, std::optional<std::array<float, 3>> fixedDestination,
    PveRouteApproachDiagnostic* diagnostic)
{
    auto fail = [&](std::string_view reason, std::uint64_t actor = 0)
    {
        if (diagnostic)
            *diagnostic = {reason, actor};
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
    auto readiness = ObservePveRunMapReadiness(map, frame, now);
    if (!instance || instance->IsEncounterInProgress() || !readiness || readiness->Cohesion != Readiness::Ready)
        return fail("cohort-or-native-goal");
    std::uint16_t routeGoal = 0;
    std::optional<std::array<float, 3>> targetPosition;
    if (readiness->OpeningPack.State == PveObjectiveState::Pending)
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
    if (fixedDestination)
        center = *fixedDestination;
    else if (auto step = ObservePveLivingRouteStep(*tank, *targetPosition))
        center = step->Destination;
    else
        return fail("long-corridor-or-ground-step");
    auto const& entry = frame.Entrance->Position;
    // This adapter covers only the original first-floor forge approach. Upper-floor travel and
    // encounter/event movement need their own executable route gates.
    if (!Acore::IsValidMapCoord(center[0], center[1], center[2]) || center[2] < 0 || center[2] > 45 ||
        std::hypot(center[0] - entry[0], center[1] - entry[1], center[2] - entry[2]) > 300)
        return fail("first-floor-volume");
    PveEntranceMusterObservation result;
    result.Source = frame;
    result.RouteGoal = routeGoal;
    for (std::size_t index = 0; index < players.size(); ++index)
    {
        auto* player = players[index];
        auto const& member = frame.Members[index];
        if (!player || !player->IsAlive() || player->IsInCombat() || player->IsInFlight() || player->IsFlying() ||
            player->isSwimming() || player->GetVehicle() || player->GetTransport() || player->GetCharmerGUID() ||
            player->GetPositionZ() < 0 || player->GetPositionZ() > 45 || player->IsNonMeleeSpellCast(false) ||
            !player->GetMaxHealth() ||
            static_cast<std::uint64_t>(player->GetHealth()) * 100 <
                static_cast<std::uint64_t>(player->GetMaxHealth()) * (member.Role == Role::Damage ? 80u : 90u))
            return fail("member-state-or-health", member.Actor.Ticket.Actor.Guid);
        // A cleared noncombat staging step does not grant a pull. Native per-member pull
        // readiness retains its healer/caster mana, gear, performance and cooldown requirements.
        if (player->GetExactDist(center[0], center[1], center[2]) <= 3.0f)
        {
            // Point-only hazard observation for a member already at the step; no path or task is issued.
            PveGroundPathObservation point;
            point.Start = {player->GetPositionX(), player->GetPositionY(), player->GetPositionZ()};
            point.Points.push_back(point.Start);
            if (!Clear(*player, point, frame.Group, diagnostic))
                return std::nullopt;
            continue;
        }
        auto path = ObservePveGroundPath(*player, center);
        if (!path || path->Length > 40)
            return fail("ground-path", member.Actor.Ticket.Actor.Guid);
        if (!Clear(*player, *path, frame.Group, diagnostic))
            return std::nullopt;
        result.Members.push_back({member.Actor.Ticket.Actor, std::move(*path)});
    }
    result.SampledAt = MonotonicNow();
    return frame.IsCurrent(result.SampledAt) ? std::optional{std::move(result)} : std::nullopt;
}
}  // namespace PlayerbotPve
