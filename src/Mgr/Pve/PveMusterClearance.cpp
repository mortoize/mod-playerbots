/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveMusterClearance.h"

#include <cmath>

#include "CellImpl.h"
#include "Creature.h"
#include "DynamicObject.h"
#include "GameObject.h"
#include "Map.h"
#include "MotionMaster.h"
#include "MoveSpline.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PveContent.h"
#include "PveGroundPath.h"

namespace PlayerbotPve
{
namespace
{
struct Objects
{
    Player& Observer;
    std::array<float, 3> Center;
    std::size_t Visited = 0;
    bool Blocked = false;
    bool Exhausted = false;
    bool Uncertain = false;
    std::optional<PveGroundPathObservation> Path;

    bool IsCurrentUkEntryQuestGiver(Creature& creature)
    {
        // Pinned native UK spawn1971386/entry24137 has no scripted or spell-based attack.
        // Its faction is hostile to Alliance. Do not ignore it by faction/name or ignore other enemies.
        auto* map = Observer.FindMap();
        auto const* data = creature.GetCreatureData();
        auto const* definition = creature.GetCreatureTemplate();
        if (!map || map->GetId() != 574 || !map->GetInstanceId() || !IsPveContentCoreCurrent() ||
            creature.GetSpawnId() != 1971386 || creature.GetEntry() != 24137 || !data || !data->dbData ||
            data != sObjectMgr->GetCreatureData(1971386) || data->mapid != 574 || data->id != 24137 || data->ScriptId ||
            data->movementType != IDLE_MOTION_TYPE || data->wander_distance != 0.0f || !definition ||
            definition->ScriptID || !definition->AIName.empty() || creature.GetFaction() != 118 ||
            !std::all_of(std::begin(definition->spells), std::end(definition->spells),
                         [](auto spell) { return spell == 0; }) ||
            creature.GetTransport() || creature.GetVehicle() || creature.GetCharmerOrOwnerGUID() ||
            creature.HasUnitState(UNIT_STATE_CASTING) || !creature.IsStopped() || !creature.movespline->Finalized() ||
            creature.GetDefaultMovementType() != IDLE_MOTION_TYPE || creature.GetMotionMaster()->empty() ||
            creature.GetMotionMaster()->GetCurrentMovementGeneratorType() != IDLE_MOTION_TYPE ||
            creature.GetExactDist(data->posX, data->posY, data->posZ) > 0.1f || creature.m_CombatDistance != 0.0f)
            return false;
        auto range = map->GetCreatureBySpawnIdStore().equal_range(1971386);
        std::size_t visited = 0, matches = 0;
        for (auto it = range.first; it != range.second; ++it)
        {
            if (++visited > 8)
                return false;
            if (auto* candidate = it->second; candidate && candidate->IsInWorld() && candidate->InSamePhase(&Observer))
            {
                if (candidate != &creature)
                    return false;
                ++matches;
            }
        }
        return matches == 1;
    }

    std::optional<bool> KeepsNativeAggroDistance(Creature& creature)
    {
        float speed = creature.GetSpeed(MOVE_RUN);
        float aggro = std::max(creature.GetAggroRange(&Observer), creature.GetAttackDistance(&Observer));
        // One second of the NPC's actual run speed plus2m covers the250ms map recheck/stop interval.
        // Native CanStartAttack measures center distance with both object radii excluded.
        float margin = aggro + speed + 2.0f;
        if (!std::isfinite(speed) || speed <= 0.0f || !std::isfinite(aggro) || aggro < 0.0f || !std::isfinite(margin))
        {
            return std::nullopt;
        }
        std::array<float, 3> start{Observer.GetPositionX(), Observer.GetPositionY(), Observer.GetPositionZ()};
        if (creature.GetExactDist(start[0], start[1], start[2]) <= margin)
            return false;
        // An actor already within the3m arrival volume does not receive a new movement command.
        if (Observer.GetExactDist(Center[0], Center[1], Center[2]) <= 3.0f)
            return true;
        if (!Path)
            Path = ObservePveGroundPath(Observer, Center);
        if (!Path)
        {
            return std::nullopt;
        }
        auto const& points = Path->Points;
        for (std::size_t index = 1; index < points.size(); ++index)
        {
            auto const& a = points[index - 1];
            auto const& b = points[index];
            double dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2];
            double length = dx * dx + dy * dy + dz * dz;
            double t = length > 0.0
                           ? std::clamp(((creature.GetPositionX() - a[0]) * dx + (creature.GetPositionY() - a[1]) * dy +
                                         (creature.GetPositionZ() - a[2]) * dz) /
                                            length,
                                        0.0, 1.0)
                           : 0.0;
            if (std::hypot(creature.GetPositionX() - (a[0] + t * dx), creature.GetPositionY() - (a[1] + t * dy),
                           creature.GetPositionZ() - (a[2] + t * dz)) <= margin)
                return false;
        }
        return true;
    }

    void Check(WorldObject& object)
    {
        if (!object.IsInWorld() || !object.InSamePhase(&Observer) ||
            object.GetExactDist(Center[0], Center[1], Center[2]) > 50.0f)
            return;
        if (auto* unit = object.ToUnit())
        {
            if (!unit->IsAlive())
                return;
            if (unit->IsInCombat())
                Blocked = true;
            else if (unit->IsHostileTo(&Observer) || Observer.IsHostileTo(unit))
            {
                auto* creature = unit->ToCreature();
                if (!creature || !IsCurrentUkEntryQuestGiver(*creature))
                    Blocked = true;
                else if (auto clear = KeepsNativeAggroDistance(*creature); !clear)
                    Uncertain = true;
                else if (!*clear)
                    Blocked = true;
            }
        }
        else if (object.GetTypeId() == TYPEID_DYNAMICOBJECT)
            Blocked = true;  // Unknown native persistent area effect: no inferred safe passage.
        else if (auto* go = object.ToGameObject())
            if (go->GetExactDist(Center[0], Center[1], Center[2]) <= 15.0f)
                switch (go->GetGoType())
                {
                    case GAMEOBJECT_TYPE_DOOR:
                    case GAMEOBJECT_TYPE_TRAP:
                    case GAMEOBJECT_TYPE_TRANSPORT:
                    case GAMEOBJECT_TYPE_MO_TRANSPORT:
                    case GAMEOBJECT_TYPE_GOOBER:
                    case GAMEOBJECT_TYPE_DESTRUCTIBLE_BUILDING:
                        Blocked = true;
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
            if (Blocked || Exhausted)
                return;
            if (++Visited > 256)
            {
                Exhausted = true;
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
}  // namespace

bool IsPveCurrentUkEntryQuestGiver(Player& observer, Creature& creature)
{
    Objects objects{observer, {observer.GetPositionX(), observer.GetPositionY(), observer.GetPositionZ()}};
    return objects.IsCurrentUkEntryQuestGiver(creature);
}

Readiness ObservePveMusterClearance(Player& observer, std::array<float, 3> const& center)
{
    auto* map = observer.FindMap();
    if (!map || !observer.IsInWorld() || !observer.IsAlive() || observer.IsBeingTeleported() ||
        !Acore::IsValidMapCoord(center[0], center[1], center[2]) ||
        observer.GetExactDist(center[0], center[1], center[2]) > 12.0f)
        return Readiness::Unknown;
    // The local scan must not claim absence from unloaded object grids. Native IsGridLoaded checks
    // object-data loading, not just terrain creation. A50m square spans at most four native grids.
    for (auto x : {-50.0f, 50.0f})
        for (auto y : {-50.0f, 50.0f})
            if (!map->IsGridLoaded(center[0] + x, center[1] + y))
                return Readiness::Unknown;
    Objects objects{observer, center};
    Cell::VisitObjects(center[0], center[1], map, objects, 50.0f);
    if (objects.Blocked)
        return Readiness::NotReady;
    return objects.Exhausted || objects.Uncertain ? Readiness::Unknown : Readiness::Ready;
}
}  // namespace PlayerbotPve
