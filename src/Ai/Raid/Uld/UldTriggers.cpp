/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "UldTriggers.h"

#include <list>

#include "EncounterMarkers.h"
#include "EncounterTank.h"
#include "FollowMasterStrategy.h"
#include "GameObject.h"
#include "InstanceScript.h"
#include "MovementActions.h"
#include "NativeMapParty.h"
#include "Object.h"
#include "PlayerbotAI.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "Playerbots.h"
#include "RtiTargetValue.h"
#include "ScriptedCreature.h"
#include "SharedDefines.h"
#include "Spell.h"
#include "SpellAuras.h"
#include "SpellHistory.h"
#include "SpellMgr.h"
#include "SupportExecutionPolicy.h"
#include "Trigger.h"
#include "UldBossHelper.h"
#include "UldScripts.h"
#include "UldTankPolicy.h"
#include "UldYoggPolicy.h"
#include "Vehicle.h"
#include "WorldSession.h"

const std::vector<uint32> availableVehicles = {NPC_VEHICLE_CHOPPER, NPC_SALVAGED_DEMOLISHER,
                                               NPC_SALVAGED_DEMOLISHER_TURRET, NPC_SALVAGED_SIEGE_ENGINE,
                                               NPC_SALVAGED_SIEGE_ENGINE_TURRET};

bool FlameLeviathanOnVehicleTrigger::IsActive()
{
    Unit* vehicleBase = bot->GetVehicleBase();
    Vehicle* vehicle = bot->GetVehicle();
    if (!vehicleBase || !vehicle)
        return false;

    uint32 entry = vehicleBase->GetEntry();
    for (uint32 comp : availableVehicles)
    {
        if (entry == comp)
            return true;
    }
    return false;
}

bool FlameLeviathanVehicleNearTrigger::IsActive()
{
    if (bot->GetVehicle())
        return false;

    Player* master = botAI->GetMaster();
    if (!master)
        return false;

    if (!master->GetVehicle())
        return false;

    return true;
}

bool RazorscaleFlyingAloneTrigger::IsActive()
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "razorscale");
    if (!boss)
    {
        return false;
    }

    // Check if the boss is flying
    if (boss->GetPositionZ() < RazorscaleBossHelper::RAZORSCALE_FLYING_Z_THRESHOLD)
    {
        return false;
    }

    // Get the list of attackers
    GuidVector attackers = context->GetValue<GuidVector>("attackers")->Get();
    if (attackers.empty())
    {
        return true;  // No attackers implies flying alone
    }

    std::vector<Unit*> dark_rune_adds;

    // Loop through attackers to find dark rune adds
    for (ObjectGuid const& guid : attackers)
    {
        Unit* unit = botAI->GetUnit(guid);
        if (!unit)
            continue;

        uint32 entry = unit->GetEntry();

        // Check for valid dark rune entries
        if (entry == RazorscaleBossHelper::UNIT_DARK_RUNE_WATCHER ||
            entry == RazorscaleBossHelper::UNIT_DARK_RUNE_GUARDIAN ||
            entry == RazorscaleBossHelper::UNIT_DARK_RUNE_SENTINEL)
        {
            dark_rune_adds.push_back(unit);
        }
    }

    // Return whether there are no dark rune adds
    return dark_rune_adds.empty();
}

bool RazorscaleDevouringFlamesTrigger::IsActive()
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "razorscale");
    if (!boss)
        return false;

    GuidVector npcs = AI_VALUE(GuidVector, "nearest hostile npcs");
    for (auto& npc : npcs)
    {
        Unit* unit = botAI->GetUnit(npc);
        if (unit && unit->GetEntry() == RazorscaleBossHelper::UNIT_DEVOURING_FLAME)
        {
            return true;
        }
    }

    return false;
}

bool RazorscaleAvoidSentinelTrigger::IsActive()
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "razorscale");
    if (!boss)
        return false;

    GuidVector npcs = AI_VALUE(GuidVector, "nearest hostile npcs");
    for (auto& npc : npcs)
    {
        Unit* unit = botAI->GetUnit(npc);
        if (unit && unit->GetEntry() == RazorscaleBossHelper::UNIT_DARK_RUNE_SENTINEL)
        {
            return true;
        }
    }

    return false;
}

bool RazorscaleAvoidWhirlwindTrigger::IsActive()
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "razorscale");
    if (!boss)
        return false;

    GuidVector npcs = AI_VALUE(GuidVector, "nearest hostile npcs");
    for (auto& npc : npcs)
    {
        Unit* unit = botAI->GetUnit(npc);
        if (unit && unit->GetEntry() == RazorscaleBossHelper::UNIT_DARK_RUNE_SENTINEL &&
            (unit->HasAura(RazorscaleBossHelper::SPELL_SENTINEL_WHIRLWIND) ||
             unit->GetCurrentSpell(CURRENT_CHANNELED_SPELL)))
        {
            return true;
        }
    }

    return false;
}

bool RazorscaleGroundedTrigger::IsActive()
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "razorscale");
    if (!boss)
    {
        return false;
    }

    // Check if the boss is flying
    if (boss->GetPositionZ() < RazorscaleBossHelper::RAZORSCALE_FLYING_Z_THRESHOLD)
    {
        return true;
    }
    return false;
}

bool RazorscaleHarpoonAvailableTrigger::IsActive()
{
    // Get harpoon data from the helper
    std::vector<RazorscaleBossHelper::HarpoonData> const& harpoonData = RazorscaleBossHelper::GetHarpoonData();

    // Get the boss entity
    Unit* boss = AI_VALUE2(Unit*, "find target", "razorscale");
    if (!boss || !boss->IsAlive())
    {
        return false;
    }

    // Update the boss AI context in the helper
    RazorscaleBossHelper razorscaleHelper(botAI);

    if (!razorscaleHelper.UpdateBossAI())
    {
        return false;
    }

    // Check each harpoon entry
    for (auto const& harpoon : harpoonData)
    {
        // Skip harpoons whose chain spell is already active on the boss
        if (razorscaleHelper.IsHarpoonFired(harpoon.chainSpellId))
        {
            continue;
        }

        // Find the nearest harpoon GameObject within 200 yards
        if (GameObject* harpoonGO = bot->FindNearestGameObject(harpoon.gameObjectEntry, 200.0f))
        {
            if (RazorscaleBossHelper::IsHarpoonReady(harpoonGO))
            {
                return true;  // At least one harpoon is available and ready to be fired
            }
        }
    }

    // No harpoons are available or need to be fired
    return false;
}

bool RazorscaleFuseArmorTrigger::IsActive()
{
    // Get the boss entity
    Unit* boss = AI_VALUE2(Unit*, "find target", "razorscale");
    if (!boss || !boss->IsAlive())
    {
        return false;
    }

    // Only proceed if this bot can actually tank
    if (!PlayerbotAI::IsTank(bot))
        return false;

    Group* group = bot->GetGroup();
    if (!group)
        return false;

    // Iterate through group members to find the main tank with Fuse Armor
    for (GroupReference* gref = group->GetFirstMember(); gref; gref = gref->next())
    {
        Player* member = gref->GetSource();
        if (!member || !PlayerbotAI::IsMainTank(member))
            continue;

        Aura* fuseArmor = member->GetAura(RazorscaleBossHelper::SPELL_FUSEARMOR);
        if (fuseArmor && fuseArmor->GetStackAmount() >= RazorscaleBossHelper::FUSEARMOR_THRESHOLD)
            return true;
    }

    return false;
}

bool IronAssemblyLightningTendrilsTrigger::IsActive()
{
    // Check boss and it is alive
    Unit* boss = AI_VALUE2(Unit*, "find target", "stormcaller brundir");
    if (!boss || !boss->IsAlive())
        return false;

    // Check if bot is within 35 yards of the boss
    if (boss->GetDistance(bot) > 35.0f)
        return false;

    // Check if the boss has the Lightning Tendrils aura
    return boss->HasAura(SPELL_LIGHTNING_TENDRILS_10_MAN) || boss->HasAura(SPELL_LIGHTNING_TENDRILS_25_MAN);
}

bool IronAssemblyOverloadTrigger::IsActive()
{
    // Check if bot is tank
    if (PlayerbotAI::IsTank(bot))
        return false;

    // Check boss and it is alive
    Unit* boss = AI_VALUE2(Unit*, "find target", "stormcaller brundir");
    if (!boss || !boss->IsAlive())
        return false;

    // Check if bot is within 35 yards of the boss
    if (boss->GetDistance(bot) > 35.0f)
        return false;

    // Check if the boss has the Overload aura
    return boss->HasAura(SPELL_OVERLOAD_10_MAN) || boss->HasAura(SPELL_OVERLOAD_25_MAN) ||
           boss->HasAura(SPELL_OVERLOAD_10_MAN_2) || boss->HasAura(SPELL_OVERLOAD_25_MAN_2);
}

bool IronAssemblyRuneOfPowerTrigger::IsActive()
{
    Unit* target = botAI->GetUnit(bot->GetTarget());
    if (!target || !target->IsAlive())
        return false;

    if (!target->HasAura(SPELL_RUNE_OF_POWER))
        return false;

    if (target->GetVictim() != bot)
        return false;

    return PlayerbotAI::IsTank(bot);
}

bool KologarnMarkDpsTargetTrigger::IsActive()
{
    // Check boss and it is alive
    Unit* boss = AI_VALUE2(Unit*, "find target", "kologarn");
    if (!boss || !boss->IsAlive())
        return false;

    // Only tank bot can mark target
    if (!PlayerbotAI::IsTank(bot))
        return false;

    // Get current raid dps target
    Group* group = bot->GetGroup();
    if (!group)
        return false;

    int8 skullIndex = 7;
    ObjectGuid currentSkullTarget = group->GetTargetIcon(skullIndex);
    Unit* currentSkullUnit = botAI->GetUnit(currentSkullTarget);

    // Check that rubble is marked
    if (currentSkullUnit && currentSkullUnit->IsAlive() && currentSkullUnit->GetEntry() == NPC_RUBBLE)
    {
        return false;  // Skull marker is already set on rubble
    }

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
            return true;  // Found a rubble to mark
        }
    }

    // Check that right arm is marked
    if (currentSkullUnit && currentSkullUnit->IsAlive() && currentSkullUnit->GetEntry() == NPC_RIGHT_ARM)
    {
        return false;  // Skull marker is already set on right arm
    }

    // Check that there is right arm to mark
    Unit* rightArm = AI_VALUE2(Unit*, "find target", "right arm");
    if (rightArm && rightArm->IsAlive())
    {
        return true;  // Found a right arm to mark
    }

    // Check that main body is marked
    if (currentSkullUnit && currentSkullUnit->IsAlive() && currentSkullUnit->GetEntry() == NPC_KOLOGARN)
    {
        return false;  // Skull marker is already set on main body
    }

    // Main body is not marked
    return true;
}

bool KologarnFallFromFloorTrigger::IsActive()
{
    // Check boss and it is alive
    Unit* boss = AI_VALUE2(Unit*, "find target", "kologarn");
    if (!boss || !boss->IsAlive())
    {
        return false;
    }

    // Check if bot is on the floor
    return bot->GetPositionZ() < ULDUAR_KOLOGARN_AXIS_Z_PATHING_ISSUE_DETECT;
}

bool KologarnRubbleSlowdownTrigger::IsActive()
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "kologarn");

    // Check boss and it is alive
    if (!boss || !boss->IsAlive())
        return false;

    // Check if bot is hunter
    if (bot->getClass() != CLASS_HUNTER)
        return false;

    Group* group = bot->GetGroup();
    if (!group)
        return false;

    // Check that the current skull mark is set on rubble
    int8 skullIndex = 7;
    ObjectGuid currentSkullTarget = group->GetTargetIcon(skullIndex);
    Unit* currentSkullUnit = botAI->GetUnit(currentSkullTarget);
    if (!currentSkullUnit || !currentSkullUnit->IsAlive() || currentSkullUnit->GetEntry() != NPC_RUBBLE)
        return false;

    if (bot->GetSpellHistory()->HasCooldown(SPELL_FROST_TRAP))
        return false;

    return true;
}

bool KologarnEyebeamTrigger::IsActive()
{
    auto* boss = AI_VALUE2(Unit*, "find target", "kologarn");
    if (!boss || boss->GetEntry() != 32930 || !boss->IsAlive() || !boss->IsInCombat() || bot->GetMapId() != 603 ||
        bot->FindMap() != boss->FindMap())
        return false;
    std::list<Creature*> eyes;
    bot->GetCreatureListWithEntryInGrid(eyes, std::vector<uint32>{33632, 33802}, 16.0f);
    return std::any_of(eyes.begin(), eyes.end(),
                       [&](Creature* eye)
                       {
                           return eye && eye->IsAlive() && eye->InSamePhase(bot) &&
                                  UldTank::BeamDanger(eye->GetEntry(), eye->GetVictim() == bot,
                                                      bot->GetExactDist2d(eye));
                       });
}

bool KologarnAttackDpsTargetTrigger::IsActive()
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "kologarn");

    // Check boss and it is alive
    if (!boss || !boss->IsAlive())
        return false;

    // Get bot's current target
    Unit* currentTarget = botAI->GetUnit(bot->GetTarget());
    if (!currentTarget || !currentTarget->IsAlive())
        return false;

    // Get the current raid marker from the group
    Group* group = bot->GetGroup();
    if (!group)
        return false;

    ObjectGuid skullTarget = group->GetTargetIcon(RtiTargetValue::skullIndex);
    ObjectGuid crossTarget = group->GetTargetIcon(RtiTargetValue::crossIndex);

    if (crossTarget && (PlayerbotAI::IsMainTank(bot) || PlayerbotAI::IsAssistTankOfIndex(bot, 0)))
    {
        return currentTarget->GetGUID() != crossTarget;
    }
    else
    {
        return currentTarget->GetGUID() != skullTarget;
    }
}

bool KologarnRtiTargetTrigger::IsActive()
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "kologarn");

    // Check boss and it is alive
    if (!boss || !boss->IsAlive())
        return false;

    std::string rtiMark = AI_VALUE(std::string, "rti");

    if (PlayerbotAI::IsMainTank(bot) || PlayerbotAI::IsAssistTankOfIndex(bot, 0))
        return rtiMark != "cross";

    return rtiMark != "skull";
}

bool UlduarTankHandoff(PlayerbotAI* ai, Unit* boss, uint32 expected, bool execute)
{
    auto* player = ai->GetBot();
    if (!boss || !boss->IsCreature() || boss->GetEntry() != expected || !boss->IsAlive() || player->GetMapId() != 603 ||
        player->FindMap() != boss->FindMap() || !boss->IsInWorld() || !boss->IsInCombat() ||
        !player->IsInCombatWith(boss) || !player->IsValidAttackTarget(boss) ||
        boss->HasAuraType(SPELL_AURA_MOD_TAUNT) || player->IsCrowdControlled() || player->IsNonMeleeSpellCast(false))
        return false;
    auto* active = boss->GetVictim() ? boss->GetVictim()->ToPlayer() : nullptr;
    if (!active || active == player || active->GetGroup() != player->GetGroup() ||
        !EncounterHelpers::IsFreeEncounterTank(active) || !EncounterHelpers::IsFreeEncounterTank(player))
        return false;
    auto tanks = EncounterHelpers::CurrentNativeTankSource(player);
    if (!tanks || tanks->Main.IsEmpty())
        return false;
    auto* instance = player->GetInstanceScript();
    uint32 key = expected == 32930 ? 5 : 8;  // ulduar.h BOSS_KOLOGARN / BOSS_THORIM
    if (!instance || instance->GetBossState(key) != IN_PROGRESS || instance->GetCreature(key) != boss ||
        !player->GetGroup() || !player->GetGroup()->isRaidGroup() || !player->InSamePhase(boss))
        return false;

    bool large = player->GetMap()->Is25ManRaid();
    auto slot = [&](Player* member)
    {
        if (member->GetGUID() == tanks->Main)
            return 0;
        int assist = tanks->AssistIndex(member);
        return assist < 0 ? -1 : assist + 1;
    };
    auto stacks = [&](Player& member) -> unsigned
    {
        if (expected == 32865)
            return member.HasAura(SPELL_UNBALANCING_STRIKE, boss->GetGUID());
        // Overhead Smash forces the victim to cast Crunch Armor.
        uint32 id = large ? 64002 : 63355;
        auto* aura = member.GetAura(id, member.GetGUID());
        if (!aura)
            aura = member.GetAura(id, boss->GetGUID());
        return aura ? aura->GetStackAmount() : 0;
    };
    auto current = stacks(*active);
    if (!UldTank::NeedSwap(expected, current, stacks(*player), UldTank::RotationSlot(expected, large, slot(active)),
                           large))
        return false;

    // Use the native main/assist order. A third designated clean bot can
    // cover Kologarn-25 while the previous tank still has the 45s aura.
    bool thirdAllowed = large && expected == 32930;
    unsigned confirmed = 0;
    for (auto const& entry : tanks->Members)
        if (UldTank::RotationSlot(expected, large, slot(entry.Actor)) &&
            EncounterHelpers::IsFreeEncounterTank(entry.Actor))
            ++confirmed;
    thirdAllowed = thirdAllowed && confirmed == 3;
    if (slot(active) == 2 && !thirdAllowed)
        return false;
    Player* chosen = nullptr;
    uint32 taunt = 0;
    int order = thirdAllowed ? 3 : 2;
    for (auto const& entry : tanks->Members)
    {
        auto* member = entry.Actor;
        int rank = slot(member);
        if (member == active || rank >= order || !UldTank::RotationSlot(expected, large, rank) ||
            !EncounterHelpers::IsFreeEncounterTank(member) || stacks(*member) || !member->IsInCombatWith(boss) ||
            member->IsCrowdControlled() || member->IsNonMeleeSpellCast(false) || !member->IsValidAttackTarget(boss))
            continue;
        auto id = EncounterHelpers::EncounterTauntSpell(*member);
        auto const* info = id ? sSpellMgr->GetSpellInfo(id) : nullptr;
        auto* actor = sPlayerbotsMgr.GetLifecycleAI(member);
        if (!actor || !info || !member->HasActiveSpell(id) || member->GetSpellHistory()->HasCooldown(id) ||
            member->GetSpellHistory()->HasGlobalCooldown(info) || !member->IsWithinLOSInMap(boss) ||
            !member->IsWithinDistInMap(boss, info->GetMaxRange(false)) ||
            !PlayerbotPve::SupportExecutionPolicy::AllowSpell(*actor, id, boss))
            continue;
        chosen = member;
        order = rank;
        taunt = id;
    }
    return chosen == player && (!execute || (ai->CanCastSpell(taunt, boss) && boss->GetVictim() == active &&
                                             !stacks(*player) && ai->CastSpell(taunt, boss)));
}

bool KologarnCrunchArmorTrigger::IsActive()
{
    return UlduarTankHandoff(botAI, AI_VALUE2(Unit*, "find target", "kologarn"), 32930, false);
}

bool AuriayaFallFromFloorTrigger::IsActive()
{
    // Check boss and it is alive
    Unit* boss = AI_VALUE2(Unit*, "find target", "auriaya");
    if (!boss || !boss->IsAlive())
        return false;

    // Check if bot is on the floor
    return bot->GetPositionZ() < ULDUAR_AURIAYA_AXIS_Z_PATHING_ISSUE_DETECT;
}

namespace
{
Creature* HodirForMovement(Player& player, PlayerbotAI& ai)
{
    auto* instance = player.GetInstanceScript();
    if (player.GetMapId() != 603 || !instance || instance->GetBossState(7) != IN_PROGRESS || !player.IsAlive() ||
        !player.IsInWorld() || player.IsBeingTeleported() || player.IsDuringRemoveFromWorld() || player.IsFalling() ||
        player.GetVehicle() || player.GetCharmerGUID() || !player.GetGroup() || !player.GetSession() ||
        player.GetSession()->GetSessionOrigin() != SessionOrigin::Headless || ai.GetSupportState().IsPaused() ||
        ai.GetSupportState().Intent() || ai.GetSupportState().DueIntent() ||
        PlayerbotAdmin::IsBlocked(player.GetGUID()) || PlayerbotAdmin::IsHeld(player.GetGUID()) ||
        PlayerbotAdmin::IsSaving(player.GetGUID()) || !ai.CanMove() || player.HasAura(61969))
        return nullptr;
    auto* boss = instance->GetCreature(7);  // ulduar.h BOSS_HODIR
    return boss && boss->GetEntry() == 32845 && boss->IsAlive() && boss->IsInCombat() && player.InSamePhase(boss) &&
                   player.IsInCombatWith(boss)
               ? boss
               : nullptr;
}
}  // namespace

bool HodirBitingColdTrigger::IsActive()
{
    auto* boss = HodirForMovement(*bot, *botAI);
    auto* cold = bot->GetAura(SPELL_BITING_COLD_PLAYER_AURA, bot->GetGUID());
    return boss && cold && !bot->HasAura(SPELL_FLASH_FREEZE) &&
           UldTank::MoveForCold(cold->GetStackAmount(), bot->HasAura(61969), bot->HasAura(62821),
                                boss->FindCurrentSpellBySpellId(SPELL_FLASH_FREEZE) != nullptr);
}

bool HodirNearSnowpackedIcicleTrigger::IsActive()
{
    auto* boss = HodirForMovement(*bot, *botAI);
    return boss && boss->FindCurrentSpellBySpellId(SPELL_FLASH_FREEZE) &&
           bot->FindNearestCreature(NPC_SNOWPACKED_ICICLE, 80);
}

bool FreyaNearNatureBombTrigger::IsActive()
{
    // Check boss and it is alive
    Unit* boss = AI_VALUE2(Unit*, "find target", "freya");
    if (!boss || !boss->IsAlive())
    {
        return false;
    }

    // Find the nearest Nature Bomb
    GameObject* target = bot->FindNearestGameObject(GOBJECT_NATURE_BOMB, 12.0f);
    return target != nullptr;
}

bool FreyaMarkDpsTargetTrigger::IsActive()
{
    // Check boss and it is alive
    Unit* boss = AI_VALUE2(Unit*, "find target", "freya");
    if (!boss || !boss->IsAlive())
        return false;

    // Only tank bot can mark target
    if (!PlayerbotAI::IsTank(bot))
        return false;

    // Get current raid dps target
    Group* group = bot->GetGroup();
    if (!group)
        return false;

    int8 skullIndex = 7;
    ObjectGuid currentSkullTarget = group->GetTargetIcon(skullIndex);
    Unit* currentSkullUnit = botAI->GetUnit(currentSkullTarget);

    if (currentSkullUnit && !currentSkullUnit->IsAlive())
    {
        currentSkullUnit = nullptr;
    }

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
        {
            eonarsGift = target;
        }
        else if (target->GetEntry() == NPC_ANCIENT_CONSERVATOR)
        {
            ancientConservator = target;
        }
        else if (target->GetEntry() == NPC_SNAPLASHER)
        {
            snaplasher = target;
        }
        else if (target->GetEntry() == NPC_ANCIENT_WATER_SPIRIT)
        {
            ancientWaterSpirit = target;
        }
        else if (target->GetEntry() == NPC_STORM_LASHER)
        {
            stormLasher = target;
        }
        else if (target->GetEntry() == NPC_DETONATING_LASHER && !firstDetonatingLasher)
        {
            firstDetonatingLasher = target;
        }
    }

    // Check that eonars gift is need to be mark
    if (eonarsGift && (!currentSkullUnit || currentSkullUnit->GetEntry() != eonarsGift->GetEntry()))
    {
        return true;
    }

    // Check that ancient conservator is need to be mark
    if (ancientConservator && (!currentSkullUnit || currentSkullUnit->GetEntry() != ancientConservator->GetEntry()))
    {
        return true;
    }

    // Check that trio of adds is need to be mark
    if (snaplasher || ancientWaterSpirit || stormLasher)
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
        if (highestHealthUnit && (!currentSkullUnit || currentSkullUnit->GetEntry() != highestHealthUnit->GetEntry()))
        {
            return true;
        }
    }

    // Check that detonating lasher is need to be mark
    if (firstDetonatingLasher &&
        (!currentSkullUnit || currentSkullUnit->GetEntry() != firstDetonatingLasher->GetEntry()))
    {
        Map* map = bot->GetMap();
        if (!map || !map->IsRaid())
            return false;

        uint32 healthThreshold = map->Is25ManRaid() ? 7200 : 4900;  // Detonate maximum damage

        // Check that detonate lasher dont kill raid members
        for (GroupReference* gref = group->GetFirstMember(); gref; gref = gref->next())
        {
            Player* member = gref->GetSource();
            if (!member || !member->IsAlive())
                continue;

            if (member->GetHealth() < healthThreshold)
                return false;
        }

        return true;
    }

    return false;
}

bool FreyaMoveToHealingSporeTrigger::IsActive()
{
    // Check for the Freya boss
    Unit* boss = AI_VALUE2(Unit*, "find target", "freya");
    if (!boss || !boss->IsAlive())
        return false;

    if (!PlayerbotAI::IsRanged(bot))
        return false;

    Unit* conservatory = AI_VALUE2(Unit*, "find target", "ancient conservator");
    if (!conservatory || !conservatory->IsAlive())
        return false;

    GuidVector targets = AI_VALUE(GuidVector, "nearest npcs");
    float nearestDistance = std::numeric_limits<float>::max();
    bool foundSpore = false;

    // Iterate through all targets to find healthy spores
    for (ObjectGuid const& guid : targets)
    {
        Unit* unit = botAI->GetUnit(guid);
        if (!unit || !unit->IsAlive())
            continue;

        // Check if the unit is a healthy spore
        if (unit->GetEntry() == NPC_HEALTHY_SPORE)
        {
            foundSpore = true;
            float distance = bot->GetDistance(unit);
            if (distance < nearestDistance)
            {
                nearestDistance = distance;
            }
        }
    }

    // If no healthy spores are found, return false
    if (!foundSpore)
        return false;

    // If the nearest spore is farther than 6 yards, a move is required
    return nearestDistance > 6.0f;
}

bool ThorimUnbalancingStrikeTrigger::IsActive()
{
    return UlduarTankHandoff(botAI, AI_VALUE2(Unit*, "find target", "thorim"), 32865, false);
}

bool ThorimMarkDpsTargetTrigger::IsActive()
{
    if (bot->GetDistance(ULDUAR_THORIM_NEAR_ARENA_CENTER) > 110.0f)
        return false;

    Group* group = bot->GetGroup();
    if (!group)
        return false;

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
            return true;

        if (evoker && evoker->IsAlive() && bot->GetDistance(evoker) < 50.0f &&
            (!currentSkullUnit || currentSkullUnit->GetEntry() != evoker->GetEntry()))
            return true;

        Unit* boss = AI_VALUE2(Unit*, "find target", "thorim");

        if (!boss || !boss->IsInWorld() || boss->IsDuringRemoveFromWorld())
            return false;

        if (!boss->IsAlive())
            return false;

        if (!boss->IsHostileTo(bot))
            return false;

        if (boss->GetPositionZ() < ULDUAR_THORIM_AXIS_Z_FLOOR_THRESHOLD && (!currentSkullUnit || !currentSkullUnit->IsAlive()))
        {
            EncounterHelpers::SetBotEncounterIcon(bot, group, RtiTargetValue::skullIndex, boss->GetGUID());
            return true;
        }

        return false;
    }
    else if (PlayerbotAI::IsAssistTankOfIndex(bot, 0))
    {
        Player* mainTank = nullptr;
        for (GroupReference* gref = group->GetFirstMember(); gref; gref = gref->next())
        {
            Player* member = gref->GetSource();
            if (member && PlayerbotAI::IsMainTank(member))
            {
                mainTank = member;
                break;
            }
        }

        if (mainTank && bot->GetDistance(mainTank) < 30.0f)
            return false;

        ObjectGuid currentCrossTarget = group->GetTargetIcon(RtiTargetValue::crossIndex);
        Unit* currentCrossUnit = botAI->GetUnit(currentCrossTarget);
        if (currentCrossUnit && !currentCrossUnit->IsAlive())
        {
            currentCrossUnit = nullptr;
        }

        Unit* acolyte = AI_VALUE2(Unit*, "find target", "dark rune acolyte");
        if (currentCrossUnit && currentCrossUnit->GetEntry() == NPC_DARK_RUNE_ACOLYTE_I)
            return false;

        Unit* runicColossus = AI_VALUE2(Unit*, "find target", "runic colossus");
        Unit* ancientRuneGiant = AI_VALUE2(Unit*, "find target", "ancient rune giant");

        if (acolyte && acolyte->IsAlive() && (!currentCrossUnit || currentCrossUnit->GetEntry() != acolyte->GetEntry()))
            return true;

        if (currentCrossUnit && currentCrossUnit->GetEntry() == NPC_RUNIC_COLOSSUS)
            return false;
        if (runicColossus && runicColossus->IsAlive() &&
            (!currentCrossUnit || currentCrossUnit->GetEntry() != runicColossus->GetEntry()))
            return true;

        if (currentCrossUnit && currentCrossUnit->GetEntry() == NPC_ANCIENT_RUNE_GIANT)
            return false;
        if (ancientRuneGiant && ancientRuneGiant->IsAlive() &&
            (!currentCrossUnit || currentCrossUnit->GetEntry() != ancientRuneGiant->GetEntry()))
            return true;

        return false;
    }

    return false;
}

bool ThorimGauntletPositioningTrigger::IsActive()
{
    if (bot->GetDistance(ULDUAR_THORIM_NEAR_ARENA_CENTER) > 110.0f)
        return false;

    Difficulty raidDifficulty = bot->GetRaidDifficulty();

    Group* group = bot->GetGroup();
    if (!group)
        return false;
    uint32 requiredAssistTankQuantity = 1;
    uint32 requiredHealerQuantity = 0;
    uint32 requiredDpsQuantity = 0;

    if (raidDifficulty == Difficulty::RAID_DIFFICULTY_10MAN_NORMAL)
    {
        requiredDpsQuantity = 3;
        requiredHealerQuantity = 1;
    }
    else if (raidDifficulty == Difficulty::RAID_DIFFICULTY_25MAN_NORMAL)
    {
        requiredDpsQuantity = 7;
        requiredHealerQuantity = 2;
    }

    for (GroupReference* gref = group->GetFirstMember(); gref; gref = gref->next())
    {
        Player* member = gref->GetSource();
        if (!member)
            continue;

        if (requiredDpsQuantity > 0 && PlayerbotAI::IsDps(member))
        {
            requiredDpsQuantity--;
            if (bot->GetGUID() == member->GetGUID())
                break;
        }

        if (requiredAssistTankQuantity > 0 && PlayerbotAI::IsAssistTankOfIndex(member, 0))
        {
            requiredAssistTankQuantity--;
            if (bot->GetGUID() == member->GetGUID())
                break;
        }

        if (requiredHealerQuantity > 0 && PlayerbotAI::IsHeal(member))
        {
            requiredHealerQuantity--;
            if (bot->GetGUID() == member->GetGUID())
                break;
        }

        if (requiredDpsQuantity == 0 && requiredAssistTankQuantity == 0 && requiredHealerQuantity == 0)
            return false;
    }

    Unit* master = botAI->GetMaster();
    if (master->GetDistance(ULDUAR_THORIM_NEAR_ENTRANCE_POSITION) < 10.0f && (bot->GetDistance2d(master) > 5.0f))
    {
        return true;
    }

    if ((master->GetDistance(ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_6_YARDS_1) < 6.0f ||
         master->GetDistance(ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_6_YARDS_2) < 6.0f ||
         master->GetDistance(ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_5_YARDS_1) < 5.0f ||
         master->GetDistance(ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_10_YARDS_1) < 10.0f ||
         master->GetDistance(ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_10_YARDS_2) < 10.0f ||
         master->GetDistance(ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_10_YARDS_3) < 10.0f) &&
        bot->GetDistance(ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_6_YARDS_1) > 6.0f &&
        bot->GetDistance(ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_6_YARDS_2) > 6.0f &&
        bot->GetDistance(ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_5_YARDS_1) > 5.0f &&
        bot->GetDistance(ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_10_YARDS_1) > 10.0f &&
        bot->GetDistance(ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_10_YARDS_2) > 10.0f &&
        bot->GetDistance(ULDUAR_THORIM_GAUNTLET_LEFT_SIDE_10_YARDS_3) > 10.0f)
    {
        if (bot->GetPositionZ() > ULDUAR_THORIM_AXIS_Z_FLOOR_THRESHOLD)
            return false;

        return true;
    }

    if ((master->GetDistance(ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_6_YARDS_1) < 6.0f ||
         master->GetDistance(ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_6_YARDS_2) < 6.0f ||
         master->GetDistance(ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_5_YARDS_1) < 5.0f ||
         master->GetDistance(ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_10_YARDS_1) < 10.0f ||
         master->GetDistance(ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_10_YARDS_2) < 10.0f ||
         master->GetDistance(ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_10_YARDS_3) < 10.0f) &&
        bot->GetDistance(ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_6_YARDS_1) > 6.0f &&
        bot->GetDistance(ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_6_YARDS_2) > 6.0f &&
        bot->GetDistance(ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_5_YARDS_1) > 5.0f &&
        bot->GetDistance(ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_10_YARDS_1) > 10.0f &&
        bot->GetDistance(ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_10_YARDS_2) > 10.0f &&
        bot->GetDistance(ULDUAR_THORIM_GAUNTLET_RIGHT_SIDE_10_YARDS_3) > 10.0f)
    {
        if (bot->GetPositionZ() > ULDUAR_THORIM_AXIS_Z_FLOOR_THRESHOLD)
            return false;

        return true;
    }

    Unit* boss = AI_VALUE2(Unit*, "find target", "thorim");
    if (boss && boss->IsAlive() && bot->GetPositionZ() > ULDUAR_THORIM_AXIS_Z_FLOOR_THRESHOLD &&
        boss->GetPositionZ() < ULDUAR_THORIM_AXIS_Z_FLOOR_THRESHOLD)
    {
        return true;
    }

    return false;
}

bool ThorimArenaPositioningTrigger::IsActive()
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "thorim");
    if (!boss || !boss->IsInWorld() || boss->IsDuringRemoveFromWorld())
        return false;

    if (!boss->IsAlive())
        return false;

    if (!boss->IsHostileTo(bot))
        return false;

    if (boss->GetPositionZ() < ULDUAR_THORIM_AXIS_Z_FLOOR_THRESHOLD)
        return false;

    Difficulty raidDifficulty = bot->GetRaidDifficulty();

    Group* group = bot->GetGroup();
    if (!group)
        return false;
    uint32 requiredAssistTankQuantity = 1;
    uint32 requiredHealerQuantity = 0;
    uint32 requiredDpsQuantity = 0;

    if (raidDifficulty == Difficulty::RAID_DIFFICULTY_10MAN_NORMAL)
    {
        requiredDpsQuantity = 3;
        requiredHealerQuantity = 1;
    }
    else if (raidDifficulty == Difficulty::RAID_DIFFICULTY_25MAN_NORMAL)
    {
        requiredDpsQuantity = 7;
        requiredHealerQuantity = 2;
    }

    for (GroupReference* gref = group->GetFirstMember(); gref; gref = gref->next())
    {
        Player* member = gref->GetSource();
        if (!member)
            continue;

        if (requiredDpsQuantity > 0 && PlayerbotAI::IsDps(member))
        {
            requiredDpsQuantity--;
            if (bot->GetGUID() == member->GetGUID())
                return false;
        }

        if (requiredAssistTankQuantity > 0 && PlayerbotAI::IsAssistTankOfIndex(member, 0))
        {
            requiredAssistTankQuantity--;
            if (bot->GetGUID() == member->GetGUID())
                return false;
        }

        if (requiredHealerQuantity > 0 && PlayerbotAI::IsHeal(member))
        {
            requiredHealerQuantity--;
            if (bot->GetGUID() == member->GetGUID())
                return false;
        }

        if (requiredDpsQuantity == 0 && requiredAssistTankQuantity == 0 && requiredHealerQuantity == 0)
            break;
    }

    GuidVector targets = AI_VALUE(GuidVector, "possible targets");
    Unit* target = nullptr;
    for (auto i = targets.begin(); i != targets.end(); ++i)
    {
        target = botAI->GetUnit(*i);
        if (!target || !target->IsAlive())
            continue;

        uint32 entry = target->GetEntry();

        if (entry == NPC_DARK_RUNE_ACOLYTE_I || entry == NPC_CAPTURED_MERCENARY_SOLDIER_ALLY ||
            entry == NPC_CAPTURED_MERCENARY_SOLDIER_HORDE || entry == NPC_CAPTURED_MERCENARY_CAPTAIN_ALLY ||
            entry == NPC_CAPTURED_MERCENARY_CAPTAIN_HORDE || entry == NPC_JORMUNGAR_BEHEMOT ||
            entry == NPC_DARK_RUNE_WARBRINGER || entry == NPC_DARK_RUNE_EVOKER || entry == NPC_DARK_RUNE_CHAMPION ||
            entry == NPC_DARK_RUNE_COMMONER)
            return false;
    }

    if (bot && bot->GetDistance(ULDUAR_THORIM_NEAR_ARENA_CENTER) > 5.0f)
        return true;

    return false;
}

bool ThorimFallFromFloorTrigger::IsActive()
{
    if (bot->GetDistance(ULDUAR_THORIM_NEAR_ARENA_CENTER) > 110.0f)
        return false;

    // Check if bot is on the floor
    return bot->GetPositionZ() < ULDUAR_THORIM_AXIS_Z_PATHING_ISSUE_DETECT;
}

bool ThorimPhase2PositioningTrigger::IsActive()
{
    if (!PlayerbotAI::IsRanged(bot) && !PlayerbotAI::IsMainTank(bot))
        return false;

    Unit* boss = AI_VALUE2(Unit*, "find target", "thorim");
    if (!boss || !boss->IsInWorld() || boss->IsDuringRemoveFromWorld())
        return false;

    if (!boss->IsAlive())
        return false;

    if (!boss->IsHostileTo(bot))
        return false;

    if (boss->GetPositionZ() > ULDUAR_THORIM_AXIS_Z_FLOOR_THRESHOLD)
        return false;

    if (PlayerbotAI::IsMainTank(bot))
    {
        if (bot->GetDistance(ULDUAR_THORIM_PHASE2_TANK_SPOT) > 1.0f && boss->GetVictim() == bot)
            return true;

        return false;
    }

    Group* group = bot->GetGroup();
    if (!group)
        return false;

    uint32 memberPositionNumber = 0;
    for (GroupReference* gref = group->GetFirstMember(); gref; gref = gref->next())
    {
        Player* member = gref->GetSource();
        if (!member)
            continue;

        if (PlayerbotAI::IsRanged(member))
        {
            if (bot->GetGUID() == member->GetGUID())
                break;

            memberPositionNumber++;

            if (memberPositionNumber == 3)
                memberPositionNumber = 0;
        }
    }

    if (memberPositionNumber == 0 && bot->GetDistance(ULDUAR_THORIM_PHASE2_RANGE1_SPOT) > 1.0f)
        return true;

    if (memberPositionNumber == 1 && bot->GetDistance(ULDUAR_THORIM_PHASE2_RANGE2_SPOT) > 1.0f)
        return true;

    if (memberPositionNumber == 2 && bot->GetDistance(ULDUAR_THORIM_PHASE2_RANGE3_SPOT) > 1.0f)
        return true;

    return false;
}

bool MimironAvoidanceTrigger::IsActive() { return MimironMoveNeeded(botAI, false); }
bool MimironSpacingTrigger::IsActive() { return MimironMoveNeeded(botAI, true); }
bool MimironFocusTrigger::IsActive()
{
    auto* target = MimironFocus(botAI);
    return target && AI_VALUE(Unit*, "current target") != target;
}

bool VezaxVaporTrigger::IsActive()
{
    auto* boss = AI_VALUE2(Unit*, "find target", "general vezax");
    return boss && boss->IsAlive() && boss->IsInCombat() && bot->IsInCombat() &&
           (bot->HasAura(63322) || (bot->GetMaxPower(POWER_MANA) &&
                                    bot->GetPower(POWER_MANA) * 100ull < bot->GetMaxPower(POWER_MANA) * 35ull));
}

bool VezaxShadowCrashTrigger::IsActive()
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "general vezax");

    // Check boss and it is alive
    if (!boss || !boss->IsAlive())
        return false;

    return bot->HasAura(SPELL_VEZAX_SHADOW_CRASH);
}

bool VezaxMarkOfTheFacelessTrigger::IsActive()
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "general vezax");

    // Check boss and it is alive
    if (!boss || !boss->IsAlive())
        return false;

    if (!bot->HasAura(SPELL_MARK_OF_THE_FACELESS))
        return false;

    float distance = bot->GetDistance2d(ULDUAR_VEZAX_MARK_OF_THE_FACELESS_SPOT.GetPositionX(),
                                        ULDUAR_VEZAX_MARK_OF_THE_FACELESS_SPOT.GetPositionY());

    return distance > 2.0f;
}

namespace
{
bool YoggActor(Player& member)
{
    auto* ai = sPlayerbotsMgr.GetLifecycleAI(&member);
    auto guid = member.GetGUID();
    return member.IsAlive() && member.IsInWorld() && member.GetSession() &&
           member.GetSession()->GetSessionOrigin() == SessionOrigin::Headless && ai && !member.IsBeingTeleported() &&
           !member.IsDuringRemoveFromWorld() && !member.GetVehicle() && !member.GetCharmerGUID() &&
           !member.HasUnitState(UNIT_STATE_LOST_CONTROL) && !ai->GetSupportState().IsPaused() &&
           !ai->GetSupportState().Intent() && !ai->GetSupportState().DueIntent() && !PlayerbotAdmin::IsBlocked(guid) &&
           !PlayerbotAdmin::IsHeld(guid) && !PlayerbotAdmin::IsSaving(guid);
}

Creature* YoggCreature(Player& bot, uint32 key, uint32 entry)
{
    auto* instance = bot.GetInstanceScript();
    auto* c = instance ? instance->GetCreature(key) : nullptr;
    return c && c->IsInWorld() && c->IsAlive() && c->GetEntry() == entry && c->InSamePhase(&bot) ? c : nullptr;
}
}  // namespace

// Paired ulduar.h and instance_ulduar.cpp: encounter 12, Sara 760, brain 761.
bool YoggSaronTrigger::IsYoggSaronFight()
{
    auto* instance = bot->GetInstanceScript();
    return bot->GetMapId() == 603 && instance && instance->GetBossState(12) == IN_PROGRESS && bot->GetGroup() &&
           bot->GetGroup()->isRaidGroup() && YoggActor(*bot) && (bot->GetPositionZ() > 300 || IsInBrainLevel());
}

Unit* YoggSaronTrigger::GetSaraIfAlive()
{
    return IsYoggSaronFight() ? YoggCreature(*bot, 760, NPC_SARA_PHASE_1) : nullptr;
}

Creature* YoggSaronTrigger::Brain() { return IsYoggSaronFight() ? YoggCreature(*bot, 761, NPC_BRAIN) : nullptr; }

bool YoggSaronTrigger::IsPhase2()
{
    auto* boss = IsYoggSaronFight() ? YoggCreature(*bot, 12, NPC_YOGG_SARON) : nullptr;
    return boss && boss->HasAura(SPELL_SHADOW_BARRIER);
}

bool YoggSaronTrigger::IsPhase3()
{
    auto* boss = IsYoggSaronFight() ? YoggCreature(*bot, 12, NPC_YOGG_SARON) : nullptr;
    return boss && !boss->HasAura(SPELL_SHADOW_BARRIER) && bot->IsValidAttackTarget(boss);
}

bool YoggSaronTrigger::IsInBrainLevel() { return bot->GetPositionZ() > 230 && bot->GetPositionZ() < 270; }

bool YoggSaronAvoidCloudTrigger::IsActive()
{
    return GetSaraIfAlive() && !IsInBrainLevel() && !IsPhase2() && !IsPhase3() &&
           bot->FindNearestCreature(NPC_OMINOUS_CLOUD, 11);
}

bool YoggSaronTrigger::GuardianOnMe()
{
    if (!PlayerbotAI::IsTank(bot) || !GetSaraIfAlive() || IsInBrainLevel() || IsPhase2() || IsPhase3())
        return false;
    std::list<Creature*> guardians;
    bot->GetCreatureListWithEntryInGrid(guardians, NPC_GUARDIAN_OF_YS, 100);
    for (auto* add : guardians)
        if (add->IsAlive() && add->InSamePhase(bot) && add->GetVictim() == bot)
            return true;
    return false;
}

bool YoggSaronGuardianPositioningTrigger::IsActive()
{
    return GuardianOnMe() && bot->GetExactDist2d(ULDUAR_YOGG_SARON_MIDDLE) > 2;
}

bool YoggSaronSanityTrigger::IsActive()
{
    if (!IsYoggSaronFight() || IsInBrainLevel() || bot->HasAura(SPELL_BRAIN_LINK) || GuardianOnMe())
        return false;
    auto* sanity = bot->GetAura(SPELL_SANITY);
    auto* well = bot->FindNearestCreature(NPC_SANITY_WELL, 100);
    return sanity && well &&
           (sanity->GetStackAmount() < 40 || (bot->GetDistance(well) < 3 && sanity->GetStackAmount() < 100));
}

bool YoggSaronDeathOrbTrigger::IsActive()
{
    TooCloseToCreatureTrigger danger(botAI);
    return IsPhase2() && !IsInBrainLevel() && danger.TooCloseToCreature(NPC_DEATH_ORB, 10.0f);
}

bool YoggSaronMaladyOfTheMindTrigger::IsActive()
{
    TooCloseToPlayerWithDebuffTrigger danger(botAI);
    return IsPhase2() && !IsInBrainLevel() && botAI->CanMove() &&
           danger.TooCloseToPlayerWithDebuff(SPELL_MALADY_OF_THE_MIND, 15.0f);
}

bool YoggSaronMarkTargetTrigger::IsActive()
{
    return !IsInBrainLevel() && !PlayerbotAI::IsHeal(bot) && (IsPhase2() || IsPhase3());
}

bool YoggSaronBrainLinkTrigger::IsActive() { return IsPhase2() && !IsInBrainLevel() && bot->HasAura(SPELL_BRAIN_LINK); }

Creature* YoggSaronTrigger::AssignedPortal()
{
    if (IsInBrainLevel() || !IsPhase2() || PlayerbotAI::IsTank(bot) || PlayerbotAI::IsHeal(bot))
        return nullptr;
    std::list<Creature*> nearby;
    bot->GetCreatureListWithEntryInGrid(nearby, NPC_DESCEND_INTO_MADNESS, 150);
    std::vector<Creature*> portals;
    for (auto* p : nearby)
        if (p->IsAlive() && p->InSamePhase(bot) && p->HasNpcFlag(UNIT_NPC_FLAG_SPELLCLICK) && p->GetPositionZ() > 300 &&
            bot->CanSeeSpellClickOn(p))
            portals.push_back(p);
    if (portals.empty())
        return nullptr;
    std::sort(portals.begin(), portals.end(), [](auto* a, auto* b) { return a->GetGUID() < b->GetGUID(); });

    std::vector<bool> taken(portals.size());
    std::vector<UldYoggPolicy::Member> members;
    for (auto* ref = bot->GetGroup()->GetFirstMember(); ref; ref = ref->next())
    {
        auto* p = ref->GetSource();
        if (!p || !p->IsAlive() || !p->IsInWorld() || p->GetMap() != bot->GetMap() || !p->InSamePhase(bot) ||
            p->GetPositionZ() <= 300)
            continue;
        if (!YoggActor(*p))
        {
            auto closest = std::min_element(portals.begin(), portals.end(),
                                            [p](auto* a, auto* b) { return p->GetExactDist(a) < p->GetExactDist(b); });
            if (p->GetExactDist(*closest) < 10)
                taken[std::distance(portals.begin(), closest)] = true;
            continue;
        }
        auto* sanity = p->GetAura(SPELL_SANITY);
        if (!sanity || sanity->GetStackAmount() < 40 || PlayerbotAI::IsTank(p) || PlayerbotAI::IsHeal(p) ||
            p->HasAura(SPELL_BRAIN_LINK))
            continue;
        UldYoggPolicy::Member member{p->GetGUID().GetRawValue(), PlayerbotAI::IsMelee(p), {}};
        for (auto* portal : portals)
            member.distances.push_back(p->GetExactDist(portal));
        members.push_back(std::move(member));
    }
    int index = UldYoggPolicy::Assign(bot->GetGUID().GetRawValue(), bot->GetMap()->Is25ManRaid(), members, taken);
    return index < 0 ? nullptr : portals[index];
}

bool YoggSaronMoveToEnterPortalTrigger::IsActive()
{
    auto* p = AssignedPortal();
    return p && bot->GetExactDist(p) > 2;
}

bool YoggSaronUsePortalTrigger::IsActive()
{
    auto* p = AssignedPortal();
    return p && bot->GetExactDist(p) <= 2;
}

bool YoggSaronTrigger::ExitDue()
{
    if (!IsInBrainLevel() || !IsYoggSaronFight())
        return false;
    auto* brain = Brain();
    auto* cast = brain ? brain->GetCurrentSpell(CURRENT_GENERIC_SPELL) : nullptr;
    auto* exit = bot->FindNearestGameObject(GO_FLEE_TO_THE_SURFACE_PORTAL, 200);
    if (!exit || !brain || !cast || cast->GetSpellInfo()->Id != SPELL_INDUCE_MADNESS || IsPhase3())
        return true;
    float yards = bot->GetExactDist(exit);
    return UldYoggPolicy::Leave(std::max(0, cast->GetCastTimeRemaining()), yards * 1.5f, bot->GetSpeed(MOVE_RUN), true,
                                brain->GetHealthPct() <= 30);
}

bool YoggSaronIllusionRoomTrigger::IsActive() { return IsInBrainLevel() && IsPhase2() && !ExitDue(); }

bool YoggSaronMoveToExitPortalTrigger::IsActive() { return ExitDue(); }

bool YoggSaronLunaticGazeTrigger::IsActive()
{
    auto* boss = IsPhase3() ? YoggCreature(*bot, 12, NPC_YOGG_SARON) : nullptr;
    return boss && !IsInBrainLevel() && boss->FindCurrentSpellBySpellId(SPELL_LUNATIC_GAZE_YS);
}

bool YoggSaronPhase3PositioningTrigger::IsActive()
{
    if (!IsPhase3() || IsInBrainLevel() || YoggSaronSanityTrigger(botAI).IsActive())
        return false;
    bool ranged = PlayerbotAI::IsRanged(bot);
    return bot->GetExactDist2d(ranged ? ULDUAR_YOGG_SARON_PHASE_3_RANGED_SPOT : ULDUAR_YOGG_SARON_PHASE_3_MELEE_SPOT) >
           15;
}
