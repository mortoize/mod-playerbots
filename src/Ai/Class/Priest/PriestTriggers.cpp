/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PriestTriggers.h"

#include <cmath>

#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "Playerbots.h"
#include "Spell.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "TargetValue.h"

bool ShadowProtectionTrigger::IsActive()
{
    return BuffTrigger::IsActive() && !botAI->HasAura("prayer of shadow protection", GetTarget());
}

bool PowerWordFortitudeTrigger::IsActive()
{
    return BuffTrigger::IsActive() && !botAI->HasAura("power word: fortitude", GetTarget()) &&
           !botAI->HasAura("prayer of fortitude", GetTarget());
}

bool DivineSpiritTrigger::IsActive()
{
    return BuffTrigger::IsActive() && !botAI->HasAura("divine spirit", GetTarget()) &&
           !botAI->HasAura("prayer of spirit", GetTarget());
}

bool InnerFireTrigger::IsActive()
{
    Unit* target = GetTarget();
    return SpellTrigger::IsActive() && !botAI->HasAura(spell, target);
}

bool FearWardOnMainTankTrigger::IsActive()
{
    uint32 const spellId = AI_VALUE2(uint32, "spell id", spell);
    if (!spellId || bot->GetSpellHistory()->HasCooldown(spellId))
        return false;

    return BuffOnMainTankTrigger::IsActive();
}

bool ShadowformTrigger::IsActive() { return !botAI->HasAura("shadowform", bot); }

bool ShadowfiendTrigger::IsActive() { return BoostTrigger::IsActive() && !bot->GetSpellHistory()->HasCooldown(34433); }

BindingHealTrigger::BindingHealTrigger(PlayerbotAI* botAI)
    : PartyMemberLowHealthTrigger(botAI, "binding heal", sPlayerbotAIConfig.LowHealth, 0)
{
}

bool BindingHealTrigger::IsActive()
{
    return PartyMemberLowHealthTrigger::IsActive() &&
           AI_VALUE2(uint8, "health", "self target") < sPlayerbotAIConfig.MediumHealth;
}


bool MindSearChannelCheckTrigger::IsActive()
{
    auto* channel = bot->GetCurrentSpell(CURRENT_CHANNELED_SPELL);
    auto const* info = channel ? channel->GetSpellInfo() : nullptr;
    auto const* firstRank = info ? info->GetFirstRankSpell() : nullptr;
    if (!firstRank || firstRank->Id != 48045)
        return false;

    auto primaryGuid = bot->GetGuidValue(UNIT_FIELD_CHANNEL_OBJECT);
    if (!primaryGuid || primaryGuid != channel->m_targets.GetUnitTargetGUID())
        return false;
    auto* primary = botAI->GetUnit(primaryGuid);
    if (!primary || !primary->IsAlive() || !primary->IsInWorld() || primary->FindMap() != bot->FindMap() ||
        !primary->InSamePhase(bot) || !std::isfinite(primary->GetPositionX()) ||
        !std::isfinite(primary->GetPositionY()) || !std::isfinite(primary->GetPositionZ()) ||
        !primary->HasAura(info->Id, bot->GetGUID()))
        return false;

    auto const& periodic = info->Effects[EFFECT_0];
    if (periodic.Effect != SPELL_EFFECT_APPLY_AURA || periodic.ApplyAuraName != SPELL_AURA_PERIODIC_TRIGGER_SPELL ||
        !periodic.TriggerSpell)
        return false;
    auto const* pulse = sSpellMgr->GetSpellInfo(periodic.TriggerSpell);
    auto const* pulseRoot = pulse ? pulse->GetFirstRankSpell() : nullptr;
    if (!pulseRoot || pulseRoot->Id != 49821 || pulse->GetRank() != info->GetRank())
        return false;
    auto const& damage = pulse->Effects[EFFECT_0];
    if (damage.Effect != SPELL_EFFECT_SCHOOL_DAMAGE || (damage.TargetA.GetTarget() != TARGET_UNIT_DEST_AREA_ENEMY &&
                                                        damage.TargetB.GetTarget() != TARGET_UNIT_DEST_AREA_ENEMY))
        return false;
    auto radius = PlayerbotPve::ObserveSupportSpellRadius(*bot, *pulse, EFFECT_0);
    if (!radius)
        return false;

    // The original native pulse script excludes this exact channel-object GUID.
    return !HasEnoughAoeTargetsExcluding(botAI, primary->GetPosition(), *radius, minEnemies, primaryGuid);
}
