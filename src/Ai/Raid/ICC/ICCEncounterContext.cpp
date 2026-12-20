/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "ICCEncounterContext.h"

#include <algorithm>
#include <list>

#include "Creature.h"
#include "GameTime.h"
#include "Group.h"
#include "ICCScripts.h"
#include "ICCTriggers.h"
#include "InstanceScript.h"
#include "Item.h"
#include "Log.h"
#include "Map.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "Playerbots.h"
#include "Timer.h"
#include "Transport.h"

namespace
{
constexpr uint32 bpcCacheMs = 200;
constexpr float bpcFloorZ = 361.18222f;
constexpr float vortexSpacing = 13.0f;

bool IsMemberHere(Player* member, Player* bot)
{
    return member && member->IsInWorld() && member->IsAlive() && member->GetMap() == bot->GetMap();
}

std::shared_ptr<IccBpcGroupState const> GetGroupState(Player* bot, Group* group)
{
    auto& cache = IcecrownHelpers::IccState(bot->GetInstanceId()).bpcGroups;
    uint32 const now = getMSTime();
    auto const cached = cache.find(group->GetGUID());
    if (cached != cache.end() && getMSTimeDiff(cached->second->EvaluatedMs, now) < bpcCacheMs)
        return cached->second;

    auto state = std::make_shared<IccBpcGroupState>();
    state->EvaluatedMs = now;
    auto const previous = cached != cache.end() ? cached->second : nullptr;
    Creature* keleseth = IccGetPrince(bot, ICC_GUID_KELESETH);
    Creature* taldaram = IccGetPrince(bot, ICC_GUID_TALDARAM);
    Creature* valanar = IccGetPrince(bot, ICC_GUID_VALANAR);
    if (!keleseth || !taldaram || !valanar)
        return nullptr;

    state->Keleseth = keleseth->GetGUID();
    state->Taldaram = taldaram->GetGUID();
    state->Valanar = valanar->GetGUID();
    state->MainTank = PlayerbotAI::GetMainTankGuid(group);
    state->EmpoweredVortex = valanar->HasUnitState(UNIT_STATE_CASTING) &&
                             (valanar->FindCurrentSpellBySpellId(SPELL_EMPOWERED_SHOCK_VORTEX1) ||
                              valanar->FindCurrentSpellBySpellId(SPELL_EMPOWERED_SHOCK_VORTEX2) ||
                              valanar->FindCurrentSpellBySpellId(SPELL_EMPOWERED_SHOCK_VORTEX3) ||
                              valanar->FindCurrentSpellBySpellId(SPELL_EMPOWERED_SHOCK_VORTEX4));

    std::vector<Player*> tanks;
    std::vector<IccBpcPolicy::Ranged> ranged;
    std::vector<Player*> rangedMembers;
    bool mainTankPresent = false;
    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* member = ref->GetSource();
        if (!IsMemberHere(member, bot))
            continue;

        mainTankPresent = mainTankPresent || member->GetGUID() == state->MainTank;
        if (member->GetGUID() != state->MainTank && PlayerbotAI::IsTank(member))
            tanks.push_back(member);

        if (previous && member->GetGUID() == previous->KelesethTank && member->GetGUID() != state->MainTank &&
            (PlayerbotAI::IsTank(member) || !GET_PLAYERBOT_AI(member)))
            state->KelesethTank = member->GetGUID();

        if (!GET_PLAYERBOT_AI(member) || !PlayerbotAI::IsRangedDps(member))
            continue;

        Aura* prison = GET_PLAYERBOT_AI(member)->GetAura("Shadow Prison", member, false, true);
        if (prison && prison->GetStackAmount() > 18)
            continue;

        unsigned const priority = member->getClass() == CLASS_HUNTER ? 0 : member->getClass() == CLASS_DRUID ? 1 : 2;
        ranged.push_back({member->GetGUID().GetRawValue(), member->GetPositionX(), member->GetPositionY(),
                          member->GetPositionZ(), priority});
        rangedMembers.push_back(member);
    }

    std::sort(tanks.begin(), tanks.end(),
              [](Player const* left, Player const* right) { return left->GetGUID() < right->GetGUID(); });
    if (!mainTankPresent)
    {
        state->MainTank = tanks.empty() ? ObjectGuid::Empty : tanks.front()->GetGUID();
        if (!tanks.empty())
            tanks.erase(tanks.begin());
        if (state->KelesethTank == state->MainTank)
            state->KelesethTank.Clear();
    }
    if (previous)
        for (Player* tank : tanks)
            if (tank->GetGUID() == previous->KelesethTank)
                state->KelesethTank = tank->GetGUID();

    Player* victim = keleseth->GetVictim() ? keleseth->GetVictim()->ToPlayer() : nullptr;
    if (IsMemberHere(victim, bot) && group->IsMember(victim->GetGUID()) && victim->GetGUID() != state->MainTank &&
        (PlayerbotAI::IsTank(victim) || !GET_PLAYERBOT_AI(victim)))
        state->KelesethTank = victim->GetGUID();

    if (state->KelesethTank.IsEmpty() && !tanks.empty())
        state->KelesethTank = tanks.front()->GetGUID();

    std::list<Creature*> creatures;
    valanar->GetCreatureListWithEntryInGrid(
        creatures,
        std::vector<uint32>{NPC_DARK_NUCLEUS, NPC_SHOCK_VORTEX, NPC_BALL_OF_FLAME, NPC_BALL_OF_INFERNO_FLAME,
                            NPC_KINETIC_BOMB1, NPC_KINETIC_BOMB2, NPC_KINETIC_BOMB3, NPC_KINETIC_BOMB4},
        120.0f);
    std::vector<IccBpcPolicy::Bomb> bombs;
    IccBpcPolicy::BlockedLines blocked;
    for (Creature* creature : creatures)
    {
        if (!creature->IsAlive() || !creature->IsInWorld())
            continue;

        switch (creature->GetEntry())
        {
            case NPC_DARK_NUCLEUS:
                state->Nuclei.push_back(creature->GetGUID());
                break;
            case NPC_SHOCK_VORTEX:
                state->Vortices.push_back(creature->GetGUID());
                break;
            case NPC_BALL_OF_FLAME:
                state->Flames.push_back(creature->GetGUID());
                break;
            case NPC_BALL_OF_INFERNO_FLAME:
                state->Infernos.push_back(creature->GetGUID());
                break;
            default:
                state->AllBombs.push_back(creature->GetGUID());
                if (!creature->HasUnitFlag(UNIT_FLAG_NOT_SELECTABLE))
                {
                    bombs.push_back({creature->GetGUID().GetRawValue(), creature->GetPositionX(),
                                     creature->GetPositionY(), creature->GetPositionZ()});
                    for (Player* member : rangedMembers)
                        if (member->GetExactDist(creature) <= 80.0f && !member->IsWithinLOSInMap(creature))
                            blocked.emplace(creature->GetGUID().GetRawValue(), member->GetGUID().GetRawValue());
                }
                break;
        }
    }

    state->Bombs =
        IccBpcPolicy::AssignBombs(bombs, ranged, previous ? previous->Bombs : IccBpcPolicy::Assignments{}, blocked);
    if (!previous || previous->MainTank != state->MainTank || previous->KelesethTank != state->KelesethTank ||
        previous->Bombs != state->Bombs)
    {
        LOG_DEBUG(
            "playerbots",
            "[ICC BPC] unix={} tms={} map={} instance={} difficulty={} group={} MT={} Keleseth={} bombAssignments={}",
            GameTime::GetGameTime().count(), now, ICC_MAP_ID, bot->GetInstanceId(),
            uint32(bot->GetMap()->GetDifficulty()), group->GetGUID().ToString(), state->MainTank.ToString(),
            state->KelesethTank.ToString(), state->Bombs.size());
        for (auto const& [bomb, owner] : state->Bombs)
            LOG_DEBUG("playerbots", "[ICC BPC] unix={} tms={} instance={} bomb={} owner={}",
                      GameTime::GetGameTime().count(), now, bot->GetInstanceId(), bomb, owner);
    }
    std::erase_if(
        cache, [now](auto const& entry) { return getMSTimeDiff(entry.second->EvaluatedMs, now) > ICC_RESET_GRACE_MS; });
    cache[group->GetGUID()] = state;
    return state;
}
}  // namespace

Creature* IccGetPrince(Player* bot, uint32 data)
{
    if (!bot || bot->GetMapId() != ICC_MAP_ID)
        return nullptr;

    InstanceScript* instance = bot->GetInstanceScript();
    return instance ? instance->GetCreature(data) : nullptr;
}

IccBpcBotState IccCalculateBpcState(PlayerbotAI* botAI)
{
    IccBpcBotState state;
    Player* bot = botAI->GetBot();
    if (!bot || !bot->IsInWorld() || bot->GetMapId() != ICC_MAP_ID || !bot->GetGroup())
        return state;

    InstanceScript* instance = bot->GetInstanceScript();
    if (!instance || instance->GetBossState(ICC_BOSS_BLOOD_PRINCES) != IN_PROGRESS)
        return state;

    state.Group = GetGroupState(bot, bot->GetGroup());
    if (!state.Group)
        return state;

    state.MainTank = state.Group->MainTank == bot->GetGUID();
    state.KelesethTank = state.Group->KelesethTank == bot->GetGUID();
    if (state.MainTank)
    {
        Creature* valanar = IccGetPrince(bot, ICC_GUID_VALANAR);
        Creature* taldaram = IccGetPrince(bot, ICC_GUID_TALDARAM);
        for (ObjectGuid const& guid : state.Group->Nuclei)
            if (Unit* nucleus = botAI->GetUnit(guid))
                if (bot->GetExactDist2d(nucleus) < 30.0f || (valanar && valanar->GetExactDist2d(nucleus) < 30.0f) ||
                    (taldaram && taldaram->GetExactDist2d(nucleus) < 30.0f))
                    state.NucleusNearMainTank = true;
    }
    for (auto const& [bombGuid, ownerGuid] : state.Group->Bombs)
        if (ownerGuid == bot->GetGUID().GetRawValue())
            if (Unit* bomb = botAI->GetUnit(ObjectGuid(bombGuid)))
                if (bomb->IsAlive() && bomb->GetPositionZ() - bpcFloorZ <= 35.0f)
                    state.Bomb = bomb->GetGUID();

    for (ObjectGuid const& guid : state.Group->Vortices)
        if (Unit* vortex = botAI->GetUnit(guid))
            if (vortex->IsAlive() && bot->GetExactDist2d(vortex) < vortexSpacing)
                state.AvoidVortex = true;

    if (state.Group->EmpoweredVortex && !state.MainTank && !state.KelesethTank)
        for (GroupReference* ref = bot->GetGroup()->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->GetSource();
            if (IsMemberHere(member, bot) && member != bot && bot->GetExactDist2d(member) < vortexSpacing)
                state.Spread = true;
        }

    for (ObjectGuid const& guid : state.Group->Flames)
        if (Unit* flame = botAI->GetUnit(guid))
            if (flame->GetVictim() == bot)
                state.FlameTarget = true;

    Creature* taldaram = IccGetPrince(bot, ICC_GUID_TALDARAM);
    for (ObjectGuid const& guid : state.Group->Infernos)
        if (Unit* flame = botAI->GetUnit(guid))
        {
            if (flame->GetVictim() == bot)
                state.FlameTarget = true;
            else if (!state.MainTank && !state.KelesethTank && state.Bomb.IsEmpty() &&
                     bot->getClass() != CLASS_HUNTER && taldaram && flame->GetExactDist2d(taldaram) > 2.0f &&
                     flame->GetExactDist2d(taldaram) <= 10.0f)
                state.FlameSoak = true;
        }

    return state;
}

IccGunshipState IccCalculateGunshipState(PlayerbotAI* botAI)
{
    IccGunshipState state;
    Player* bot = botAI->GetBot();
    if (!bot || !bot->IsInWorld() || bot->GetMapId() != ICC_MAP_ID)
        return state;

    InstanceScript* instance = bot->GetInstanceScript();
    if (!instance)
        return state;

    EncounterState const encounter = instance->GetBossState(ICC_BOSS_GUNSHIP);
    if (encounter == DONE)
        return state;

    state.InProgress = encounter == IN_PROGRESS;
    Item* pack = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_BODY);
    state.Equipped = pack && pack->GetEntry() == ITEM_GOBLIN_ROCKET_PACK;
    Unit* vehicle = bot->GetVehicleBase();
    state.InCannon =
        state.InProgress && vehicle && (vehicle->GetEntry() == NPC_CANNONA || vehicle->GetEntry() == NPC_CANNONH);
    if (!bot->GetTransport())
        return state;

    std::list<Creature*> candidates;
    bot->GetCreatureListWithEntryInGrid(candidates, std::vector<uint32>{NPC_ZAFOD_BOOMBOX, NPC_CANNONA, NPC_CANNONH},
                                        150.0f);
    Creature* nearest = nullptr;
    for (Creature* candidate : candidates)
    {
        if (!candidate->IsAlive() || candidate->GetTransport() != bot->GetTransport() || !candidate->IsFriendlyTo(bot))
            continue;

        if (candidate->GetEntry() == NPC_ZAFOD_BOOMBOX)
        {
            if (!nearest || bot->GetExactDist(candidate) < bot->GetExactDist(nearest))
                nearest = candidate;
        }
        else if (state.Equipped && !vehicle && PlayerbotAI::IsDps(bot) && !candidate->HasAura(SPELL_BELOW_ZERO))
            state.CannonReady = true;
    }

    if (nearest && !state.Equipped && !bot->IsInCombat())
    {
        state.Zafod = nearest->GetGUID();
        state.Prepare = true;
    }

    return state;
}
