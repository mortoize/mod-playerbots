/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "UKActions.h"

#include "Playerbots.h"
#include "Spell.h"
#include "ThreatHelpers.h"
#include "UKTriggers.h"

bool AttackFrostTombAction::isUseful()
{
    auto* tomb = FindUtgardeKeepFrostTomb(bot);
    return !PlayerbotAI::IsTank(bot) && !PlayerbotAI::IsHeal(bot) && tomb && AI_VALUE(Unit*, "current target") != tomb;
}

bool AttackFrostTombAction::Execute(Event /*event*/)
{
    if (PlayerbotAI::IsTank(bot) || PlayerbotAI::IsHeal(bot))
        return false;
    auto* tomb = FindUtgardeKeepFrostTomb(bot);
    if (!tomb || AI_VALUE(Unit*, "current target") == tomb || !Attack(tomb))
        return false;

    // Changing selection does not retarget a spell already in flight or being channeled.
    // Finish the urgent switch without cancelling healing, buffs or a cast at this Tomb.
    for (auto kind : {CURRENT_GENERIC_SPELL, CURRENT_CHANNELED_SPELL})
        if (auto* spell = bot->GetCurrentSpell(kind))
            if (!spell->GetSpellInfo()->IsPositive() && spell->m_targets.GetUnitTargetGUID() != tomb->GetGUID())
                bot->InterruptSpell(kind, false);
    return true;
}

bool AttackDalronnAction::Execute(Event /*event*/)
{
    if (PlayerbotAI::IsTank(bot) || PlayerbotAI::IsHeal(bot))
        return false;
    Unit* boss = FindUtgardeKeepThreatTarget(bot, 24201);
    if (!boss) { return false; }

    if (AI_VALUE(Unit*, "current target") == boss)
    {
        return false;
    }
    return Attack(boss);
}

bool IngvarDodgeSmashAction::isUseful() { return NeedsIngvarTankDodge(botAI); }
bool IngvarDodgeSmashAction::Execute(Event /*event*/)
{
    if (!NeedsIngvarTankDodge(botAI))
        return false;
    Unit* boss = FindUtgardeKeepThreatTarget(bot, 23954);
    if (!boss) { return false; }

    float distance = bot->GetExactDist2d(boss->GetPosition());
    // Extra units to move into the boss, instead of being just 1 pixel past his midpoint.
    // Can be adjusted - this value tends to mirror how a human would play,
    // and visibly ensures you won't get hit while not creating excessive movements.
    float distanceExtra = 2.0f;
    return Move(bot->GetAngle(boss), distance + distanceExtra);
}

bool IngvarSmashReturnAction::isUseful() { return NeedsIngvarTankReturn(botAI); }
bool IngvarSmashReturnAction::Execute(Event /*event*/)
{
    if (!NeedsIngvarTankReturn(botAI))
        return false;
    Unit* boss = FindUtgardeKeepThreatTarget(bot, 23954);
    if (!boss) { return false; }

    float distance = bot->GetExactDist2d(boss->GetPosition());
    return Move(bot->GetAngle(boss), distance + bot->GetMeleeReach());
}

bool IngvarStopCastingAction::isUseful() { return NeedsIngvarCastStop(bot); }

bool IngvarStopCastingAction::Execute(Event /*event*/)
{
    auto incoming = IngvarRoarCastRemaining(bot);
    if (!incoming)
        return false;
    bool interrupted = false;
    for (auto kind : {CURRENT_GENERIC_SPELL, CURRENT_CHANNELED_SPELL})
        if (auto* spell = bot->GetCurrentSpell(kind))
            if ((spell->getState() == SPELL_STATE_PREPARING || spell->getState() == SPELL_STATE_CASTING) &&
                spell->GetCastTimeRemaining() > 0 &&
                std::int64_t(spell->GetCastTimeRemaining()) + IngvarCastStopMargin >= *incoming)
            {
                bot->InterruptSpell(kind, false);
                interrupted = !bot->GetCurrentSpell(kind) || interrupted;
            }
    return interrupted;
}
