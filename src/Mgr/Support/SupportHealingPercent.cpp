/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "SupportHealingPercent.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "Player.h"
#include "SpellAuraEffects.h"
#include "SpellInfo.h"
#include "SpellMgr.h"

namespace PlayerbotPve
{
namespace
{
bool RelevantAurasBounded(Player const& caster, Player const& recipient)
{
    // Native same-effect stacking compares abs(amount); INT32_MIN has no representable absolute value.
    for (auto type : {SPELL_AURA_MOD_HEALING_DONE_PERCENT, SPELL_AURA_OVERRIDE_CLASS_SCRIPTS})
    {
        auto const& effects = caster.GetAuraEffectsByType(type);
        if (effects.size() > 256 ||
            !std::all_of(effects.begin(), effects.end(), [](auto const* effect)
                         { return effect && effect->GetAmount() != std::numeric_limits<std::int32_t>::min(); }))
            return false;
    }
    // Native Glyph of Regrowth and Lesser Healing Wave conditions search these recipient lists.
    for (auto type : {SPELL_AURA_PERIODIC_HEAL, SPELL_AURA_DUMMY})
    {
        auto const& effects = recipient.GetAuraEffectsByType(type);
        if (effects.size() > 256 ||
            !std::all_of(effects.begin(), effects.end(), [](auto const* effect) { return effect != nullptr; }))
            return false;
    }
    return true;
}
}  // namespace

std::optional<float> ObserveSupportHealingPercentDone(Player& caster, Player& recipient, SpellInfo const& info,
                                                      bool periodic)
{
    if (!info.Id || sSpellMgr->GetSpellInfo(info.Id) != &info || !caster.HasActiveSpell(info.Id) || info.IsPassive() ||
        !info.SchoolMask || (info.SchoolMask & ~127u) ||
        (periodic ? !info.HasAura(SPELL_AURA_PERIODIC_HEAL) : !info.HasEffect(SPELL_EFFECT_HEAL)))
        return std::nullopt;
    // This subset avoids native owner/totem/potion/triggered-family special paths.
    switch (info.SpellFamilyName)
    {
        case SPELLFAMILY_PALADIN:
        case SPELLFAMILY_PRIEST:
        case SPELLFAMILY_SHAMAN:
        case SPELLFAMILY_DRUID:
            break;
        default:
            return std::nullopt;
    }
    if (!caster.IsInWorld() || !recipient.IsInWorld() || caster.IsDuringRemoveFromWorld() ||
        recipient.IsDuringRemoveFromWorld() || caster.IsBeingTeleported() || recipient.IsBeingTeleported() ||
        !caster.GetMap() || caster.GetMap() != recipient.GetMap() ||
        !(caster.GetPhaseMask() & recipient.GetPhaseMask()) || !caster.IsAlive() || !recipient.IsAlive() ||
        !caster.GetHealth() || !recipient.GetHealth() || !caster.GetMaxHealth() || !recipient.GetMaxHealth() ||
        caster.GetHealth() > caster.GetMaxHealth() || recipient.GetHealth() > recipient.GetMaxHealth() ||
        caster.GetOwnerGUID() || recipient.GetOwnerGUID() || caster.GetCharmerGUID() || recipient.GetCharmerGUID() ||
        caster.GetTransport() || recipient.GetTransport() || caster.GetVehicle() || recipient.GetVehicle() ||
        caster.GetVehicleKit() || recipient.GetVehicleKit() || !caster.IsFriendlyTo(&recipient) ||
        !RelevantAurasBounded(caster, recipient))
        return std::nullopt;
    // The pinned native percent-only body reads current aura/HP conditions. It does not apply
    // spell modifiers or calculate base amounts; full SpellHealingBonusDone is not a preview API.
    float result = caster.SpellPctHealingModsDone(&recipient, &info, periodic ? DOT : HEAL);
    return std::isfinite(result) ? std::optional<float>(result) : std::nullopt;
}
}  // namespace PlayerbotPve
