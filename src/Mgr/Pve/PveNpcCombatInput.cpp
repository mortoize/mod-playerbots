/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveNpcCombatInput.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

#include "Creature.h"
#include "Map.h"
#include "SmartAI.h"
#include "SmartScript.h"
#include "SpellInfo.h"
#include "SpellMgr.h"

namespace PlayerbotPve
{
namespace
{
bool FitsEffectAmount(double value)
{
    return std::isfinite(value) && value >= std::numeric_limits<std::int32_t>::min() &&
           value <= std::numeric_limits<std::int32_t>::max();
}

bool CurrentNativeCreature(Creature const& caster)
{
    return caster.GetEntry() && caster.IsInWorld() && caster.GetMap() && !caster.IsDuringRemoveFromWorld() &&
           caster.IsAlive() && caster.GetHealth() && caster.GetMaxHealth() &&
           caster.GetHealth() <= caster.GetMaxHealth() && caster.GetLevel() && !caster.IsControlledByPlayer() &&
           !caster.GetOwnerGUID() && !caster.GetCharmerGUID() && !caster.GetSpellModOwner() &&
           !caster.GetComboPoints() && !caster.GetTransport() && !caster.GetVehicle() && !caster.GetVehicleKit();
}
}  // namespace

std::optional<PveNpcSpellInput> ObservePveNpcSpellInput(Creature const& caster, SpellInfo const& info)
{
    static_assert(MAX_SPELL_EFFECTS == 3);
    if (!CurrentNativeCreature(caster) || !info.Id || sSpellMgr->GetSpellInfo(info.Id) != &info || !info.SchoolMask ||
        (info.SchoolMask & ~127u) || info.DmgClass > SPELL_DAMAGE_CLASS_RANGED ||
        info.MaxLevel > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()) ||
        info.BaseLevel > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()) ||
        info.SpellLevel > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()))
        return std::nullopt;
    PveNpcSpellInput result;
    result.Spell = info.Id;
    result.SchoolMask = info.SchoolMask;
    result.DamageClass = info.DmgClass;
    bool any = false;
    for (std::uint8_t index = 0; index < MAX_SPELL_EFFECTS; ++index)
    {
        auto const& effect = info.Effects[index];
        if (!effect.IsEffect())
            continue;
        any = true;
        if (!std::isfinite(effect.RealPointsPerLevel) || !std::isfinite(effect.PointsPerComboPoint))
            return std::nullopt;
        if (info.SpellLevel && info.SpellLevel != caster.GetLevel() && effect.RealPointsPerLevel == 0.0f &&
            info.HasAttribute(SPELL_ATTR0_SCALES_WITH_CREATURE_LEVEL))
        {
            bool scaled = false;
            switch (effect.Effect)
            {
                case SPELL_EFFECT_SCHOOL_DAMAGE:
                case SPELL_EFFECT_DUMMY:
                case SPELL_EFFECT_POWER_DRAIN:
                case SPELL_EFFECT_HEALTH_LEECH:
                case SPELL_EFFECT_HEAL:
                case SPELL_EFFECT_WEAPON_DAMAGE:
                case SPELL_EFFECT_POWER_BURN:
                case SPELL_EFFECT_SCRIPT_EFFECT:
                case SPELL_EFFECT_NORMALIZED_WEAPON_DMG:
                case SPELL_EFFECT_FORCE_CAST_WITH_VALUE:
                case SPELL_EFFECT_TRIGGER_SPELL_WITH_VALUE:
                case SPELL_EFFECT_TRIGGER_MISSILE_SPELL_WITH_VALUE:
                    scaled = true;
                    break;
                default:
                    break;
            }
            switch (effect.ApplyAuraName)
            {
                case SPELL_AURA_PERIODIC_DAMAGE:
                case SPELL_AURA_DUMMY:
                case SPELL_AURA_PERIODIC_HEAL:
                case SPELL_AURA_DAMAGE_SHIELD:
                case SPELL_AURA_PROC_TRIGGER_DAMAGE:
                case SPELL_AURA_PERIODIC_LEECH:
                case SPELL_AURA_PERIODIC_MANA_LEECH:
                case SPELL_AURA_SCHOOL_ABSORB:
                case SPELL_AURA_PERIODIC_TRIGGER_SPELL_WITH_VALUE:
                    scaled = true;
                    break;
                default:
                    break;
            }
            if (auto const* trigger = sSpellMgr->GetSpellInfo(effect.TriggerSpell))
                if (trigger->HasAttribute(SPELL_ATTR0_SCALES_WITH_CREATURE_LEVEL))
                    scaled = false;
            // Native weapon-percent effects do not use this ratio. Required class/expansion ratios remain unknown.
            if (scaled)
                return std::nullopt;
        }
        std::int64_t base = effect.BasePoints;
        if (effect.RealPointsPerLevel != 0.0f)
        {
            auto level = static_cast<std::int32_t>(caster.GetLevel());
            if (info.MaxLevel && level > static_cast<std::int32_t>(info.MaxLevel))
                level = static_cast<std::int32_t>(info.MaxLevel);
            else if (level < static_cast<std::int32_t>(info.BaseLevel))
                level = static_cast<std::int32_t>(info.BaseLevel);
            level -= static_cast<std::int32_t>(std::max(info.BaseLevel, info.SpellLevel));
            float addition = level * effect.RealPointsPerLevel;
            if (!FitsEffectAmount(addition))
                return std::nullopt;
            base += static_cast<std::int32_t>(addition);
            if (!FitsEffectAmount(static_cast<double>(base)))
                return std::nullopt;
        }
        auto first = base + (effect.DieSides ? std::min(1, effect.DieSides) : 0);
        auto last = base + (effect.DieSides ? std::max(1, effect.DieSides) : 0);
        if (!FitsEffectAmount(static_cast<double>(first)) || !FitsEffectAmount(static_cast<double>(last)) ||
            !FitsEffectAmount(static_cast<float>(first)) || !FitsEffectAmount(static_cast<float>(last)))
            return std::nullopt;
        result.Effects[index] = SupportEffectBaseRange{effect.Effect,
                                                       effect.ApplyAuraName,
                                                       effect.Amplitude,
                                                       effect.TriggerSpell,
                                                       effect.MiscValue,
                                                       static_cast<std::int32_t>(static_cast<float>(first)),
                                                       static_cast<std::int32_t>(static_cast<float>(last)),
                                                       0};
    }
    return any ? std::optional{result} : std::nullopt;
}

std::optional<std::vector<PveNpcScheduledCast>> ObservePveNpcScheduledCasts(Creature& caster, std::uint32_t phase)
{
    if (!CurrentNativeCreature(caster) || !phase || !(caster.GetPhaseMask() & phase) || !caster.IsAIEnabled)
        return std::nullopt;
    auto* ai = dynamic_cast<SmartAI*>(caster.AI());
    auto const* script = ai ? ai->GetScript() : nullptr;
    if (!script || script->GetEvents().size() > 128)
        return std::nullopt;
    std::vector<PveNpcScheduledCast> result;
    std::set<std::uint32_t> ids;
    constexpr auto allowedFlags = SMART_EVENT_FLAG_NOT_REPEATABLE | SMART_EVENT_FLAG_DIFFICULTY_ALL;
    for (auto const& event : script->GetEvents())
    {
        bool source = (event.entryOrGuid > 0 && static_cast<std::uint32_t>(event.entryOrGuid) == caster.GetEntry()) ||
                      (event.entryOrGuid < 0 && -static_cast<std::int64_t>(event.entryOrGuid) == caster.GetSpawnId());
        if (!source || event.source_type != SMART_SCRIPT_TYPE_CREATURE || !ids.insert(event.event_id).second ||
            event.link || event.event.type != SMART_EVENT_UPDATE_IC || event.event.event_phase_mask ||
            !event.event.event_chance || event.event.event_chance > 100 || (event.event.event_flags & ~allowedFlags) ||
            event.action.type != SMART_ACTION_CAST || event.target.type != SMART_TARGET_VICTIM ||
            event.action.cast.triggerFlags || event.action.cast.targetsLimit || event.action.raw.param5 ||
            event.action.raw.param6 || (event.action.cast.castFlags & ~SMARTCAST_INTERRUPT_PREVIOUS) ||
            event.target.raw.param1 || event.target.raw.param2 || event.target.raw.param3 || event.target.raw.param4 ||
            event.target.x || event.target.y || event.target.z || event.target.o)
            return std::nullopt;
        auto difficultyFlags = event.event.event_flags & SMART_EVENT_FLAG_DIFFICULTY_ALL;
        if (difficultyFlags && (!caster.GetMap()->IsDungeon() || caster.GetMap()->GetSpawnMode() > 3 ||
                                !(difficultyFlags & (1u << (caster.GetMap()->GetSpawnMode() + 1)))))
            return std::nullopt;
        auto const* info = sSpellMgr->GetSpellInfo(event.action.cast.spell);
        auto input = info ? ObservePveNpcSpellInput(caster, *info) : std::nullopt;
        if (!input)
            return std::nullopt;
        PveNpcScheduledCast fact;
        fact.Event = event.event_id;
        fact.Input = std::move(*input);
        fact.InitialMinimumMs = event.event.minMaxRepeat.min;
        fact.InitialMaximumMs = event.event.minMaxRepeat.max;
        fact.RepeatMinimumMs = event.event.minMaxRepeat.repeatMin;
        fact.RepeatMaximumMs = event.event.minMaxRepeat.repeatMax;
        fact.RemainingMs = event.timer;
        fact.ChancePercent = event.event.event_chance;
        fact.CastFlags = event.action.cast.castFlags;
        fact.OneShot = event.event.event_flags & SMART_EVENT_FLAG_NOT_REPEATABLE;
        fact.AlreadyProcessed = event.runOnce;
        if (!CountPveNpcScheduledCastOpportunities(fact, 0))
            return std::nullopt;
        result.push_back(std::move(fact));
    }
    return result;
}

std::optional<std::uint32_t> CountPveNpcScheduledCastOpportunities(PveNpcScheduledCast const& cast,
                                                                   std::uint32_t horizonMs)
{
    constexpr auto maximum = static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max());
    if (horizonMs > 120000 || !cast.Input.Spell || !cast.ChancePercent || cast.ChancePercent > 100 ||
        cast.InitialMinimumMs > cast.InitialMaximumMs || cast.InitialMaximumMs > maximum ||
        cast.RepeatMinimumMs > cast.RepeatMaximumMs || cast.RepeatMaximumMs > maximum || cast.RemainingMs > maximum ||
        (!cast.OneShot && !cast.RepeatMinimumMs))
        return std::nullopt;
    if ((cast.OneShot && cast.AlreadyProcessed) || cast.RemainingMs > horizonMs)
        return 0;
    return cast.OneShot ? 1u : 1u + (horizonMs - cast.RemainingMs) / cast.RepeatMinimumMs;
}
}  // namespace PlayerbotPve
