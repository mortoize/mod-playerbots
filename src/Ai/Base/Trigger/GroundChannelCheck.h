/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_GROUND_CHANNEL_CHECK_H
#define PLAYERBOTS_GROUND_CHANNEL_CHECK_H

#include <cmath>

#include "DynamicObject.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "Spell.h"
#include "TargetValue.h"

// Map-owner observation only. Unknown or unrelated native channel/area metadata does not request
// cancellation. This does not select a new destination, authorize a cast or validate a whole route.
inline bool ShouldCancelGroundChannel(PlayerbotAI* botAI, uint32 expectedRoot, uint32 minEnemies)
{
    auto* bot = botAI ? botAI->GetBot() : nullptr;
    auto* spell = bot ? bot->GetCurrentSpell(CURRENT_CHANNELED_SPELL) : nullptr;
    auto const* info = spell ? spell->GetSpellInfo() : nullptr;
    auto const* firstRank = info ? info->GetFirstRankSpell() : nullptr;
    if (!firstRank || firstRank->Id != expectedRoot)
        return false;

    auto* area = bot->GetDynObject(info->Id);
    if (!area || !area->IsInWorld() || area->FindMap() != bot->FindMap() || area->GetCasterGUID() != bot->GetGUID() ||
        !(area->GetPhaseMask() & bot->GetPhaseMask()) || !std::isfinite(area->GetRadius()) ||
        area->GetRadius() <= 0.0f || !std::isfinite(area->GetPositionX()) || !std::isfinite(area->GetPositionY()) ||
        !std::isfinite(area->GetPositionZ()))
        return false;

    return !HasEnoughAoeTargets(botAI, area->GetPosition(), area->GetRadius(), minEnemies);
}

#endif
