/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "NexMultipliers.h"

#include "ChooseTargetActions.h"
#include "GenericSpellActions.h"
#include "MovementActions.h"
#include "NexActions.h"
#include "NexCommander.h"
#include "NexRift.h"
#include "NexTelestra.h"
#include "NexTriggers.h"
#include "Playerbots.h"
#include "ReachTargetActions.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SpellMgr.h"
#include "ThreatHelpers.h"

float FactionCommanderMultiplier::GetValue(Action* action)
{
    // Do not suppress a heal, unrelated movement or a player-directed order.
    if (dynamic_cast<ReachMeleeAction*>(action) && NexCommander::HoldMelee(*botAI, action->GetTarget()))
        return 0.0f;
    return 1.0f;
}

float TelestraMultiplier::GetValue(Action* action)
{
    if (dynamic_cast<DpsAssistAction*>(action) && NexTelestra::Select(*botAI))
        return 0.0f;
    return 1.0f;
}

float AnomalusMultiplier::GetValue(Action* action)
{
    if (dynamic_cast<DpsAssistAction*>(action) && NexRift::Select(*botAI))
        return 0.0f;
    return 1.0f;
}

bool OrmorokMultiplier::Reflects(Unit const& boss, Unit const* target, SpellInfo const* info)
{
    if (!info || target != &boss)
        return false;

    constexpr uint32 SpellReflection = 47981;
    auto const* shield = boss.GetAuraEffect(SpellReflection, EFFECT_0, boss.GetGUID());
    if (!shield || shield->GetAuraType() != SPELL_AURA_REFLECT_SPELLS || shield->GetAmount() <= 0 ||
        shield->GetBase()->IsRemoved() || shield->GetBase()->GetDuration() <= 0)
        return false;

    // Match Spell::m_canReflect and WorldObject::SpellHitResult. As in MajordomoReflectionMultiplier,
    // a channel can send a separate magic spell at the selected target.
    auto canReflect = [](SpellInfo const* spell)
    {
        return spell && spell->DmgClass == SPELL_DAMAGE_CLASS_MAGIC && !spell->HasAttribute(SPELL_ATTR0_IS_ABILITY) &&
               !spell->HasAttribute(SPELL_ATTR1_NO_REFLECTION) && !spell->HasAttribute(SPELL_ATTR0_NO_IMMUNITIES) &&
               !spell->IsPassive() && (!spell->IsPositive() || spell->HasEffect(SPELL_EFFECT_DISPEL));
    };
    if (canReflect(info))
        return true;

    if (info->IsChanneled())
        for (auto const& effect : info->GetEffects())
            if (effect.ApplyAuraName == SPELL_AURA_PERIODIC_TRIGGER_SPELL && effect.TriggerSpell &&
                canReflect(sSpellMgr->GetSpellInfo(effect.TriggerSpell)))
                return true;

    return false;
}

float OrmorokMultiplier::GetValue(Action* action)
{
    if (auto* cast = dynamic_cast<CastSpellAction*>(action))
        if (auto* source = ReflectionSource())
            if (Reflects(*source, cast->GetTarget(), sSpellMgr->GetSpellInfo(cast->GetSupportSpellId())))
                return 0.0f;

    Unit* boss = FindThreatTarget(bot, "ormorok the tree-shaper");
    if (!boss) { return 1.0f; }

    // These are used for auto ranged repositioning, need to suppress so ranged dps don't ping-pong
    if (dynamic_cast<FleeAction*>(action))
    {
        return 0.0f;
    }
    // This boss is annoying and shuffles around a lot. Don't let tank move once fight has started.
    // Extra checks are to allow the tank to close distance and engage the boss initially
    if (dynamic_cast<MovementAction*>(action) && !dynamic_cast<DodgeSpikesAction*>(action)
        && PlayerbotAI::IsTank(bot) && bot->IsWithinMeleeRange(boss)
        && AI_VALUE2(bool, "facing", "current target"))
    {
        return 0.0f;
    }
    return 1.0f;
}
