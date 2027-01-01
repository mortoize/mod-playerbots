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
#include "MotionMaster.h"
#include "MoveSpline.h"
#include "MovementTypedefs.h"
#include "ObjectMgr.h"
#include "PathGenerator.h"
#include "Player.h"
#include "PveNpcCombatInput.h"
#include "PveUkFirstFloor.h"
#include "PveUkShield.h"
#include "SmartAI.h"
#include "SmartScript.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "UKDrakeHall.h"
#include "Vehicle.h"

namespace PlayerbotPve
{
// Three launch speeds spanning 49722, both chase directions and five
// lateral offsets. Use position copies and the native explicit-start path
// overload. Each actual landing still needs a fresh path before moving.
std::vector<PveGroundPathObservation> ObserveUkReturnLanes(Player& tank, Creature& drake)
{
    using Point = std::array<float, 3>;
    auto* map = tank.FindMap();
    if (!map || map->GetId() != 574 || map->GetDifficulty() != DUNGEON_DIFFICULTY_NORMAL || drake.FindMap() != map ||
        drake.GetSpawnId() != 125953 || drake.GetEntry() != 24083 ||
        !IsPveUkDrakeDamageSource(drake, tank.GetPhaseMask()) || !tank.IsAlive() || tank.IsInCombat() ||
        tank.IsFalling() || tank.GetTransport() || tank.GetVehicle() || !tank.IsStopped() ||
        tank.GetExactDist(355.6f, 133.0f, 30.745f) > 1.25f)
        return {};
    Point here{tank.GetPositionX(), tank.GetPositionY(), tank.GetPositionZ()};
    auto axis = PveUkDrakeRearPoint(here, {drake.GetPositionX(), drake.GetPositionY(), drake.GetPositionZ()}, 1);
    if (!axis)
        return {};
    std::vector<PveGroundPathObservation> paths;
    paths.reserve(30);
    for (float direction : {1.f, -1.f})
    {
        float dx = ((*axis)[0] - here[0]) * direction / 16;
        float dy = ((*axis)[1] - here[1]) * direction / 16;
        for (int lane = -2; lane <= 2; ++lane)
        {
            Point launch{here[0] - dy * lane, here[1] + dx * lane, here[2]};
            auto z = map->GetHeight(tank.GetPhaseMask(), launch[0], launch[1], here[2] + 1, true, 3);
            if (!std::isfinite(z) || std::abs(z - here[2]) > 0.5f)
                return {};
            launch[2] = z;
            UkDrakeHall::KnockReturn ticket{launch, dx, dy, 1};
            for (float vertical : {18.7f, 15.f, 11.3f})
            {
                auto seconds = 2.0f * vertical / Movement::gravity;
                float length = seconds * 7.5f;
                Position hit(launch[0], launch[1], z, tank.GetOrientation());
                tank.MovePositionToFirstCollision(hit, length, std::atan2(dy, dx) - tank.GetOrientation());
                Point landing{hit.GetPositionX(), hit.GetPositionY(), hit.GetPositionZ()};
                if (!ticket.InLane(landing, 2) ||
                    std::hypot(landing[0] - launch[0] - dx * length, landing[1] - launch[1] - dy * length) > 0.05f)
                    return {};
                auto path = ObserveUkReturnProjection(tank, landing, launch);
                auto delay =
                    1001u +
                    static_cast<unsigned>(std::ceil(
                        1000.0 * std::max(double(seconds), double(hit.GetExactDist(launch[0], launch[1], z)) / 7.5)));
                if (!path || path->Points.empty() || !ticket.Timely(delay, path->Length, tank.GetSpeed(MOVE_RUN)) ||
                    !std::all_of(path->Points.begin(), path->Points.end(),
                                 [&](auto const& p) { return ticket.InLane(p, -0.5f); }))
                    return {};
                auto const& end = path->Points.back();
                if (std::hypot(end[0] - launch[0], end[1] - launch[1], end[2] - launch[2]) > 0.5f)
                    return {};
                paths.push_back(std::move(*path));
            }
        }
    }
    return paths;
}

std::optional<PveUkShield> ObservePveUkShield(Player& tank)
{
    if (!tank.IsInWorld() || !tank.IsAlive() || !tank.FindMap() || tank.IsDuringRemoveFromWorld() ||
        tank.IsBeingTeleported() || tank.GetMapId() != 574 || !tank.GetInstanceId())
        return std::nullopt;

    // Original first_spell_id 17 from db_world/spell_ranks. The isolated fixture may load
    // only rank 14, so verify the DBC identity independently of the optional rank chain.
    constexpr std::array ranks{17u,    592u,   600u,   3747u,  6065u,  6066u,  10898u,
                               10899u, 10900u, 10901u, 25217u, 25218u, 48065u, 48066u};
    PveUkShield result;
    result.Tank = tank.GetGUID().GetRawValue();
    auto const& effects = tank.GetAuraEffectsByType(SPELL_AURA_SCHOOL_ABSORB);
    if (!result.Tank || effects.size() > 64)
        return std::nullopt;

    for (auto const* effect : effects)
    {
        if (!effect)
            return std::nullopt;
        if (std::find(ranks.begin(), ranks.end(), effect->GetId()) == ranks.end())
        {
            ++result.OtherAbsorbs;
            continue;
        }
        auto const* aura = effect->GetBase();
        auto const* app = aura ? aura->GetApplicationOfTarget(tank.GetGUID()) : nullptr;
        auto const* info = aura ? aura->GetSpellInfo() : nullptr;
        // Unit::CalcAbsorbResist changes GetAmount in place after each hit. Never
        // recalculate base points, multiply by stacks, or combine rank applications.
        if (result.Spell || !app || app->GetRemoveMode() || !app->HasEffect(EFFECT_0) || aura->IsRemoved() ||
            aura->GetOwner() != &tank || !aura->GetCasterGUID().IsPlayer() || aura->GetStackAmount() != 1 ||
            aura->GetDuration() <= 0 || aura->GetDuration() > aura->GetMaxDuration() || effect->GetAmount() <= 0 ||
            effect->GetEffIndex() != EFFECT_0 || aura->GetEffect(EFFECT_0) != effect || effect->GetMiscValue() != 127 ||
            !info || info->SpellFamilyName != SPELLFAMILY_PRIEST ||
            info->Effects[EFFECT_0].Effect != SPELL_EFFECT_APPLY_AURA ||
            info->Effects[EFFECT_0].ApplyAuraName != SPELL_AURA_SCHOOL_ABSORB)
            return std::nullopt;

        result.Priest = aura->GetCasterGUID().GetRawValue();
        result.Spell = effect->GetId();
        result.Remaining = static_cast<std::uint32_t>(effect->GetAmount());
        result.DurationMs = static_cast<std::uint32_t>(aura->GetDuration());
    }
    return result;
}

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

// The six original spawns below all have zero wander and an
// idle generator. This accounts only for independent out-of-combat movement.
// The full aggro radius, both reaches and the two-yard buffer still apply.
bool IsPveUkIdleHallSource(Player& observer, Creature& enemy)
{
    auto spawn = enemy.GetSpawnId();
    auto const* data = enemy.GetCreatureData();
    if ((spawn != 125948 && spawn != 125949 && spawn != 125950 && spawn != 125951 && spawn != 125953 &&
         spawn != 1971381 && spawn != 1971382 && !PveUkExitKeeper(spawn)) ||
        !observer.IsInWorld() || observer.IsInCombat() || observer.FindMap() != enemy.FindMap() ||
        !observer.IsAlive() || !IsPveUkDrakeDamageSource(enemy, observer.GetPhaseMask()) || !data ||
        data->movementType != IDLE_MOTION_TYPE || data->wander_distance != 0 ||
        enemy.GetDefaultMovementType() != IDLE_MOTION_TYPE || enemy.GetWanderDistance() != 0 || enemy.GetFormation() ||
        !enemy.IsStopped() || enemy.IsFlying() || enemy.IsEvadingAttacks() || enemy.IsNonMeleeSpellCast(false) ||
        enemy.IsCrowdControlled() || !enemy.HasReactState(REACT_AGGRESSIVE) || enemy.m_CombatDistance != 0 ||
        enemy.CanStartAttack(&observer) || !enemy.movespline || !enemy.movespline->Finalized() ||
        enemy.GetExactDist(data->posX, data->posY, data->posZ) > 0.1f ||
        enemy.GetHomePosition().GetExactDist(data->posX, data->posY, data->posZ) > 0.1f)
        return false;
    float radius = std::max(enemy.GetAttackDistance(&observer), enemy.GetAggroRange(&observer));
    if (!std::isfinite(radius) || radius < 0 ||
        enemy.GetExactDist(&observer) <= radius + enemy.GetCombatReach() + observer.GetCombatReach() + 2.0f)
        return false;
    auto* motion = enemy.GetMotionMaster();
    if (!motion || motion->empty() || motion->GetCurrentMovementGeneratorType() != IDLE_MOTION_TYPE ||
        !motion->GetMotionSlot(MOTION_SLOT_IDLE) || motion->GetMotionSlot(MOTION_SLOT_ACTIVE) ||
        motion->GetMotionSlot(MOTION_SLOT_CONTROLLED))
        return false;
    if (enemy.GetEntry() == 24083)
    {
        // utgarde_keep.cpp npc_enslaved_proto_drake::SetData only takes off
        // within ten yards of the upper protodrakeCheckPos. UpdateAI needs a victim.
        return enemy.GetExactDist(206.24f, -190.28f, 200.11f) > 100.0f;
    }
    // smart_scripts 24082/0. OOC 0 -> 1 disables combat movement and
    // attacking. Only range events may re-enable these after acquiring a victim.
    auto* ai = dynamic_cast<SmartAI*>(enemy.AI());
    auto const* script = ai ? ai->GetScript() : nullptr;
    if (enemy.GetScriptId() || !script || !HandlerCasts(enemy))
        return false;
    unsigned seen = 0;
    for (auto const& row : script->GetEvents())
    {
        if (row.entryOrGuid != 24082 || row.source_type != SMART_SCRIPT_TYPE_CREATURE || row.event_id > 21 ||
            (seen & (1u << row.event_id)))
            return false;
        seen |= 1u << row.event_id;
        if (row.action.type == SMART_ACTION_CAST)
            continue;  // HandlerCasts verifies all four original normal-mode spells and events.
        if (row.target.type != SMART_TARGET_SELF)
            return false;
        switch (row.event_id)
        {
            case 0:
                if (row.event.type != SMART_EVENT_UPDATE_OOC || row.link != 1 ||
                    row.action.type != SMART_ACTION_ALLOW_COMBAT_MOVEMENT || row.action.combatMove.move)
                    return false;
                break;
            case 1:
                if (row.event.type != SMART_EVENT_LINK || row.action.type != SMART_ACTION_AUTO_ATTACK ||
                    row.action.autoAttack.attack)
                    return false;
                break;
            case 10:
            case 12:
            case 15:
                if (row.event.type != SMART_EVENT_RANGE || row.action.type != SMART_ACTION_ALLOW_COMBAT_MOVEMENT)
                    return false;
                break;
            default:
                if (row.action.type != SMART_ACTION_SET_SHEATH && row.action.type != SMART_ACTION_AUTO_ATTACK &&
                    row.action.type != SMART_ACTION_INC_EVENT_PHASE)
                    return false;
                break;
        }
    }
    return (seen & 3u) == 3u;
}

std::optional<std::array<float, 3>> ObserveUkSpreadFloor(Player& member, std::array<float, 3> point)
{
    auto* map = member.FindMap();
    if (!map || map->GetId() != 574 || !map->GetInstanceId() || map->IsHeroic() || !std::isfinite(point[0]) ||
        !std::isfinite(point[1]) || !std::isfinite(point[2]))
        return std::nullopt;
    float floor = map->GetHeight(member.GetPhaseMask(), point[0], point[1], point[2] + 1.0f, true, 3.0f);
    if (!std::isfinite(floor) || std::abs(floor - point[2]) > 1.0f)
        return std::nullopt;
    point[2] = floor;
    return point;
}

std::optional<PveUkSpreadLegs> ObserveUkSpreadLegs(Player& player, Creature& drake, std::array<float, 3> const& rear,
                                                   PveGroundPathObservation path)
{
    auto speed = player.GetSpeed(MOVE_RUN);
    if (!std::isfinite(path.Length) || path.Length < 1 || path.Length > 40 || path.Points.empty() ||
        path.Points.size() > 32 || !std::isfinite(speed) || speed <= 0 ||
        path.Actor != player.GetGUID().GetRawValue() || path.Instance != player.GetInstanceId() || path.Map != 574 ||
        player.GetMapId() != 574 || player.IsInCombat() || player.FindMap() != drake.FindMap())
        return std::nullopt;
    if (PveUkSpreadLegFits(path.Length, speed))
        return PveUkSpreadLegs{std::nullopt, std::move(path), 0};
    // Only the first verified ground pair. Staging is intentionally
    // inside the receiving corridor, but beyond the idle drake's breath.
    // The usual spread check must still veto any throw at this waypoint.
    if (drake.GetSpawnId() != 125953 || !IsPveUnriddenUkDrake(drake) || !player.IsStopped())
        return std::nullopt;
    std::array source{drake.GetPositionX(), drake.GetPositionY(), drake.GetPositionZ()};
    float reach = player.GetCombatReach() + drake.GetCombatReach();
    float walked = 0, best = path.Length;
    std::size_t split = 0;
    auto last = path.Start;
    for (std::size_t k = 0; k + 1 < path.Points.size(); ++k)
    {
        auto const& p = path.Points[k];
        walked += std::hypot(p[0] - last[0], p[1] - last[1], p[2] - last[2]);
        last = p;
        auto score = std::abs(walked - path.Length * 0.5f);
        if (!k || score >= best || !PveUkSpreadLegFits(walked, speed) ||
            !PveUkSpreadLegFits(path.Length - walked + 1.0f, speed) ||
            std::hypot(p[0] - source[0], p[1] - source[1]) <= 16.0f + reach ||
            PveUkDrakeSupportOutside(source, rear, p, reach - 1.0f))
            continue;
        split = k;
        best = score;
    }
    if (!split)
        return std::nullopt;
    auto const& stop = path.Points[split];
    auto first = ObservePveGroundPath(player, stop);
    if (!first || first->Points.empty() || !PveUkSpreadLegFits(first->Length, speed))
        return std::nullopt;
    auto const& end = first->Points.back();
    if (std::hypot(end[0] - stop[0], end[1] - stop[1], end[2] - stop[2]) > 0.5f ||
        PveUkDrakeSupportOutside(source, rear, end, reach) ||
        std::hypot(end[0] - source[0], end[1] - source[1]) <= 15.5f + reach)
        return std::nullopt;
    return PveUkSpreadLegs{std::move(first), std::move(path), split};
}

// Read the paired core's basic NPC-to-player table without rolling RNG,
// invoking mutable script hooks or casting. Only valid at the sampled facing.
// See Entities/Unit/Unit.cpp: RollMeleeOutcomeAgainst (both overloads),
// MeleeSpellMissChance, GetUnit{Dodge,Parry,Block}Chance and CalculateMeleeDamage.
std::optional<PveUkWhiteTable> ObservePveUkWhiteTable(Creature& source, Player& tank, PveUkDrakeStage const& stage)
{
    if (source.GetGUID().GetRawValue() != stage.Guid || source.GetSpawnId() != stage.Source.Spawn ||
        source.GetEntry() != stage.Source.Entry || !tank.IsStandState() || tank.IsInCombat() ||
        !IsPveUkDrakeDamageSource(source, tank.GetPhaseMask()) || source.GetSpellModOwner() ||
        !(PveUkRageIncoming(stage) || PveUkDrakeIncoming(stage) || PveUkHandlerIncoming(stage)))
        return std::nullopt;
    auto chance = ObservePveNpcPhysicalCriticalChance(source, tank);
    if (!chance || !chance->IsConsistent() || chance->Path != PveNpcPhysicalCriticalPath::BasicMelee ||
        chance->CrushingPossible || chance->RecipientSittingOrSleeping || chance->NativeRawPercent > 100)
        return std::nullopt;
    auto const& victim = static_cast<Unit const&>(tank);
    auto skill = source.GetWeaponSkillValue(BASE_ATTACK, &victim);
    if (skill > 1000)
        return std::nullopt;
    auto diff = static_cast<int>(skill) - victim.GetMaxSkillValueForLevel(&source);
    bool defending = (victim.HasInArc(float(M_PI), &source) || victim.HasIgnoreHitDirectionAura()) &&
                     !victim.IsNonMeleeSpellCast(false, false, true) && !victim.HasUnitState(UNIT_STATE_CONTROLLED);
    return PreviewPveUkWhiteTable(
        source.MeleeSpellMissChance(&victim, BASE_ATTACK, diff, 0), victim.GetUnitDodgeChance(),
        victim.GetUnitParryChance(), victim.GetUnitBlockChance(), chance->UpperPercent, diff,
        source.GetTotalAuraModifier(SPELL_AURA_MOD_EXPERTISE),
        source.GetTotalAuraModifierByMiscValue(SPELL_AURA_MOD_COMBAT_RESULT_CHANCE, VICTIMSTATE_DODGE),
        source.GetTotalAuraMultiplier(SPELL_AURA_MOD_ENEMY_DODGE), defending, victim.GetShieldBlockValue(),
        stage.ArmoredWhiteMaximum, stage.RageSwingOpportunities);
}

double ObservePveUkPressureCorrection(Creature& source, Player& tank, PveUkDrakeStage const& stage)
{
    if (source.GetGUID().GetRawValue() != stage.Guid || source.GetEntry() != stage.Source.Entry ||
        source.GetSpawnId() != stage.Source.Spawn || source.GetSpellModOwner() || !tank.IsStandState() ||
        source.FindMap() != tank.FindMap() || !source.InSamePhase(&tank))
        return 0;
    bool drake = stage.Source.Entry == 24083;
    if (!(drake ? PveUkRageIncoming(stage) || PveUkDrakeIncoming(stage) : bool(PveUkHandlerIncoming(stage))))
        return 0;
    double correction = 0;
    auto chance = ObservePveNpcPhysicalCriticalChance(source, tank);
    if (chance && chance->IsConsistent() && chance->Path == PveNpcPhysicalCriticalPath::BasicMelee)
        correction = PveUkWhiteDuplicate(stage, chance->UpperPercent, chance->CrushingPossible,
                                         chance->RecipientSittingOrSleeping, drake);
    // Use the same direct-hit critical chance sequence as Spell.cpp.
    auto cannotCrit = [&](SpellInfo const* info)
    {
        if (!info || info->DmgClass == SPELL_DAMAGE_CLASS_RANGED)
            return false;
        auto school = info->GetSchoolMask();
        float done = source.SpellDoneCritChance(&tank, info, school, BASE_ATTACK, false);
        float taken = tank.SpellTakenCritChance(&source, info, school, done, BASE_ATTACK, false);
        return done == -100.0f && std::isfinite(taken) && taken <= 0;
    };
    if (drake)
    {
        // AuraEffect::CalcPeriodicCritChance starts at zero without a spell mod owner.
        correction += stage.RendBase;
        if (cannotCrit(sSpellMgr->GetSpellInfo(50653)))
            correction += stage.FireStage;
        if (cannotCrit(sSpellMgr->GetSpellInfo(49722)))
            correction += (double(stage.ArmoredWhiteMaximum) + stage.KnockWeaponBonus) * stage.Events.Knocks;
        return correction;
    }
    if (cannotCrit(sSpellMgr->GetSpellInfo(38621)))
        correction += double(stage.ArmoredWhiteMaximum) * stage.Events.Strikes;
    // Unit::CalculateSpellDamageTaken applies armor to physical school damage
    // even when the ability uses the magic hit table. Round per impact.
    auto const* info = sSpellMgr->GetSpellInfo(54983);
    auto each = stage.ThrowStage / stage.Events.Throws;
    auto armored = each;
    if (info && info->GetSchoolMask() == SPELL_SCHOOL_MASK_NORMAL &&
        !info->HasAttribute(SPELL_ATTR4_IGNORE_DAMAGE_TAKEN_MODIFIERS) &&
        Unit::IsDamageReducedByArmor(info->GetSchoolMask(), info) && each <= std::numeric_limits<std::int32_t>::max())
    {
        auto actual =
            Unit::CalcArmorReducedDamage(&source, &tank, static_cast<std::uint32_t>(each), info, 0, BASE_ATTACK);
        if (actual > 0 && actual <= each)
            armored = actual;
    }
    // Keep the original raw window and every white/strike opportunity. Only this
    // correction can use the native 54983 timer (db_world smart_scripts 24082, rows 2/4).
    bool timed = info && !info->IsChanneled() && !info->IsAutoRepeatRangedSpell() &&
                 !source.IsNonMeleeSpellCast(false) && HandlerCasts(source);
    if (timed)
    {
        auto const& rows = static_cast<SmartAI*>(source.AI())->GetScript()->GetEvents();
        for (auto const& row : rows)
            if (row.action.type == SMART_ACTION_CAST && row.action.cast.spell == 54983)
            {
                std::uint32_t flags = SMART_EVENT_FLAG_DIFFICULTY_0;
                if (row.event_id == 2)
                    flags |= SMART_EVENT_FLAG_NOT_REPEATABLE;
                if (row.action.cast.castFlags || row.action.cast.triggerFlags || row.event.event_flags != flags)
                    timed = false;
            }
    }
    auto throws =
        PveUkHandlerThrowLimit(stage.HorizonMs, stage.Events.Throws, timed ? info->CalcCastTime(&source) : 0u, timed);
    return correction + 2.0 * stage.ThrowStage - (cannotCrit(info) ? 1.0 : 2.0) * armored * throws;
}

// Unit.cpp ApplyAttackTimePercentMod updates two independent floats. Even after both
// handlers' 43664 expire, (100/170)*(170/100) is not exactly one in binary32.
// Only recognize the two exact native round trips, never round the observed timer up.
static bool ExpiredExitRage(Creature const& source, float field, float speed)
{
    if (source.GetSpawnId() != 125948 || source.GetCreatureTemplate()->BaseAttackTime != 830 ||
        source.HasAura(43664) || source.HasAuraType(SPELL_AURA_MOD_MELEE_HASTE) ||
        source.HasAuraType(SPELL_AURA_MOD_MELEE_RANGED_HASTE) || source.HasAuraType(SPELL_AURA_MOD_ATTACKSPEED) ||
        source.HasAuraType(SPELL_AURA_MELEE_SLOW))
        return false;
    auto restored = [](float value, unsigned count)
    {
        for (unsigned i = 0; i < count; ++i)
            value *= 100.0f / 170.0f;
        for (unsigned i = 0; i < count; ++i)
            value *= 170.0f / 100.0f;
        return value;
    };
    for (unsigned count : {1u, 2u})
        if (field == restored(830.0f, count) && speed == restored(1.0f, count))
            return true;
    return false;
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
        if (!reset)
            return std::nullopt;
        if (interval->SpeedMultiplier != 1.0f || interval->NativeIntervalFieldMs != result.ResetMs)
        {
            if (!ExpiredExitRage(source, interval->NativeIntervalFieldMs, interval->SpeedMultiplier) ||
                (result.ResetMs != 829 && result.ResetMs != 830))
                return std::nullopt;
            // Keep the native 829/830 for ordinary swings. Charge two new haste effects
            // from time zero, truncating between them (286/287 ms). Admission separately
            // proves both nearby handlers dead and at most two other handlers alive.
            reset = PveUkRageReset(*reset);
            if (!reset)
                return std::nullopt;
            result.ExpiredExitRage = true;
        }
        result.RageSwingOpportunities = 1 + horizon / *reset;
    }
    return result;
}

std::optional<PveUkFocusExposure> ObservePveUkFocusExposure(Creature& first, Creature& second, Player& tank,
                                                            std::uint32_t phase, PveUkForgeDamageEstimate const& damage)
{
    auto horizon = damage.HorizonMs;
    if (first.GetEntry() == second.GetEntry() || !tank.IsStandState() || damage.State != Readiness::Ready ||
        damage.DefeatAtMs.size() != 2 || !damage.DefeatAtMs.front() || damage.DefeatAtMs.front() >= horizon ||
        damage.DefeatAtMs.back() != horizon || damage.Damage.size() != 3 ||
        damage.EnemyHealth != std::uint64_t{first.GetHealth()} + second.GetHealth())
        return std::nullopt;
    // Keep handlerPresent=true on both measures, including when the handler falls first.
    auto a = ObservePveUkDrakeStage(first, tank, phase, damage.DefeatAtMs.front(), true);
    auto b = ObservePveUkDrakeStage(second, tank, phase, horizon, true);
    if (!a || !b)
        return std::nullopt;
    bool drakeFirst = first.GetEntry() == 24083;
    auto firstRaw = drakeFirst ? PveUkRageIncoming(*a) : PveUkHandlerIncoming(*a);
    auto secondRaw = drakeFirst ? PveUkHandlerIncoming(*b) : PveUkRageIncoming(*b);
    if (!firstRaw || !secondRaw)
        return std::nullopt;
    auto const& dragon = drakeFirst ? *a : *b;
    auto ticks = PveUkFocusRendTicks(dragon.HorizonMs, horizon);
    if (!ticks || *ticks < dragon.Events.RendTicks)
        return std::nullopt;
    PveUkFocusExposure result;
    result.FirstMs = a->HorizonMs;
    result.HorizonMs = horizon;
    result.RendTicks = *ticks;
    result.Knocks = dragon.Events.Knocks;
    result.First = *firstRaw - ObservePveUkPressureCorrection(first, tank, *a);
    result.Second = *secondRaw - ObservePveUkPressureCorrection(second, tank, *b);
    if (*ticks > dragon.Events.RendTicks)
    {
        // A 2-5s exposure can already have an application but no tick yet.
        auto longStage = ObservePveUkDrakeStage(first, tank, phase, horizon, true);
        if (!drakeFirst || first.GetSpellModOwner() || !longStage || !longStage->Events.RendTicks ||
            !longStage->RendBase || longStage->RendBase % longStage->Events.RendTicks ||
            *ticks > longStage->Events.RendTicks)
            return std::nullopt;
        auto tick = longStage->RendBase / longStage->Events.RendTicks;
        if (dragon.RendBase != tick * dragon.Events.RendTicks)
            return std::nullopt;
        // SpellAuraEffects.cpp: CalcPeriodicCritChance = zero for this unowned NPC.
        result.First += double(tick) * (*ticks - dragon.Events.RendTicks);
    }
    if (!std::isfinite(result.First) || !std::isfinite(result.Second) || result.First <= 0 || result.Second <= 0)
        return std::nullopt;
    auto left = ObservePveUkWhiteTable(first, tank, *a);
    auto right = ObservePveUkWhiteTable(second, tank, *b);
    if (left && right && left->AdjustedWhite <= result.First && right->AdjustedWhite <= result.Second)
        result.Weighted = result.First + result.Second - left->AdjustedWhite - right->AdjustedWhite +
                          left->WeightedWhite + right->WeightedWhite;
    return result;
}

// PlayerbotAI::SMSG_MOVE_KNOCK_BACK forwards to MotionMaster::MoveKnockbackFrom.
// For 49722 use the original maximum arc, ignoring favourable ceiling clipping.
// WorldObject::MovePositionToFirstCollision delegates to Map::CheckCollisionAndGetValidCoords.
// PathGenerator::BuildPolyPath backs off 1% at a Detour hit. Recast from every
// returned point, including apparently stationary points near a mesh edge.
// The same axis and lateral envelope are required by ObserveDrakeThrow.
PveUkDrakeWall ObservePveUkDrakeWall(Player& tank, Creature& drake, PveUkDrakeStage const& stage)
{
    return ObservePveUkDrakeWall(tank, drake, stage, nullptr);
}

PveUkDrakeWall ObservePveUkDrakeWall(Player& tank, Creature& drake, PveUkDrakeStage const& stage,
                                     PveUkWallCheck* diagnostic)
{
    if (diagnostic)
        *diagnostic = {};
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
    auto reject = [&](std::string_view name, float measured, float limit)
    {
        if (diagnostic)
            diagnostic->Reject(name, measured, limit);
        return false;
    };
    auto level = [&](Point const& p)
    {
        if (!valid(p))
            return reject("floor-grid", 0, 1);
        auto dz = std::abs(p[2] - here[2]);
        if (dz > 0.5f)
            return reject("floor-rise", dz, 0.5f);
        if (map->IsInWater(tank.GetPhaseMask(), p[0], p[1], p[2], height))
            return reject("floor-water", 1, 0);
        auto ground = map->GetHeight(tank.GetPhaseMask(), p[0], p[1], p[2] + 1.0f, true, 3.0f);
        if (!std::isfinite(ground))
            return reject("floor-invalid", ground, p[2]);
        auto gap = std::abs(ground - p[2]);
        return gap <= 0.5f || reject("floor-gap", gap, 0.5f);
    };
    auto project = [&](Point const& start, Point& end)
    {
        end = {start[0] + distance * dx, start[1] + distance * dy, start[2]};
        if (!valid(end))
            return reject("ray-grid", 0, 1);
        PathGenerator ray(&tank);
        ray.SetUseRaycast(true);
        if (!ray.CalculatePath(start[0], start[1], start[2], end[0], end[1], end[2], false))
            return reject("ray-calculate", 0, 1);
        if (diagnostic)
        {
            diagnostic->PathFlags = static_cast<unsigned>(ray.GetPathType());
            diagnostic->PathPoints = ray.GetPath().size();
            if (!ray.GetPath().empty())
            {
                auto const& stop = ray.GetPath().back();
                diagnostic->HasDetour = true;
                diagnostic->Detour = {stop.x, stop.y, stop.z};
            }
        }
        if (ray.GetPathType() != PATHFIND_INCOMPLETE)
            return reject("ray-type", float(ray.GetPathType()), float(PATHFIND_INCOMPLETE));
        if (ray.GetPath().size() != 2)
            return reject("ray-points", float(ray.GetPath().size()), 2);
        // Map.cpp: failOnCollision is deliberately true. Preserve even a rejected output point.
        bool accepted =
            map->CheckCollisionAndGetValidCoords(&tank, start[0], start[1], start[2], end[0], end[1], end[2], true);
        if (diagnostic)
        {
            diagnostic->HasCollision = true;
            diagnostic->Collision = end;
        }
        if (!accepted)
            return reject("map-reject", 0, 1);
        if (!level(end))
            return false;
        auto const& stop = ray.GetPath().back();
        float difference = std::hypot(end[0] - stop.x, end[1] - stop.y);
        if (!(difference <= 0.05f))
            return reject("map-detour", difference, 0.05f);
        float offset = std::abs((end[0] - start[0]) * dy - (end[1] - start[1]) * dx);
        return offset <= 0.05f || reject("ray-lateral", offset, 0.05f);
    };
    // CountPveUkDrakeEvents bounds a 120 s horizon to 17 knock opportunities.
    std::array<PveUkDrakeWallWave, 17> waves{};
    if (events->Knocks > waves.size())
        return fail("wall-count");
    Point rear{};
    float farthest = 0;
    for (unsigned i = 0; i < waves.front().size(); ++i)
    {
        auto lateral = static_cast<float>(i) - PveUkDrakeWall::Lateral;
        Point const origin{here[0] - dy * lateral, here[1] + dx * lateral, here[2]};
        Point start = origin;
        if (!level(start))
            return fail("wall-floor");
        for (unsigned n = 0; n < events->Knocks; ++n)
        {
            Point end{start[0] + distance * dx, start[1] + distance * dy, start[2]};
            if (!valid(end))
                return fail("wall-floor");
            auto& lane = waves[n][i];
            for (auto* hit : {&lane.Body, &lane.Head})
            {
                float z = start[2] + (hit == &lane.Body ? height * 0.5f : height);
                float x, y, h;
                if (collision.GetDynamicTree().GetObjectHitPos(tank.GetPhaseMask(), start[0], start[1], z, end[0],
                                                               end[1], z, x, y, h, 0.0f))
                    return fail("wall-dynamic");
                if (!collision.GetStaticTree().GetObjectHitPos(start[0], start[1], z, end[0], end[1], z, x, y, h, 0.0f))
                    return fail("wall-open");
                *hit = std::hypot(x - origin[0], y - origin[1]);
            }
            if (diagnostic)
            {
                *diagnostic = {};
                diagnostic->Lane = i;
                diagnostic->Wave = n;
                diagnostic->Start = start;
                diagnostic->Requested = end;
                diagnostic->Current = lane;
            }
            if (!project(start, end))
                return fail("wall-raycast");
            auto x = end[0] - origin[0], y = end[1] - origin[1];
            if (std::abs(x * dy - y * dx) > 0.05f)
                return fail("wall-drift");
            lane.Repeat = x * dx + y * dy;
            lane.First = n ? waves.front()[i].First : lane.Repeat;
            if (i == 2 && lane.Repeat > farthest)
            {
                rear = end;
                farthest = lane.Repeat;
            }
            ++result.Projections;
            start = end;
        }
        ++result.Lanes;
    }
    if (!PveUkDrakeWallSeriesAligned(std::span{waves}.first(events->Knocks), events->Knocks))
    {
        if (diagnostic)
            *diagnostic = ExplainUkWallEdge(std::span{waves}.first(events->Knocks), events->Knocks);
        return fail("wall-edge");
    }
    result.Rear = rear;
    result.Reason = "wall-clipped";
    return result;
}
}  // namespace PlayerbotPve
