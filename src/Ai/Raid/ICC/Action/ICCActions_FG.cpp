/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <limits>

#include "GenericSpellActions.h"
#include "ICCActions.h"
#include "ICCScripts.h"
#include "ICCTriggers.h"
#include "IccTankAndSporePolicy.h"
#include "IccTankHandoff.h"
#include "InstanceScript.h"
#include "Multiplier.h"
#include "NearestNpcsValue.h"
#include "ObjectAccessor.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "Playerbots.h"
#include "RtiValue.h"
#include "Vehicle.h"
#include "WorldSession.h"

// Festergut
bool IccFestergutGroupPositionAction::Execute(Event /*event*/)
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "festergut");
    if (!boss)
        return false;

    if (PlayerbotAI::IsTank(bot))
    {
        if (IccTryTankHandoff(*botAI, *boss))
            return true;

        if (bot->GetExactDist2d(ICC_FESTERGUT_TANK_POSITION) > 5.0f)
            return MoveTo(bot->GetMapId(), ICC_FESTERGUT_TANK_POSITION.GetPositionX(),
                          ICC_FESTERGUT_TANK_POSITION.GetPositionY(), ICC_FESTERGUT_TANK_POSITION.GetPositionZ(), false,
                          false, false, true, MovementPriority::MOVEMENT_NORMAL);

        return false;
    }

    // Check for spores in the group
    if (HasSporesInGroup())
        return false;

    // No spore, no goo dodge - melee stack on main tank.
    if (PlayerbotAI::IsMelee(bot))
    {
        Unit* mainTank = boss->GetVictim();
        if (mainTank && mainTank->IsPlayer() && mainTank->ToPlayer()->GetGroup() == bot->GetGroup() &&
            PlayerbotAI::IsTank(mainTank->ToPlayer()) && bot->GetExactDist2d(mainTank) > 3.0f)
            return MoveTo(bot->GetMapId(), mainTank->GetPositionX(), mainTank->GetPositionY(),
                          mainTank->GetPositionZ(), false, false, false, true,
                          MovementPriority::MOVEMENT_NORMAL);
        return false;
    }

    // Position non-tank ranged and healers
    return PositionNonTankMembers();
}

bool IccFestergutGroupPositionAction::HasSporesInGroup()
{
    return IccAnyGroupMemberHasAura(bot, SPELL_GAS_SPORE);
}

bool IccFestergutGroupPositionAction::PositionNonTankMembers()
{
    // Only position ranged and healers without spores
    if (!(PlayerbotAI::IsRanged(bot) || PlayerbotAI::IsHeal(bot)))
        return false;

    Group* group = bot->GetGroup();
    if (!group)
        return false;

    int32 positionIndex = CalculatePositionIndex(group);
    if (positionIndex == -1)
        return false;

    // Position calculation parameters
    constexpr float tankToBossAngle = 4.58f;
    constexpr float minBossDistance = 15.0f;
    constexpr float spreadDistance = 10.0f;
    constexpr int32 columnsPerRow = 6;

    // Calculate grid position
    int32 row = positionIndex / columnsPerRow;
    int32 col = positionIndex % columnsPerRow;

    // Calculate base position
    float xOffset = (col - 2) * spreadDistance;                // Center around tank position
    float yOffset = minBossDistance + (row * spreadDistance);  // Each row further back

    // Add zigzag offset for odd rows
    if (row % 2 == 1)
        xOffset += spreadDistance / 2.0f;

    // Rotate position based on tank-to-boss angle
    float finalX =
        ICC_FESTERGUT_TANK_POSITION.GetPositionX() + (cos(tankToBossAngle) * yOffset - sin(tankToBossAngle) * xOffset);
    float finalY =
        ICC_FESTERGUT_TANK_POSITION.GetPositionY() + (sin(tankToBossAngle) * yOffset + cos(tankToBossAngle) * xOffset);
    float finalZ = ICC_FESTERGUT_TANK_POSITION.GetPositionZ();

    // Update Z coordinate
    bot->UpdateAllowedPositionZ(finalX, finalY, finalZ);

    // Move if not in position
    if (bot->GetExactDist2d(finalX, finalY) > 3.0f)
        return MoveTo(bot->GetMapId(), finalX, finalY, finalZ, false, false, false, true,
                      MovementPriority::MOVEMENT_COMBAT);

    return false;
}

int32 IccFestergutGroupPositionAction::CalculatePositionIndex(Group* group)
{
    std::vector<ObjectGuid> healerGuids;
    std::vector<ObjectGuid> rangedDpsGuids;
    std::vector<ObjectGuid> hunterGuids;

    // Collect all eligible members with their GUIDs
    for (GroupReference* itr = group->GetFirstMember(); itr != nullptr; itr = itr->next())
    {
        Player* member = itr->GetSource();
        if (!member || !member->IsAlive() || PlayerbotAI::IsTank(member))
            continue;

        ObjectGuid memberGuid = member->GetGUID();

        if (PlayerbotAI::IsHeal(member))
            healerGuids.push_back(memberGuid);
        else if (PlayerbotAI::IsRanged(member))
        {
            if (member->getClass() == CLASS_HUNTER)
                hunterGuids.push_back(memberGuid);
            else
                rangedDpsGuids.push_back(memberGuid);
        }
    }

    // Sort GUIDs for consistent ordering across all bots
    std::sort(healerGuids.begin(), healerGuids.end());
    std::sort(rangedDpsGuids.begin(), rangedDpsGuids.end());
    std::sort(hunterGuids.begin(), hunterGuids.end());

    ObjectGuid botGuid = bot->GetGUID();

    // Find which group this bot belongs to
    auto healerIt = std::find(healerGuids.begin(), healerGuids.end(), botGuid);
    auto rangedIt = std::find(rangedDpsGuids.begin(), rangedDpsGuids.end(), botGuid);
    auto hunterIt = std::find(hunterGuids.begin(), hunterGuids.end(), botGuid);

    // Calculate global position index considering group constraints
    int32 const healerRows = 2;
    int32 const columnsPerRow = 6;

    // Healers: rows 0-1 (first two rows)
    if (healerIt != healerGuids.end())
    {
        int32 healerIndex = static_cast<int32>(std::distance(healerGuids.begin(), healerIt));

        // Ensure healers only occupy first two rows
        if (healerIndex < healerRows * columnsPerRow)
            return healerIndex;

        // If too many healers, overflow to later rows but keep them early
        return healerIndex;  // Will be in row = index / 6, col = index % 6
    }

    // Non-hunter ranged DPS: can be any row (no strict restriction)
    if (rangedIt != rangedDpsGuids.end())
    {
        int32 rangedIndex = static_cast<int32>(std::distance(rangedDpsGuids.begin(), rangedIt));

        // Start after all healers, then fill remaining spots
        return static_cast<int32>(healerGuids.size()) + rangedIndex;
    }

    // Hunters: never in 1st row (row 0)
    if (hunterIt != hunterGuids.end())
    {
        int32 hunterIndex = static_cast<int32>(std::distance(hunterGuids.begin(), hunterIt));

        // Calculate how many non-healer positions are before this hunter position
        int32 baseOffset = static_cast<int32>(healerGuids.size()) + static_cast<int32>(rangedDpsGuids.size());

        // Each row of hunters starts at positions that are multiples of columnsPerRow
        // To avoid row 0, skip first column slots reserved for healers/non-hunters
        return baseOffset + hunterIndex;
    }

    return -1;
}

bool IccFestergutSporeAction::Execute(Event /*event*/)
{
    auto* instance = bot->GetInstanceScript();
    auto* boss = instance ? instance->GetCreature(4) : nullptr;
    if (!boss || boss->GetEntry() != 36626 || !boss->IsAlive() || instance->GetBossState(4) != IN_PROGRESS ||
        !bot->GetGroup() || !bot->GetSession() || bot->GetSession()->GetSessionOrigin() != SessionOrigin::Headless ||
        PlayerbotAI::IsTank(bot) || bot->GetCharmerGUID() || bot->HasUnitState(UNIT_STATE_LOST_CONTROL) ||
        botAI->GetSupportState().IsPaused() || botAI->GetSupportState().Intent() ||
        botAI->GetSupportState().DueIntent())
        return false;

    auto info = FindSporedPlayers();
    if (info.sporedPlayers.empty())
        return false;

    Position pos = DetermineTargetPosition(info, CalculateSpreadPosition());
    if (bot->GetExactDist(pos) <= 1.5f)
        return false;

    return MoveTo(bot->GetMapId(), pos.GetPositionX(), pos.GetPositionY(), pos.GetPositionZ(), false, false, false,
                  true, MovementPriority::MOVEMENT_FORCED);
}

Position IccFestergutSporeAction::CalculateSpreadPosition()
{
    if (GooNear(ICC_FESTERGUT_RANGED_SPORE) && !GooNear(ICC_FESTERGUT_RANGED_SPORE_2))
        return ICC_FESTERGUT_RANGED_SPORE_2;

    return ICC_FESTERGUT_RANGED_SPORE;
}

IccFestergutSporeAction::SporeInfo IccFestergutSporeAction::FindSporedPlayers()
{
    SporeInfo info;
    auto* group = bot->GetGroup();
    if (!group)
        return info;

    for (auto const& slot : group->GetMemberSlots())
    {
        auto* member = ObjectAccessor::GetPlayer(*bot, slot.guid);
        if (!member || !member->GetSession() || !member->IsAlive() || !member->IsInWorld() ||
            member->GetGroup() != group || !member->InSamePhase(bot) || member->IsBeingTeleported() ||
            member->GetCharmerGUID() || !member->HasAura(SPELL_GAS_SPORE))
            continue;

        info.sporedPlayers.push_back(member);
    }
    return info;
}

bool IccFestergutSporeAction::GooNear(Position const& pos)
{
    constexpr float gooDangerRadius = 12.0f;

    for (Position const& goo : IcecrownHelpers::ActiveGooPositions(bot->GetMap()->GetInstanceId(), 8000))
    {
        float dx = pos.GetPositionX() - goo.GetPositionX();
        float dy = pos.GetPositionY() - goo.GetPositionY();
        if (dx * dx + dy * dy < gooDangerRadius * gooDangerRadius)
            return true;
    }
    return false;
}

Position IccFestergutSporeAction::DetermineTargetPosition(SporeInfo const& info, Position const& spread)
{
    using namespace IccTankAndSporePolicy;
    auto point = [](Position const& p) { return Point{p.GetPositionX(), p.GetPositionY()}; };
    auto* instance = bot->GetInstanceScript();
    auto* boss = instance ? instance->GetCreature(4) : nullptr;
    auto* tank = boss && boss->GetVictim() ? boss->GetVictim()->ToPlayer() : nullptr;
    Point melee = tank && tank->GetGroup() == bot->GetGroup() && PlayerbotAI::IsTank(tank)
                      ? point(tank->GetPosition())
                      : point(ICC_FESTERGUT_MELEE_SPORE);
    std::vector<Carrier> carriers;
    float seconds = 12.0f;
    for (auto* unit : info.sporedPlayers)
    {
        auto* member = unit->ToPlayer();
        auto* aura = unit->GetAura(SPELL_GAS_SPORE);
        if (!member || !member->GetSession() || !aura || aura->GetDuration() <= 0)
            continue;

        auto guid = member->GetGUID();
        auto* ai = sPlayerbotsMgr.GetLifecycleAI(member);
        bool movable =
            ai && member->GetSession()->GetSessionOrigin() == SessionOrigin::Headless && !PlayerbotAI::IsTank(member) &&
            !member->HasUnitState(UNIT_STATE_ROOT | UNIT_STATE_LOST_CONTROL) && !ai->GetSupportState().IsPaused() &&
            !ai->GetSupportState().Intent() && !ai->GetSupportState().DueIntent() && !PlayerbotAdmin::IsBlocked(guid) &&
            !PlayerbotAdmin::IsHeld(guid) && !PlayerbotAdmin::IsSaving(guid);
        auto time = std::max(0.0f, aura->GetDuration() / 1000.0f - 0.5f);
        seconds = std::min(seconds, time);
        carriers.push_back(
            {guid.GetRawValue(), point(member->GetPosition()), movable, time * member->GetSpeed(MOVE_RUN)});
    }

    std::vector<Point> ranged;
    for (auto const& spot : {ICC_FESTERGUT_RANGED_SPORE, ICC_FESTERGUT_RANGED_SPORE_2})
        if (!GooNear(spot))
            ranged.push_back(point(spot));

    bool meleeSafe = !GooNear(Position(melee.X, melee.Y, spread.GetPositionZ()));
    auto stations = Stations(carriers, melee, ranged, meleeSafe);
    auto preferred = PlayerbotAI::IsMelee(bot) && meleeSafe ? melee : point(spread);
    if (!bot->HasAura(SPELL_GAS_SPORE))
    {
        auto unsafe = [&](Station const& station)
        { return GooNear(Position(station.Location.X, station.Location.Y, spread.GetPositionZ())); };
        if (std::any_of(stations.begin(), stations.end(), [&](Station const& station) { return !unsafe(station); }))
            std::erase_if(stations, unsafe);
    }
    auto pos = Destination(stations, bot->GetGUID().GetRawValue(), point(bot->GetPosition()), preferred,
                           seconds * bot->GetSpeed(MOVE_RUN));
    return Position(pos.X, pos.Y, spread.GetPositionZ());
}

bool IccFestergutAvoidMalleableGooAction::Execute(Event /*event*/)
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "festergut");
    if (!boss)
        return false;

    // Tanks hold aggro at the fixed tank spot - never dodge.
    if (PlayerbotAI::IsTank(bot))
        return false;

    // Festergut heroic - Putricide throws Malleable Goo from the balcony at
    // random non-tank players. The impact is a triggered cast with no cast bar
    // and no DynamicObject, so the IccPutricideListenerScript stamps the target's
    // position into IcecrownHelpers::malleableGooImpacts at OnSpellCast time.
    // Any bot within 12yd of an active impact must flee; danger persists 8s.
    // Once a bot dodges, we return true (blocking group-position) until the
    // impact expires so the bot doesn't immediately re-enter the danger zone.
    constexpr float gooDangerRadius = 12.0f;

    float botX = bot->GetPositionX();
    float botY = bot->GetPositionY();
    float botZ = bot->GetPositionZ();
    ObjectGuid botGuid = bot->GetGUID();

    std::vector<Position> goos = IcecrownHelpers::ActiveGooPositions(bot->GetMap()->GetInstanceId(), 8000);
    bool botInDanger = false;
    for (Position const& goo : goos)
    {
        float dx = botX - goo.GetPositionX();
        float dy = botY - goo.GetPositionY();
        if (dx * dx + dy * dy < gooDangerRadius * gooDangerRadius)
            botInDanger = true;
    }

    if (!botInDanger)
    {
        // Already safe. Return false so DPS/heal rotations can still fire -
        // the multiplier blocks repositioning actions during the wait window
        // via festergutGooWaitUntil so the bot stays put without idling.
        return false;
    }

    // Keep 10yd between fleeing bots. During spore phase melee stack at the
    // tank spot, so we ignore melee allies (the tank/melee pile would reject
    // every nearby candidate). When no spore is active, melee also spread.
    constexpr float botSpacing = 10.0f;
    bool const sporeActive = IccAnyGroupMemberHasAura(bot, SPELL_GAS_SPORE);

    std::vector<Position> alliesToSpace;
    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* itr = group->GetFirstMember(); itr != nullptr; itr = itr->next())
        {
            Player* member = itr->GetSource();
            if (!member || !member->IsAlive() || member->GetGUID() == botGuid)
                continue;
            if (sporeActive && PlayerbotAI::IsMelee(member))
                continue;
            alliesToSpace.push_back(member->GetPosition());
        }
    }

    constexpr int angleSteps = 24;
    float const radii[] = {13.0f, 16.0f, 20.0f};
    float bestScore = -1.0f;
    float bestX = botX;
    float bestY = botY;
    bool found = false;

    // Per-bot preferred flee angle - stable across ticks, distinct per GUID -
    // so stacked bots fan out into different sectors instead of converging.
    float preferredAngle = (botGuid.GetCounter() % angleSteps) * (2.0f * float(M_PI) / angleSteps);
    constexpr float angleBias = 3.0f;

    for (float r : radii)
    {
        for (int i = 0; i < angleSteps; ++i)
        {
            float a = (2.0f * float(M_PI) * i) / angleSteps;
            float cx = botX + std::cos(a) * r;
            float cy = botY + std::sin(a) * r;

            float minGooDistSq = std::numeric_limits<float>::max();
            bool safe = true;
            for (Position const& g : goos)
            {
                float gdx = cx - g.GetPositionX();
                float gdy = cy - g.GetPositionY();
                float d2 = gdx * gdx + gdy * gdy;
                if (d2 < gooDangerRadius * gooDangerRadius)
                {
                    safe = false;
                    break;
                }
                if (d2 < minGooDistSq)
                    minGooDistSq = d2;
            }
            if (!safe)
                continue;

            bool tooCloseToAlly = false;
            for (Position const& a2 : alliesToSpace)
            {
                float adx = cx - a2.GetPositionX();
                float ady = cy - a2.GetPositionY();
                if (adx * adx + ady * ady < botSpacing * botSpacing)
                {
                    tooCloseToAlly = true;
                    break;
                }
            }
            if (tooCloseToAlly)
                continue;

            if (!bot->IsWithinLOS(cx, cy, botZ))
                continue;

            float travel = std::sqrt((cx - botX) * (cx - botX) + (cy - botY) * (cy - botY));
            float score = std::sqrt(minGooDistSq) - travel * 0.1f + std::cos(a - preferredAngle) * angleBias;

            if (score > bestScore)
            {
                bestScore = score;
                bestX = cx;
                bestY = cy;
                found = true;
            }
        }
        if (found)
            break;
    }

    if (found)
    {
        return MoveTo(bot->GetMapId(), bestX, bestY, botZ, false, false, false, false,
                      MovementPriority::MOVEMENT_COMBAT);
    }

    return false;
}
