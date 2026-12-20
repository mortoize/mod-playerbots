/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ICCENCOUNTERCONTEXT_H
#define PLAYERBOTS_ICCENCOUNTERCONTEXT_H

#include <memory>
#include <vector>

#include "ICCBpcPolicy.h"
#include "ObjectGuid.h"

class Creature;
class Player;
class PlayerbotAI;

enum IccInstanceData : uint32
{
    ICC_BOSS_GUNSHIP = 2,
    ICC_BOSS_BLOOD_PRINCES = 7,
    ICC_GUID_KELESETH = 19,
    ICC_GUID_TALDARAM = 20,
    ICC_GUID_VALANAR = 21
};

struct IccBpcGroupState
{
    uint32 EvaluatedMs = 0;
    ObjectGuid MainTank;
    ObjectGuid KelesethTank;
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

IccBpcBotState IccCalculateBpcState(PlayerbotAI* botAI);
IccGunshipState IccCalculateGunshipState(PlayerbotAI* botAI);
Creature* IccGetPrince(Player* bot, uint32 data);

#endif
