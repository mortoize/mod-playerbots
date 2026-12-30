/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_HOR_NATIVE_H
#define PLAYERBOTS_HOR_NATIVE_H

class Aura;
class Creature;
class Player;

namespace HoRNative
{
// Current owner-map reactions after validating the original encounter source.
// These observe auras only. They never authorize a cast or activate a boss.
Aura* Despair(Player& member, Creature& boss);
bool Shared(Player& member, Creature& boss);
unsigned BossPressure(Player& member, Creature& boss, bool incoming);
}  // namespace HoRNative

#endif
