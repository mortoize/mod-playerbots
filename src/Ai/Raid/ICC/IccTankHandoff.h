/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ICC_TANK_HANDOFF_H
#define PLAYERBOTS_ICC_TANK_HANDOFF_H

class Player;
class PlayerbotAI;
class Unit;

bool IccTryTankHandoff(PlayerbotAI& ai, Unit& boss);
bool IccNeedsTankHandoff(Player& candidate, Unit& boss);
bool IccProtectCurrentTank(Player& bot, Unit& boss);

#endif
