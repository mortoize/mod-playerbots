/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ICCENCOUNTERCONTEXT_H
#define PLAYERBOTS_ICCENCOUNTERCONTEXT_H

#include "ICCBpcPolicy.h"
#include "ObjectGuid.h"
#include "Position.h"
#include <map>
#include <memory>
#include <set>
#include <vector>

class Creature;
class Player;
class PlayerbotAI;

enum IccInstanceData : uint32
{
    ICC_BOSS_GUNSHIP = 2,
    ICC_BOSS_BLOOD_PRINCES = 7,
    ICC_BOSS_VALITHRIA = 10,
    ICC_BOSS_LICH_KING = 12,
    ICC_GUID_KELESETH = 19,
    ICC_GUID_TALDARAM = 20,
    ICC_GUID_VALANAR = 21
};

struct IccBpcGroupState
{
    uint32 EvaluatedMs = 0;
    ObjectGuid MainTank;
    ObjectGuid KelesethTank;
    ObjectGuid TaldaramTank;
    ObjectGuid Raid;
    IccBpcPolicy::PrinceTanks Tanks() const
    {
        return {MainTank.GetRawValue(), KelesethTank.GetRawValue(), TaldaramTank.GetRawValue()};
    }
    ObjectGuid Keleseth;
    ObjectGuid Taldaram;
    ObjectGuid Valanar;
    IccBpcPolicy::Assignments Bombs;
    std::vector<ObjectGuid> AllBombs;
    std::vector<ObjectGuid> Nuclei;
    std::vector<ObjectGuid> Vortices;
    std::vector<ObjectGuid> Flames;
    std::vector<ObjectGuid> Infernos;
    bool EmpoweredVortex = false;
};

struct IccBpcBotState
{
    std::shared_ptr<IccBpcGroupState const> Group;
    ObjectGuid Bomb;
    bool MainTank = false;
    bool KelesethTank = false;
    bool TaldaramTank = false;
    bool TankDuty() const { return MainTank || KelesethTank || TaldaramTank; }
    bool NucleusNearMainTank = false;
    bool AvoidVortex = false;
    bool Spread = false;
    bool FlameTarget = false;
    bool FlameSoak = false;
};

struct IccGunshipState
{
    ObjectGuid Zafod;
    bool Prepare = false;
    bool InProgress = false;
    bool Equipped = false;
    bool CannonReady = false;
    bool InCannon = false;
};

struct IccLichKingPlague
{
    ObjectGuid Add;
    ObjectGuid Dispeller;
    int32 NextTickMs = 0;
    bool Ready = false;
};

struct IccLichKingGroupState
{
    uint32 EvaluatedMs = 0;
    uint32 Phase = 0;
    ObjectGuid Boss;
    ObjectGuid MainTank;
    ObjectGuid NominatedTank;
    ObjectGuid AddTank;
    ObjectGuid BossVictim;
    std::vector<ObjectGuid> InfestTargets;
    std::map<ObjectGuid, ObjectGuid> AddOwners;
    std::map<ObjectGuid, ObjectGuid> SphereOwners;
    std::vector<ObjectGuid> VileSpirits;
    std::vector<ObjectGuid> Defiles;
    int VileSlot = -1;
    ObjectGuid Enrage;
    ObjectGuid Hunter;
    std::map<ObjectGuid, IccLichKingPlague> Plagues;
};

struct IccLichKingBotState
{
    std::shared_ptr<IccLichKingGroupState const> Group;
    ObjectGuid Dispel;
    ObjectGuid Terenas;
    ObjectGuid Warden;
    ObjectGuid HeroicTerenas;
    bool DefileDanger = false;
};

IccLichKingBotState IccCalculateLichKingState(PlayerbotAI* botAI);
struct IccValithriaGroupState
{
    uint32 EvaluatedMs = 0;
    ObjectGuid Dragon;
    std::set<ObjectGuid> Outside;
    std::set<ObjectGuid> Healers;
    std::map<ObjectGuid, ObjectGuid> Portals;
    std::map<ObjectGuid, Position> PortalPositions;
    bool RaidEmergency = false;
};

struct IccValithriaBotState
{
    std::shared_ptr<IccValithriaGroupState const> Group;
    ObjectGuid Portal;
    bool Outside = false;
    bool HealDragon = false;
};

IccValithriaBotState IccCalculateValithriaState(PlayerbotAI* botAI);
bool IccBpcCanTank(Player* bot, IccBpcGroupState const& state);
IccBpcBotState IccCalculateBpcState(PlayerbotAI* botAI);
IccGunshipState IccCalculateGunshipState(PlayerbotAI* botAI);
Creature* IccGetPrince(Player* bot, uint32 data);

char const* IccBombSpell(Player const& player);
#endif
