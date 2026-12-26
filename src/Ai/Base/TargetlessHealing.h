/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_TARGETLESS_HEALING_H
#define PLAYERBOTS_TARGETLESS_HEALING_H

#include "Player.h"
#include "PlayerbotAI.h"
#include "Strategy.h"

namespace PlayerbotCombat
{
// An offensive target is optional for a healer. This selects engine behavior, not PvE role capacity.
inline bool CanHealWithoutAttackTarget(PlayerbotAI& ai)
{
    auto* player = ai.GetBot();
    return player && player->IsAlive() && player->IsInCombat() &&
           ai.ContainsStrategy(STRATEGY_TYPE_HEAL, BOT_STATE_COMBAT) &&
           !ai.ContainsStrategy(STRATEGY_TYPE_TANK, BOT_STATE_COMBAT);
}
}  // namespace PlayerbotCombat

#endif
