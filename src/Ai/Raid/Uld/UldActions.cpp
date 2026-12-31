/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "UldActions.h"

#include <cmath>
#include <list>
#include <optional>
#include <tuple>

#include "AiObjectContext.h"
#include "CombatStrategy.h"
#include "DBCEnums.h"
#include "EncounterMarkers.h"
#include "FollowMasterStrategy.h"
#include "GameObject.h"
#include "Group.h"
#include "InstanceScript.h"
#include "Item.h"
#include "LastMovementValue.h"
#include "LootMgr.h"
#include "Map.h"
#include "NativeMapParty.h"
#include "ObjectGuid.h"
#include "PathGenerator.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "Playerbots.h"
#include "Position.h"
#include "PveGroundPath.h"
#include "RtiTargetValue.h"
#include "RtiValue.h"
#include "ScriptedCreature.h"
#include "ServerFacade.h"
#include "Spell.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SupportExecutionPolicy.h"
#include "TankAssistStrategy.h"
#include "TemporarySummon.h"
#include "UldBossHelper.h"
#include "UldMimironPolicy.h"
#include "UldScripts.h"
#include "UldTankPolicy.h"
#include "UldTriggers.h"
#include "UldVaporPolicy.h"
#include "UldYoggPolicy.h"
#include "Unit.h"
#include "Vehicle.h"
#include "WorldPacket.h"
#include "WorldSession.h"

const std::string ADD_STRATEGY_CHAR = "+";
const std::string REMOVE_STRATEGY_CHAR = "-";

const std::vector<uint32> availableVehicles = {NPC_VEHICLE_CHOPPER, NPC_SALVAGED_DEMOLISHER,
                                               NPC_SALVAGED_DEMOLISHER_TURRET, NPC_SALVAGED_SIEGE_ENGINE,
                                               NPC_SALVAGED_SIEGE_ENGINE_TURRET};

const std::vector<Position> corners = {
    {183.53f, 66.53f, 409.80f}, {383.03f, 75.10f, 411.71f}, {379.74f, -133.05f, 410.88f}, {158.67f, -137.54f, 409.80f}};

const Position ULDUAR_KOLOGARN_RESTORE_POSITION = Position(1764.3749f, -24.02903f, 448.0f, 0.00087690353f);
const Position ULDUAR_KOLOGARN_EYEBEAM_LEFT_POSITION = Position(1781.2051f, 9.34402f, 449.0f, 0.00087690353f);
const Position ULDUAR_KOLOGARN_EYEBEAM_RIGHT_POSITION = Position(1763.2561f, -24.44305f, 449.0f, 0.00087690353f);
const Position ULDUAR_THORIM_JUMP_START_POINT = Position(2137.137f, -291.19025f, 438.24753f, 1.7059844f);
const Position ULDUAR_YOGG_SARON_BOSS_ROOM_RESTORE_POINT = Position(1928.8923f, -24.871964f, 324.88956f, 6.247805f);

const Position yoggPortalLoc[] = {
    {1970.48f, -9.75f, 325.5f},  {1992.76f, -10.21f, 325.5f}, {1995.53f, -39.78f, 325.5f}, {1969.25f, -42.00f, 325.5f},
    {1960.62f, -32.00f, 325.5f}, {1981.98f, -5.69f, 325.5f},  {1982.78f, -45.73f, 325.5f}, {2000.66f, -29.68f, 325.5f},
    {1999.88f, -19.61f, 325.5f}, {1961.37f, -19.54f, 325.5f}};

bool FlameLeviathanVehicleAction::Execute(Event /*event*/)
{
    vehicleBase_ = bot->GetVehicleBase();
    vehicle_ = bot->GetVehicle();
    if (!vehicleBase_ || !vehicle_)
        return false;

    GuidVector attackers = context->GetValue<GuidVector>("attackers")->Get();
    Unit* target = nullptr;
    Unit* flame = nullptr;
    for (auto i = attackers.begin(); i != attackers.end(); ++i)
    {
        Unit* unit = botAI->GetUnit(*i);
        if (!unit)
            continue;
        if (unit->GetEntry() == 33139)  // Flame Leviathan Turret
            continue;
        if (unit->GetEntry() == 33142)  // Leviathan Defense Turret
            continue;
        if (unit->GetEntry() == 33113)  // Flame Leviathan
        {
            flame = unit;
            continue;
        }
        if (!target || bot->GetExactDist(target) > bot->GetExactDist(unit))
            target = unit;
    }
    // Flame Leviathan is chasing me
    if (flame && flame->GetVictim() == vehicleBase_)
        if (MoveAvoidChasing(flame))
            return true;

    uint32 entry = vehicleBase_->GetEntry();
    switch (entry)
    {
        case NPC_SALVAGED_DEMOLISHER:
            return DemolisherAction(flame ? flame : target);
        case NPC_SALVAGED_DEMOLISHER_TURRET:
            return DemolisherTurretAction(target ? target: flame);
        case NPC_SALVAGED_SIEGE_ENGINE:
            return SiegeEngineAction(flame ? flame : target);
        case NPC_SALVAGED_SIEGE_ENGINE_TURRET:
            return SiegeEngineTurretAction(target ? target: flame);
        case NPC_VEHICLE_CHOPPER:
            return ChopperAction(target ? target: flame);
        default:
            break;
    }
    return false;
}

bool FlameLeviathanVehicleAction::MoveAvoidChasing(Unit* target)
{
    if (!target)
        return false;
    if (avoidChaseIdx == -1)
    {
        for (uint32 i = 0; i < corners.size(); i++)
        {
            if (bot->GetExactDist(corners[i]) > target->GetExactDist(corners[i]))
                continue;
            if (avoidChaseIdx == -1 || bot->GetExactDist(corners[i]) > bot->GetExactDist(corners[avoidChaseIdx]))
                avoidChaseIdx = i;
        }
        if (avoidChaseIdx == -1)
            avoidChaseIdx = 0;
    }
    else
    {
        if (bot->GetExactDist(corners[avoidChaseIdx]) < 5.0f && target->GetExactDist(bot) < 50.0f)
            avoidChaseIdx = (avoidChaseIdx + 1) % corners.size();
    }
    Position const& to = corners[avoidChaseIdx];
    return MoveTo(bot->GetMap()->GetId(), to.GetPositionX(), to.GetPositionY(), to.GetPositionZ(), false, false, false,
                  false, MovementPriority::MOVEMENT_COMBAT);
}

bool FlameLeviathanVehicleAction::DemolisherAction(Unit* target)
{
    if (!target)
        return false;
    Aura* bluePyrite = target->GetAura(68605);
    if (!bluePyrite || (vehicleBase_->GetPower(POWER_ENERGY) >= 20) || bluePyrite->GetDuration() <= 5000)
    {
        uint32 spellId = 62490;
        if (botAI->CanCastVehicleSpell(spellId, target))
            if (botAI->CastVehicleSpell(spellId, target))
            {
                vehicleBase_->GetSpellHistory()->AddCooldown(spellId, 0, Milliseconds(1000));
                return true;
            }
    }
    uint32 spellId = 62306;
    if (botAI->CanCastVehicleSpell(spellId, target))
        if (botAI->CastVehicleSpell(spellId, target))
        {
            vehicleBase_->GetSpellHistory()->AddCooldown(spellId, 0, Milliseconds(1000));
            return true;
        }
    return false;
}

bool FlameLeviathanVehicleAction::DemolisherTurretAction(Unit* target)
{
    int32 liquidCount = 0;
    {
        GuidVector npcs = AI_VALUE(GuidVector, "nearest npcs");
        for (auto i = npcs.begin(); i != npcs.end(); i++)
        {
            Unit* unit = botAI->GetUnit(*i);
            if (!unit)
                continue;
            if (unit->GetEntry() != 33189)
                continue;
            if (unit->GetDistance(bot) >= 49.0f)
                continue;
            ++liquidCount;
            if (vehicleBase_->GetPower(POWER_ENERGY) <= 25) // Liquid Pyrite
            {
                uint32 spellId = 62479;
                if (botAI->CanCastVehicleSpell(spellId, unit))
                    if (botAI->CastVehicleSpell(spellId, unit))
                    {
                        vehicleBase_->GetSpellHistory()->AddCooldown(spellId, 0, Milliseconds(1000));
                        return true;
                    }
            }
        }
    }
    if (liquidCount <= 10)
    {
        GuidVector targets = AI_VALUE(GuidVector, "possible targets");
        for (auto i = targets.begin(); i != targets.end(); i++)
        {
            Unit* unit = botAI->GetUnit(*i);
            if (!unit)
                continue;
            if (unit->GetEntry() == 33214) // Mechanolift 304-A
            {
                uint32 spellId = 64979;
                if (botAI->CanCastVehicleSpell(spellId, unit))
                    if (botAI->CastVehicleSpell(spellId, unit))
                    {
                        vehicleBase_->GetSpellHistory()->AddCooldown(spellId, 0, Milliseconds(1000));
                        return true;
                    }
            }
        }
    }
    if (!target)
        return false;
    uint32 spellId = 62634;
    if (botAI->CanCastVehicleSpell(spellId, target))
        if (botAI->CastVehicleSpell(spellId, target))
        {
            vehicleBase_->GetSpellHistory()->AddCooldown(spellId, 0, Milliseconds(1000));
            return true;
        }
    return false;
}

bool FlameLeviathanVehicleAction::SiegeEngineAction(Unit* target)
{
    if (!target)
        return false;
    if (target->GetCurrentSpell(CURRENT_CHANNELED_SPELL) || target->HasAura(62396))
    {
        uint32 spellId = 62522;
        if (botAI->CanCastVehicleSpell(spellId, target))
            if (botAI->CastVehicleSpell(spellId, target))
            {
                vehicleBase_->GetSpellHistory()->AddCooldown(spellId, 0, Milliseconds(10000));
                return true;
            }
    }
    uint32 spellId = 62345;
    if (vehicleBase_->GetPower(POWER_ENERGY) >= 80 && botAI->CanCastVehicleSpell(spellId, target))
        if (botAI->CastVehicleSpell(spellId, target))
        {
            vehicleBase_->GetSpellHistory()->AddCooldown(spellId, 0, Milliseconds(1000));
            return true;
        }
    return false;
}

bool FlameLeviathanVehicleAction::SiegeEngineTurretAction(Unit* target)
{
    if (!target)
        return false;
    uint32 spellId = 62358;
    if (botAI->CanCastVehicleSpell(spellId, target))
        if (botAI->CastVehicleSpell(spellId, target))
        {
            vehicleBase_->GetSpellHistory()->AddCooldown(spellId, 0, Milliseconds(1000));
            return true;
        }
    return false;
}

bool FlameLeviathanVehicleAction::ChopperAction(Unit* target)
{
    if (!target)
        return false;
    uint32 spellId = 62286;
    if (botAI->CanCastVehicleSpell(spellId, target))
        if (botAI->CastVehicleSpell(spellId, target))
        {
            vehicleBase_->GetSpellHistory()->AddCooldown(spellId, 0, Milliseconds(15000));
            return true;
        }
    spellId = 62974;
    if (botAI->CanCastVehicleSpell(spellId, target))
        if (botAI->CastVehicleSpell(spellId, target))
        {
            vehicleBase_->GetSpellHistory()->AddCooldown(spellId, 0, Milliseconds(1000));
            return true;
        }
    return false;
}

bool FlameLeviathanEnterVehicleAction::Execute(Event /*event*/)
{
    // do not switch vehicles yet
    if (bot->GetVehicle())
        return false;
    Unit* vehicleToEnter = nullptr;
    GuidVector npcs = AI_VALUE(GuidVector, "nearest vehicles far");
    for (GuidVector::iterator i = npcs.begin(); i != npcs.end(); i++)
    {
        Unit* vehicleBase = botAI->GetUnit(*i);
        if (!vehicleBase)
            continue;

        if (vehicleBase->HasUnitFlag(UNIT_FLAG_NOT_SELECTABLE))
            continue;

        if (!ShouldEnter(vehicleBase))
            continue;

        if (!vehicleToEnter || bot->GetExactDist(vehicleToEnter) > bot->GetExactDist(vehicleBase))
            vehicleToEnter = vehicleBase;
    }

    if (!vehicleToEnter)
        return false;

    if (EnterVehicle(vehicleToEnter, true))
        return true;

    return false;
}

bool FlameLeviathanEnterVehicleAction::EnterVehicle(Unit* vehicleBase, bool moveIfFar)
{
    float dist = bot->GetDistance(vehicleBase);

    if (dist > INTERACTION_DISTANCE && !moveIfFar)
        return false;

    if (dist > INTERACTION_DISTANCE)
        return MoveTo(vehicleBase);

    botAI->RemoveShapeshift();
    // Use HandleSpellClick instead of Unit::EnterVehicle to handle special vehicle script (ulduar)
    vehicleBase->HandleSpellClick(bot);

    if (!bot->IsOnVehicle(vehicleBase))
        return false;

    // dismount because bots can enter vehicle on mount
    WorldPacket emptyPacket;
    bot->GetSession()->HandleCancelMountAuraOpcode(emptyPacket);
    return true;
}

bool FlameLeviathanEnterVehicleAction::ShouldEnter(Unit* target)
{
    Vehicle* vehicleKit = target->GetVehicleKit();
    if (!vehicleKit)
        return false;

    bool isMelee = PlayerbotAI::IsMelee(bot);
    bool allMain = AllMainVehiclesOnUse();
    bool inUse = vehicleKit->IsVehicleInUse();
    int32 entry = target->GetEntry();
    if (entry != NPC_SALVAGED_DEMOLISHER && entry != NPC_SALVAGED_SIEGE_ENGINE && entry != NPC_VEHICLE_CHOPPER)
        return false;
    // two phase enter (make all main vehicles in use -> next player enter)
    if (!allMain)
    {
        if (inUse)
            return false;
        if (entry != NPC_SALVAGED_DEMOLISHER && entry != NPC_SALVAGED_SIEGE_ENGINE)
            return false;
        if (entry == NPC_SALVAGED_DEMOLISHER && isMelee)
            return false;
        if (entry == NPC_SALVAGED_SIEGE_ENGINE && !isMelee)
            return false;
        return true;
    }

    if (!vehicleKit->GetAvailableSeatCount())
        return false;

    // do not enter useless seat
    if (entry == NPC_SALVAGED_SIEGE_ENGINE)
    {
        Unit* turret = vehicleKit->GetPassenger(7);
        if (!turret)
            return false;
        Vehicle* turretVehicle = turret->GetVehicleKit();
        if (!turretVehicle)
            return false;
        if (turretVehicle->IsVehicleInUse())
            return false;
        return true;
    }

    if (entry == NPC_SALVAGED_DEMOLISHER)
    {
        if (vehicleKit->GetPassenger(0))
        {
            Unit* target2 = vehicleKit->GetPassenger(1);
            if (!target2)
                return false;
            Vehicle* vehicle2 = target2->GetVehicleKit();
            if (!vehicle2)
                return false;
            if (vehicle2->GetPassenger(0))
                return false;
        }
        return true;
    }

    if (entry == NPC_VEHICLE_CHOPPER && vehicleKit->GetAvailableSeatCount() <= 1)
        return false;

    return true;
}

bool FlameLeviathanEnterVehicleAction::AllMainVehiclesOnUse()
{
    Group* group = bot->GetGroup();
    if (!group)
        return false;
    int demolisher = 0;
    int siege = 0;
    for (GroupReference* gref = group->GetFirstMember(); gref; gref = gref->next())
    {
        Player* player = gref->GetSource();
        if (!player)
            continue;
        Unit* vehicleBase = player->GetVehicleBase();
        if (!vehicleBase)
            continue;
        if (vehicleBase->GetEntry() == NPC_SALVAGED_DEMOLISHER)
            ++demolisher;
        else if (vehicleBase->GetEntry() == NPC_SALVAGED_SIEGE_ENGINE)
            ++siege;
    }
    Difficulty diff = bot->GetRaidDifficulty();
    int maxC = (diff == RAID_DIFFICULTY_10MAN_NORMAL || diff == RAID_DIFFICULTY_10MAN_HEROIC) ? 2 : 5;
    return demolisher >= maxC && siege >= maxC;
}

bool RazorscaleAvoidDevouringFlameAction::Execute(Event /*event*/)
{
    RazorscaleBossHelper razorscaleHelper(botAI);

    if (!razorscaleHelper.UpdateBossAI())
        return false;

    bool isMainTank = PlayerbotAI::IsMainTank(bot);
    const float flameRadius = 3.5f;

    // Main tank moves further so they can hold adds away from flames, but only during the air phases
    const float safeDistanceMultiplier = (isMainTank && !razorscaleHelper.IsGroundPhase()) ? 2.3f : 1.0f;
    const float safeDistance = flameRadius * safeDistanceMultiplier;

    // Get the boss
    Unit* boss = AI_VALUE2(Unit*, "find target", "razorscale");
    if (!boss)
        return false;

    GuidVector npcs = AI_VALUE(GuidVector, "nearest hostile npcs");
    Unit* closestFlame = nullptr;
    float closestDistance = std::numeric_limits<float>::max();

    // Find the closest Devouring Flame
    for (auto& npc : npcs)
    {
        Unit* unit = botAI->GetUnit(npc);
        if (unit && unit->GetEntry() == RazorscaleBossHelper::UNIT_DEVOURING_FLAME)
        {
            float distance = bot->GetDistance2d(unit);
            if (distance < closestDistance)
            {
                closestDistance = distance;
                closestFlame = unit;
            }
        }
    }

    // Off tanks are following the main tank during grounded and should prioritise stacking
    if (razorscaleHelper.IsGroundPhase() && (PlayerbotAI::IsTank(bot) && !PlayerbotAI::IsMainTank(bot)))
        return false;

    // Handle movement from flames
    if (closestDistance < safeDistance)
        return MoveAway(closestFlame, safeDistance);

    return false;
}

bool RazorscaleAvoidDevouringFlameAction::isUseful()
{
    bool isMainTank = PlayerbotAI::IsMainTank(bot);

    const float flameRadius = 3.5f;
    const float safeDistanceMultiplier = isMainTank ? 2.3f : 1.0f;
    const float safeDistance = flameRadius * safeDistanceMultiplier;

    GuidVector npcs = AI_VALUE(GuidVector, "nearest hostile npcs");
    for (auto& npc : npcs)
    {
        Unit* unit = botAI->GetUnit(npc);
        if (unit && unit->GetEntry() == RazorscaleBossHelper::UNIT_DEVOURING_FLAME)
        {
            float distance = bot->GetDistance2d(unit);
            if (distance < safeDistance)
                return true;  // Bot is within the danger distance
        }
    }

    return false;  // No nearby flames or bot is at a safe distance
}

bool RazorscaleAvoidSentinelAction::Execute(Event /*event*/)
{
    bool isMainTank = PlayerbotAI::IsMainTank(bot);
    bool isRanged = PlayerbotAI::IsRanged(bot);
    const float radius = 8.0f;

    GuidVector npcs = AI_VALUE(GuidVector, "nearest hostile npcs");

    Unit* lowestHealthSentinel = nullptr;
    uint32 lowestHealth = UINT32_MAX;
    bool movedAway = false;

    // Iterate through all nearby NPCs
    for (auto& npc : npcs)
    {
        Unit* unit = botAI->GetUnit(npc);
        if (unit && unit->GetEntry() == RazorscaleBossHelper::UNIT_DARK_RUNE_SENTINEL)
        {
            // Check if this sentinel has the lowest health
            if (unit->GetHealth() < lowestHealth)
            {
                lowestHealth = unit->GetHealth();
                lowestHealthSentinel = unit;
            }

            // Move away if ranged and too close
            if (isRanged && bot->GetDistance2d(unit) < radius)
                movedAway = MoveAway(unit, radius) || movedAway;
        }
    }

    // Check if the main tank is a human player
    Unit* mainTankUnit = AI_VALUE(Unit*, "main tank");
    Player* mainTank = mainTankUnit ? mainTankUnit->ToPlayer() : nullptr;

    if (mainTank && !GET_PLAYERBOT_AI(mainTank))  // Main tank is a real player
    {
        // Iterate through the first 3 bot tanks to assign the Skull marker
        for (int i = 0; i < 3; ++i)
        {
            if (PlayerbotAI::IsAssistTankOfIndex(bot, i) && GET_PLAYERBOT_AI(bot))  // Bot is a valid tank
            {
                Group* group = bot->GetGroup();
                if (group && lowestHealthSentinel)
                {
                    int8 skullIndex = 7;  // Skull
                    ObjectGuid currentSkullTarget = group->GetTargetIcon(skullIndex);

                    // If there's no skull set yet, or the skull is on a different target, set the sentinel
                    if (!currentSkullTarget || (lowestHealthSentinel->GetGUID() != currentSkullTarget))
                        EncounterHelpers::SetBotEncounterIcon(bot, group, skullIndex, lowestHealthSentinel->GetGUID());
                }
                break;  // Stop after finding the first valid bot tank
            }
        }
    }
    else if (isMainTank && lowestHealthSentinel)  // Bot is the main tank
    {
        Group* group = bot->GetGroup();
        if (group)
        {
            int8 skullIndex = 7;  // Skull
            ObjectGuid currentSkullTarget = group->GetTargetIcon(skullIndex);

            // If there's no skull set yet, or the skull is on a different target, set the sentinel
            if (!currentSkullTarget || (lowestHealthSentinel->GetGUID() != currentSkullTarget))
                EncounterHelpers::SetBotEncounterIcon(bot, group, skullIndex, lowestHealthSentinel->GetGUID());
        }
    }

    return movedAway;  // Return true if moved
}

bool RazorscaleAvoidSentinelAction::isUseful()
{
    bool isMainTank = PlayerbotAI::IsMainTank(bot);
    Unit* mainTankUnit = AI_VALUE(Unit*, "main tank");
    Player* mainTank = mainTankUnit ? mainTankUnit->ToPlayer() : nullptr;

    // If this bot is the main tank, it should always try to mark
    if (isMainTank)
        return true;

    // If the main tank is a human, check if this bot is one of the first three valid bot tanks
    if (mainTank && !GET_PLAYERBOT_AI(mainTank))  // Main tank is a human player
    {
        for (int i = 0; i < 3; ++i)
        {
            if (PlayerbotAI::IsAssistTankOfIndex(bot, i) && GET_PLAYERBOT_AI(bot))  // Bot is a valid tank
                return true;  // This bot should assist with marking
        }
    }

    bool isRanged = PlayerbotAI::IsRanged(bot);
    const float radius = 8.0f;

    GuidVector npcs = AI_VALUE(GuidVector, "nearest hostile npcs");
    for (auto& npc : npcs)
    {
        Unit* unit = botAI->GetUnit(npc);
        if (unit && unit->GetEntry() == RazorscaleBossHelper::UNIT_DARK_RUNE_SENTINEL)
        {
            if (isRanged && bot->GetDistance2d(unit) < radius)
                return true;
        }
    }

    return false;
}

bool RazorscaleAvoidWhirlwindAction::Execute(Event /*event*/)
{
    if (PlayerbotAI::IsTank(bot))
    {
        return false;
    }

    const float radius = 8.0f;
    GuidVector npcs = AI_VALUE(GuidVector, "nearest hostile npcs");
    for (auto& npc : npcs)
    {
        Unit* unit = botAI->GetUnit(npc);
        if (unit && unit->GetEntry() == RazorscaleBossHelper::UNIT_DARK_RUNE_SENTINEL)
        {
            float currentDistance = bot->GetDistance2d(unit);
            if (currentDistance < radius)
                return MoveAway(unit, radius);
        }
    }
    return false;
}

bool RazorscaleAvoidWhirlwindAction::isUseful()
{
    // Tanks do not avoid Whirlwind
    if (PlayerbotAI::IsTank(bot))
    {
        return false;
    }

    const float radius = 8.0f;
    GuidVector npcs = AI_VALUE(GuidVector, "nearest hostile npcs");
    for (auto& npc : npcs)
    {
        Unit* unit = botAI->GetUnit(npc);
        if (unit && unit->GetEntry() == RazorscaleBossHelper::UNIT_DARK_RUNE_SENTINEL)
        {
            if (unit->HasAura(RazorscaleBossHelper::SPELL_SENTINEL_WHIRLWIND) ||
                unit->GetCurrentSpell(CURRENT_CHANNELED_SPELL))
            {
                if (bot->GetDistance2d(unit) < radius)
                {
                    return true;
                }
            }
        }
    }

    return false;
}

bool RazorscaleIgnoreBossAction::isUseful()
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "razorscale");
    if (!boss)
    {
        return false;
    }

    // Check if the boss is flying
    if (boss->GetPositionZ() >= RazorscaleBossHelper::RAZORSCALE_FLYING_Z_THRESHOLD)
    {
        // Check if the bot is outside the designated area
        if (bot->GetDistance2d(RazorscaleBossHelper::RAZORSCALE_ARENA_CENTER_X,
                               RazorscaleBossHelper::RAZORSCALE_ARENA_CENTER_Y) >
            RazorscaleBossHelper::RAZORSCALE_ARENA_RADIUS + 25.0f)
        {
            return true;  // Movement to the center is the top priority for all bots
        }

        if (!PlayerbotAI::IsTank(bot))
            return false;

        Group* group = bot->GetGroup();
        if (!group)
            return false;

        // Check if the boss is already set as the moon marker
        int8 moonIndex = 4;  // Moon marker index
        ObjectGuid currentMoonTarget = group->GetTargetIcon(moonIndex);
        if (currentMoonTarget == boss->GetGUID())
            return false;  // Moon marker is already correctly set, no further action needed

        // Proceed to tank-specific logic
        Unit* mainTankUnit = AI_VALUE(Unit*, "main tank");
        Player* mainTank = mainTankUnit ? mainTankUnit->ToPlayer() : nullptr;

        // If this bot is the main tank, it needs to set the moon marker
        if (mainTankUnit == bot)
            return true;

        // If the main tank is a human, check if this bot is the lowest-indexed bot tank
        if (mainTank && !GET_PLAYERBOT_AI(mainTank))  // Main tank is a human player
        {
            for (int i = 0; i < 3; ++i)  // Only iterate through the first 3 indexes
            {
                if (PlayerbotAI::IsAssistTankOfIndex(bot, i) && GET_PLAYERBOT_AI(bot))  // Valid bot tank
                    return true;  // This bot should assign the marker
            }
        }
    }

    return false;
}

bool RazorscaleIgnoreBossAction::Execute(Event /*event*/)
{
    if (!bot)
        return false;

    Unit* boss = AI_VALUE2(Unit*, "find target", "razorscale");
    if (!boss)
        return false;

    Group* group = bot->GetGroup();
    if (!group)
        return false;

    // Check if the bot is outside the designated area and move inside first
    if (bot->GetDistance2d(RazorscaleBossHelper::RAZORSCALE_ARENA_CENTER_X,
                           RazorscaleBossHelper::RAZORSCALE_ARENA_CENTER_Y) >
        RazorscaleBossHelper::RAZORSCALE_ARENA_RADIUS + 25.0f)
    {
        return MoveInside(ULDUAR_MAP_ID, RazorscaleBossHelper::RAZORSCALE_ARENA_CENTER_X,
                          RazorscaleBossHelper::RAZORSCALE_ARENA_CENTER_Y, bot->GetPositionZ(),
                          RazorscaleBossHelper::RAZORSCALE_ARENA_RADIUS - 10.0f, MovementPriority::MOVEMENT_NORMAL);
    }

    if (!PlayerbotAI::IsTank(bot))
        return false;

    // Check if the boss is already set as the moon marker
    int8 moonIndex = 4;
    ObjectGuid currentMoonTarget = group->GetTargetIcon(moonIndex);
    if (currentMoonTarget == boss->GetGUID())
        return false;  // Moon marker is already correctly set

    // Get the main tank and determine role
    Unit* mainTankUnit = AI_VALUE(Unit*, "main tank");
    Player* mainTank = mainTankUnit ? mainTankUnit->ToPlayer() : nullptr;

    // If the main tank is a human, assign the moon marker using the lowest-indexed bot tank
    if (mainTank && !GET_PLAYERBOT_AI(mainTank))  // Main tank is a real player
    {
        for (int i = 0; i < 3; ++i)  // Only iterate through the first 3 indexes
        {
            if (PlayerbotAI::IsAssistTankOfIndex(bot, i) && GET_PLAYERBOT_AI(bot))  // Bot is a valid tank
            {
                EncounterHelpers::SetBotEncounterIcon(bot, group, moonIndex, boss->GetGUID());
                SetNextMovementDelay(1000);
                break;  // Assign the moon marker and stop
            }
        }
    }
    else if (mainTankUnit == bot)  // If this bot is the main tank
    {
        EncounterHelpers::SetBotEncounterIcon(bot, group, moonIndex, boss->GetGUID());
        SetNextMovementDelay(1000);
    }

    // Tanks move inside the arena
    return MoveInside(ULDUAR_MAP_ID, RazorscaleBossHelper::RAZORSCALE_ARENA_CENTER_X,
                      RazorscaleBossHelper::RAZORSCALE_ARENA_CENTER_Y, bot->GetPositionZ(),
                      RazorscaleBossHelper::RAZORSCALE_ARENA_RADIUS - 10.0f, MovementPriority::MOVEMENT_NORMAL);
}

bool RazorscaleGroundedAction::isUseful()
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "razorscale");
    if (!boss || !boss->IsAlive() || boss->GetPositionZ() > RazorscaleBossHelper::RAZORSCALE_FLYING_Z_THRESHOLD)
        return false;

    if (PlayerbotAI::IsMainTank(bot))
    {
        Group* group = bot->GetGroup();
        if (!group)
            return false;

        // Check if the boss is marked with Moon
        int8 moonIndex = 4;
        ObjectGuid currentMoonTarget = group->GetTargetIcon(moonIndex);

        // Useful only if the boss is currently marked with Moon
        return currentMoonTarget == boss->GetGUID();
    }

    if (PlayerbotAI::IsTank(bot) && !PlayerbotAI::IsMainTank(bot))
    {
        Group* group = bot->GetGroup();
        if (!group)
            return false;

        // Find the main tank
        Player* mainTank = nullptr;
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->GetSource();
            if (member && PlayerbotAI::IsMainTank(member))
            {
                mainTank = member;
                break;
            }
        }

        if (mainTank)
        {
            constexpr float maxDistance = 2.0f;
            float distanceToMainTank = bot->GetDistance2d(mainTank);
            return (distanceToMainTank > maxDistance);
        }
    }

    if (PlayerbotAI::IsMelee(bot))
        return false;

    if (PlayerbotAI::IsRanged(bot))
    {
        constexpr float landingX = 588.0f;
        constexpr float landingY = -166.0f;
        constexpr float landingZ = 391.1f;

        float bossX = boss->GetPositionX();
        float bossY = boss->GetPositionY();
        float bossZ = boss->GetPositionZ();

        bool atInitialLandingPosition =
            (fabs(bossX - landingX) < 2.0f) && (fabs(bossY - landingY) < 2.0f) && (fabs(bossZ - landingZ) < 1.0f);

        constexpr float initialLandingRadius = 14.0f;
        constexpr float normalRadius = 12.0f;

        if (atInitialLandingPosition)
        {
            float adjustedCenterX = RazorscaleBossHelper::RAZORSCALE_ARENA_CENTER_X;
            float adjustedCenterY = RazorscaleBossHelper::RAZORSCALE_ARENA_CENTER_Y - 20.0f;

            float distanceToAdjustedCenter = bot->GetDistance2d(adjustedCenterX, adjustedCenterY);
            return distanceToAdjustedCenter > initialLandingRadius;
        }

        float distanceToCenter = bot->GetDistance2d(RazorscaleBossHelper::RAZORSCALE_ARENA_CENTER_X,
                                                    RazorscaleBossHelper::RAZORSCALE_ARENA_CENTER_Y);
        return distanceToCenter > normalRadius;
    }

    return false;
}

bool RazorscaleGroundedAction::Execute(Event /*event*/)
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "razorscale");
    if (!boss || !boss->IsAlive() || boss->GetPositionZ() > RazorscaleBossHelper::RAZORSCALE_FLYING_Z_THRESHOLD)
        return false;

    Group* group = bot->GetGroup();
    if (!group)
        return false;

    Unit* mainTankUnit = AI_VALUE(Unit*, "main tank");
    Player* mainTank = mainTankUnit ? mainTankUnit->ToPlayer() : nullptr;

    if (mainTank && !GET_PLAYERBOT_AI(mainTank))  // Main tank is a human player
    {
        // Iterate through the first 3 bot tanks to handle the moon marker
        for (int i = 0; i < 3; ++i)
        {
            if (PlayerbotAI::IsAssistTankOfIndex(bot, i) && GET_PLAYERBOT_AI(bot))  // Bot is a valid tank
            {
                int8 moonIndex = 4;
                ObjectGuid currentMoonTarget = group->GetTargetIcon(moonIndex);

                // If the moon marker is set to the boss, reset it
                if (currentMoonTarget == boss->GetGUID())
                {
                    EncounterHelpers::SetBotEncounterIcon(bot, group, moonIndex, ObjectGuid::Empty);
                    SetNextMovementDelay(1000);
                    return true;
                }
            }
        }
    }
    else if (PlayerbotAI::IsMainTank(bot))  // Bot is the main tank
    {
        int8 moonIndex = 4;
        ObjectGuid currentMoonTarget = group->GetTargetIcon(moonIndex);

        // If the moon marker is set to the boss, reset it
        if (currentMoonTarget == boss->GetGUID())
        {
            EncounterHelpers::SetBotEncounterIcon(bot, group, moonIndex, ObjectGuid::Empty);
            SetNextMovementDelay(1000);
            return true;
        }
    }

    if (mainTank && (PlayerbotAI::IsTank(bot) && !PlayerbotAI::IsMainTank(bot)))
    {
        constexpr float followDistance = 2.0f;
        return MoveNear(mainTank, followDistance, MovementPriority::MOVEMENT_COMBAT);
    }

    if (PlayerbotAI::IsRanged(bot))
    {
        constexpr float landingX = 588.0f;
        constexpr float landingY = -166.0f;
        constexpr float landingZ = 391.1f;

        float bossX = boss->GetPositionX();
        float bossY = boss->GetPositionY();
        float bossZ = boss->GetPositionZ();

        bool atInitialLandingPosition =
            (fabs(bossX - landingX) < 2.0f) && (fabs(bossY - landingY) < 2.0f) && (fabs(bossZ - landingZ) < 1.0f);

        if (atInitialLandingPosition)
        {
            // If at the initial landing position, use 12-yard radius with a
            // 20 yard offset on the Y axis so everyone is behind the boss
            return MoveInside(ULDUAR_MAP_ID, RazorscaleBossHelper::RAZORSCALE_ARENA_CENTER_X,
                              RazorscaleBossHelper::RAZORSCALE_ARENA_CENTER_Y - 20.0f, bot->GetPositionZ(),
                              RazorscaleBossHelper::RAZORSCALE_ARENA_RADIUS - 12.0f, MovementPriority::MOVEMENT_COMBAT);
        }

        // Otherwise, move inside a 12-yard radius around the arena center
        return MoveInside(ULDUAR_MAP_ID, RazorscaleBossHelper::RAZORSCALE_ARENA_CENTER_X,
                          RazorscaleBossHelper::RAZORSCALE_ARENA_CENTER_Y, bot->GetPositionZ(), 12.0f,
                          MovementPriority::MOVEMENT_COMBAT);
    }
    return false;
}

bool RazorscaleHarpoonAction::Execute(Event /*event*/)
{
    if (!bot)
        return false;

    RazorscaleBossHelper razorscaleHelper(botAI);

    // Update the boss AI context
    if (!razorscaleHelper.UpdateBossAI())
        return false;

    Unit* boss = razorscaleHelper.GetBoss();
    if (!boss || !boss->IsAlive())
        return false;

    // Retrieve harpoon data from the helper
    std::vector<RazorscaleBossHelper::HarpoonData> const& harpoonData = razorscaleHelper.GetHarpoonData();

    GameObject* closestHarpoon = nullptr;
    float minDistance = std::numeric_limits<float>::max();

    // Find the nearest harpoon that hasn't been fired and is not on cooldown
    for (auto const& harpoon : harpoonData)
    {
        if (razorscaleHelper.IsHarpoonFired(harpoon.chainSpellId))
            continue;

        if (GameObject* harpoonGO = bot->FindNearestGameObject(harpoon.gameObjectEntry, 200.0f))
        {
            if (RazorscaleBossHelper::IsHarpoonReady(harpoonGO))
            {
                float distance = bot->GetDistance2d(harpoonGO);
                if (distance < minDistance)
                {
                    minDistance = distance;
                    closestHarpoon = harpoonGO;
                }
            }
        }
    }

    if (!closestHarpoon)
        return false;

    // Find the nearest ranged DPS (not a healer) to the harpoon
    Player* closestRangedDPS = nullptr;
    minDistance = std::numeric_limits<float>::max();
    GuidVector groupBots = AI_VALUE(GuidVector, "group members");

    for (auto& guid : groupBots)
    {
        Player* member = ObjectAccessor::FindPlayer(guid);
        if (member && member->IsAlive() && PlayerbotAI::IsRanged(member) && PlayerbotAI::IsDps(member) &&
            !PlayerbotAI::IsHeal(member))
        {
            float distance = member->GetDistance2d(closestHarpoon);
            if (distance < minDistance)
            {
                minDistance = distance;
                closestRangedDPS = member;
            }
        }
    }

    // Only proceed if this bot is the closest ranged DPS
    if (closestRangedDPS != bot)
        return false;

    float botDist = bot->GetDistance(closestHarpoon);
    if (botDist > INTERACTION_DISTANCE - 1.0f)
    {
        return MoveTo(bot->GetMapId(), closestHarpoon->GetPositionX(), closestHarpoon->GetPositionY(),
                      closestHarpoon->GetPositionZ());
    }

    SetNextMovementDelay(1000);

    // Interact with the harpoon
    {
        WorldPacket usePacket(CMSG_GAMEOBJ_USE);
        usePacket << closestHarpoon->GetGUID();
        bot->GetSession()->HandleGameObjectUseOpcode(usePacket);
    }

    {
        WorldPacket reportPacket(CMSG_GAMEOBJ_REPORT_USE);
        reportPacket << closestHarpoon->GetGUID();
        bot->GetSession()->HandleGameobjectReportUse(reportPacket);
    }

    RazorscaleBossHelper::SetHarpoonOnCooldown(closestHarpoon);

    return true;
}

bool RazorscaleHarpoonAction::isUseful()
{
    RazorscaleBossHelper razorscaleHelper(botAI);

    // Update the boss AI context to ensure we have the latest info
    if (!razorscaleHelper.UpdateBossAI())
        return false;

    Unit* boss = razorscaleHelper.GetBoss();
    if (!boss || !boss->IsAlive())
        return false;

    std::vector<RazorscaleBossHelper::HarpoonData> const& harpoonData = razorscaleHelper.GetHarpoonData();

    for (auto const& harpoon : harpoonData)
    {
        if (razorscaleHelper.IsHarpoonFired(harpoon.chainSpellId))
            continue;

        if (GameObject* harpoonGO = bot->FindNearestGameObject(harpoon.gameObjectEntry, 200.0f))
        {
            if (RazorscaleBossHelper::IsHarpoonReady(harpoonGO))
            {
                // Check if this bot is a ranged DPS (not a healer)
                if (PlayerbotAI::IsRanged(bot) && PlayerbotAI::IsDps(bot) && !PlayerbotAI::IsHeal(bot))
                    return true;
            }
        }
    }

    return false;
}

bool RazorscaleFuseArmorAction::isUseful()
{
    // If this bot cannot tank at all, no need to do anything
    if (!PlayerbotAI::IsTank(bot))
        return false;

    // If this bot is the main tank AND has Fuse Armor at the threshold, return true immediately
    if (PlayerbotAI::IsMainTank(bot))
    {
        Aura* fuseArmor = bot->GetAura(RazorscaleBossHelper::SPELL_FUSEARMOR);
        if (fuseArmor && fuseArmor->GetStackAmount() >= RazorscaleBossHelper::FUSEARMOR_THRESHOLD)
            return true;
    }

    // Otherwise, check if there's any other main tank with high Fuse Armor
    Group* group = bot->GetGroup();
    if (!group)
        return false;

    for (GroupReference* gref = group->GetFirstMember(); gref; gref = gref->next())
    {
        Player* member = gref->GetSource();
        if (!member)
            continue;

        if (PlayerbotAI::IsMainTank(member) && member != bot)
        {
            Aura* fuseArmor = member->GetAura(RazorscaleBossHelper::SPELL_FUSEARMOR);
            if (fuseArmor && fuseArmor->GetStackAmount() >= RazorscaleBossHelper::FUSEARMOR_THRESHOLD)
            {
                // There is another main tank with high Fuse Armor
                return true;
            }
        }
    }

    return false;
}

bool RazorscaleFuseArmorAction::Execute(Event /*event*/)
{
    // We already know from isUseful() that:
    //  1) This bot can tank, AND
    //  2) There is at least one main tank (possibly this bot) with Fuse Armor >= threshold.

    RazorscaleBossHelper bossHelper(botAI);

    // Attempt to reassign the roles based on health/Fuse Armor debuff
    bossHelper.AssignRolesBasedOnHealth();
    return true;
}

bool IronAssemblyLightningTendrilsAction::isUseful()
{
    IronAssemblyLightningTendrilsTrigger ironAssemblyLightningTendrilsTrigger(botAI);
    return ironAssemblyLightningTendrilsTrigger.IsActive();
}

bool IronAssemblyLightningTendrilsAction::Execute(Event /*event*/)
{
    const float radius = 18.0f + 10.0f;  // 18 yards + 10 yards for safety

    Unit* boss = AI_VALUE2(Unit*, "find target", "stormcaller brundir");
    if (!boss)
        return false;

    float currentDistance = bot->GetDistance2d(boss);

    if (currentDistance < radius)
        return MoveAway(boss, radius - currentDistance);

    return false;
}

bool IronAssemblyOverloadAction::isUseful()
{
    IronAssemblyOverloadTrigger ironAssemblyOverloadTrigger(botAI);
    return ironAssemblyOverloadTrigger.IsActive();
}

bool IronAssemblyOverloadAction::Execute(Event /*event*/)
{
    const float radius = 20.0f + 5.0f;  // 20 yards + 5 yards for safety

    Unit* boss = AI_VALUE2(Unit*, "find target", "stormcaller brundir");
    if (!boss)
        return false;

    float currentDistance = bot->GetDistance2d(boss);

    if (currentDistance < radius)
        return MoveAway(boss, radius - currentDistance);

    return false;
}

bool IronAssemblyRuneOfPowerAction::isUseful()
{
    IronAssemblyRuneOfPowerTrigger ironAssemblyRuneOfPowerTrigger(botAI);
    return ironAssemblyRuneOfPowerTrigger.IsActive();
}

bool IronAssemblyRuneOfPowerAction::Execute(Event /*event*/)
{
    Unit* target = botAI->GetUnit(bot->GetTarget());
    if (!target || !target->IsAlive())
        return false;

    return MoveAway(target, 10.0f, true);
}

bool KologarnMarkDpsTargetAction::isUseful()
{
    KologarnMarkDpsTargetTrigger kologarnMarkDpsTargetTrigger(botAI);
    return kologarnMarkDpsTargetTrigger.IsActive();
}

bool KologarnMarkDpsTargetAction::Execute(Event /*event*/)
{
    Unit* targetToMark = nullptr;
    Unit* additionalTargetToMark = nullptr;
    Unit* targetToCcMark = nullptr;
    int8 skullIndex = 7;  // Skull
    int8 crossIndex = 6;  // Cross
    int8 moonIndex = 4;   // Moon

    Unit* boss = AI_VALUE2(Unit*, "find target", "kologarn");
    if (!boss || !boss->IsAlive())
        return false;

    // Check that there is rubble to mark
    GuidVector targets = AI_VALUE(GuidVector, "possible targets");
    Unit* target = nullptr;
    for (auto i = targets.begin(); i != targets.end(); ++i)
    {
        target = botAI->GetUnit(*i);
        if (!target)
            continue;

        if (target->GetEntry() == NPC_RUBBLE && target->IsAlive())
        {
            targetToMark = target;
            additionalTargetToMark = boss;
        }
    }

    if (!targetToMark)
    {
        Unit* rightArm = AI_VALUE2(Unit*, "find target", "right arm");
        if (rightArm && rightArm->IsAlive())
        {
            targetToMark = rightArm;
            additionalTargetToMark = boss;
        }
    }

    if (!targetToMark)
    {
        Unit* boss = AI_VALUE2(Unit*, "find target", "kologarn");
        if (boss && boss->IsAlive())
            targetToMark = boss;
    }

    if (!targetToMark)
        return false;  // No target to mark

    Unit* leftArm = AI_VALUE2(Unit*, "find target", "left arm");
    if (leftArm && leftArm->IsAlive())
        targetToCcMark = leftArm;

    bool isMainTank = PlayerbotAI::IsMainTank(bot);
    Unit* mainTankUnit = AI_VALUE(Unit*, "main tank");
    Player* mainTank = mainTankUnit ? mainTankUnit->ToPlayer() : nullptr;

    if (mainTank && !GET_PLAYERBOT_AI(mainTank))  // Main tank is a real player
    {
        // Iterate through the first 3 bot tanks to assign the Skull marker
        for (int i = 0; i < 3; ++i)
        {
            if (PlayerbotAI::IsAssistTankOfIndex(bot, i) && GET_PLAYERBOT_AI(bot))  // Bot is a valid tank
            {
                Group* group = bot->GetGroup();
                if (group)
                {
                    EncounterHelpers::SetBotEncounterIcon(bot, group, skullIndex, targetToMark->GetGUID());
                    if (targetToCcMark)
                        EncounterHelpers::SetBotEncounterIcon(bot, group, moonIndex, targetToCcMark->GetGUID());

                    if (additionalTargetToMark)
                        EncounterHelpers::SetBotEncounterIcon(bot, group, crossIndex,
                                                              additionalTargetToMark->GetGUID());

                    return true;
                }
                break;  // Stop after finding the first valid bot tank
            }
        }
    }
    else if (isMainTank && bot->IsAlive())  // Bot is the main tank
    {
        Group* group = bot->GetGroup();
        if (group)
        {
            EncounterHelpers::SetBotEncounterIcon(bot, group, skullIndex, targetToMark->GetGUID());
            if (targetToCcMark)
                EncounterHelpers::SetBotEncounterIcon(bot, group, moonIndex, targetToCcMark->GetGUID());

            if (additionalTargetToMark)
                EncounterHelpers::SetBotEncounterIcon(bot, group, crossIndex, additionalTargetToMark->GetGUID());

            return true;
        }
    }
    else
    {
        for (int i = 0; i < 3; ++i)
        {
            if (PlayerbotAI::IsAssistTankOfIndex(bot, i) && GET_PLAYERBOT_AI(bot) &&
                bot->IsAlive())  // Bot is a valid tank
            {
                Group* group = bot->GetGroup();
                if (group)
                {
                    EncounterHelpers::SetBotEncounterIcon(bot, group, skullIndex, targetToMark->GetGUID());
                    if (targetToCcMark)
                        EncounterHelpers::SetBotEncounterIcon(bot, group, moonIndex, targetToCcMark->GetGUID());

                    if (additionalTargetToMark)
                        EncounterHelpers::SetBotEncounterIcon(bot, group, crossIndex,
                                                              additionalTargetToMark->GetGUID());

                    return true;
                }
                break;  // Stop after finding the first valid bot tank
            }
        }
    }

    return false;
}

bool KologarnFallFromFloorAction::Execute(Event /*event*/)
{
    if (bot->GetMapId() != 603 || bot->IsFalling() || !KologarnFallFromFloorTrigger(botAI).IsActive())
        return false;
    Position const& goal = ULDUAR_KOLOGARN_RESTORE_POSITION;
    auto path =
        PlayerbotPve::ObservePveGroundPath(*bot, {goal.GetPositionX(), goal.GetPositionY(), goal.GetPositionZ()});
    return path && MoveTo(603, goal.GetPositionX(), goal.GetPositionY(), goal.GetPositionZ(), false, false, false, true,
                          MovementPriority::MOVEMENT_COMBAT);
}

bool KologarnFallFromFloorAction::isUseful()
{
    KologarnFallFromFloorTrigger kologarnFallFromFloorTrigger(botAI);
    return kologarnFallFromFloorTrigger.IsActive();
}

bool KologarnRubbleSlowdownAction::Execute(Event /*event*/)
{
    Group* group = bot->GetGroup();
    if (!group)
        return false;

    int8 skullIndex = 7;
    ObjectGuid currentSkullTarget = group->GetTargetIcon(skullIndex);
    Unit* currentSkullUnit = botAI->GetUnit(currentSkullTarget);
    if (!currentSkullUnit || !currentSkullUnit->IsAlive() || currentSkullUnit->GetEntry() != NPC_RUBBLE)
        return false;

    return botAI->CastSpell("frost trap", currentSkullUnit);
}

bool KologarnEyebeamAction::Execute(Event /*event*/)
{
    if (!isUseful() || bot->IsFalling() || bot->HasUnitState(UNIT_STATE_NOT_MOVE))
        return false;
    std::list<Creature*> eyes;
    bot->GetCreatureListWithEntryInGrid(eyes, std::vector<uint32>{33632, 33802}, 32.0f);
    eyes.remove_if([&](Creature* eye) { return !eye || !eye->IsAlive() || !eye->InSamePhase(bot); });
    if (eyes.empty() || eyes.size() > 8)
        return false;
    auto first = ULDUAR_KOLOGARN_EYEBEAM_LEFT_POSITION;
    auto second = ULDUAR_KOLOGARN_EYEBEAM_RIGHT_POSITION;
    if (bot->GetExactDist(first) > bot->GetExactDist(second))
        std::swap(first, second);
    for (auto const& goal : {first, second})
    {
        auto path =
            PlayerbotPve::ObservePveGroundPath(*bot, {goal.GetPositionX(), goal.GetPositionY(), goal.GetPositionZ()});
        if (!path || path->Length < 2)
            continue;
        bool clear = true;
        for (auto* eye : eyes)
        {
            if (eye->GetExactDist2d(&goal) < 8)
                clear = false;
            auto floor = std::min(5.0f, bot->GetExactDist2d(eye));
            auto previous = path->Start;
            for (auto const& point : path->Points)
            {
                float dx = point[0] - previous[0], dy = point[1] - previous[1];
                float squared = dx * dx + dy * dy;
                float t = squared > 0 ? std::clamp(((eye->GetPositionX() - previous[0]) * dx +
                                                    (eye->GetPositionY() - previous[1]) * dy) /
                                                       squared,
                                                   0.0f, 1.0f)
                                      : 0;
                if (eye->GetExactDist2d(previous[0] + t * dx, previous[1] + t * dy) + 0.1f < floor)
                    clear = false;
                previous = point;
            }
        }
        if (clear)
            return MoveTo(603, goal.GetPositionX(), goal.GetPositionY(), goal.GetPositionZ(), false, false, false, true,
                          MovementPriority::MOVEMENT_FORCED);
    }
    return false;
}

bool KologarnEyebeamAction::isUseful()
{
    KologarnEyebeamTrigger kologarnEyebeamTrigger(botAI);
    if (!kologarnEyebeamTrigger.IsActive())
        return false;

    return botAI->HasCheat(BotCheatMask::raid);
}

bool KologarnRtiTargetAction::isUseful()
{
    KologarnRtiTargetTrigger kologarnRtiTargetTrigger(botAI);
    return kologarnRtiTargetTrigger.IsActive();
}

bool KologarnRtiTargetAction::Execute(Event /*event*/)
{
    if (PlayerbotAI::IsMainTank(bot) || PlayerbotAI::IsAssistTankOfIndex(bot, 0))
    {
        context->GetValue<std::string>("rti")->Set("cross");
        return true;
    }

    context->GetValue<std::string>("rti")->Set("skull");
    return true;
}

bool KologarnCrunchArmorAction::isUseful() { return KologarnCrunchArmorTrigger(botAI).IsActive(); }

bool KologarnCrunchArmorAction::Execute(Event /*event*/)
{
    return UlduarTankHandoff(botAI, AI_VALUE2(Unit*, "find target", "kologarn"), 32930, true);
}

bool AuriayaFallFromFloorAction::Execute(Event /*event*/)
{
    if (bot->GetMapId() != 603 || bot->IsFalling() || !AuriayaFallFromFloorTrigger(botAI).IsActive())
        return false;
    Player* guide = botAI->GetMaster();
    if (!guide || !guide->IsAlive() || guide->FindMap() != bot->FindMap() || !guide->InSamePhase(bot) ||
        guide->GetPositionZ() < ULDUAR_AURIAYA_AXIS_Z_PATHING_ISSUE_DETECT)
        return false;
    Position const& goal = *guide;
    auto path =
        PlayerbotPve::ObservePveGroundPath(*bot, {goal.GetPositionX(), goal.GetPositionY(), goal.GetPositionZ()});
    return path && MoveTo(603, goal.GetPositionX(), goal.GetPositionY(), goal.GetPositionZ(), false, false, false, true,
                          MovementPriority::MOVEMENT_COMBAT);
}

bool AuriayaFallFromFloorAction::isUseful()
{
    AuriayaFallFromFloorTrigger auriayaFallFromFloorTrigger(botAI);
    return auriayaFallFromFloorTrigger.IsActive();
}

namespace
{
using HodirPoint = std::array<float, 3>;

bool ClearHodirPath(Player& player, PlayerbotPve::PveGroundPathObservation const& path)
{
    // npc_ulduar_icicle: second-stage falls 62457/65370 hit for 4/7 yards.
    // 33174 is the actual post-impact snowdrift, never the incoming 33173.
    for (uint32 id : {33169u, 33173u})
    {
        std::list<Creature*> icicles;
        player.GetCreatureListWithEntryInGrid(icicles, id, path.Length + 12);
        for (auto* ice : icicles)
        {
            if (!ice->IsAlive() || !ice->InSamePhase(&player) || ice->GetDisplayId() == 11686)
                continue;
            // The packed icicle remains visible briefly after impact.
            // A live drift at the same spot proves its fall already resolved.
            if (id == 33173)
                if (auto* drift = ice->FindNearestCreature(NPC_SNOWPACKED_ICICLE, 1);
                    drift && drift->HasAura(65705) && drift->GetExactDist(ice) < 1)
                    continue;
            auto prev = path.Start;
            for (auto const& next : path.Points)
            {
                if (prev[0] == next[0] && prev[1] == next[1])
                    continue;
                if (!UldTank::SafeFromIce(prev[0] - ice->GetPositionX(), prev[1] - ice->GetPositionY(),
                                          next[0] - prev[0], next[1] - prev[1], id == 33169 ? 5.0f : 8.0f))
                    return false;
                prev = next;
            }
        }
    }
    return true;
}
}  // namespace

bool HodirMoveSnowpackedIcicleAction::isUseful() { return HodirNearSnowpackedIcicleTrigger(botAI).IsActive(); }

bool HodirMoveSnowpackedIcicleAction::Execute(Event /*event*/)
{
    if (!isUseful())
        return false;
    auto* boss = bot->GetInstanceScript()->GetCreature(7);
    auto* cast = boss ? boss->FindCurrentSpellBySpellId(SPELL_FLASH_FREEZE) : nullptr;
    if (!cast)
        return false;
    int left = cast->GetCastTimeRemaining();
    std::list<Creature*> shelters;
    bot->GetCreatureListWithEntryInGrid(shelters, NPC_SNOWPACKED_ICICLE, 80);
    std::optional<HodirPoint> chosen;
    float best = 100;
    for (auto* drift : shelters)
    {
        if (!drift->IsAlive() || !drift->InSamePhase(bot))
            continue;
        auto* source = drift->GetAura(65705);
        if (!source)
            continue;
        auto distance = bot->GetExactDist(drift);
        if (distance <= 7 && bot->HasAura(62464) &&
            UldTank::ReachShelter(0, bot->GetSpeed(MOVE_RUN), left, source->GetDuration(), true))
        {
            if (bot->isMoving())
                bot->StopMoving();
            // Preserve a last pulse at the cast boundary, allow normal healing beforehand.
            return left <= 1000;
        }
        if (distance <= 1)
            continue;
        // Approach the inner safe area instead of insisting on the exact
        // centre. 65705 is registered by creature_template_addon for 33174.
        float angle = drift->GetAngle(bot);
        float offset = distance > 7 ? 5.0f : 0;
        HodirPoint goal{drift->GetPositionX() + offset * std::cos(angle),
                        drift->GetPositionY() + offset * std::sin(angle), drift->GetPositionZ()};
        auto path = PlayerbotPve::ObservePveGroundPath(*bot, goal);
        if (!path || path->Length >= best || !ClearHodirPath(*bot, *path) ||
            !UldTank::ReachShelter(path->Length, bot->GetSpeed(MOVE_RUN), left, source->GetDuration(), false))
            continue;
        best = path->Length;
        chosen = goal;
    }
    return chosen && MoveTo(603, (*chosen)[0], (*chosen)[1], (*chosen)[2], false, false, false, true,
                            MovementPriority::MOVEMENT_FORCED);
}

bool HodirBitingColdJumpAction::Execute(Event /*event*/)
{
    if (!isUseful() || bot->isMoving() || bot->HasUnitState(UNIT_STATE_NOT_MOVE) || bot->IsNonMeleeSpellCast(false))
        return false;
    auto* boss = bot->GetInstanceScript()->GetCreature(7);
    auto* cold = bot->GetAuraEffect(SPELL_BITING_COLD_PLAYER_AURA, EFFECT_0, bot->GetGUID());
    if (!boss || !cold)
        return false;
    bool melee = PlayerbotAI::IsTank(bot) || PlayerbotAI::IsMelee(bot);
    float speed = bot->GetSpeed(melee ? MOVE_RUN_BACK : (bot->IsWalking() ? MOVE_WALK : MOVE_RUN));
    float distance = UldTank::ColdDistance(speed, cold->GetPeriodicTimer(), cold->GetAmplitude());
    if (!distance)
        return false;

    // A chord keeps melee inside native reach. Backpedal uses the actual
    // PointMovementGenerator speed; no walk flag, aura or spline speed edits.
    float radius = boss->GetExactDist2d(bot);
    float limit = melee ? boss->GetMeleeRange(bot) - 0.25f : 35.0f;
    float desired = melee ? limit : std::clamp(radius, 12.0f, limit);
    if (radius < 1 || distance >= radius + desired || distance < std::abs(radius - desired))
        return false;
    float cosine = (radius * radius + desired * desired - distance * distance) / (2 * radius * desired);
    float arc = std::acos(std::clamp(cosine, -1.0f, 1.0f));
    if (melee && arc > 1.65f)
        return false;
    for (float sign : {1.0f, -1.0f})
    {
        float angle = boss->GetAngle(bot) + sign * arc;
        float x = boss->GetPositionX() + desired * std::cos(angle);
        float y = boss->GetPositionY() + desired * std::sin(angle);
        float z = bot->GetMap()->GetHeight(bot->GetPhaseMask(), x, y, bot->GetPositionZ() + 3, true, 6);
        auto path = PlayerbotPve::ObservePveGroundPath(*bot, {x, y, z});
        if (!path || path->Length < distance - 0.1f || path->Length > distance + 1 || !ClearHodirPath(*bot, *path))
            continue;
        return MoveTo(603, x, y, z, false, false, false, true, MovementPriority::MOVEMENT_COMBAT, false, melee);
    }
    return false;
}

bool HodirBitingColdJumpAction::isUseful() { return HodirBitingColdTrigger(botAI).IsActive(); }

bool FreyaMoveAwayNatureBombAction::isUseful()
{
    // Check boss and it is alive
    Unit* boss = AI_VALUE2(Unit*, "find target", "freya");
    if (!boss || !boss->IsAlive())
    {
        return false;
    }

    // Find the nearest Nature Bomb
    GameObject* target = bot->FindNearestGameObject(GOBJECT_NATURE_BOMB, 12.0f);
    if (!target)
        return false;

    return true;
}

bool FreyaMoveAwayNatureBombAction::Execute(Event /*event*/)
{
    GameObject* target = bot->FindNearestGameObject(GOBJECT_NATURE_BOMB, 12.0f);
    if (!target)
        return false;

    return FleePosition(target->GetPosition(), 13.0f);
}

bool FreyaMarkDpsTargetAction::isUseful()
{
    FreyaMarkDpsTargetTrigger freyaMarkDpsTargetTrigger(botAI);
    return freyaMarkDpsTargetTrigger.IsActive();
}

bool FreyaMarkDpsTargetAction::Execute(Event /*event*/)
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "freya");
    if (!boss || !boss->IsAlive())
        return false;

    Unit* targetToMark = nullptr;

    // Check which adds is up
    Unit* eonarsGift = nullptr;
    Unit* ancientConservator = nullptr;
    Unit* snaplasher = nullptr;
    Unit* ancientWaterSpirit = nullptr;
    Unit* stormLasher = nullptr;
    Unit* firstDetonatingLasher = nullptr;

    GuidVector targets = AI_VALUE(GuidVector, "possible targets");
    Unit* target = nullptr;
    for (auto i = targets.begin(); i != targets.end(); ++i)
    {
        target = botAI->GetUnit(*i);
        if (!target || !target->IsAlive())
            continue;

        if (target->GetEntry() == NPC_EONARS_GIFT)
            eonarsGift = target;
        else if (target->GetEntry() == NPC_ANCIENT_CONSERVATOR)
            ancientConservator = target;
        else if (target->GetEntry() == NPC_SNAPLASHER)
            snaplasher = target;
        else if (target->GetEntry() == NPC_ANCIENT_WATER_SPIRIT)
            ancientWaterSpirit = target;
        else if (target->GetEntry() == NPC_STORM_LASHER)
            stormLasher = target;
        else if (target->GetEntry() == NPC_DETONATING_LASHER && !firstDetonatingLasher)
            firstDetonatingLasher = target;
    }

    // Check that eonars gift is need to be mark
    if (eonarsGift)
        targetToMark = eonarsGift;

    // Check that ancient conservator is need to be mark
    if (ancientConservator && !targetToMark)
        targetToMark = ancientConservator;

    // Check that trio of adds is need to be mark
    if ((snaplasher || ancientWaterSpirit || stormLasher) && !targetToMark)
    {
        Unit* highestHealthUnit = nullptr;
        uint32 highestHealth = 0;

        if (snaplasher && snaplasher->GetHealth() > highestHealth)
        {
            highestHealth = snaplasher->GetHealth();
            highestHealthUnit = snaplasher;
        }
        if (ancientWaterSpirit && ancientWaterSpirit->GetHealth() > highestHealth)
        {
            highestHealth = ancientWaterSpirit->GetHealth();
            highestHealthUnit = ancientWaterSpirit;
        }
        if (stormLasher && stormLasher->GetHealth() > highestHealth)
        {
            highestHealthUnit = stormLasher;
        }

        // If the highest health unit is not already marked, mark it
        if (highestHealthUnit)
        {
            targetToMark = highestHealthUnit;
        }
    }

    // Check that detonating lasher is need to be mark
    if (firstDetonatingLasher && !targetToMark)
        targetToMark = firstDetonatingLasher;

    if (!targetToMark)
        return false;  // No target to mark

    bool isMainTank = PlayerbotAI::IsMainTank(bot);
    Unit* mainTankUnit = AI_VALUE(Unit*, "main tank");
    Player* mainTank = mainTankUnit ? mainTankUnit->ToPlayer() : nullptr;
    int8 squareIndex = 5;  // Square
    int8 skullIndex = 7;   // Skull

    if (mainTank && !GET_PLAYERBOT_AI(mainTank))  // Main tank is a real player
    {
        // Iterate through the first 3 bot tanks to assign the Skull marker
        for (int i = 0; i < 3; ++i)
        {
            if (PlayerbotAI::IsAssistTankOfIndex(bot, i) && GET_PLAYERBOT_AI(bot))  // Bot is a valid tank
            {
                Group* group = bot->GetGroup();
                if (group)
                {
                    ObjectGuid currentSkullTarget = group->GetTargetIcon(skullIndex);

                    if (!currentSkullTarget || (targetToMark->GetGUID() != currentSkullTarget))
                    {
                        EncounterHelpers::SetBotEncounterIcon(bot, group, skullIndex, targetToMark->GetGUID());
                        EncounterHelpers::SetBotEncounterIcon(bot, group, squareIndex, boss->GetGUID());
                        return true;
                    }
                }
                break;
            }
        }
    }
    else if (isMainTank)  // Bot is the main tank
    {
        Group* group = bot->GetGroup();
        if (group)
        {
            ObjectGuid currentSkullTarget = group->GetTargetIcon(skullIndex);

            if (!currentSkullTarget || (targetToMark->GetGUID() != currentSkullTarget))
            {
                EncounterHelpers::SetBotEncounterIcon(bot, group, skullIndex, targetToMark->GetGUID());
                EncounterHelpers::SetBotEncounterIcon(bot, group, squareIndex, boss->GetGUID());
                botAI->GetAiObjectContext()->GetValue<std::string>("rti")->Set("square");
                return true;
            }
        }
    }

    return false;
}

bool FreyaMoveToHealingSporeAction::isUseful()
{
    FreyaMoveToHealingSporeTrigger freyaMoveToHealingSporeTrigger(botAI);
    return freyaMoveToHealingSporeTrigger.IsActive();
}

bool FreyaMoveToHealingSporeAction::Execute(Event /*event*/)
{
    GuidVector targets = AI_VALUE(GuidVector, "nearest npcs");
    Creature* nearestSpore = nullptr;
    float nearestDistance = std::numeric_limits<float>::max();

    for (auto guid : targets)
    {
        Unit* unit = botAI->GetUnit(guid);
        if (!unit)
            continue;

        // Check if this unit is a healthy spore and alive
        if (unit->GetEntry() != NPC_HEALTHY_SPORE || !unit->IsAlive())
            continue;

        float distance = bot->GetDistance2d(unit);
        if (distance < nearestDistance)
        {
            nearestDistance = distance;
            nearestSpore = static_cast<Creature*>(unit);
        }
    }

    if (!nearestSpore)
        return false;

    return MoveTo(nearestSpore->GetMapId(), nearestSpore->GetPositionX(), nearestSpore->GetPositionY(),
                  nearestSpore->GetPositionZ(), false, false, false, true, MovementPriority::MOVEMENT_COMBAT);
}

bool ThorimUnbalancingStrikeAction::isUseful() { return ThorimUnbalancingStrikeTrigger(botAI).IsActive(); }

bool ThorimUnbalancingStrikeAction::Execute(Event /*event*/)
{
    return UlduarTankHandoff(botAI, AI_VALUE2(Unit*, "find target", "thorim"), 32865, true);
}

bool ThorimMarkDpsTargetAction::isUseful()
{
    ThorimMarkDpsTargetTrigger thorimMarkDpsTargetTrigger(botAI);
    return thorimMarkDpsTargetTrigger.IsActive();
}

bool ThorimMarkDpsTargetAction::Execute(Event /*event*/)
{
    Unit* targetToMark = nullptr;

    Group* group = bot->GetGroup();
    if (!group)
        return false;

    ObjectGuid currentMoonTarget = group->GetTargetIcon(RtiTargetValue::moonIndex);
    Unit* currentMoonUnit = botAI->GetUnit(currentMoonTarget);
    Unit* boss = AI_VALUE2(Unit*, "find target", "thorim");
    if (!currentMoonUnit && boss && boss->IsAlive() && boss->GetPositionZ() > ULDUAR_THORIM_AXIS_Z_FLOOR_THRESHOLD)
    {
        EncounterHelpers::SetBotEncounterIcon(bot, group, RtiTargetValue::moonIndex, boss->GetGUID());
    }

    if (currentMoonUnit && boss && currentMoonUnit->GetEntry() == boss->GetEntry() &&
        boss->GetPositionZ() < ULDUAR_THORIM_AXIS_Z_FLOOR_THRESHOLD)
    {
        EncounterHelpers::SetBotEncounterIcon(bot, group, RtiTargetValue::skullIndex, boss->GetGUID());
        return true;
    }

    if (PlayerbotAI::IsMainTank(bot))
    {
        ObjectGuid currentSkullTarget = group->GetTargetIcon(RtiTargetValue::skullIndex);
        Unit* currentSkullUnit = botAI->GetUnit(currentSkullTarget);
        if (currentSkullUnit && !currentSkullUnit->IsAlive())
        {
            currentSkullUnit = nullptr;
        }

        Unit* acolyte = AI_VALUE2(Unit*, "find target", "dark rune acolyte");
        Unit* evoker = AI_VALUE2(Unit*, "find target", "dark rune evoker");

        if (acolyte && acolyte->IsAlive() && bot->GetDistance(acolyte) < 50.0f &&
            (!currentSkullUnit || currentSkullUnit->GetEntry() != acolyte->GetEntry()))
            targetToMark = acolyte;
        else if (evoker && evoker->IsAlive() && bot->GetDistance(evoker) < 50.0f &&
                 (!currentSkullUnit || currentSkullUnit->GetEntry() != evoker->GetEntry()))
            targetToMark = evoker;
        else
            return false;
    }
    else if (PlayerbotAI::IsAssistTankOfIndex(bot, 0))
    {
        ObjectGuid currentCrossTarget = group->GetTargetIcon(RtiTargetValue::crossIndex);
        Unit* currentCrossUnit = botAI->GetUnit(currentCrossTarget);
        if (currentCrossUnit && !currentCrossUnit->IsAlive())
        {
            currentCrossUnit = nullptr;
        }

        Unit* acolyte = AI_VALUE2(Unit*, "find target", "dark rune acolyte");
        Unit* runicColossus = AI_VALUE2(Unit*, "find target", "runic colossus");
        Unit* ancientRuneGiant = AI_VALUE2(Unit*, "find target", "ancient rune giant");
        Unit* ironHonorGuard = AI_VALUE2(Unit*, "find target", "iron ring guard");
        Unit* ironRingGuard = AI_VALUE2(Unit*, "find target", "iron honor guard");

        if (acolyte && acolyte->IsAlive() && (!currentCrossUnit || currentCrossUnit->GetEntry() != acolyte->GetEntry()))
            targetToMark = acolyte;
        else if (runicColossus && runicColossus->IsAlive() &&
                 (!currentCrossUnit || currentCrossUnit->GetEntry() != runicColossus->GetEntry()))
            targetToMark = runicColossus;
        else if (ancientRuneGiant && ancientRuneGiant->IsAlive() &&
                 (!currentCrossUnit || currentCrossUnit->GetEntry() != ancientRuneGiant->GetEntry()))
            targetToMark = ancientRuneGiant;
        else if (ironHonorGuard && ironHonorGuard->IsAlive() &&
                 (!currentCrossUnit || currentCrossUnit->GetEntry() != ironHonorGuard->GetEntry()))
            targetToMark = ironHonorGuard;
        else if (ironRingGuard && ironRingGuard->IsAlive() &&
                 (!currentCrossUnit || currentCrossUnit->GetEntry() != ironRingGuard->GetEntry()))
            targetToMark = ironRingGuard;
        else
            return false;
    }

    if (!targetToMark)
        return false;  // No target to mark

    if (PlayerbotAI::IsMainTank(bot))
    {
        EncounterHelpers::SetBotEncounterIcon(bot, group, RtiTargetValue::skullIndex, targetToMark->GetGUID());
        return true;
    }

    if (PlayerbotAI::IsAssistTankOfIndex(bot, 0))
    {
        EncounterHelpers::SetBotEncounterIcon(bot, group, RtiTargetValue::crossIndex, targetToMark->GetGUID());
        return true;
    }

    return false;
}

bool ThorimArenaPositioningAction::isUseful()
{
    ThorimArenaPositioningTrigger thorimArenaPositioningTrigger(botAI);
    return thorimArenaPositioningTrigger.IsActive();
}

bool ThorimArenaPositioningAction::Execute(Event /*event*/)
{
    FollowMasterStrategy followMasterStrategy(botAI);

    MoveTo(bot->GetMapId(), ULDUAR_THORIM_NEAR_ARENA_CENTER.GetPositionX(),
           ULDUAR_THORIM_NEAR_ARENA_CENTER.GetPositionY(), ULDUAR_THORIM_NEAR_ARENA_CENTER.GetPositionZ(), false, false,
           false, true, MovementPriority::MOVEMENT_COMBAT, true);

    if (botAI->HasStrategy(followMasterStrategy.getName(), BotState::BOT_STATE_NON_COMBAT))
    {
        botAI->ChangeStrategy(REMOVE_STRATEGY_CHAR + followMasterStrategy.getName(), BotState::BOT_STATE_NON_COMBAT);
    }

    return true;
}

bool ThorimGauntletPositioningAction::isUseful()
{
    ThorimGauntletPositioningTrigger thorimGauntletPositioningTrigger(botAI);
    return thorimGauntletPositioningTrigger.IsActive();
}

bool ThorimGauntletPositioningAction::Execute(Event /*event*/)
{
    FollowMasterStrategy followMasterStrategy(botAI);

    Unit* master = botAI->GetMaster();

    std::string const rti = AI_VALUE(std::string, "rti");
    if (rti != "cross")
    {
        botAI->GetAiObjectContext()->GetValue<std::string>("rti")->Set("cross");
    }

    if (master->GetDistance(ULDUAR_THORIM_NEAR_ENTRANCE_POSITION) < 10.0f && (bot->GetDistance2d(master) > 5.0f))
    {
        if (MoveTo(bot->GetMapId(), master->GetPositionX(), master->GetPositionY(), master->GetPositionZ(), false,
                   false, false, true, MovementPriority::MOVEMENT_NORMAL, true))
        {
            if (!botAI->HasStrategy(followMasterStrategy.getName(), BotState::BOT_STATE_NON_COMBAT))
            {
                botAI->ChangeStrategy(ADD_STRATEGY_CHAR + followMasterStrategy.getName(),
                                      BotState::BOT_STATE_NON_COMBAT);
            }

            return true;
        }
    }

    if (master->GetDistance(ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_6_YARDS_1) < 6.0f ||
        master->GetDistance(ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_6_YARDS_2) < 6.0f ||
        master->GetDistance(ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_5_YARDS_1) < 5.0f ||
        master->GetDistance(ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_10_YARDS_1) < 10.0f ||
        master->GetDistance(ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_10_YARDS_2) < 10.0f ||
        master->GetDistance(ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_10_YARDS_3) < 10.0f)
    {
        float distance1 = master->GetDistance(ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_6_YARDS_1);
        float distance2 = master->GetDistance(ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_6_YARDS_2);
        float distance3 = master->GetDistance(ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_5_YARDS_1);
        float distance4 = master->GetDistance(ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_10_YARDS_1);
        float distance5 = master->GetDistance(ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_10_YARDS_2);
        float distance6 = master->GetDistance(ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_10_YARDS_3);

        float smallestDistance = std::min({distance1, distance2, distance3, distance4, distance5, distance6});

        Position targetPosition;

        if (smallestDistance == distance1)
        {
            return MoveTo(bot->GetMapId(), ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_6_YARDS_1.GetPositionX(),
                          ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_6_YARDS_1.GetPositionY(),
                          ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_6_YARDS_1.GetPositionZ(), false, false, false, true,
                          MovementPriority::MOVEMENT_NORMAL, true);
        }
        else if (smallestDistance == distance2)
        {
            return MoveTo(bot->GetMapId(), ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_6_YARDS_2.GetPositionX(),
                          ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_6_YARDS_2.GetPositionY(),
                          ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_6_YARDS_2.GetPositionZ(), false, false, false, true,
                          MovementPriority::MOVEMENT_COMBAT);
        }
        else if (smallestDistance == distance3)
        {
            return MoveTo(bot->GetMapId(), ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_5_YARDS_1.GetPositionX(),
                          ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_5_YARDS_1.GetPositionY(),
                          ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_5_YARDS_1.GetPositionZ(), false, false, false, true,
                          MovementPriority::MOVEMENT_NORMAL, true);
        }
        else if (smallestDistance == distance4)
        {
            return MoveTo(bot->GetMapId(), ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_10_YARDS_1.GetPositionX(),
                          ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_10_YARDS_1.GetPositionY(),
                          ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_10_YARDS_1.GetPositionZ(), false, false, false, true,
                          MovementPriority::MOVEMENT_NORMAL, true);
        }
        else if (smallestDistance == distance5)
        {
            return MoveTo(bot->GetMapId(), ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_10_YARDS_2.GetPositionX(),
                          ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_10_YARDS_2.GetPositionY(),
                          ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_10_YARDS_2.GetPositionZ(), false, false, false, true,
                          MovementPriority::MOVEMENT_NORMAL, true);
        }
        else if (smallestDistance == distance6)
        {
            return MoveTo(bot->GetMapId(), ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_10_YARDS_3.GetPositionX(),
                          ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_10_YARDS_3.GetPositionY(),
                          ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_10_YARDS_3.GetPositionZ(), false, false, false, true,
                          MovementPriority::MOVEMENT_NORMAL, true);
        }
        else
            return false;
    }

    if (master->GetDistance(ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_6_YARDS_1) < 6.0f ||
        master->GetDistance(ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_6_YARDS_2) < 6.0f ||
        master->GetDistance(ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_5_YARDS_1) < 5.0f ||
        master->GetDistance(ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_10_YARDS_1) < 10.0f ||
        master->GetDistance(ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_10_YARDS_2) < 10.0f ||
        master->GetDistance(ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_10_YARDS_3) < 10.0f)
    {
        float distance1 = master->GetDistance(ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_6_YARDS_1);
        float distance2 = master->GetDistance(ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_6_YARDS_2);
        float distance3 = master->GetDistance(ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_5_YARDS_1);
        float distance4 = master->GetDistance(ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_10_YARDS_1);
        float distance5 = master->GetDistance(ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_10_YARDS_2);
        float distance6 = master->GetDistance(ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_10_YARDS_3);

        float smallestDistance = std::min({distance1, distance2, distance3, distance4, distance5, distance6});

        Position targetPosition;

        if (smallestDistance == distance1)
        {
            return MoveTo(bot->GetMapId(), ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_6_YARDS_1.GetPositionX(),
                          ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_6_YARDS_1.GetPositionY(),
                          ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_6_YARDS_1.GetPositionZ(), false, false, false, true,
                          MovementPriority::MOVEMENT_NORMAL, true);
        }
        else if (smallestDistance == distance2)
        {
            return MoveTo(bot->GetMapId(), ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_6_YARDS_2.GetPositionX(),
                          ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_6_YARDS_2.GetPositionY(),
                          ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_6_YARDS_2.GetPositionZ(), false, false, false, true,
                          MovementPriority::MOVEMENT_COMBAT);
        }
        else if (smallestDistance == distance3)
        {
            return MoveTo(bot->GetMapId(), ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_5_YARDS_1.GetPositionX(),
                          ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_5_YARDS_1.GetPositionY(),
                          ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_5_YARDS_1.GetPositionZ(), false, false, false, true,
                          MovementPriority::MOVEMENT_NORMAL, true);
        }
        else if (smallestDistance == distance4)
        {
            return MoveTo(bot->GetMapId(), ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_10_YARDS_1.GetPositionX(),
                          ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_10_YARDS_1.GetPositionY(),
                          ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_10_YARDS_1.GetPositionZ(), false, false, false, true,
                          MovementPriority::MOVEMENT_NORMAL, true);
        }
        else if (smallestDistance == distance5)
        {
            return MoveTo(bot->GetMapId(), ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_10_YARDS_2.GetPositionX(),
                          ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_10_YARDS_2.GetPositionY(),
                          ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_10_YARDS_2.GetPositionZ(), false, false, false, true,
                          MovementPriority::MOVEMENT_NORMAL, true);
        }
        else if (smallestDistance == distance6)
        {
            return MoveTo(bot->GetMapId(), ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_10_YARDS_3.GetPositionX(),
                          ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_10_YARDS_3.GetPositionY(),
                          ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_10_YARDS_3.GetPositionZ(), false, false, false, true,
                          MovementPriority::MOVEMENT_NORMAL, true);
        }
        else
            return false;
    }

    Unit* boss = AI_VALUE2(Unit*, "find target", "thorim");
    if (boss && boss->IsAlive() && bot->GetPositionZ() > ULDUAR_THORIM_AXIS_Z_FLOOR_THRESHOLD &&
        boss->GetPositionZ() < ULDUAR_THORIM_AXIS_Z_FLOOR_THRESHOLD)
    {
        MoveTo(bot->GetMapId(), ULDUAR_THORIM_JUMP_START_POINT.GetPositionX(),
               ULDUAR_THORIM_JUMP_START_POINT.GetPositionY(), ULDUAR_THORIM_JUMP_START_POINT.GetPositionZ(), false,
               false, false, true, MovementPriority::MOVEMENT_NORMAL, true);

        if (bot->GetDistance(ULDUAR_THORIM_JUMP_START_POINT) > 0.5f)
            return false;

        JumpTo(bot->GetMapId(), ULDUAR_THORIM_JUMP_END_POINT.GetPositionX(),
               ULDUAR_THORIM_JUMP_END_POINT.GetPositionY(), ULDUAR_THORIM_JUMP_END_POINT.GetPositionZ(),
               MovementPriority::MOVEMENT_COMBAT);
    }

    return false;
}

bool ThorimFallFromFloorAction::Execute(Event /*event*/)
{
    if (bot->GetMapId() != 603 || bot->IsFalling() || !ThorimFallFromFloorTrigger(botAI).IsActive())
        return false;
    Position const& goal = ULDUAR_THORIM_NEAR_ARENA_CENTER;
    auto path =
        PlayerbotPve::ObservePveGroundPath(*bot, {goal.GetPositionX(), goal.GetPositionY(), goal.GetPositionZ()});
    return path && MoveTo(603, goal.GetPositionX(), goal.GetPositionY(), goal.GetPositionZ(), false, false, false, true,
                          MovementPriority::MOVEMENT_COMBAT);
}

bool ThorimFallFromFloorAction::isUseful()
{
    ThorimFallFromFloorTrigger thorimFallFromFloorTrigger(botAI);
    return thorimFallFromFloorTrigger.IsActive();
}

bool ThorimPhase2PositioningAction::Execute(Event /*event*/)
{
    Position targetPosition;
    bool backward = false;

    if (PlayerbotAI::IsMainTank(bot))
    {
        targetPosition = ULDUAR_THORIM_PHASE2_TANK_SPOT;
        backward = true;
    }
    else
    {
        Group* group = bot->GetGroup();
        if (!group)
            return false;

        uint32 memberPositionNumber = 0;
        for (GroupReference* gref = group->GetFirstMember(); gref; gref = gref->next())
        {
            Player* member = gref->GetSource();
            if (!member)
                continue;

            if (PlayerbotAI::IsRanged(member) || PlayerbotAI::IsHeal(member))
            {
                if (bot->GetGUID() == member->GetGUID())
                    break;

                memberPositionNumber++;

                if (memberPositionNumber == 3)
                    memberPositionNumber = 0;
            }
        }

        if (memberPositionNumber == 0)
            targetPosition = ULDUAR_THORIM_PHASE2_RANGE1_SPOT;

        if (memberPositionNumber == 1)
            targetPosition = ULDUAR_THORIM_PHASE2_RANGE2_SPOT;

        if (memberPositionNumber == 2)
            targetPosition = ULDUAR_THORIM_PHASE2_RANGE3_SPOT;
    }

    MoveTo(bot->GetMapId(), targetPosition.GetPositionX(), targetPosition.GetPositionY(), targetPosition.GetPositionZ(),
           false, false, false, true, MovementPriority::MOVEMENT_COMBAT, true, backward);

    if (bot->GetDistance(targetPosition) > 1.0f)
        return false;

    return true;
}

bool ThorimPhase2PositioningAction::isUseful()
{
    ThorimPhase2PositioningTrigger thorimPhase2PositioningTrigger(botAI);
    return thorimPhase2PositioningTrigger.IsActive();
}

namespace
{
using namespace UldMimiron;

// ulduar.h and instance_ulduar.cpp: exact current parts and the moving DB Target.
struct MimironRoom
{
    Creature* Chassis;
    Creature* Turret;
    Creature* Head;
    Creature* Tracker;

    bool Combined() const
    {
        return Chassis && Turret && Head && Turret->GetVehicleBase() == Chassis && Head->GetVehicleBase() == Turret;
    }
};

std::optional<MimironRoom> ObserveMimiron(Player* player)
{
    if (!player || !player->IsAlive() || !player->IsInWorld() || player->IsBeingTeleported() ||
        player->IsDuringRemoveFromWorld() || !player->IsInCombat() || player->GetMapId() != 603 ||
        !player->GetGroup() || !player->GetGroup()->isRaidGroup() || player->GetVehicle() || player->GetCharmerGUID() ||
        player->GetExactDist2d(2744.65f, 2569.46f) > 85.0f || std::abs(player->GetPositionZ() - 364.4f) > 8)
        return std::nullopt;
    auto* instance = player->GetInstanceScript();
    if (!instance || instance->GetBossState(10) != IN_PROGRESS)
        return std::nullopt;
    auto source = [&](uint32 id, uint32 entry) -> Creature*
    {
        auto* unit = instance->GetCreature(id);
        return unit && unit->GetEntry() == entry && unit->IsInWorld() && unit->IsAlive() && unit->InSamePhase(player) &&
                       unit->FindMap() == player->FindMap()
                   ? unit
                   : nullptr;
    };
    return MimironRoom{source(301, NPC_LEVIATHAN_MKII), source(302, NPC_VX001), source(303, NPC_AERIAL_COMMAND_UNIT),
                       source(304, 33576)};
}

Point PositionOf(Unit const& unit) { return {unit.GetPositionX(), unit.GetPositionY()}; }

struct MimironThreats
{
    std::vector<Danger> Disks;
    std::optional<Barrage> Beam;
    bool Urgent = false;
};

std::optional<MimironThreats> ObserveMimironThreats(Player& player, MimironRoom const& room)
{
    MimironThreats result;
    Point start = PositionOf(player);
    auto add = [&](Creature& source, float radius)
    {
        auto center = PositionOf(source);
        result.Disks.push_back({center, radius});
        result.Urgent |= Distance(start, center) <= radius;
    };
    if (room.Chassis && room.Chassis->FindCurrentSpellBySpellId(SPELL_SHOCK_BLAST))
        add(*room.Chassis, 18.0f);
    if (auto* vx = room.Turret)
    {
        auto* spin = vx->FindCurrentSpellBySpellId(SPELL_SPINNING_UP);
        // 63274 parks effect zero on the DB Target. Its linked 63300 also
        // continues without an active spell cast (2026_08_22_02.sql).
        if (spin || vx->HasAura(63274) || vx->HasAura(63300) ||
            (room.Tracker && room.Tracker->HasAura(63274, vx->GetGUID())))
        {
            if (!room.Tracker || room.Tracker->GetSpawnId() != 13395)
                return std::nullopt;
            result.Beam = Barrage{PositionOf(*vx), PositionOf(*room.Tracker),
                                  spin ? std::clamp(spin->GetCastTimeRemaining() / 1000.0f, 0.0f, 4.0f) : 0.0f};
            for (float horizon : {0.0f, 0.5f, 1.0f, 1.5f, 2.0f})
                result.Urgent |= Margin(*result.Beam, start, result.Beam->WindupSeconds + horizon) < 3.0f;
        }
    }
    std::list<Creature*> sources;
    player.GetCreatureListWithEntryInGrid(
        sources, std::vector<uint32>{NPC_PROXIMITY_MINE, NPC_BOMB_BOT, NPC_ROCKET_STRIKE_N, 34121, 34149}, 45.0f);
    if (sources.size() > 128)
        return std::nullopt;
    for (auto* unit : sources)
    {
        if (!unit || !unit->IsAlive() || !unit->IsInWorld() || !unit->InSamePhase(&player))
            continue;
        // Paired Spell.dbc: 66351, 63801, 63041 and 64626/65333 plus clearance.
        switch (unit->GetEntry())
        {
            case NPC_PROXIMITY_MINE:
                add(*unit, 4.0f);
                break;
            case NPC_BOMB_BOT:
                add(*unit, 8.0f);
                break;
            case NPC_ROCKET_STRIKE_N:
                add(*unit, 5.0f);
                break;
            case 34121:
                add(*unit, 5.0f);
                break;
            case 34149:
                add(*unit, 32.0f);
                break;
        }
    }
    return result;
}

struct MimironMotion
{
    MimironThreats Threats;
    std::vector<Point> Party;
};

std::optional<MimironMotion> MimironMotionFor(PlayerbotAI* ai, bool spacing)
{
    auto* player = ai->GetBot();
    auto room = ObserveMimiron(player);
    if (!room || player->IsFalling() || player->GetTransport() || player->IsCrowdControlled() ||
        player->HasUnitState(UNIT_STATE_NOT_MOVE) || ai->GetSupportState().IsPaused())
        return std::nullopt;
    if (spacing && (!PlayerbotAI::IsRanged(player) || PlayerbotAI::IsTank(player) ||
                    (!room->Chassis && !room->Turret) || player->IsNonMeleeSpellCast(false)))
        return std::nullopt;
    auto hazards = ObserveMimironThreats(*player, *room);
    if (!hazards || hazards->Urgent == spacing)
        return std::nullopt;
    MimironMotion result{std::move(*hazards), {}};
    auto party = EncounterHelpers::ObserveCurrentMapParty(player, 25);
    bool crowded = false;
    if (party)
        for (auto* other : *party)
            if (other != player && other->IsAlive() && other->InSamePhase(player) &&
                other->IsWithinDistInMap(player, 15.0f))
            {
                result.Party.push_back(PositionOf(*other));
                crowded |= other->GetExactDist2d(player) < 5.0f;
            }
    if (spacing && !crowded)
        return std::nullopt;
    return result;
}

float Separation(Point point, std::vector<Point> const& others)
{
    float nearest = 7;
    for (auto const& other : others)
        nearest = std::min(nearest, Distance(point, other));
    return nearest;
}

std::optional<float> MimironRouteScore(MimironMotion const& motion, Point start, Point end, float seconds, bool spacing)
{
    if (Distance(end, {2744.65f, 2569.46f}) > 55 || seconds > 2.5f)
        return std::nullopt;
    float gain = Separation(end, motion.Party) - Separation(start, motion.Party);
    if (spacing && gain < 0.5f)
        return std::nullopt;
    float score = gain * 0.15f;
    bool improves = spacing;
    for (auto const& disk : motion.Threats.Disks)
    {
        if (!Clear(start, end, disk))
            return std::nullopt;
        float from = Distance(start, disk.Center);
        if (from <= disk.Radius)
        {
            float delta = Distance(end, disk.Center) - from;
            improves |= delta > 0.5f;
            score += delta;
        }
    }
    if (auto const& beam = motion.Threats.Beam)
    {
        float worst = 100;
        float after = 100;
        for (float look : {0.0f, 0.5f, 1.0f, 1.5f, 2.0f})
        {
            float t = beam->WindupSeconds + look;
            worst = std::min(worst, Margin(*beam, start, t));
            after = std::min(after, Margin(*beam, end, t));
        }
        if (worst >= 0 && after < 0)
            return std::nullopt;
        improves |= after > worst + 0.5f;
        score += 2.0f * (after - worst);
    }
    return improves && score > 0 ? std::optional{score} : std::nullopt;
}

bool MimironPathClear(MimironThreats const& threats, PlayerbotPve::PveGroundPathObservation const& path, float speed)
{
    Point previous{path.Start[0], path.Start[1]};
    float elapsed = 0;
    for (auto const& point : path.Points)
    {
        Point next{point[0], point[1]};
        for (auto const& disk : threats.Disks)
            if (!Clear(previous, next, disk))
                return false;
        if (auto const& beam = threats.Beam)
        {
            float length = Distance(previous, next);
            auto count = std::max(1, static_cast<int>(std::ceil(length / 0.4f)));
            for (int i = 1; i <= count; ++i)
            {
                float t = static_cast<float>(i) / count;
                Point here{std::lerp(previous.X, next.X, t), std::lerp(previous.Y, next.Y, t)};
                float when = elapsed + t * length / speed;
                if (when >= beam->WindupSeconds && Margin(*beam, here, when) < 0 &&
                    Margin(*beam, here, when) < Margin(*beam, previous, elapsed))
                    return false;
            }
            elapsed += length / speed;
        }
        previous = next;
    }
    return true;
}

std::optional<std::array<float, 3>> MimironStep(PlayerbotAI* ai, bool spacing)
{
    auto motion = MimironMotionFor(ai, spacing);
    if (!motion)
        return std::nullopt;
    auto* player = ai->GetBot();
    auto speed = player->GetSpeed(MOVE_RUN);
    if (!std::isfinite(speed) || speed <= 0)
        return std::nullopt;
    struct Option
    {
        Point End;
        float Score;
    };
    Point start = PositionOf(*player);
    std::vector<Option> options;
    for (auto radius : {5.5f, 3.0f})
        for (unsigned i = 0; i < 16; ++i)
        {
            float a = i * std::numbers::pi_v<float> / 8;
            Point end{start.X + radius * std::cos(a), start.Y + radius * std::sin(a)};
            if (auto score = MimironRouteScore(*motion, start, end, radius / speed, spacing))
                options.push_back({end, *score});
        }
    std::stable_sort(options.begin(), options.end(), [](auto const& a, auto const& b) { return a.Score > b.Score; });
    for (std::size_t i = 0; i < options.size() && i < 6; ++i)
    {
        auto [x, y] = options[i].End;
        float z = player->FindMap()->GetHeight(player->GetPhaseMask(), x, y, player->GetPositionZ() + 1, true, 3.0f);
        if (!std::isfinite(z) || std::abs(z - player->GetPositionZ()) > 1.5f)
            continue;
        auto path = PlayerbotPve::ObservePveGroundPath(*player, {x, y, z});
        if (!path || path->Length > 6.0f || path->Length / speed > 2.5f ||
            !MimironPathClear(motion->Threats, *path, speed))
            continue;
        return path->Destination;
    }
    return std::nullopt;
}

bool MimironCanAttack(Player& player, Creature* source)
{
    return source && source->IsAlive() && source->IsInWorld() && source->InSamePhase(&player) && source->IsInCombat() &&
           !source->IsEvadingAttacks() && !source->FindCurrentSpellBySpellId(64383) &&
           !source->HasBreakableByDamageCrowdControlAura() && player.IsValidAttackTarget(source);
}
}  // namespace

bool MimironMoveNeeded(PlayerbotAI* ai, bool spacing) { return MimironMotionFor(ai, spacing).has_value(); }

bool MimironAvoidanceAction::Execute(Event /*event*/)
{
    if (!PlayerbotPve::SupportExecutionPolicy::AllowAction(*botAI, *this))
        return false;
    auto step = MimironStep(botAI, false);
    return step && MoveTo(bot->GetMapId(), (*step)[0], (*step)[1], (*step)[2], false, true, true, true,
                          MovementPriority::MOVEMENT_FORCED, true);
}

bool MimironSpacingAction::Execute(Event /*event*/)
{
    if (!PlayerbotPve::SupportExecutionPolicy::AllowAction(*botAI, *this))
        return false;
    auto step = MimironStep(botAI, true);
    return step && MoveTo(bot->GetMapId(), (*step)[0], (*step)[1], (*step)[2], false, false, true, true,
                          MovementPriority::MOVEMENT_COMBAT, true);
}

namespace
{
constexpr uint32 MagneticCoreItem = 46029;

std::optional<uint8> MagneticSlot(Player& player, Creature& body)
{
    if (body.GetEntry() != NPC_ASSAULT_BOT || body.IsAlive() || !body.IsInWorld() || !body.InSamePhase(&player) ||
        !body.IsWithinDistInMap(&player, INTERACTION_DISTANCE) || !player.IsWithinLOSInMap(&body) ||
        !player.isAllowedToLoot(&body) || body.GetLootRecipientGroup() != player.GetGroup() ||
        body.loot.loot_type == LOOT_SKINNING)
        return std::nullopt;
    auto& loot = body.loot;
    for (std::size_t i = 0; i < loot.items.size() && i < MAX_NR_LOOT_ITEMS; ++i)
    {
        auto const& item = loot.items[i];
        if (item.itemid == MagneticCoreItem &&
            UldMimiron::CoreRights(item.AllowedForPlayer(&player, body.GetGUID()), item.is_blocked, item.is_looted,
                                   loot.roundRobinPlayer && loot.roundRobinPlayer != player.GetGUID(),
                                   player.GetGroup()->GetLootMethod() == MASTER_LOOT))
            return static_cast<uint8>(i);
    }
    return std::nullopt;
}

struct CorePlan
{
    Item* Carried = nullptr;
    Creature* Body = nullptr;
    std::optional<std::array<float, 3>> Step = std::nullopt;
};

CorePlan ObserveCore(PlayerbotAI* ai)
{
    auto* player = ai->GetBot();
    auto room = ObserveMimiron(player);
    if (!room || !room->Head || room->Head->GetVehicleBase() || !MimironCanAttack(*player, room->Head) ||
        player->GetLootGUID() || player->GetTradeData() || player->IsNonMeleeSpellCast(false) || player->IsFalling() ||
        player->IsCrowdControlled() || player->isMoving() || ai->GetSupportState().IsPaused() ||
        ai->GetSupportState().DueIntent() || !EncounterHelpers::MayMarkEncounter(*player))
        return {};
    auto risks = ObserveMimironThreats(*player, *room);
    if (!risks || risks->Urgent)
        return {};
    std::list<Creature*> cores;
    player->GetCreatureListWithEntryInGrid(cores, 34068, 85.0f);
    auto* carried = player->GetItemByEntry(MagneticCoreItem);
    Creature* corpse = nullptr;
    if (!carried)
    {
        std::list<Creature*> bodies;
        player->GetDeadCreatureListInGrid(bodies, INTERACTION_DISTANCE);
        if (bodies.size() > 32)
            return {};
        for (auto* body : bodies)
            if (body && MagneticSlot(*player, *body) && (!corpse || body->GetGUID() < corpse->GetGUID()))
                corpse = body;
    }
    auto task = UldMimiron::DecideCore(!room->Combined(), room->Head->HasAura(64436), !cores.empty(),
                                       carried != nullptr, corpse != nullptr, player->GetExactDist2d(room->Head));
    // A mobile damage dealer may ferry a core. Do not drag a tank, healer,
    // the current plasma target or a bot under a stay/guard order.
    if (carried && task == UldMimiron::CoreTask::None && !room->Combined() && !room->Head->HasAura(64436) &&
        cores.empty() && PlayerbotAI::IsDps(player) && !PlayerbotAI::IsHeal(player) && !PlayerbotAI::IsTank(player) &&
        player != room->Head->GetVictim() && !player->GetTransport() && !player->HasUnitState(UNIT_STATE_NOT_MOVE) &&
        !ai->HasStrategy("stay", BOT_STATE_NON_COMBAT) && !ai->HasStrategy("guard", BOT_STATE_NON_COMBAT) &&
        !ai->HasStrategy("stay", BOT_STATE_COMBAT) && !ai->HasStrategy("guard", BOT_STATE_COMBAT) &&
        player->CanUseItem(carried) == EQUIP_ERR_OK && !risks->Beam)
    {
        auto from = PositionOf(*player);
        auto head = PositionOf(*room->Head);
        auto end = UldMimiron::CoreStep(from, head);
        float speed = player->GetSpeed(MOVE_RUN);
        if (!std::isfinite(speed) || speed <= 0 || Distance(from, end) < 1 || Distance(end, {2744.65f, 2569.46f}) > 55)
            return {};
        float z =
            player->FindMap()->GetHeight(player->GetPhaseMask(), end.X, end.Y, player->GetPositionZ() + 1, true, 3.0f);
        if (!std::isfinite(z) || std::abs(z - player->GetPositionZ()) > 1.5f)
            return {};
        auto path = PlayerbotPve::ObservePveGroundPath(*player, {end.X, end.Y, z});
        if (path && path->Length <= 6.0f && path->Length / speed <= 2.5f && MimironPathClear(*risks, *path, speed) &&
            Distance({path->Destination[0], path->Destination[1]}, head) + 1 < Distance(from, head))
            return {nullptr, nullptr, path->Destination};
    }
    if (task == UldMimiron::CoreTask::Collect)
    {
        ItemPosCountVec dest;
        if (player->CanStoreNewItem(NULL_BAG, NULL_SLOT, dest, MagneticCoreItem, 1) == EQUIP_ERR_OK)
            return {nullptr, corpse};
    }
    if (task == UldMimiron::CoreTask::Deploy && carried->GetTemplate()->Spells[0].SpellId == 64444 &&
        player->CanUseItem(carried) == EQUIP_ERR_OK && player->IsWithinLOSInMap(room->Head))
    {
        // Serialize simultaneous carriers by GUID at the actual drop site.
        auto party = EncounterHelpers::ObserveCurrentMapParty(player, 25);
        if (!party)
            return {};
        for (auto* other : *party)
            if (other->IsAlive() && other->GetGUID() < player->GetGUID() && other->GetItemByEntry(MagneticCoreItem) &&
                other->GetExactDist2d(room->Head) <= 6.0f && other->IsWithinLOSInMap(room->Head))
                return {};
        return {carried, nullptr};
    }
    return {};
}
}  // namespace

bool MimironCoreTrigger::IsActive()
{
    auto plan = ObserveCore(botAI);
    return plan.Carried || plan.Body || plan.Step;
}

bool MimironCoreAction::Execute(Event)
{
    if (!PlayerbotPve::SupportExecutionPolicy::AllowAction(*botAI, *this))
        return false;
    auto plan = ObserveCore(botAI);
    if (plan.Step)
        return MoveTo(bot->GetMapId(), (*plan.Step)[0], (*plan.Step)[1], (*plan.Step)[2], false, false, true, true,
                      MovementPriority::MOVEMENT_COMBAT, true);
    if (plan.Carried)
    {
        botAI->ImbueItem(plan.Carried);
        return true;
    }
    if (!plan.Body)
        return false;
    auto guid = plan.Body->GetGUID();
    auto* session = bot->GetSession();
    WorldPacket open(CMSG_LOOT);
    open << guid;
    session->HandleLootOpcode(open);
    if (bot->GetLootGUID() != guid)
        return false;
    // Opening the window can change round-robin ownership and start rolls.
    if (auto slot = MagneticSlot(*bot, *plan.Body))
    {
        WorldPacket take(CMSG_AUTOSTORE_LOOT_ITEM);
        take << *slot;
        session->HandleAutostoreLootItemOpcode(take);
    }
    if (bot->GetLootGUID() == guid)
    {
        WorldPacket close(CMSG_LOOT_RELEASE);
        close << guid;
        session->HandleLootReleaseOpcode(close);
    }
    return bot->HasItemCount(MagneticCoreItem, 1);
}

Unit* MimironFocus(PlayerbotAI* ai)
{
    auto* player = ai->GetBot();
    auto room = ObserveMimiron(player);
    if (!room || !room->Head || ai->GetSupportState().IsPaused() || PlayerbotAI::IsHeal(player) ||
        !ai->GetAiObjectContext()->GetValue<GuidVector>("prioritized targets")->Get().empty())
        return nullptr;
    bool tank = PlayerbotAI::IsTank(player);
    bool ranged = PlayerbotAI::IsRangedDps(player);
    if (!tank && !PlayerbotAI::IsDps(player))
        return nullptr;
    if (room->Combined())
    {
        std::array<Creature*, 3> pieces{room->Chassis, room->Turret, room->Head};
        std::array<UldMimiron::Part, 3> health{};
        for (unsigned i = 0; i < pieces.size(); ++i)
            health[i] = {pieces[i]->GetHealth(), pieces[i]->GetMaxHealth(), !MimironCanAttack(*player, pieces[i])};
        auto index = UldMimiron::Focus(health, tank, ranged);
        return index < pieces.size() ? pieces[index] : nullptr;
    }
    if (!MimironCanAttack(*player, room->Head))
        return nullptr;
    // SmartAI 33836: 63801 detonates within five yards; only ranged
    // damage may switch to a live, actually engaged Bomb Bot.
    std::list<Creature*> adds;
    player->GetCreatureListWithEntryInGrid(adds, std::vector<uint32>{NPC_BOMB_BOT, NPC_ASSAULT_BOT}, 70.0f);
    if (adds.size() > 32)
        return nullptr;
    Creature* bomb = nullptr;
    Creature* assault = nullptr;
    for (auto* add : adds)
    {
        if (!MimironCanAttack(*player, add))
            continue;
        if (add->GetEntry() == NPC_BOMB_BOT)
        {
            auto* summon = add->ToTempSummon();
            if (ranged && !tank && summon && summon->GetSummonerGUID() == room->Head->GetGUID() &&
                player->GetExactDist2d(add) > 8 &&
                (!bomb || player->GetExactDist2d(add) < player->GetExactDist2d(bomb)))
                bomb = add;
        }
        else if (auto* victim = add->GetVictim() ? add->GetVictim()->ToPlayer() : nullptr;
                 victim && victim->GetGroup() == player->GetGroup() &&
                 (!assault || player->GetExactDist2d(add) < player->GetExactDist2d(assault)))
            assault = add;
    }
    if (ranged && !tank)
        return bomb ? bomb : room->Head;
    return assault ? assault : !tank && player->IsWithinMeleeRange(room->Head) ? room->Head : nullptr;
}

Unit* MimironFocusAction::GetTarget() { return MimironFocus(botAI); }
bool MimironFocusAction::Execute(Event /*event*/)
{
    auto* target = GetTarget();
    return target && AI_VALUE(Unit*, "current target") != target && Attack(target);
}

bool VezaxVaporAction::Execute(Event /*event*/)
{
    auto* boss = AI_VALUE2(Unit*, "find target", "general vezax");
    if (!boss || boss->GetEntry() != 33271 || !boss->IsAlive() || !boss->IsInCombat() || !bot->IsInCombat() ||
        bot->GetMapId() != 603 || bot->FindMap() != boss->FindMap() || !bot->InSamePhase(boss) || bot->HasAura(63276) ||
        bot->IsCrowdControlled() || bot->GetVehicle() || !bot->IsAlive() || boss->GetVictim() == bot ||
        bot->HasUnitState(UNIT_STATE_NOT_MOVE))
        return false;
    // boss_general_vezax.cpp: killing a living vapor disables hard mode. Only
    // consider the periodic aura on an already defeated summon of this boss.
    std::list<Creature*> sources;
    bot->GetCreatureListWithEntryInGrid(sources, 33488, 30.0f);
    sources.remove_if(
        [&](Creature* pool)
        {
            return !pool || pool->IsAlive() || !pool->IsInWorld() || !pool->InSamePhase(bot) || !pool->ToTempSummon() ||
                   pool->ToTempSummon()->GetSummonerGUID() != boss->GetGUID() || !pool->HasAura(63323) ||
                   std::abs(bot->GetPositionZ() - pool->GetPositionZ()) > 3.0f;
        });
    if (sources.empty() || sources.size() > 8)
        return false;
    auto* nearest = *std::min_element(sources.begin(), sources.end(), [&](Creature* a, Creature* b)
                                      { return bot->GetExactDist2d(a) < bot->GetExactDist2d(b); });
    auto* aura = bot->GetAura(63322);
    auto decision =
        UldVapor::Decide(bot->GetHealth(), bot->GetMaxHealth(), bot->GetPower(POWER_MANA), bot->GetMaxPower(POWER_MANA),
                         aura ? aura->GetStackAmount() : 0, bot->GetExactDist2d(nearest), PlayerbotAI::IsTank(bot));
    if (decision == UldVapor::Step::Wait)
        return false;
    bool leave = decision == UldVapor::Step::Leave;
    if (!leave && (bot->IsNonMeleeSpellCast(false) || !bot->IsWithinLOSInMap(nearest)))
        return false;
    float angle = nearest->GetAngle(bot);
    for (float turn : {0.0f, 0.6f, -0.6f, 1.2f, -1.2f})
    {
        auto radius = leave ? 12.0f : 4.0f;
        std::array point{nearest->GetPositionX() + radius * std::cos(angle + turn),
                         nearest->GetPositionY() + radius * std::sin(angle + turn), nearest->GetPositionZ()};
        auto path = PlayerbotPve::ObservePveGroundPath(*bot, point);
        if (!path || path->Length > 20 || path->Length < 1)
            continue;
        bool clear = true;
        for (auto* pool : sources)
        {
            if (!leave && pool == nearest)
                continue;
            auto start = pool->GetExactDist2d(bot);
            if (pool->GetExactDist2d(point[0], point[1]) < 11.0f)
                clear = false;
            for (auto const& node : path->Points)
                if (pool->GetExactDist2d(node[0], node[1]) + 0.1f < std::min(start, 10.0f))
                    clear = false;
        }
        if (clear)
            return MoveTo(603, point[0], point[1], point[2], false, false, false, true,
                          leave ? MovementPriority::MOVEMENT_FORCED : MovementPriority::MOVEMENT_COMBAT);
    }
    return false;
}

bool VezaxShadowCrashAction::Execute(Event /*event*/)
{
    // Find General Vezax boss
    Unit* boss = AI_VALUE2(Unit*, "find target", "general vezax");
    if (!boss || !boss->IsAlive())
        return false;

    // Get bot's current position relative to boss
    float bossX = boss->GetPositionX();
    float bossY = boss->GetPositionY();
    float bossZ = boss->GetPositionZ();

    float botX = bot->GetPositionX();
    float botY = bot->GetPositionY();

    // Calculate current angle and distance from boss
    float currentAngle = atan2(botY - bossY, botX - bossX);
    float currentDistance = bot->GetDistance2d(boss);

    // Set desired distance from boss (stay close enough for melee, far enough for ranged)
    float desiredDistance = 15.0f;

    // If too close or too far, adjust distance first
    if (currentDistance < desiredDistance - 2.0f || currentDistance > desiredDistance + 2.0f)
        currentDistance = desiredDistance;

    // Calculate movement increment - move in increments around the boss
    float angleIncrement = M_PI / 10;
    float newAngle = currentAngle + angleIncrement;

    // Calculate new position
    float newX = bossX + currentDistance * cos(newAngle);
    float newY = bossY + currentDistance * sin(newAngle);
    float newZ = bossZ;  // Keep same Z level as boss

    // Move to the new position
    return MoveTo(boss->GetMapId(), newX, newY, newZ, false, false, false, true, MovementPriority::MOVEMENT_COMBAT,
                  true);
}

bool VezaxMarkOfTheFacelessAction::Execute(Event /*event*/)
{
    return MoveTo(bot->GetMapId(), ULDUAR_VEZAX_MARK_OF_THE_FACELESS_SPOT.GetPositionX(),
                  ULDUAR_VEZAX_MARK_OF_THE_FACELESS_SPOT.GetPositionY(),
                  ULDUAR_VEZAX_MARK_OF_THE_FACELESS_SPOT.GetPositionZ(), false, false, false, true,
                  MovementPriority::MOVEMENT_FORCED, true, false);
}

// Yogg-Saron. See paired boss_yoggsaron.cpp for portal, influence,
// sanity, guardian and brain mechanics. No encounter state or player RTI edits.
bool YoggGroundAction::Step(Position const& dest)
{
    YoggSaronTrigger encounter(botAI);
    if (!encounter.IsYoggSaronFight() || !botAI->CanMove() || bot->GetExactDist(dest) <= 1 ||
        std::abs(bot->GetPositionZ() - dest.GetPositionZ()) > 12)
        return false;

    // Plan a short combat step on a complete corridor. Recheck the selected
    // point with terrain, LOS and the PvE ground observer before normal movement.
    float z = bot->GetMap()->GetHeight(bot->GetPhaseMask(), dest.GetPositionX(), dest.GetPositionY(),
                                       dest.GetPositionZ() + 3, true, 10);
    if (!std::isfinite(z) || std::abs(z - dest.GetPositionZ()) > 6)
        return false;
    PathGenerator route(bot);
    route.SetPathLengthLimit(250);
    if (!route.CalculatePath(dest.GetPositionX(), dest.GetPositionY(), z, false) ||
        route.GetPathType() != PATHFIND_NORMAL || route.GetPath().size() < 2)
        return false;
    auto const& end = route.GetActualEndPosition();
    if (std::hypot(dest.GetPositionX() - end.x, dest.GetPositionY() - end.y, z - end.z) > 1.5f)
        return false;
    std::array<float, 3> point{};
    for (auto const& p : route.GetPath())
    {
        point = {p.x, p.y, p.z};
        if (bot->GetExactDist(p.x, p.y, p.z) >= 7)
            break;
    }
    auto path = PlayerbotPve::ObservePveGroundPath(*bot, point);
    if (!path || path->Length < 1 || path->Length > 15)
        return false;
    std::list<Creature*> clouds;
    bot->GetCreatureListWithEntryInGrid(clouds, NPC_OMINOUS_CLOUD, 30);
    for (auto* cloud : clouds)
    {
        if (!cloud->IsAlive() || !cloud->InSamePhase(bot) || !cloud->HasAura(63084))
            continue;
        auto prev = path->Start;
        for (auto const& next : path->Points)
        {
            if (next[0] == prev[0] && next[1] == prev[1])
                continue;
            if (!UldYoggPolicy::ClearsCloud(prev[0] - cloud->GetPositionX(), prev[1] - cloud->GetPositionY(),
                                            next[0] - prev[0], next[1] - prev[1],
                                            8 + bot->GetCombatReach() + cloud->GetCombatReach()))
                return false;
            prev = next;
        }
    }
    return MoveTo(bot->GetMapId(), point[0], point[1], point[2], false, false, false, true,
                  MovementPriority::MOVEMENT_FORCED, true, false);
}

bool YoggGroundAction::Engage(Unit* target)
{
    if (!target || !target->IsAlive() || !target->IsInWorld() || target->GetMap() != bot->GetMap() ||
        !target->InSamePhase(bot) || !bot->IsValidAttackTarget(target) || PlayerbotAI::IsHeal(bot))
        return false;
    if (!bot->IsWithinLOSInMap(target) ||
        (PlayerbotAI::IsMelee(bot) ? !bot->IsWithinMeleeRange(target) : bot->GetDistance(target) > 28))
    {
        Position p = target->GetPosition();
        if (target->GetEntry() == NPC_BRAIN)
            p = ULDUAR_YOGG_SARON_BRAIN_ROOM_MIDDLE;
        else
            p.m_positionZ = bot->GetMap()->GetHeight(bot->GetPhaseMask(), p.GetPositionX(), p.GetPositionY(),
                                                     bot->GetPositionZ() + 5, true, 12);
        return Step(p);
    }
    return AI_VALUE(Unit*, "current target") != target && Attack(target);
}

bool YoggSaronAvoidCloudAction::Execute(Event /*event*/)
{
    if (!YoggSaronAvoidCloudTrigger(botAI).IsActive())
        return false;
    auto* cloud = bot->FindNearestCreature(NPC_OMINOUS_CLOUD, 11);
    if (!cloud)
        return false;
    float away = cloud->GetAngle(bot);
    for (float turn : {0.0f, 0.6f, -0.6f, 1.2f, -1.2f})
    {
        float x = bot->GetPositionX() + 7 * std::cos(away + turn);
        float y = bot->GetPositionY() + 7 * std::sin(away + turn);
        float z = bot->GetMap()->GetHeight(bot->GetPhaseMask(), x, y, bot->GetPositionZ() + 4, true, 10);
        if (Step(Position(x, y, z)))
            return true;
    }
    return false;
}

bool YoggSaronGuardianPositioningAction::Execute(Event /*event*/)
{
    return YoggSaronGuardianPositioningTrigger(botAI).IsActive() && Step(ULDUAR_YOGG_SARON_MIDDLE);
}

bool YoggSaronSanityAction::Execute(Event /*event*/)
{
    if (!YoggSaronSanityTrigger(botAI).IsActive())
        return false;
    auto* well = bot->FindNearestCreature(NPC_SANITY_WELL, 100);
    return well && well->InSamePhase(bot) && bot->GetDistance(well) >= 1 && Step(*well);
}

bool YoggSaronMarkTargetAction::Execute(Event /*event*/)
{
    if (!YoggSaronMarkTargetTrigger(botAI).IsActive())
        return false;
    bool third = YoggSaronTrigger(botAI).IsPhase3();
    Unit* choice = nullptr;
    auto rank = [&](Unit* unit)
    {
        return std::tuple{UldYoggPolicy::Priority(unit->GetEntry(), third, unit->HasAura(64162)),
                          third ? unit->GetHealthPct() : bot->GetExactDist(unit), unit->GetGUID()};
    };
    // Respect live raid skulls. Never change strategy or icons to force a target.
    auto* skull = botAI->GetUnit(bot->GetGroup()->GetTargetIcon(RtiTargetValue::skullIndex));
    if (skull && skull->IsAlive() && bot->IsValidAttackTarget(skull) && std::get<0>(rank(skull)) < 99)
        return Engage(skull);
    for (auto const& guid : AI_VALUE(GuidVector, "nearest npcs"))
    {
        auto* unit = botAI->GetUnit(guid);
        if (unit && unit->IsAlive() && unit->InSamePhase(bot) && bot->IsValidAttackTarget(unit) &&
            std::get<0>(rank(unit)) < 99 && (!choice || rank(unit) < rank(choice)))
            choice = unit;
    }
    if (!choice && third)
        choice = bot->GetInstanceScript()->GetCreature(12);
    return Engage(choice);
}

bool YoggSaronBrainLinkAction::Execute(Event /*event*/)
{
    if (!YoggSaronBrainLinkTrigger(botAI).IsActive())
        return false;
    Player* partner = nullptr;
    for (auto* ref = bot->GetGroup()->GetFirstMember(); ref; ref = ref->next())
    {
        auto* p = ref->GetSource();
        if (!p || p == bot || !p->IsAlive() || !p->IsInWorld() || p->GetMap() != bot->GetMap() ||
            !p->InSamePhase(bot) || std::abs(p->GetPositionZ() - bot->GetPositionZ()) > 10 ||
            !p->HasAura(SPELL_BRAIN_LINK))
            continue;
        if (partner)
            return false;
        partner = p;
    }
    return partner && bot->GetDistance(partner) > 16 && Step(*partner);
}

bool YoggSaronMoveToEnterPortalAction::Execute(Event /*event*/)
{
    auto* portal = YoggSaronTrigger(botAI).AssignedPortal();
    return portal && bot->GetExactDist(portal) > 2 && Step(*portal);
}

bool YoggSaronUsePortalAction::Execute(Event /*event*/)
{
    auto* p = YoggSaronTrigger(botAI).AssignedPortal();
    // SpellHandler.cpp HandleSpellClick -> boss_yoggsaron_descend_portal.
    // Recompute after each consumed portal. Only the script moves the player.
    return p && bot->GetExactDist(p) <= 2 && bot->IsWithinLOSInMap(p) && p->HasNpcFlag(UNIT_NPC_FLAG_SPELLCLICK) &&
           bot->CanSeeSpellClickOn(p) && p->HandleSpellClick(bot);
}

bool YoggSaronIllusionRoomAction::Execute(Event /*event*/)
{
    YoggSaronTrigger encounter(botAI);
    if (!YoggSaronIllusionRoomTrigger(botAI).IsActive())
        return false;
    auto* brain = encounter.Brain();
    if (!brain || !brain->AI())
        return false;
    // boss_yoggsaron_influence_tentacle applies Grim Reprisal to the
    // disguised NPCs before the first hit. Exclude actors and Laughing Skulls.
    Unit* choice = nullptr;
    for (auto const& guid : AI_VALUE(GuidVector, "nearest npcs"))
    {
        auto* unit = botAI->GetUnit(guid);
        if (!unit || !unit->IsAlive() || !unit->IsCreature() || unit->GetPositionZ() > 270 || !unit->InSamePhase(bot) ||
            !unit->HasAura(63305) || !bot->IsValidAttackTarget(unit))
            continue;
        if (!choice || bot->GetExactDist(unit) < bot->GetExactDist(choice))
            choice = unit;
    }
    if (choice)
        return Engage(choice);

    uint32 illusion = brain->AI()->GetData(2);  // DATA_GET_CURRENT_ILLUSION
    auto entry = UldYoggPolicy::Door(illusion);
    auto* door = entry ? brain->FindNearestGameObject(entry, 150) : nullptr;
    if (!door || !door->isSpawned() || !door->InSamePhase(bot) ||
        !UldYoggPolicy::EnterBrain(illusion, door->GetEntry(), door->GetGoState() == GO_STATE_ACTIVE,
                                   brain->FindCurrentSpellBySpellId(SPELL_INDUCE_MADNESS) != nullptr, false))
        return false;
    return Engage(brain);
}

bool YoggSaronMoveToExitPortalAction::Execute(Event /*event*/)
{
    if (!YoggSaronTrigger(botAI).ExitDue())
        return false;
    auto* portal = bot->FindNearestGameObject(GO_FLEE_TO_THE_SURFACE_PORTAL, 200);
    if (!portal || !portal->isSpawned() || !portal->InSamePhase(bot))
        return false;
    // Mirror WorldSession::HandleGameObjectUseOpcode. Retry until the actual
    // floor changes. Never infer a successful return from the Use call.
    if (!portal->IsWithinDistInMap(bot, portal->GetInteractionDistance()) || !bot->IsWithinLOSInMap(portal))
        return Step(*portal);
    if (!bot->CanUseGameObjectNow() || !portal->CanBeUsedDirectlyBy(bot))
        return false;
    portal->Use(bot);
    return true;
}

bool YoggSaronLunaticGazeAction::Execute(Event /*event*/)
{
    if (!YoggSaronLunaticGazeTrigger(botAI).IsActive())
        return false;
    auto* boss = bot->GetInstanceScript()->GetCreature(12);
    if (!boss || !bot->HasInArc(static_cast<float>(M_PI), boss))
        return false;
    bot->SetFacingTo(Position::NormalizeOrientation(bot->GetAngle(boss) + static_cast<float>(M_PI)));
    return true;
}

bool YoggSaronPhase3PositioningAction::Execute(Event /*event*/)
{
    if (!YoggSaronPhase3PositioningTrigger(botAI).IsActive())
        return false;
    return Step(PlayerbotAI::IsRanged(bot) ? ULDUAR_YOGG_SARON_PHASE_3_RANGED_SPOT
                                           : ULDUAR_YOGG_SARON_PHASE_3_MELEE_SPOT);
}
