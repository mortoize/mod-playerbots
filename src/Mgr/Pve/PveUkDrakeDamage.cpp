/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveUkDrakeDamage.h"

#include <cmath>
#include <iterator>

#include "ConditionMgr.h"
#include "Creature.h"
#include "DBCStructure.h"
#include "DisableMgr.h"
#include "Map.h"
#include "MovementTypedefs.h"
#include "ObjectMgr.h"
#include "PathGenerator.h"
#include "Player.h"
#include "PveNpcCombatInput.h"
#include "PveUkFirstFloor.h"
#include "SmartAI.h"
#include "SmartScript.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "Vehicle.h"

namespace PlayerbotPve
{
namespace
{
bool HallSource(Creature const& source)
{
    auto* map = source.FindMap();
    auto const* data = source.GetCreatureData();
    if (!map || !source.IsInWorld() || source.IsDuringRemoveFromWorld() || !source.IsAlive() || map->GetId() != 574 ||
        !map->GetInstanceId() || map->GetDifficulty() != DUNGEON_DIFFICULTY_NORMAL || source.GetCharmerOrOwnerGUID() ||
        source.IsControlledByPlayer() || source.GetTransport() || source.GetVehicle() || !source.IsAIEnabled ||
        !source.AI() || !source.GetCreatureTemplate() || !data || !data->dbData || data->mapid != 574 ||
        !(data->spawnMask & 1u) || !(data->phaseMask & source.GetPhaseMask()) || data->id != source.GetEntry() ||
        sObjectMgr->GetCreatureData(source.GetSpawnId()) != data)
        return false;
    auto range = map->GetCreatureBySpawnIdStore().equal_range(source.GetSpawnId());
    if (range.first == range.second || std::next(range.first) != range.second || range.first->second != &source)
        return false;
    return std::any_of(PveUkDrakeSources.begin(), PveUkDrakeSources.end(),
                       [&](auto const& row)
                       {
                           return row.Source.Spawn == source.GetSpawnId() && row.Source.Entry == source.GetEntry() &&
                                  std::hypot(data->posX - row.Home[0], data->posY - row.Home[1],
                                             data->posZ - row.Home[2]) <= 0.1f;
                       });
}

bool HandlerCasts(Creature& source)
{
    auto* ai = dynamic_cast<SmartAI*>(source.AI());
    auto const* script = ai ? ai->GetScript() : nullptr;
    if (!script || script->GetEvents().size() > 22)
        return false;
    unsigned seen = 0;
    for (auto const& row : script->GetEvents())
    {
        if (row.action.type != SMART_ACTION_CAST)
            continue;
        if (row.entryOrGuid != 24082 || row.source_type != SMART_SCRIPT_TYPE_CREATURE ||
            row.event.event_chance != 100 || row.event.event_phase_mask ||
            !(row.event.event_flags & SMART_EVENT_FLAG_DIFFICULTY_0) || row.action.cast.triggerFlags ||
            row.action.cast.targetsLimit)
            return false;
        auto const& timer = row.event.minMaxRepeat;
        auto spell = row.action.cast.spell;
        bool victim = row.target.type == SMART_TARGET_VICTIM;
        unsigned bit = 0;
        if (row.event_id == 2 && victim && spell == 54983 && row.event.type == SMART_EVENT_AGGRO &&
            (row.event.event_flags & SMART_EVENT_FLAG_NOT_REPEATABLE))
            bit = 1;
        if (row.event_id == 4 && victim && spell == 54983 && row.event.type == SMART_EVENT_RANGE &&
            timer.rangeMin == 8 && timer.rangeMax == 25 && timer.repeatMin == 2300 && timer.repeatMax == 5000)
            bit = 2;
        if (row.event_id == 17 && victim && spell == 38621 && row.event.type == SMART_EVENT_UPDATE_IC &&
            timer.min == 2000 && timer.max == 3000 && timer.repeatMin == 8000 && timer.repeatMax == 9500)
            bit = 4;
        if (row.event_id == 19 && spell == 43664 && row.event.type == SMART_EVENT_FRIENDLY_MISSING_BUFF &&
            row.target.type == SMART_TARGET_ACTION_INVOKER && !row.event.missingBuff.onlyInCombat &&
            row.event.missingBuff.spell == 43664 && row.event.missingBuff.radius == 100 && timer.repeatMin == 15000 &&
            timer.repeatMax == 21000 && row.action.cast.castFlags == SMARTCAST_AURA_NOT_PRESENT)
            bit = 8;
        if (!bit || (seen & bit))
            return false;
        seen |= bit;
    }
    return seen == 15;
}
}  // namespace

// SmartAI event 19 selects a friendly combatant within 100 yards. This
// is an invoker, not necessarily the aura target. Spell::SelectImplicitNearbyTargets
// searches from the caster for db_world conditions (13,3,43664), 20 yards.
bool IsPveUkRageTargetVerified()
{
    auto const* info = sSpellMgr->GetSpellInfo(43664);
    if (!info || info->GetMaxRange(true) != 20.0f || info->GetMaxRange(false) != 20.0f)
        return false;
    for (unsigned index = 0; index < 2; ++index)
    {
        auto const& effect = info->Effects[index];
        auto const* list = effect.ImplicitTargetConditions;
        if (effect.TargetA.GetTarget() != TARGET_UNIT_NEARBY_ENTRY || effect.TargetB.GetTarget() || !list ||
            list->size() != 1)
            return false;
        auto const* row = list->front();
        if (!row || row->SourceType != CONDITION_SOURCE_TYPE_SPELL_IMPLICIT_TARGET || row->SourceEntry != 43664 ||
            row->SourceGroup != 3 || row->ConditionType != CONDITION_OBJECT_ENTRY_GUID ||
            row->ConditionValue1 != TYPEID_UNIT || row->ConditionValue2 != 24083 || row->ConditionValue3 ||
            row->ConditionTarget || row->ReferenceId || row->NegativeCondition || row->ScriptId)
            return false;
    }
    return true;
}

bool IsPveUnriddenUkDrake(Creature const& source)
{
    // creature_template VehicleId 108 also exists on ground spawns. vehicle_accessory.sql
    // assigns rider 24849 only to 1971380, excluded by the exact first-floor allowlist.
    auto* kit = source.GetVehicleKit();
    return source.GetEntry() == 24083 && HallSource(source) && source.GetScriptName() == "npc_enslaved_proto_drake" &&
           source.GetCreatureTemplate()->VehicleId == 108 && kit && kit->GetBase() == &source &&
           kit->GetVehicleInfo() && kit->GetVehicleInfo()->m_ID == 108 && !kit->HasDetachedAccessories() &&
           !kit->Seats.empty() && kit->Seats.size() <= 8 &&
           std::all_of(kit->Seats.begin(), kit->Seats.end(), [](auto const& seat) { return seat.second.IsEmpty(); });
}

bool IsPveUkDrakeDamageSource(Creature const& source, std::uint32_t phase)
{
    if (!phase || !(phase & source.GetPhaseMask()) || !source.GetHealth() ||
        source.GetHealth() > source.GetMaxHealth() || source.IsInCombat() || source.IsEngaged() ||
        source.IsInEvadeMode() || source.GetVictim())
        return false;
    return IsPveUnriddenUkDrake(source) || (source.GetEntry() == 24082 && HallSource(source) &&
                                            !source.GetVehicleKit() && source.GetAIName() == "SmartAI");
}

std::optional<PveUkDrakeStage> ObservePveUkDrakeStage(Creature& source, Player& tank, std::uint32_t phase,
                                                      std::uint32_t horizon, bool handlerPresent)
{
    auto events = CountPveUkDrakeEvents(source.GetEntry(), horizon);
    if (!events || !IsPveUkDrakeDamageSource(source, phase) || !(tank.GetPhaseMask() & phase) || !tank.IsAlive() ||
        tank.IsInCombat() || tank.FindMap() != source.FindMap())
        return std::nullopt;
    auto interval = ObserveSupportAttackInterval(source, BASE_ATTACK);
    auto melee = ObservePveNpcBasicMeleeDamageStage(source, tank);
    if (!interval || !interval->ResetIntervalMs || !melee)
        return std::nullopt;
    auto armor = ObservePveNpcArmorDamageStage(source, tank, {melee->Minimum, melee->Maximum});
    if (!armor || !armor->ArmorApplied)
        return std::nullopt;
    PveUkDrakeStage result;
    result.Source = {source.GetEntry(), source.GetSpawnId()};
    result.Guid = source.GetGUID().GetRawValue();
    result.HorizonMs = horizon;
    result.Events = *events;
    result.ResetMs = interval->ResetIntervalMs;
    result.SwingOpportunities = 1 + horizon / result.ResetMs;
    result.RageSwingOpportunities = result.SwingOpportunities;
    result.ArmoredWhiteMaximum = armor->Maximum;
    result.WhiteStage = std::uint64_t{armor->Maximum} * result.SwingOpportunities;
    if (source.GetEntry() == 24082)
    {
        auto const* thrown = sSpellMgr->GetSpellInfo(54983);
        auto const* strike = sSpellMgr->GetSpellInfo(38621);
        auto const* debuff = sSpellMgr->GetSpellInfo(37578);
        if (!HandlerCasts(source) || !thrown || !strike || !debuff ||
            !strike->Effects[0].IsEffect(SPELL_EFFECT_WEAPON_PERCENT_DAMAGE) || strike->Effects[0].BasePoints != 99 ||
            strike->Effects[0].DieSides != 1 || !strike->Effects[1].IsEffect(SPELL_EFFECT_TRIGGER_SPELL) ||
            strike->Effects[1].TriggerSpell != 37578 || debuff->GetDuration() != 5000 ||
            debuff->Effects[1].ApplyAuraName != SPELL_AURA_MOD_DAMAGE_PERCENT_DONE ||
            debuff->Effects[1].MiscValue != 1 || debuff->Effects[1].BasePoints != -76 ||
            debuff->Effects[1].DieSides != 1)
            return std::nullopt;
        auto hit = ObservePveNpcDirectSpellDamageStage(source, tank, *thrown, EFFECT_0);
        if (!hit)
            return std::nullopt;
        result.ThrowStage = std::uint64_t{hit->Taken[1]} * events->Throws;
        result.StrikeWeaponPercent = 100;
        return result;
    }
    auto const* breath = sSpellMgr->GetSpellInfo(50653);
    auto const* knock = sSpellMgr->GetSpellInfo(49722);
    auto const* rend = sSpellMgr->GetSpellInfo(43931);
    auto const* rage = sSpellMgr->GetSpellInfo(43664);
    auto expansion = source.GetCreatureTemplate()->expansion;
    if (!breath || !knock || !rend || !rage || expansion >= MAX_EXPANSIONS ||
        breath->Effects[0].TargetA.GetTarget() != TARGET_UNIT_CONE_ENEMY_24 ||
        breath->Effects[0].CalcRadius(&source) != 15.0f || !knock->Effects[0].IsEffect(SPELL_EFFECT_WEAPON_DAMAGE) ||
        knock->Effects[0].BasePoints != 29 || knock->Effects[0].DieSides != 1 ||
        !knock->Effects[1].IsEffect(SPELL_EFFECT_KNOCK_BACK) || knock->Effects[1].MiscValue != 75 ||
        knock->Effects[1].BasePoints != 112 || knock->Effects[1].DieSides != 75 ||
        knock->Effects[1].RealPointsPerLevel || knock->Effects[1].TargetB.GetTarget() != TARGET_UNIT_SRC_AREA_ENEMY ||
        knock->Effects[0].TargetB.GetTarget() != TARGET_UNIT_SRC_AREA_ENEMY ||
        knock->Effects[0].CalcRadius(&source) != 10.0f || knock->Effects[1].CalcRadius(&source) != 10.0f ||
        rend->SpellLevel != 20 || !rend->HasAttribute(SPELL_ATTR0_SCALES_WITH_CREATURE_LEVEL) ||
        rend->Effects[0].BasePoints != 42 || rend->Effects[0].DieSides != 1 || rend->Effects[0].RealPointsPerLevel ||
        rend->Effects[0].ApplyAuraName != SPELL_AURA_PERIODIC_DAMAGE || rend->Effects[0].Amplitude != 3000 ||
        rend->GetDuration() != 15000 || rage->Effects[0].ApplyAuraName != SPELL_AURA_MOD_MELEE_HASTE ||
        rage->Effects[0].BasePoints != 69 || rage->Effects[0].DieSides != 1 || rage->GetDuration() != 15000 ||
        rage->Effects[0].RealPointsPerLevel || rage->Effects[1].ApplyAuraName != SPELL_AURA_PERIODIC_DAMAGE ||
        rage->Effects[1].Amplitude != 2000 || rage->Effects[1].BasePoints != 332 || rage->Effects[1].DieSides != 35)
        return std::nullopt;
    auto fire = ObservePveNpcFireSpellDamageStage(source, tank, *breath, EFFECT_0);
    // SpellInfo.cpp CalcValue, deterministic die=1 and per-creature-level scaling.
    auto const* base = sObjectMgr->GetCreatureBaseStats(20, source.getClass());
    auto const* current = sObjectMgr->GetCreatureBaseStats(source.GetLevel(), source.getClass());
    if (!fire || !base || !current || !(base->BaseDamage[expansion] > 0))
        return std::nullopt;
    float tick = 43.0f * (current->BaseDamage[expansion] / base->BaseDamage[expansion]);
    if (!std::isfinite(tick) || tick < 1 || tick > 1000000)
        return std::nullopt;
    result.RendBase = static_cast<std::uint64_t>(tick) * events->RendTicks;
    result.FireStage = std::uint64_t{fire->Bonus.Taken[1]} * events->Breaths;
    result.KnockWeaponBonus = 30;
    // Independent full-window sensitivity to a handler buff. Do not double-apply active haste
    // or count the drake's self-damage as DPS credit.
    if (handlerPresent && !source.HasAura(43664))
    {
        auto reset = PveUkRageReset(result.ResetMs);
        if (!reset || interval->SpeedMultiplier != 1.0f || interval->NativeIntervalFieldMs != result.ResetMs)
            return std::nullopt;
        result.RageSwingOpportunities = 1 + horizon / *reset;
    }
    return result;
}

// PlayerbotAI::SMSG_MOVE_KNOCK_BACK forwards to MotionMaster::MoveKnockbackFrom.
// For 49722 use the original maximum arc, ignoring favourable ceiling clipping.
// WorldObject::MovePositionToFirstCollision delegates to Map::CheckCollisionAndGetValidCoords.
// PathGenerator::BuildPolyPath backs off 1% at a Detour hit. Check the second
// stop from the first and reject drift, shortcuts, dynamic obstructions and drops.
PveUkDrakeWall ObservePveUkDrakeWall(Player& tank, Creature& drake, PveUkDrakeStage const& stage)
{
    PveUkDrakeWall result;
    auto fail = [&](std::string_view reason)
    {
        result.Reason = reason;
        return result;
    };
    auto* map = tank.FindMap();
    auto events = CountPveUkDrakeEvents(24083, stage.HorizonMs);
    if (!map || !tank.IsInWorld() || tank.IsDuringRemoveFromWorld() || !tank.IsAlive() || tank.IsInCombat() ||
        tank.GetTransport() || tank.GetVehicle() || tank.isSwimming() || tank.IsFlying() || tank.IsFalling() ||
        !tank.IsStopped() || tank.IsBeingTeleported() || drake.FindMap() != map || !drake.IsStopped() ||
        drake.IsFlying() || drake.GetGUID().GetRawValue() != stage.Guid || stage.Source.Entry != 24083 ||
        stage.Source.Spawn != drake.GetSpawnId() || !IsPveUkDrakeDamageSource(drake, tank.GetPhaseMask()) || !events ||
        events->Knocks < 3 || stage.Events.Knocks != events->Knocks || stage.KnockWeaponBonus != 30)
        return fail("wall-source");
    auto& collision = map->GetMapCollisionData();
    if (!DisableMgr::IsPathfindingEnabled(map) || !collision.GetStaticTreeSharedPtr() ||
        !collision.GetMMapData().GetNavMesh() || !collision.GetMMapData().GetNavMeshQuery())
        return fail("wall-datasets");
    std::array here{tank.GetPositionX(), tank.GetPositionY(), tank.GetPositionZ()};
    std::array source{drake.GetPositionX(), drake.GetPositionY(), drake.GetPositionZ()};
    auto axis = PveUkDrakeRearPoint(here, source, 1);
    float height = tank.GetCollisionHeight();
    float halfTime = 18.7f / Movement::gravity;
    float distance = 2.0f * halfTime * 7.5f;
    if (!axis || !std::isfinite(height) || height <= 0.5f || !std::isfinite(distance) || distance < 14.5f ||
        distance > 14.6f)
        return fail("wall-axis");
    auto dx = ((*axis)[0] - here[0]) / 16.0f, dy = ((*axis)[1] - here[1]) / 16.0f;
    using Point = std::array<float, 3>;
    auto valid = [&](Point const& p)
    { return Acore::IsValidMapCoord(p[0], p[1], p[2]) && map->IsGridLoaded(p[0], p[1]); };
    auto level = [&](Point const& p)
    {
        if (!valid(p) || std::abs(p[2] - here[2]) > 0.5f ||
            map->IsInWater(tank.GetPhaseMask(), p[0], p[1], p[2], height))
            return false;
        auto ground = map->GetHeight(tank.GetPhaseMask(), p[0], p[1], p[2] + 1.0f, true, 3.0f);
        return std::isfinite(ground) && std::abs(ground - p[2]) <= 0.5f;
    };
    auto project = [&](Point const& start, Point& end)
    {
        end = {start[0] + distance * dx, start[1] + distance * dy, start[2]};
        if (!valid(end))
            return false;
        PathGenerator ray(&tank);
        ray.SetUseRaycast(true);
        if (!ray.CalculatePath(start[0], start[1], start[2], end[0], end[1], end[2], false) ||
            ray.GetPathType() != PATHFIND_INCOMPLETE || ray.GetPath().size() != 2 ||
            !map->CheckCollisionAndGetValidCoords(&tank, start[0], start[1], start[2], end[0], end[1], end[2], true) ||
            !level(end))
            return false;
        auto const& stop = ray.GetPath().back();
        return std::hypot(end[0] - stop.x, end[1] - stop.y) <= 0.05f &&
               std::abs((end[0] - start[0]) * dy - (end[1] - start[1]) * dx) <= 0.05f;
    };
    Point rear{};
    std::array<PveUkDrakeWallLane, 5> lanes{};
    for (unsigned i = 0; i < lanes.size(); ++i)
    {
        auto lateral = static_cast<float>(i) - PveUkDrakeWall::Lateral;
        Point start{here[0] - dy * lateral, here[1] + dx * lateral, here[2]};
        Point end{start[0] + distance * dx, start[1] + distance * dy, start[2]};
        if (!level(start) || !valid(end))
            return fail("wall-floor");
        auto& lane = lanes[i];
        for (auto* hit : {&lane.Body, &lane.Head})
        {
            float z = start[2] + (hit == &lane.Body ? height * 0.5f : height);
            float x, y, h;
            if (collision.GetDynamicTree().GetObjectHitPos(tank.GetPhaseMask(), start[0], start[1], z, end[0], end[1],
                                                           z, x, y, h, 0.0f))
                return fail("wall-dynamic");
            if (!collision.GetStaticTree().GetObjectHitPos(start[0], start[1], z, end[0], end[1], z, x, y, h, 0.0f))
                return fail("wall-open");
            *hit = std::hypot(x - start[0], y - start[1]);
        }
        Point first{}, second{};
        if (!project(start, first) || !project(first, second))
            return fail("wall-raycast");
        lane.First = (first[0] - start[0]) * dx + (first[1] - start[1]) * dy;
        lane.Repeat = (second[0] - start[0]) * dx + (second[1] - start[1]) * dy;
        if (i == 2)
            rear = second;
        ++result.Lanes;
    }
    if (!PveUkDrakeWallAligned(lanes))
        return fail("wall-edge");
    result.Rear = rear;
    result.Reason = "wall-clipped";
    return result;
}
}  // namespace PlayerbotPve
