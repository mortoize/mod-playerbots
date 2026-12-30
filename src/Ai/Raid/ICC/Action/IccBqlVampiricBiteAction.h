/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ICC_BQL_VAMPIRIC_BITE_ACTION_H
#define PLAYERBOTS_ICC_BQL_VAMPIRIC_BITE_ACTION_H

#include "AttackAction.h"

class Group;
class Player;

class IccBqlVampiricBiteAction : public AttackAction
{
public:
    IccBqlVampiricBiteAction(PlayerbotAI* botAI) : AttackAction(botAI, "icc bql vampiric bite") {}
    bool Execute(Event event) override;

    Player* FindBestBiteTarget(Group* group);
    bool IsInvalidTarget(Player* player);
    bool MoveTowardsTarget(Player* target);
    bool CastVampiricBite(Player* target);
};

#endif
