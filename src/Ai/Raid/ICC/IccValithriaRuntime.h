/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ICC_VALITHRIA_RUNTIME_H
#define PLAYERBOTS_ICC_VALITHRIA_RUNTIME_H

class Creature;
class Player;
class PlayerbotAI;
struct IccValithriaBotState;

IccValithriaBotState IccRefreshValithriaPortal(PlayerbotAI* ai);
Creature* IccLiveValithriaHealTarget(Player& healer, IccValithriaBotState const& state);
bool IccValithriaPortalAvailable(Creature& portal);

#endif
