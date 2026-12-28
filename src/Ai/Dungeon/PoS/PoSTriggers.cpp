/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PoSTriggers.h"

#include <array>

#include "Spell.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "ThreatHelpers.h"

Unit* FindPitOfSaronThreatTarget(Player* bot, uint32 entry)
{
    // Original creature202042 and pit_of_saron.h DATA_TYRANNUS_GUID=15. Tyrannus is
    // summoned by the original event, so a nearest-entry/static-spawn substitute is invalid.
    if (entry == NPC_ICK)
        return FindNativeThreatTarget(bot,
                                      {658, NPC_ICK, "instance_pit_of_saron", NativeThreatSourceKind::Spawn, 202042});
    if (entry == NPC_TYRANNUS)
        return FindNativeThreatTarget(
            bot, {658, NPC_TYRANNUS, "instance_pit_of_saron", NativeThreatSourceKind::InstanceGuid, 15});
    return nullptr;
}

bool IckAndKrickTrigger::IsActive() { return FindPitOfSaronThreatTarget(bot, NPC_ICK); }

bool TyrannusTrigger::IsActive() { return FindPitOfSaronThreatTarget(bot, NPC_TYRANNUS); }

bool HasNativeTyrannusBrand(Player* bot)
{
    auto* boss = FindNativeEncounterSource(
        bot, {658, NPC_TYRANNUS, "instance_pit_of_saron", NativeThreatSourceKind::InstanceGuid, 15});
    return boss && (bot->GetAura(69172, boss->GetGUID()) || bot->GetAura(69173, boss->GetGUID()));
}

bool IsNativeTyrannusBrandRisk(uint32 spell)
{
    // Native spell effects and triggered children only. Unknown scripted effects are conservative;
    // this is not a claim that arbitrary glyph/proc scripts have been statically analyzed.
    std::array<uint32, 8> pending{spell};
    std::size_t count = 1;
    for (std::size_t index = 0; index < count; ++index)
    {
        auto const* info = sSpellMgr->GetSpellInfo(pending[index]);
        if (!info || info->HasAttribute(SPELL_ATTR0_CU_DIRECT_DAMAGE) || info->DmgClass == SPELL_DAMAGE_CLASS_MELEE ||
            info->DmgClass == SPELL_DAMAGE_CLASS_RANGED)
            return true;
        for (auto const& effect : info->Effects)
        {
            switch (effect.Effect)
            {
                case SPELL_EFFECT_SCHOOL_DAMAGE:
                case SPELL_EFFECT_WEAPON_DAMAGE:
                case SPELL_EFFECT_WEAPON_DAMAGE_NOSCHOOL:
                case SPELL_EFFECT_NORMALIZED_WEAPON_DMG:
                case SPELL_EFFECT_WEAPON_PERCENT_DAMAGE:
                case SPELL_EFFECT_HEAL:
                case SPELL_EFFECT_INSTAKILL:
                case SPELL_EFFECT_HEALTH_LEECH:
                case SPELL_EFFECT_POWER_BURN:
                case SPELL_EFFECT_HEAL_PCT:
                case SPELL_EFFECT_HEAL_MAX_HEALTH:
                case SPELL_EFFECT_HEAL_MECHANICAL:
                case SPELL_EFFECT_DUMMY:
                case SPELL_EFFECT_SCRIPT_EFFECT:
                    return true;
                default:
                    break;
            }
            switch (effect.ApplyAuraName)
            {
                case SPELL_AURA_PERIODIC_DAMAGE:
                case SPELL_AURA_PERIODIC_DAMAGE_PERCENT:
                case SPELL_AURA_PERIODIC_HEAL:
                case SPELL_AURA_PERIODIC_LEECH:
                case SPELL_AURA_PERIODIC_HEALTH_FUNNEL:
                case SPELL_AURA_PROC_TRIGGER_DAMAGE:
                case SPELL_AURA_PERIODIC_DUMMY:
                    return true;
                default:
                    break;
            }
            if (!effect.TriggerSpell)
                continue;
            if (count == pending.size() ||
                std::find(pending.begin(), pending.begin() + count, effect.TriggerSpell) != pending.begin() + count)
                return true;  // Bounded graph; cycles/repeated uncertain branches do not grant permission.
            pending[count++] = effect.TriggerSpell;
        }
    }
    return false;
}

bool NeedsNativeTyrannusBrandStop(Player* bot)
{
    if (!HasNativeTyrannusBrand(bot))
        return false;
    if (bot->GetVictim())
        return true;
    for (auto slot : {CURRENT_GENERIC_SPELL, CURRENT_CHANNELED_SPELL, CURRENT_AUTOREPEAT_SPELL})
        if (auto* current = bot->GetCurrentSpell(slot);
            current && IsNativeTyrannusBrandRisk(current->GetSpellInfo()->Id))
            return true;
    return false;
}
