/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "UKActions.h"

#include "Playerbots.h"
#include "PveRunActionGuard.h"
#include "PveUkPrince.h"
#include "SpellHistory.h"
#include "SpellMgr.h"
#include "WaitForAttackStrategy.h"
#include "Spell.h"
#include "ThreatHelpers.h"
#include "UKTriggers.h"

Unit* UkDrakePickupAction::GetTarget() { return SelectUkDrakePickup(botAI); }
Unit* UkSkeletonPickupAction::GetTarget() { return SelectUkSkeletonPickup(botAI); }
uint32 UkTankPickupAction::GetSupportSpellId() { return UkSkeletonTauntSpell(bot); }
bool UkTankPickupAction::isUseful() { return GetTarget() != nullptr; }
bool UkTankPickupAction::isPossible()
{
    auto* enemy = GetTarget();
    return enemy && botAI->CanCastSpell(GetSupportSpellId(), enemy);
}

bool UkTankPickupAction::Execute(Event /*event*/)
{
    auto* enemy = GetTarget();
    auto spell = GetSupportSpellId();
    if (!enemy || !spell || !botAI->CanCastSpell(spell, enemy))
        return false;
    auto selected = bot->GetTarget();
    bool cast = botAI->CastSpell(spell, enemy);
    if (bot->GetTarget() == enemy->GetGUID() && selected != bot->GetTarget())
        bot->SetSelection(selected);
    return cast;
}

Unit* AttackFrostTombAction::GetTarget() { return SelectUtgardeKeepRescueTarget(botAI); }

bool AttackFrostTombAction::isUseful()
{
    auto* tomb = GetTarget();
    return tomb && (AI_VALUE(Unit*, "current target") != tomb || bot->GetVictim() != tomb);
}

bool AttackFrostTombAction::Execute(Event /*event*/)
{
    auto* tomb = GetTarget();
    if (!tomb || (AI_VALUE(Unit*, "current target") == tomb && bot->GetVictim() == tomb) || !Attack(tomb))
        return false;

    // Changing selection does not retarget a spell already in flight or being channeled.
    // Finish the urgent switch without cancelling healing, buffs or a cast at this Tomb.
    for (auto kind : {CURRENT_GENERIC_SPELL, CURRENT_CHANNELED_SPELL})
        if (auto* spell = bot->GetCurrentSpell(kind))
            if (!spell->GetSpellInfo()->IsPositive() && spell->m_targets.GetUnitTargetGUID() != tomb->GetGUID())
                bot->InterruptSpell(kind, false);
    return true;
}

// boss_keleseth.cpp: 42672 summons 23965 via 42714. Only the exact
// prisoner-owned caster of 48400 selected by the UK strategy is eligible.
// The original attack action owns target changes and hostile cast interruption.
Unit* UkTombBoltAction::GetTarget()
{
    using namespace PlayerbotPve;
    if (bot->getClass() != CLASS_MAGE || !IsPveRunWaiting(*botAI) || !bot->HasActiveSpell(GetSupportSpellId()) ||
        bot->IsCrowdControlled() || !bot->IsStopped() || WaitForAttackStrategy::ShouldWait(botAI))
        return nullptr;
    auto* tomb = SelectUtgardeKeepRescueTarget(botAI);
    auto* current = AI_VALUE(Unit*, "current target");
    auto* victim = bot->GetVictim();
    auto const& state = botAI->GetSupportState();
    if (!tomb || !current || !victim ||
        !PveUkTombBoltContinuation(tomb->GetGUID().GetRawValue(), current->GetGUID().GetRawValue(),
                                   victim->GetGUID().GetRawValue(), bot->GetTarget().GetRawValue(),
                                   bot->IsNonMeleeSpellCast(false) || state.Intent() || state.DueIntent(),
                                   !bot->getAttackers().empty(), bot->GetHealthPct(), sPlayerbotAIConfig.MediumHealth))
        return nullptr;
    return tomb;
}

bool UkTombBoltAction::isPossible()
{
    auto* tomb = GetTarget();
    auto const* info = sSpellMgr->GetSpellInfo(GetSupportSpellId());
    return tomb && info && info->GetFirstRankSpell() && info->GetFirstRankSpell()->Id == 116 &&
           !info->IsTargetingArea() && !info->IsPositive() && bot->IsWithinLOSInMap(tomb) &&
           bot->GetSpellHistory()->IsReady(info) && !bot->GetSpellHistory()->HasGlobalCooldown(info) &&
           !tomb->IsImmunedToDamage(bot, info) && PlayerbotPve::AllowPveRunWaitingSpell(*botAI, info->Id, tomb) &&
           botAI->CanCastSpell(info->Id, tomb);
}

bool UkTombBoltAction::Execute(Event /*event*/)
{
    if (!isPossible())
        return false;
    auto* tomb = GetTarget();
    return tomb && botAI->CastSpell(GetSupportSpellId(), tomb);
}

// Preserve the existing action key used by UK strategies and command bindings.
Unit* AttackDalronnAction::GetTarget() { return SelectUtgardeKeepPairTarget(botAI); }

bool AttackDalronnAction::isUseful()
{
    auto* boss = GetTarget();
    return boss && (AI_VALUE(Unit*, "current target") != boss || bot->GetVictim() != boss);
}

bool AttackDalronnAction::Execute(Event /*event*/)
{
    auto* boss = GetTarget();
    if (!boss || (AI_VALUE(Unit*, "current target") == boss && bot->GetVictim() == boss))
        return false;

    return Attack(boss);
}

bool IngvarEscapeAction::isUseful() { return ObserveIngvarEscape(bot).has_value(); }

bool IngvarEscapeAction::Execute(Event /*event*/)
{
    auto escape = ObserveIngvarEscape(bot);
    return escape && Move(escape->Angle, escape->Distance);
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
