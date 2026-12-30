/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "EncounterMarkers.h"
#include "EquipAction.h"
#include "GenericSpellActions.h"
#include "ICCActions.h"
#include "ICCEncounterContext.h"
#include "ICCShared.h"
#include "ICCTriggers.h"
#include "IccGunshipPolicy.h"
#include "InstanceScript.h"
#include "Multiplier.h"
#include "NearestNpcsValue.h"
#include "ObjectAccessor.h"
#include "Playerbots.h"
#include "RtiValue.h"
#include "SpellAuraEffects.h"
#include "SpellHistory.h"
#include "SpellMgr.h"
#include "Vehicle.h"

bool IccCannonFireAction::Execute(Event /*event*/)
{
    Unit* vehicleBase = bot->GetVehicleBase();
    Vehicle* vehicle = bot->GetVehicle();

    if (!vehicleBase || !vehicle)
        return false;

    Unit* target = FindValidCannonTarget();
    if (!target)
        return false;

    // Use Incinerating Blast when we have enough energy, otherwise Cannon Blast
    static constexpr float ENERGY_THRESHOLD = 90.0f;
    if (vehicleBase->GetPower(POWER_ENERGY) >= ENERGY_THRESHOLD)
    {
        uint32 const blastSpellId = AI_VALUE2(uint32, "vehicle spell id", "incinerating blast");
        if (TryCastCannonSpell(blastSpellId, target, vehicleBase))
            return true;
    }

    uint32 const cannonSpellId = AI_VALUE2(uint32, "vehicle spell id", "cannon blast");
    return TryCastCannonSpell(cannonSpellId, target, vehicleBase);
}

Unit* IccCannonFireAction::FindValidCannonTarget()
{
    // availableTargetsGS is ordered per-faction (earliest = highest priority).
    // For each entry, enumerate all creatures and pick the nearest hostile
    // alive one. FindNearestCreature returns the single closest match which
    // may be a friendly of the same entry on our own ship, causing the entry
    // to be skipped even when a hostile of that entry exists on the enemy
    // ship.
    static constexpr float CANNON_TARGET_RANGE = 150.0f;

    for (size_t i = 0; i < availableTargetsGS.size(); ++i)
    {
        std::list<Creature*> candidates;
        bot->GetCreatureListWithEntryInGrid(candidates, availableTargetsGS[i], CANNON_TARGET_RANGE);

        Unit* best = nullptr;
        float bestDist = FLT_MAX;
        for (Creature* c : candidates)
        {
            if (!c || !c->IsAlive() || !c->IsHostileTo(bot))
                continue;
            float const d = bot->GetExactDist(c);
            if (d < bestDist)
            {
                bestDist = d;
                best = c;
            }
        }

        if (best)
            return best;
    }

    return nullptr;
}

bool IccCannonFireAction::TryCastCannonSpell(uint32 spellId, Unit* target, Unit* vehicleBase)
{
    static constexpr uint32 COOLDOWN_MS = 1000;

    if (botAI->CanCastVehicleSpell(spellId, target) && botAI->CastVehicleSpell(spellId, target))
    {
        vehicleBase->GetSpellHistory()->AddCooldown(spellId, 0, Milliseconds(COOLDOWN_MS));
        return true;
    }

    return false;
}

bool IccGunshipEnterCannonAction::Execute(Event /*event*/)
{
    // Never switch vehicles while already in one
    if (bot->GetVehicle())
        return false;

    // Require rocket pack acquired and equipped before boarding a cannon
    Item* rocketPack = bot->GetItemByEntry(ITEM_GOBLIN_ROCKET_PACK);
    if (!rocketPack || !rocketPack->IsEquipped())
        return false;

    Unit* bestVehicle = FindBestAvailableCannon();
    if (!bestVehicle)
        return false;

    return EnterVehicle(bestVehicle, true);
}

Unit* IccGunshipEnterCannonAction::FindBestAvailableCannon()
{
    Unit* bestVehicle = nullptr;

    GuidVector const npcs = AI_VALUE(GuidVector, "nearest vehicles");
    for (ObjectGuid const& npcGuid : npcs)
    {
        Unit* vehicleBase = botAI->GetUnit(npcGuid);
        if (!IsValidCannon(vehicleBase))
            continue;

        // Prefer the closest valid cannon
        if (!bestVehicle || bot->GetExactDist(vehicleBase) < bot->GetExactDist(bestVehicle))
            bestVehicle = vehicleBase;
    }

    return bestVehicle;
}

bool IccGunshipEnterCannonAction::IsValidCannon(Unit* vehicle)
{
    if (!vehicle)
        return false;

    if (vehicle->HasUnitFlag(UNIT_FLAG_NOT_SELECTABLE))
        return false;

    if (!bot->GetTransport() || vehicle->GetTransport() != bot->GetTransport() || !vehicle->IsFriendlyTo(bot))
        return false;

    if (!vehicle->GetVehicleKit() || !vehicle->GetVehicleKit()->GetAvailableSeatCount())
        return false;

    uint32 const entry = vehicle->GetEntry();
    if (entry != NPC_CANNONA && entry != NPC_CANNONH)
        return false;

    // Frozen or disabled cannon - skip
    if (vehicle->HasAura(SPELL_FROZEN_CANNON) || vehicle->HasAura(SPELL_BELOW_ZERO))
        return false;

    return true;
}

bool IccGunshipEnterCannonAction::EnterVehicle(Unit* vehicleBase, bool moveIfFar)
{
    float const dist = bot->GetDistance(vehicleBase);

    if (dist > INTERACTION_DISTANCE && !moveIfFar)
        return false;

    if (dist > INTERACTION_DISTANCE)
        return MoveTo(vehicleBase);

    botAI->RemoveShapeshift();
    bot->GetMotionMaster()->Clear();
    bot->StopMoving();

    vehicleBase->HandleSpellClick(bot);

    if (!bot->IsOnVehicle(vehicleBase))
        return false;

    // Dismount - bots can enter a vehicle while still mounted
    WorldPacket emptyPacket;
    bot->GetSession()->HandleCancelMountAuraOpcode(emptyPacket);

    return true;
}

IccGunshipRocketJumpAction::GunshipSide IccGunshipRocketJumpAction::DetectShip() const
{
    Unit* cannonA = bot->FindNearestCreature(NPC_CANNONA, 100.0f);
    if (cannonA && cannonA->IsFriendlyTo(bot))
        return GunshipSide::ALLY;

    Unit* cannonH = bot->FindNearestCreature(NPC_CANNONH, 100.0f);
    if (cannonH && cannonH->IsFriendlyTo(bot))
        return GunshipSide::HORDE;

    return GunshipSide::NONE;
}

bool IccGunshipRocketJumpAction::Execute(Event /*event*/)
{
    InstanceScript* instance = bot->GetInstanceScript();
    if (!instance || instance->GetBossState(ICC_BOSS_GUNSHIP) != IN_PROGRESS)
        return false;

    GunshipSide const side = DetectShip();
    if (side == GunshipSide::NONE)
        return false;

    // spell_igb_check_for_players handles actual falls (67335); never correct
    // coordinates or reset the AI. Leave flight and native recovery uninterrupted.
    if (!bot->IsAlive() || bot->IsFalling() || bot->HasAura(SPELL_ROCKET_PACK_USE) ||
        (!bot->GetVehicle() && !bot->GetTransport()))
        return false;

    static constexpr float HOLD_RADIUS = 20.0f;
    static constexpr uint8 SKULL_ICON_INDEX = RtiTargetValue::skullIndex;

    uint32 const mageEntry = (side == GunshipSide::ALLY) ? NPC_KOR_KRON_BATTLE_MAGE : NPC_SKYBREAKER_SORCERER;
    Position const& waitPos = (side == GunshipSide::ALLY) ? ICC_GUNSHIP_ROCKET_JUMP_ALLY2 : ICC_GUNSHIP_ROCKET_JUMP_HORDE_FRIENDLY_POINT;
    Position const& attackPos = (side == GunshipSide::ALLY) ? ICC_GUNSHIP_ROCKET_JUMP_ALLY : ICC_GUNSHIP_ROCKET_JUMP_HORDE;

    bool const isHorde = side == GunshipSide::HORDE;
    auto* friendly = FindNearestFriendlyCannon(side);
    auto* captain = bot->FindNearestCreature(isHorde ? NPC_MURADIN_BRONZEBEARD : NPC_HIGH_OVERLORD_SAURFANG, 150.0f);
    if (!friendly || !friendly->GetTransport() || !captain || !captain->IsAlive() || !captain->IsHostileTo(bot) ||
        !captain->GetTransport() || friendly->GetTransport() == captain->GetTransport())
        return false;
    bool const botOnEnemyShip =
        IccGunshipPolicy::OnEnemyDeck(isHorde, bot->GetTransport() == captain->GetTransport(), bot->GetPositionY());
    if (!botOnEnemyShip && !bot->GetVehicle() && bot->GetTransport() != friendly->GetTransport())
        return false;

    // The portal mages also channel, but only the freeze mage owns 69705 on our cannon.
    Unit* boss = nullptr;
    std::list<Creature*> cannons;
    bot->GetCreatureListWithEntryInGrid(cannons, isHorde ? NPC_CANNONH : NPC_CANNONA, 150.0f);
    for (auto* cannon : cannons)
    {
        if (!cannon || !cannon->IsFriendlyTo(bot) || cannon->GetTransport() != friendly->GetTransport())
            continue;
        auto* freeze = cannon->GetAura(SPELL_BELOW_ZERO);
        auto* mage = freeze ? ObjectAccessor::GetCreature(*bot, freeze->GetCasterGUID()) : nullptr;
        if (mage && mage->GetEntry() == mageEntry && mage->IsAlive() && mage->InSamePhase(bot) &&
            mage->GetTransport() == captain->GetTransport() && bot->IsValidAttackTarget(mage))
        {
            boss = mage;
            break;
        }
    }
    if (auto* party = bot->GetGroup(); party && party->IsLeader(bot->GetGUID()))
        CleanupSkullIcon(SKULL_ICON_INDEX);

    // Assist tank stays on friendly ship to collect and tank adds
    if (!botOnEnemyShip && PlayerbotAI::IsAssistTank(bot))
    {
        GuidVector const npcs = AI_VALUE(GuidVector, "nearest hostile npcs");

        // Find nearest uncollected add near hold position
        Unit* targetAdd = nullptr;
        float closestDist = FLT_MAX;

        for (ObjectGuid const& guid : npcs)
        {
            Unit* unit = botAI->GetUnit(guid);
            if (!unit || !unit->IsAlive())
                continue;

            if (unit->GetExactDist2d(waitPos) > HOLD_RADIUS)
                continue;

            Unit* victim = unit->GetVictim();
            bool alreadyTanked = victim && victim->IsPlayer() && PlayerbotAI::IsTank(victim->ToPlayer());
            if (alreadyTanked)
                continue;

            float dist = bot->GetExactDist2d(unit);
            if (dist < closestDist)
            {
                closestDist = dist;
                targetAdd = unit;
            }
        }

        if (targetAdd)
        {
            IccCastClassTaunt(bot, botAI, targetAdd);
            bot->SetTarget(targetAdd->GetGUID());
            bot->SetFacingToObject(targetAdd);
            Attack(targetAdd);
            return false;
        }

        // No uncollected adds - keep attacking adds targeting us
        for (ObjectGuid const& guid : npcs)
        {
            Unit* unit = botAI->GetUnit(guid);
            if (!unit || !unit->IsAlive())
                continue;

            if (unit->GetExactDist2d(waitPos) > HOLD_RADIUS)
                continue;

            if (unit->GetVictim() == bot)
            {
                bot->SetTarget(unit->GetGUID());
                bot->SetFacingToObject(unit);
                Attack(unit);
                return false;
            }
        }

        // No adds — return to hold position if drifted
        if (bot->GetExactDist2d(waitPos) > HOLD_RADIUS)
        {
            return MoveTo(bot->GetMapId(), waitPos.GetPositionX(), waitPos.GetPositionY(), waitPos.GetPositionZ(),
                          false, false, false, false, MovementPriority::MOVEMENT_NORMAL);
        }

        return false;
    }

    bool const isMainTank = PlayerbotAI::IsMainTank(bot);
    unsigned fury = 0;
    for (uint32 id : {SPELL_BATTLE_FURY2, SPELL_BATTLE_FURY3, SPELL_BATTLE_FURY4, SPELL_BATTLE_FURY5})
        if (auto* aura = captain->GetAura(id))
            fury += IccGunshipPolicy::FuryPercent(id, aura->GetStackAmount());

    using IccGunshipPolicy::Order;
    auto order = IccGunshipPolicy::Decide(
        isMainTank, PlayerbotAI::IsDps(bot) && !PlayerbotAI::IsHeal(bot) && !PlayerbotAI::IsAssistTank(bot),
        botOnEnemyShip, boss != nullptr, !isMainTank && IsMainTankOnEnemyShip(side),
        isMainTank && AnyNonTankAwayFromFriendly(side), fury);
    if (order == Order::Board || order == Order::Return)
    {
        if (bot->GetVehicle())
            return ExitCannonIfSeated();
        if (bot->IsCrowdControlled() || bot->HasUnitState(UNIT_STATE_NOT_MOVE))
            return false;
        if (order == Order::Return && bot->GetVictim() && bot->GetVictim()->GetTransport() == captain->GetTransport())
            bot->AttackStop();

        auto const* info = sSpellMgr->GetSpellInfo(SPELL_ROCKET_PACK_USE);
        float range = info ? info->GetMaxRange(false, bot) - 0.5f : 0.0f;
        auto const& home =
            isHorde ? ICC_GUNSHIP_ROCKET_JUMP_HORDE_FRIENDLY_POINT : ICC_GUNSHIP_ROCKET_JUMP_ALLY_FRIENDLY_POINT;
        auto const& middle =
            isHorde ? ICC_GUNSHIP_ROCKET_JUMP_HORDE_MIDDLE_POINT : ICC_GUNSHIP_ROCKET_JUMP_ALLY_MIDDLE_POINT;
        auto const& finish = order == Order::Return ? home : attackPos;
        auto const& stage = order == Order::Return ? middle : home;
        using IccGunshipPolicy::Leg;
        switch (IccGunshipPolicy::NextLeg(bot->GetExactDist(&finish), bot->GetExactDist(&middle),
                                          bot->GetExactDist(&stage), range))
        {
            case Leg::Finish:
                return UseRocketPack(finish);
            case Leg::Middle:
                return UseRocketPack(middle);
            case Leg::Stage:
                // Walking is only allowed to the take-off point on our current deck.
                return MoveTo(bot->GetMapId(), stage.GetPositionX(), stage.GetPositionY(), stage.GetPositionZ(), false,
                              false, false, false, MovementPriority::MOVEMENT_NORMAL);
            default:
                return false;
        }
    }

    if (isMainTank)
    {
        if (order != Order::Engage)
            return false;
        // On enemy ship. If not captain's victim, force aggro.
        if (captain->GetVictim() != bot)
        {
            IccCastClassTaunt(bot, botAI, captain);
            bot->SetTarget(captain->GetGUID());
            bot->SetFacingToObject(captain);
            Attack(captain);
            return false;
        }

        // Captain's victim: drag boss to 40f-from-friendly-cannon spot on enemy ship
        static constexpr float TANK_OFFSET_FROM_CANNON = 40.0f;
        static constexpr float TANK_POS_TOLERANCE = 3.0f;
        Unit* friendlyCannon = FindNearestFriendlyCannon(side);
        if (friendlyCannon)
        {
            float const cx = friendlyCannon->GetPositionX();
            float const cy = friendlyCannon->GetPositionY();
            float const dirX = attackPos.GetPositionX() - cx;
            float const dirY = attackPos.GetPositionY() - cy;
            float const dirLen = std::sqrt(dirX * dirX + dirY * dirY);
            if (dirLen > 0.1f)
            {
                float const tx = cx + (dirX / dirLen) * TANK_OFFSET_FROM_CANNON;
                float const ty = cy + (dirY / dirLen) * TANK_OFFSET_FROM_CANNON;
                float const tz = bot->GetPositionZ();
                float const dx = bot->GetPositionX() - tx;
                float const dy = bot->GetPositionY() - ty;
                if (IccGunshipPolicy::OnEnemyDeck(isHorde, true, ty) &&
                    std::sqrt(dx * dx + dy * dy) > TANK_POS_TOLERANCE)
                {
                    bot->SetTarget(captain->GetGUID());
                    return MoveTo(bot->GetMapId(), tx, ty, tz, false, false, false, false,
                                  MovementPriority::MOVEMENT_COMBAT);
                }
            }
        }

        bot->SetTarget(captain->GetGUID());
        bot->SetFacingToObject(captain);
        Attack(captain);
        return false;
    }

    if (order == Order::Engage && boss)
    {
        // Explicit player marks take precedence. Focus locally without rewriting raid orders.
        if (auto* party = bot->GetGroup();
            party && party->IsLeader(bot->GetGUID()) && party->GetTargetIcon(SKULL_ICON_INDEX).IsEmpty())
            UpdateBossSkullIcon(boss, SKULL_ICON_INDEX);
        if (!bot->GetVehicle())
            Attack(boss);
        return false;
    }
    else
    {
        // Melee DPS on friendly ship: assist the assist tank on adds it's tanking
        if (PlayerbotAI::IsMelee(bot) && !PlayerbotAI::IsTank(bot))
        {
            if (Group* group = bot->GetGroup())
            {
                for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
                {
                    Player* member = ref->GetSource();
                    if (!member || !member->IsAlive())
                        continue;
                    if (!PlayerbotAI::IsAssistTank(member))
                        continue;
                    Unit* assistTarget = member->GetVictim();
                    if (!assistTarget || !assistTarget->IsAlive())
                        break;
                    if (assistTarget->GetExactDist2d(waitPos) > HOLD_RADIUS)
                        break;
                    bot->SetTarget(assistTarget->GetGUID());
                    bot->SetFacingToObject(assistTarget);
                    Attack(assistTarget);
                    return false;
                }
            }
        }

        // Ranged DPS star-mark axethrower/rifleman for weapon focus fire.
        // Handoff uses the previous star's spot as anchor so the marker
        // doesn't jump to whichever add is closest to the picking bot.
        if (PlayerbotAI::IsRangedDps(bot))
        {
            static constexpr uint8 STAR_ICON_INDEX = RtiTargetValue::starIndex;
            static constexpr float ADD_SEARCH_RANGE = 200.0f;
            uint32 const addEntry = (side == GunshipSide::ALLY)
                ? NPC_KOR_KRON_AXETHROWER : NPC_SKYBREAKER_RIFLEMAN;

            Position& lastStarPos = IcecrownHelpers::IccState(bot->GetInstanceId()).gsbLastStarPos;

            if (Group* group = bot->GetGroup())
            {
                Unit* starTarget = botAI->GetUnit(group->GetTargetIcon(STAR_ICON_INDEX));
                bool const validStar = starTarget && starTarget->IsAlive()
                    && starTarget->GetEntry() == addEntry;

                if (validStar)
                {
                    lastStarPos = Position(starTarget->GetPositionX(),
                                           starTarget->GetPositionY(),
                                           starTarget->GetPositionZ());
                }
                else
                {
                    Position const refPos = (lastStarPos.GetPositionX() != 0.0f || lastStarPos.GetPositionY() != 0.0f)
                        ? lastStarPos
                        : Position(bot->GetPositionX(), bot->GetPositionY(), bot->GetPositionZ());

                    std::list<Creature*> adds;
                    bot->GetCreatureListWithEntryInGrid(adds, addEntry, ADD_SEARCH_RANGE);

                    Unit* nextAdd = nullptr;
                    float bestDist = FLT_MAX;
                    for (Creature* c : adds)
                    {
                        if (!c || !c->IsAlive() || !c->IsHostileTo(bot))
                            continue;
                        float const d = c->GetExactDist(&refPos);
                        if (d < bestDist)
                        {
                            bestDist = d;
                            nextAdd = c;
                        }
                    }

                    if (nextAdd)
                    {
                        if (group->IsLeader(bot->GetGUID()) && group->GetTargetIcon(STAR_ICON_INDEX).IsEmpty())
                            EncounterHelpers::SetBotEncounterIcon(bot, group, STAR_ICON_INDEX, nextAdd->GetGUID());
                        lastStarPos = Position(nextAdd->GetPositionX(),
                                               nextAdd->GetPositionY(),
                                               nextAdd->GetPositionZ());
                        starTarget = nextAdd;
                    }
                    else
                    {
                        starTarget = nullptr;
                    }
                }

                if (starTarget)
                {
                    context->GetValue<std::string>("rti")->Set("star");
                    if (!bot->GetVehicle())
                        Attack(starTarget);
                }
            }
        }
    }

    return false;
}

bool IccGunshipRocketJumpAction::IsMainTankOnEnemyShip(GunshipSide side) const
{
    Group* group = bot->GetGroup();
    if (!group)
        return false;

    bool const horde = side == GunshipSide::HORDE;
    auto* captain = bot->FindNearestCreature(horde ? NPC_MURADIN_BRONZEBEARD : NPC_HIGH_OVERLORD_SAURFANG, 150.0f);
    auto* tank = captain && captain->GetVictim() ? captain->GetVictim()->ToPlayer() : nullptr;
    return tank && tank->GetGroup() == group && tank->IsAlive() && tank->IsInWorld() &&
           tank->FindMap() == bot->FindMap() && tank->InSamePhase(bot) && PlayerbotAI::IsMainTank(tank) &&
           captain->GetTransport() &&
           IccGunshipPolicy::OnEnemyDeck(horde, tank->GetTransport() == captain->GetTransport(), tank->GetPositionY());
}

bool IccGunshipRocketJumpAction::AnyNonTankAwayFromFriendly(GunshipSide side) const
{
    auto* group = bot->GetGroup();
    if (!group || !bot->GetTransport())
        return false;
    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        auto* member = ref->GetSource();
        if (!member || member == bot || !member->IsInWorld() || !member->IsAlive() ||
            member->FindMap() != bot->FindMap() || !member->InSamePhase(bot) || PlayerbotAI::IsTank(member))
            continue;
        if (IccGunshipPolicy::OnEnemyDeck(side == GunshipSide::HORDE, member->GetTransport() == bot->GetTransport(),
                                          member->GetPositionY()))
            return true;
    }
    return false;
}

bool IccGunshipRocketJumpAction::ExitCannonIfSeated()
{
    Vehicle* vehicle = bot->GetVehicle();
    if (!vehicle)
        return false;

    VehicleSeatEntry const* seat = vehicle->GetSeatForPassenger(bot);
    if (!seat || !seat->CanEnterOrExit())
        return false;

    WorldPacket packet;
    bot->GetSession()->HandleRequestVehicleExit(packet);
    return true;
}

Item* IccGunshipRocketJumpAction::FindRocketPack() const
{
    return bot->GetItemByEntry(ITEM_GOBLIN_ROCKET_PACK);
}

bool IccGunshipRocketJumpAction::UseRocketPack(Position const& destination)
{
    auto* rocketPack = FindRocketPack();
    auto const* info = sSpellMgr->GetSpellInfo(SPELL_ROCKET_PACK_USE);
    if (!rocketPack || !rocketPack->IsEquipped() || !info || !bot->GetSession() || bot->GetVehicle() ||
        !bot->GetTransport() || bot->IsFalling() || bot->HasAura(SPELL_ROCKET_PACK_USE) ||
        !bot->HasAura(SPELL_ROCKET_PACK_USEABLE) || bot->IsNonMeleeSpellCast(true) ||
        bot->CanUseItem(rocketPack) != EQUIP_ERR_OK || !bot->GetSpellHistory()->IsReady(info, rocketPack->GetEntry()) ||
        bot->GetSpellHistory()->HasGlobalCooldown(info) ||
        bot->GetExactDist(&destination) > info->GetMaxRange(false, bot))
        return false;

    // Throttle rocket pack use to prevent mid-air re-jump spam
    static constexpr uint32 ROCKET_PACK_COOLDOWN_MS = 2500;
    auto& lastRocketPackUse = IcecrownHelpers::IccState(bot->GetInstanceId()).gsbLastRocketPackUse;
    uint32 const now = getMSTime();
    auto const it = lastRocketPackUse.find(bot->GetGUID());
    bool const onCooldown = it != lastRocketPackUse.end() &&
                            getMSTimeDiff(it->second, now) < ROCKET_PACK_COOLDOWN_MS;

    if (onCooldown)
        return false;

    // Settle bot before firing rocket pack - moving bots tend to misfire mid-stride
    if (bot->isMoving())
    {
        bot->GetMotionMaster()->Clear();
        bot->StopMoving();
        return true;
    }

    uint8 bagIndex = rocketPack->GetBagSlot();
    uint8 slot = rocketPack->GetSlot();
    uint8 castCount = 1;
    uint32 spellId = SPELL_ROCKET_PACK_USE;
    ObjectGuid itemGuid = rocketPack->GetGUID();
    uint32 glyphIndex = 0;
    uint8 castFlags = 0;

    WorldPacket packet(CMSG_USE_ITEM);
    packet << bagIndex << slot << castCount << spellId << itemGuid << glyphIndex << castFlags;
    packet << uint32(TARGET_FLAG_DEST_LOCATION);
    packet.appendPackGUID(0);
    packet << destination.GetPositionX() << destination.GetPositionY() << destination.GetPositionZ();

    bot->GetSession()->HandleUseItemOpcode(packet);
    lastRocketPackUse[bot->GetGUID()] = now;
    return true;
}

Unit* IccGunshipRocketJumpAction::FindNearestFriendlyCannon(GunshipSide side) const
{
    if (side == GunshipSide::NONE)
        return nullptr;

    uint32 const cannonEntry = (side == GunshipSide::ALLY) ? NPC_CANNONA : NPC_CANNONH;
    Unit* cannon = bot->FindNearestCreature(cannonEntry, 300.0f);
    if (cannon && cannon->IsFriendlyTo(bot))
        return cannon;
    return nullptr;
}

bool IccGunshipRocketJumpAction::CleanupSkullIcon(uint8 skullIconIndex)
{
    Group* group = bot->GetGroup();
    if (!group)
        return false;

    ObjectGuid const currentSkullTarget = group->GetTargetIcon(skullIconIndex);
    if (currentSkullTarget.IsEmpty())
        return false;

    Unit* skullTarget = ObjectAccessor::GetUnit(*bot, currentSkullTarget);
    if (skullTarget && !skullTarget->IsAlive() &&
        (skullTarget->GetEntry() == NPC_KOR_KRON_BATTLE_MAGE || skullTarget->GetEntry() == NPC_SKYBREAKER_SORCERER))
        EncounterHelpers::SetBotEncounterIcon(bot, group, skullIconIndex, ObjectGuid::Empty);

    return false;
}

bool IccGunshipRocketJumpAction::UpdateBossSkullIcon(Unit* boss, uint8 skullIconIndex)
{
    Group* group = bot->GetGroup();
    if (!group)
        return false;

    if (group->GetTargetIcon(skullIconIndex) != boss->GetGUID())
        EncounterHelpers::SetBotEncounterIcon(bot, group, skullIconIndex, boss->GetGUID());

    return false;
}

bool IccGunshipRocketPackSetupAction::isUseful() { return AI_VALUE(IccGunshipState, "icc gunship state").Prepare; }

bool IccGunshipRocketPackSetupAction::Execute(Event /*event*/)
{
    if (bot->IsInCombat() || !AI_VALUE(IccGunshipState, "icc gunship state").Prepare)
        return false;

    Item* pack = FindRocketPack();
    if (!pack)
        return AcquireRocketPack();

    return !pack->IsEquipped() && EquipRocketPack();
}

Item* IccGunshipRocketPackSetupAction::FindRocketPack() const
{
    return bot->GetItemByEntry(ITEM_GOBLIN_ROCKET_PACK);
}

bool IccGunshipRocketPackSetupAction::AcquireRocketPack()
{
    static constexpr uint32 ZAFOD_GOSSIP_MENU_ID = 10885;
    static constexpr uint32 ZAFOD_GOSSIP_OPTION = 0;

    ObjectGuid const zafodGuid = AI_VALUE(IccGunshipState, "icc gunship state").Zafod;
    Unit* zafod = botAI->GetUnit(zafodGuid);
    if (!zafod || !zafod->IsAlive() || !bot->GetTransport() || zafod->GetTransport() != bot->GetTransport())
        return false;

    if (bot->GetDistance(zafod) > INTERACTION_DISTANCE)
        return MoveTo(bot->GetMapId(), zafod->GetPositionX(), zafod->GetPositionY(), zafod->GetPositionZ(),
                      false, false, false, false, MovementPriority::MOVEMENT_NORMAL);

    bot->GetMotionMaster()->Clear();
    bot->StopMoving();
    bot->SetFacingToObject(zafod);

    WorldPacket gossipHello(CMSG_GOSSIP_HELLO);
    gossipHello << zafodGuid;
    bot->GetSession()->HandleGossipHelloOpcode(gossipHello);

    WorldPacket gossipSelect(CMSG_GOSSIP_SELECT_OPTION);
    gossipSelect << zafodGuid;
    gossipSelect << uint32(ZAFOD_GOSSIP_MENU_ID) << uint32(ZAFOD_GOSSIP_OPTION);
    bot->GetSession()->HandleGossipSelectOptionOpcode(gossipSelect);
    bool const acquired = FindRocketPack() != nullptr;
    context->GetValue<IccGunshipState>("icc gunship state")->Reset();
    return acquired;
}

bool IccGunshipRocketPackSetupAction::EquipRocketPack()
{
    EquipAction* equipAction = dynamic_cast<EquipAction*>(botAI->GetAiObjectContext()->GetAction("equip"));
    if (!equipAction)
        return false;

    ItemIds ids;
    ids.insert(ITEM_GOBLIN_ROCKET_PACK);
    equipAction->EquipItems(ids);
    Item* pack = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_BODY);
    bool const equipped = pack && pack->GetEntry() == ITEM_GOBLIN_ROCKET_PACK;
    context->GetValue<IccGunshipState>("icc gunship state")->Reset();
    return equipped;
}
