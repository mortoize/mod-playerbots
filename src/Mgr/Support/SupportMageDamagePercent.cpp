/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "SupportMageDamagePercent.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

#include "Creature.h"
#include "Player.h"
#include "PveUkDrakeDamage.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SpellInfo.h"
#include "SpellMgr.h"

namespace PlayerbotPve
{
namespace
{
bool BoundedEffects(Unit const& actor, AuraType type, bool auraState = false)
{
    auto const& effects = actor.GetAuraEffectsByType(type);
    return effects.size() <= 256 &&
           std::all_of(effects.begin(), effects.end(),
                       [type, auraState](auto const* effect)
                       {
                           return effect && effect->GetBase() && effect->GetSpellInfo() &&
                                  effect->GetEffIndex() < MAX_SPELL_EFFECTS &&
                                  effect->GetBase()->GetEffect(effect->GetEffIndex()) == effect &&
                                  effect->GetSpellInfo()->Effects[effect->GetEffIndex()].ApplyAuraName == type &&
                                  effect->GetAmount() != std::numeric_limits<std::int32_t>::min() &&
                                  (!auraState || (effect->GetMiscValue() >= 1 && effect->GetMiscValue() <= 23));
                       });
}

bool NativePercentInputsBounded(Player const& caster, Creature const& recipient, SpellInfo const& info)
{
    for (auto type : {SPELL_AURA_MOD_DAMAGE_PERCENT_DONE, SPELL_AURA_MOD_DAMAGE_DONE_VERSUS,
                      SPELL_AURA_MOD_DAMAGE_DONE_VERSUS_AURASTATE, SPELL_AURA_OVERRIDE_CLASS_SCRIPTS, SPELL_AURA_DUMMY,
                      SPELL_AURA_ABILITY_IGNORE_AURASTATE})
        if (!BoundedEffects(caster, type, type == SPELL_AURA_MOD_DAMAGE_DONE_VERSUS_AURASTATE))
            return false;
    for (auto type : {SPELL_AURA_PERIODIC_DAMAGE, SPELL_AURA_MOD_STALKED})
        if (!BoundedEffects(recipient, type))
            return false;
    // Generic class-script branches run before the Mage family branch. Soul Siphon calculates
    // a base amount (and can use RNG/modifiers); Dirty Deeds negates a separate effect amount.
    // These foreign paths are not read-only supported Mage percent inputs.
    for (auto const* effect : caster.GetAuraEffectsByType(SPELL_AURA_OVERRIDE_CLASS_SCRIPTS))
    {
        if (!effect->IsAffectedOnSpell(&info))
            continue;
        switch (effect->GetMiscValue())
        {
            case 4992:
            case 4993:
            case 6427:
            case 6428:
            case 6579:
            case 6580:
                return false;
            default:
                break;
        }
    }
    // HasAuraWithMechanic searches applied auras and shifts by the native spell/effect mechanic.
    auto const& applied = recipient.GetAppliedAuras();
    if (applied.size() > 256)
        return false;
    for (auto const& [id, application] : applied)
    {
        if (!application || !application->GetBase())
            return false;
        auto const* aura = application->GetBase()->GetSpellInfo();
        if (!aura || aura->Mechanic >= 64 ||
            std::any_of(std::begin(aura->Effects), std::end(aura->Effects),
                        [](auto const& effect) { return effect.Mechanic >= 64; }))
            return false;
    }
    return true;
}
}  // namespace

std::optional<float> ObserveSupportMageDamagePercentDone(Player& caster, Creature& recipient, SpellInfo const& info)
{
    if (!info.Id || sSpellMgr->GetSpellInfo(info.Id) != &info || !caster.HasActiveSpell(info.Id) ||
        caster.getClass() != CLASS_MAGE || info.SpellFamilyName != SPELLFAMILY_MAGE ||
        info.DmgClass != SPELL_DAMAGE_CLASS_MAGIC || info.IsPassive() || !info.HasEffect(SPELL_EFFECT_SCHOOL_DAMAGE) ||
        !info.SchoolMask || (info.SchoolMask & ~127u))
        return std::nullopt;
    if (!caster.IsInWorld() || !recipient.IsInWorld() || caster.IsDuringRemoveFromWorld() ||
        recipient.IsDuringRemoveFromWorld() || caster.IsBeingTeleported() || !caster.GetMap() ||
        caster.GetMap() != recipient.GetMap() || !(caster.GetPhaseMask() & recipient.GetPhaseMask()) ||
        !caster.IsAlive() || !recipient.IsAlive() || !caster.GetHealth() || !recipient.GetHealth() ||
        !caster.GetMaxHealth() || !recipient.GetMaxHealth() || caster.GetHealth() > caster.GetMaxHealth() ||
        recipient.GetHealth() > recipient.GetMaxHealth() || caster.GetOwnerGUID() || recipient.GetOwnerGUID() ||
        caster.GetCharmerGUID() || recipient.GetCharmerGUID() || caster.GetTransport() || recipient.GetTransport() ||
        caster.GetVehicle() || recipient.GetVehicle() || caster.GetVehicleKit() ||
        (recipient.GetVehicleKit() && !IsPveUnriddenUkDrake(recipient)) || !recipient.GetCreatureTemplate() ||
        recipient.GetCreatureType() > 31 || !NativePercentInputsBounded(caster, recipient, info))
        return std::nullopt;
    // Pinned native Mage percent-only path: no ApplySpellMod, base roll, damage hooks or charge use.
    // Molten Fury precedes the native affected-spell check; frozen/glyph/level and slow mechanics
    // retain the original core order. Full SpellDamageBonusDone is not a read-only preview API.
    float result = caster.SpellPctDamageModsDone(&recipient, &info, SPELL_DIRECT_DAMAGE);
    return std::isfinite(result) ? std::optional<float>(result) : std::nullopt;
}
}  // namespace PlayerbotPve
