/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "CancelChannelAction.h"

#include "AiObjectContext.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "Spell.h"
#include "Trigger.h"

bool CancelChannelAction::isUseful()
{
    auto* channel = bot->GetCurrentSpell(CURRENT_CHANNELED_SPELL);
    if (!channel)
        return false;
    if (!expectedRoot)
        return predicate.empty();  // Explicit generic cancellation keeps its existing behavior.
    if (predicate.empty())
        return false;

    auto const* info = channel->GetSpellInfo();
    auto const* firstRank = info ? info->GetFirstRankSpell() : nullptr;
    if (!firstRank || firstRank->Id != expectedRoot)
        return false;
    auto* condition = botAI->GetAiObjectContext()->GetTrigger(predicate);
    return condition && condition->IsActive();
}

bool CancelChannelAction::Execute(Event /*event*/)
{
    // A queued action must still match both its native channel and current cancellation condition.
    if (!isUseful())
        return false;
    bot->InterruptSpell(CURRENT_CHANNELED_SPELL);
    return true;
}
