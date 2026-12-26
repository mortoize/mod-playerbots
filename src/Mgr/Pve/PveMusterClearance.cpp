/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveMusterClearance.h"

#include "CellImpl.h"
#include "Creature.h"
#include "DynamicObject.h"
#include "GameObject.h"
#include "Map.h"
#include "Player.h"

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

    void Check(WorldObject& object)
    {
        if (!object.IsInWorld() || !object.InSamePhase(&Observer) ||
            object.GetExactDist(Center[0], Center[1], Center[2]) > 50.0f)
            return;
        if (auto* unit = object.ToUnit())
        {
            if (unit->IsAlive() && (unit->IsInCombat() || unit->IsHostileTo(&Observer) || Observer.IsHostileTo(unit)))
                Blocked = true;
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
    if (objects.Exhausted)
        return Readiness::Unknown;
    return objects.Blocked ? Readiness::NotReady : Readiness::Ready;
}
}  // namespace PlayerbotPve
