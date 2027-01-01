/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <iterator>

#include "EncounterMarkers.h"
#include "GenericSpellActions.h"
#include "ICCActions.h"
#include "ICCShared.h"
#include "ICCTriggers.h"
#include "IccMarrowgarPolicy.h"
#include "InstanceScript.h"
#include "Map.h"
#include "Multiplier.h"
#include "NativeMapParty.h"
#include "NearestNpcsValue.h"
#include "ObjectAccessor.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "Playerbots.h"
#include "RtiValue.h"
#include "Vehicle.h"
#include "WorldSession.h"

// Lord Marrowgar

namespace
{
namespace Lm = IccMarrowgarPolicy;

bool OnMarrowgar(Player& player, Unit* boss)
{
    // icecrown_citadel.h defines DATA_LORD_MARROWGAR as slot zero.
    auto* instance = player.GetInstanceScript();
    return player.GetMapId() == 631 && instance && instance->GetBossState(0) == IN_PROGRESS && boss &&
           boss->GetEntry() == 36612 && boss->IsInWorld() && boss->IsAlive() && boss->IsInCombat() &&
           boss->GetMap() == player.GetMap() && boss->InSamePhase(&player) && player.GetGroup();
}

bool FreeLmActor(Player& player)
{
    auto* ai = sPlayerbotsMgr.GetLifecycleAI(&player);
    auto guid = player.GetGUID();
    return ai && player.IsInWorld() && player.IsAlive() && !player.IsDuringRemoveFromWorld() &&
           !player.IsBeingTeleported() && player.GetSession() && !player.GetSession()->IsLoggingOut() &&
           player.GetSession()->GetSessionOrigin() == SessionOrigin::Headless && !player.GetVehicle() &&
           !player.GetCharmerGUID() && !player.HasAura(SPELL_LM_IMPALED) && !player.IsCrowdControlled() &&
           !ai->GetSupportState().IsPaused() && !ai->GetSupportState().Intent() && !ai->GetSupportState().DueIntent() &&
           !PlayerbotAdmin::IsBlocked(guid) && !PlayerbotAdmin::IsHeld(guid) && !PlayerbotAdmin::IsSaving(guid);
}

Lm::Rescuer ObserveRescuer(Player& player, Unit& boss, ObjectGuid main)
{
    auto const guid = player.GetGUID();
    Lm::Rescuer actor{};
    actor.Guid = guid.GetRawValue();
    actor.Headless = player.GetSession() && player.GetSession()->GetSessionOrigin() == SessionOrigin::Headless;
    if (!actor.Headless || !FreeLmActor(player) || !boss.IsInCombatWith(&player) ||
        boss.GetExactDist2d(&player) >= 150.0f)
        return actor;

    actor.Available = true;
    actor.Damage = PlayerbotAI::IsDps(&player);
    actor.Tank = guid == main || PlayerbotAI::IsTank(&player);
    actor.Healer = PlayerbotAI::IsHeal(&player);
    actor.Victim = boss.GetVictim() == &player;
    actor.Melee = PlayerbotAI::IsMelee(&player);
    return actor;
}

std::vector<Player*> PickBoneStormRangedTargets(Player* bot, Unit& boss)
{
    auto roster = EncounterHelpers::CurrentNativeTankSource(bot);
    if (!roster || roster->Members.size() > 25)
        return {};

    std::vector<Player*> ranged;
    for (auto const& row : roster->Members)
    {
        auto actor = ObserveRescuer(*row.Actor, boss, roster->Main);
        if (Lm::CanRescue(actor) && !actor.Melee)
            ranged.push_back(row.Actor);
    }

    // The core charges one of the farthest two players in 25, or the farthest player in 10.
    std::sort(ranged.begin(), ranged.end(), [](Player const* left, Player const* right)
    {
        bool const hunter = left->getClass() == CLASS_HUNTER;
        if (hunter != (right->getClass() == CLASS_HUNTER))
            return hunter;
        return left->GetGUID() < right->GetGUID();
    });
    std::size_t const limit = bot->GetMap()->Is25ManRaid() ? 2 : 1;
    if (ranged.size() > limit)
        ranged.resize(limit);
    return ranged;
}
}  // namespace

// True if any coldflame line sits within 10f of the anchor position.
// Used to widen the tank's "stay-put" tolerance so AvoidAoe can move them
// off the line without IccLmTankPositionAction dragging them back.
static bool ColdflameNearAnchor(Player* bot, Position const& anchor, float leash)
{
    std::list<Creature*> coldflames;
    bot->GetCreatureListWithEntryInGrid(coldflames, NPC_COLDFLAME, 200.0f);
    for (Creature* c : coldflames)
        if (c->GetExactDist2d(anchor.GetPositionX(), anchor.GetPositionY()) < leash)
            return true;
    return false;
}

bool IccLmTankPositionAction::Execute(Event /*event*/)
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "lord marrowgar");
    if (!OnMarrowgar(*bot, boss) || !FreeLmActor(*bot))
        return false;

    bool const isBossInBoneStorm = botAI->GetAura("Bone Storm", boss) != nullptr;
    float const maxDistanceThreshold = 3.0f;

    if (isBossInBoneStorm)
    {
        std::vector<Player*> const rangedTargets = PickBoneStormRangedTargets(bot, *boss);
        if (std::find(rangedTargets.begin(), rangedTargets.end(), bot) != rangedTargets.end())
        {
            float const anchorDist = bot->GetExactDist2d(ICC_LM_BONE_STORM_AT_POSITION.GetPositionX(),
                                                         ICC_LM_BONE_STORM_AT_POSITION.GetPositionY());

            float const bossDist = bot->GetExactDist2d(boss);
            float const proximityTrigger = 20.0f;
            float const leash = 10.0f;

            // Boss too close or standing in coldflame: reposition within leash from anchor
            bool const bossNear = bossDist < proximityTrigger;
            bool const inColdflame = [&]()
            {
                std::list<Creature*> coldflames;
                bot->GetCreatureListWithEntryInGrid(coldflames, NPC_COLDFLAME, 4.0f);
                return !coldflames.empty();
            }();

            if (bossNear || inColdflame)
            {
                // Try eight candidate offsets from the anchor at the leash radius;
                // pick first one that is far from boss and clear of coldflames.
                float bestX = bot->GetPositionX();
                float bestY = bot->GetPositionY();
                float bestScore = -1.0f;
                bool found = false;

                for (int i = 0; i < 8; ++i)
                {
                    float const angle = (float)i * (float)M_PI / 4.0f;
                    float const cx = ICC_LM_BONE_STORM_AT_POSITION.GetPositionX() + std::cos(angle) * leash;
                    float const cy = ICC_LM_BONE_STORM_AT_POSITION.GetPositionY() + std::sin(angle) * leash;

                    float const dx = cx - boss->GetPositionX();
                    float const dy = cy - boss->GetPositionY();
                    float const distToBoss = std::sqrt(dx * dx + dy * dy);

                    std::list<Creature*> coldflames;
                    bot->GetCreatureListWithEntryInGrid(coldflames, NPC_COLDFLAME, 200.0f);
                    bool hitColdflame = false;
                    for (Creature* c : coldflames)
                    {
                        if (c->GetExactDist2d(cx, cy) < 4.0f)
                        {
                            hitColdflame = true;
                            break;
                        }
                    }
                    if (hitColdflame)
                        continue;

                    if (distToBoss > bestScore)
                    {
                        bestScore = distToBoss;
                        bestX = cx;
                        bestY = cy;
                        found = true;
                    }
                }

                if (found)
                    return MoveTo(bot->GetMapId(), bestX, bestY, ICC_LM_BONE_STORM_AT_POSITION.GetPositionZ(), false,
                                  false, false, false, MovementPriority::MOVEMENT_COMBAT);
            }

            if (anchorDist > maxDistanceThreshold)
                return MoveTo(bot->GetMapId(), ICC_LM_BONE_STORM_AT_POSITION.GetPositionX(),
                              ICC_LM_BONE_STORM_AT_POSITION.GetPositionY(),
                              ICC_LM_BONE_STORM_AT_POSITION.GetPositionZ(), false, false, false, false,
                              MovementPriority::MOVEMENT_COMBAT);
            return true;
        }

        float const tankLeash =
            ColdflameNearAnchor(bot, ICC_LM_TANK_POSITION, 10.0f) ? 10.0f : maxDistanceThreshold;

        if (PlayerbotAI::IsMainTank(bot))
        {
            float const distance =
                bot->GetExactDist2d(ICC_LM_TANK_POSITION.GetPositionX(), ICC_LM_TANK_POSITION.GetPositionY());
            if (distance > tankLeash)
                return MoveTowardPosition(ICC_LM_TANK_POSITION, maxDistanceThreshold);
            return false;
        }

        if (PlayerbotAI::IsAssistTank(bot))
        {
            float const distance =
                bot->GetExactDist2d(ICC_LM_TANK_POSITION.GetPositionX(), ICC_LM_TANK_POSITION.GetPositionY());
            if (distance > tankLeash)
                return MoveTo(bot->GetMapId(), ICC_LM_TANK_POSITION.GetPositionX(),
                              ICC_LM_TANK_POSITION.GetPositionY(), ICC_LM_TANK_POSITION.GetPositionZ(), false, false,
                              false, false, MovementPriority::MOVEMENT_COMBAT);
            return false;
        }

        // Non-tanks: if too far from mid position, move toward it
        float const distance =
            bot->GetExactDist2d(ICC_LM_MID_POSITION.GetPositionX(), ICC_LM_MID_POSITION.GetPositionY());
        if (distance > 35.0f)
            return MoveTowardPosition(ICC_LM_MID_POSITION, 15.0f);

        return false;
    }

    float const tankLeash =
        ColdflameNearAnchor(bot, ICC_LM_TANK_POSITION, 10.0f) ? 10.0f : maxDistanceThreshold;

    if (botAI->HasAggro(boss) && PlayerbotAI::IsMainTank(bot) && boss->GetVictim() == bot)
    {
        float const distance =
            bot->GetExactDist2d(ICC_LM_TANK_POSITION.GetPositionX(), ICC_LM_TANK_POSITION.GetPositionY());

        if (distance > tankLeash)
            return MoveTowardPosition(ICC_LM_TANK_POSITION, maxDistanceThreshold);
    }

    if (PlayerbotAI::IsAssistTank(bot))
    {
        float const distance =
            bot->GetExactDist2d(ICC_LM_TANK_POSITION.GetPositionX(), ICC_LM_TANK_POSITION.GetPositionY());

        if (distance > tankLeash)
            return MoveTo(bot->GetMapId(), ICC_LM_TANK_POSITION.GetPositionX(), ICC_LM_TANK_POSITION.GetPositionY(),
                          ICC_LM_TANK_POSITION.GetPositionZ(), false, false, false, false,
                          MovementPriority::MOVEMENT_COMBAT);

        if (distance < maxDistanceThreshold)
        {
            bot->SetFacingToObject(boss);
            return true;
        }
    }

    return false;
}

bool IccLmTankPositionAction::MoveTowardPosition(Position const& position, float incrementSize)
{
    float moveX;
    float moveY;
    if (!IccStepToward(bot, position, incrementSize, moveX, moveY))
        return false;

    return MoveTo(bot->GetMapId(), moveX, moveY, bot->GetPositionZ(), false, false, false, false,
                  MovementPriority::MOVEMENT_COMBAT);
}

bool IccSpikeAction::Execute(Event /*event*/)
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "lord marrowgar");
    if (!OnMarrowgar(*bot, boss) || !FreeLmActor(*bot))
        return false;

    bool const isBossInBoneStorm = botAI->GetAura("Bone Storm", boss) != nullptr;
    std::vector<Unit*> const spikes = FindAliveSpikes();

    if (!spikes.empty())
    {
        HandleSpikeMarking(spikes, boss);
        return HandleSpikeAssignment(spikes, boss);
    }

    HandleNoSpikesMarking(boss);

    // Melee non-tanks in front of boss should reposition
    if (!isBossInBoneStorm && boss->GetVictim() != bot && boss->isInFront(bot) && PlayerbotAI::IsMelee(bot) &&
        PlayerbotAI::IsDps(bot) && !PlayerbotAI::IsTank(bot) && !PlayerbotAI::IsHeal(bot) &&
        !PlayerbotAI::IsMainTank(bot))
    {
        Position const safePosition = {-390.6757f, 2230.5283f, 0.0f};
        float const distance = bot->GetExactDist2d(safePosition.GetPositionX(), safePosition.GetPositionY());
        if (distance > 3.0f)
            return MoveTowardPosition(safePosition, 3.0f);
    }

    return false;
}

std::vector<Unit*> IccSpikeAction::FindAliveSpikes()
{
    // All difficulty variants — AzerothCore spawns a different entry per difficulty mode.
    // The core uses a passive vehicle for each trapped player. Check the passenger before each assignment.
    std::vector<Creature*> const found = IccGetCreaturesByEntries(bot,
        {NPC_SPIKE1, NPC_SPIKE1_10H, NPC_SPIKE1_25N, NPC_SPIKE1_25H,
         NPC_SPIKE2, NPC_SPIKE2_10H, NPC_SPIKE2_25N, NPC_SPIKE2_25H,
         NPC_SPIKE3, NPC_SPIKE3_10H, NPC_SPIKE3_25N, NPC_SPIKE3_25H},
        200.0f);
    std::vector<Unit*> spikes;
    for (auto* spike : found)
    {
        Player* passenger = GetSpikeVictim(spike);
        if (passenger && passenger->IsAlive() && passenger->GetGroup() == bot->GetGroup() &&
            passenger->HasAura(SPELL_LM_IMPALED) && passenger->IsOnVehicle(spike) && spike->InSamePhase(bot))
            spikes.push_back(spike);
    }
    return spikes;
}

bool IccSpikeAction::HandleSpikeMarking(std::vector<Unit*> const& spikes, Unit* boss)
{
    Group* group = bot->GetGroup();
    if (!group || !EncounterHelpers::MayMarkEncounter(*bot))
        return false;

    static uint8 const Icons[] = {RtiTargetValue::skullIndex, RtiTargetValue::crossIndex, RtiTargetValue::starIndex};

    std::vector<ObjectGuid> aliveSpikeGuids;
    aliveSpikeGuids.reserve(spikes.size());
    for (Unit* spike : spikes)
        aliveSpikeGuids.push_back(spike->GetGUID());

    for (uint8 const iconIdx : Icons)
    {
        ObjectGuid const iconGuid = group->GetTargetIcon(iconIdx);
        if (iconGuid.IsEmpty())
            continue;
        if (std::find(aliveSpikeGuids.begin(), aliveSpikeGuids.end(), iconGuid) != aliveSpikeGuids.end())
            continue;

        Unit* marked = botAI->GetUnit(iconGuid);
        if (marked && !marked->IsAlive())
            EncounterHelpers::SetBotEncounterIcon(bot, group, iconIdx, ObjectGuid::Empty);
    }

    // Check if the only spike left is a tank spike
    Player* firstSpikeVictim = spikes.size() == 1 ? GetSpikeVictim(spikes[0]) : nullptr;
    bool const onlyTankSpike =
        firstSpikeVictim && (PlayerbotAI::IsTank(firstSpikeVictim) || PlayerbotAI::IsMainTank(firstSpikeVictim));

    if (onlyTankSpike)
    {
        // Skull on spike, Cross on boss
        if (group->GetTargetIcon(RtiTargetValue::skullIndex) != spikes[0]->GetGUID())
            EncounterHelpers::SetBotEncounterIcon(bot, group, RtiTargetValue::skullIndex, spikes[0]->GetGUID());

        if (group->GetTargetIcon(RtiTargetValue::crossIndex) != boss->GetGUID())
            EncounterHelpers::SetBotEncounterIcon(bot, group, RtiTargetValue::crossIndex, boss->GetGUID());

        if (!group->GetTargetIcon(RtiTargetValue::starIndex).IsEmpty())
            EncounterHelpers::SetBotEncounterIcon(bot, group, RtiTargetValue::starIndex, ObjectGuid::Empty);

        return true;
    }

    // Clear icon slots beyond the current spike count
    for (size_t i = spikes.size(); i < sizeof(Icons); ++i)
    {
        if (!group->GetTargetIcon(Icons[i]).IsEmpty())
            EncounterHelpers::SetBotEncounterIcon(bot, group, Icons[i], ObjectGuid::Empty);
    }

    // Assign Skull/Cross/Star to each alive spike
    for (size_t i = 0; i < spikes.size() && i < sizeof(Icons); ++i)
    {
        uint8 const iconIdx = Icons[i];
        if (group->GetTargetIcon(iconIdx) != spikes[i]->GetGUID())
            EncounterHelpers::SetBotEncounterIcon(bot, group, iconIdx, spikes[i]->GetGUID());
    }

    return true;
}

bool IccSpikeAction::HandleNoSpikesMarking(Unit* boss)
{
    Group* group = bot->GetGroup();
    if (!group || !EncounterHelpers::MayMarkEncounter(*bot))
        return false;

    // Clear cross and star
    for (uint8 const iconIdx : {uint8(6), uint8(0)})
    {
        if (!group->GetTargetIcon(iconIdx).IsEmpty())
            EncounterHelpers::SetBotEncounterIcon(bot, group, iconIdx, ObjectGuid::Empty);
    }

    // Skull on boss
    if (group->GetTargetIcon(RtiTargetValue::skullIndex) != boss->GetGUID())
        EncounterHelpers::SetBotEncounterIcon(bot, group, RtiTargetValue::skullIndex, boss->GetGUID());

    // Human-led groups retain their own target preferences.
    context->GetValue<std::string>("rti")->Set("skull");
    return true;
}

bool IccSpikeAction::HandleSpikeAssignment(std::vector<Unit*> const& spikes, Unit* boss)
{
    Group* group = bot->GetGroup();
    if (!group)
        return false;

    auto roster = EncounterHelpers::CurrentNativeTankSource(bot);
    if (!roster || roster->Members.size() > 25)
        return false;
    auto const self = ObserveRescuer(*bot, *boss, roster->Main);
    if (!Lm::CanRescue(self))
        return false;

    auto attack = [&](Unit* target, std::size_t index)
    {
        if (index < std::size(ICC_BUCKET_MARKERS) &&
            group->GetTargetIcon(ICC_BUCKET_MARKERS[index].icon) == target->GetGUID() &&
            EncounterHelpers::MayMarkEncounter(*bot))
            context->GetValue<std::string>("rti")->Set(IccRtiNameForBucket(index));
        Attack(target);
    };

    if (self.Melee)
    {
        Unit* best = nullptr;
        float nearest = Lm::MeleeRange;
        std::size_t chosen = 0;
        for (std::size_t i = 0; i < spikes.size(); ++i)
        {
            auto* spike = spikes[i];
            auto* victim = GetSpikeVictim(spike);
            float const distance = bot->GetExactDist2d(spike);
            if (!victim || distance >= nearest || !bot->IsValidAttackTarget(spike) || !bot->IsWithinLOSInMap(spike))
                continue;
            bool const tank = victim->GetGUID() == roster->Main || PlayerbotAI::IsTank(victim);
            // isInFront takes radians. Use the full front half, not a distance in yards.
            if (!Lm::PreferMelee(distance, nearest, tank, boss->isInFront(spike), IsSpikeInColdFlame(spike)))
                continue;
            nearest = distance;
            best = spike;
            chosen = i;
        }
        if (best)
            attack(best, chosen);
        else if (spikes.size() == 1)
        {
            auto* victim = GetSpikeVictim(spikes.front());
            if (victim && (victim->GetGUID() == roster->Main || PlayerbotAI::IsTank(victim)))
                attack(boss, 1);
        }
        return false;
    }

    std::vector<Lm::Rescuer> party;
    party.reserve(roster->Members.size());
    for (auto const& row : roster->Members)
        party.push_back(ObserveRescuer(*row.Actor, *boss, roster->Main));
    auto index = Lm::RangedSpike(party, self.Guid, spikes.size());
    if (index && bot->IsValidAttackTarget(spikes[*index]) && bot->IsWithinLOSInMap(spikes[*index]))
        attack(spikes[*index], *index);
    return false;
}

bool IccSpikeAction::MoveTowardPosition(Position const& position, float incrementSize)
{
    float moveX;
    float moveY;
    if (!IccStepToward(bot, position, incrementSize, moveX, moveY))
        return false;

    return MoveTo(bot->GetMapId(), moveX, moveY, bot->GetPositionZ(), false, false, false, false,
                  MovementPriority::MOVEMENT_COMBAT);
}

Player* IccSpikeAction::GetSpikeVictim(Unit* spike)
{
    // Spike holds player via vehicle; GetVictim() is unreliable (NPC not in combat)
    if (Vehicle* veh = spike->GetVehicleKit())
    {
        for (auto const& [seatId, seatInfo] : veh->Seats)
        {
            if (Unit* passenger = ObjectAccessor::GetUnit(*spike, seatInfo.Passenger.Guid))
                return passenger->ToPlayer();
        }
    }
    return nullptr;
}

bool IccSpikeAction::IsSpikeInColdFlame(Unit* spike)
{
    float const checkRadius = 6.0f;
    std::list<Creature*> coldflames;
    spike->GetCreatureListWithEntryInGrid(coldflames, NPC_COLDFLAME, checkRadius);
    return !coldflames.empty();
}
