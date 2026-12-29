/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "SupportMageDamageDoneStage.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "Creature.h"
#include "Player.h"
#include "SpellAuraEffects.h"
#include "SpellInfo.h"
#include "SupportEffectBaseRange.h"
#include "SupportMageDamagePercent.h"
#include "SupportNativeDamagePower.h"
#include "SupportSpellScalingInput.h"

namespace PlayerbotPve
{
namespace
{
constexpr auto NativeLimit = std::numeric_limits<std::int32_t>::max();

bool FitsSigned(std::int64_t amount)
{
    return amount >= std::numeric_limits<std::int32_t>::min() && amount <= NativeLimit;
}

bool FitsSignedFloat(float amount)
{
    return std::isfinite(amount) && static_cast<double>(amount) >= std::numeric_limits<std::int32_t>::min() &&
           static_cast<double>(amount) <= NativeLimit;
}

bool AdvertisedScript(AuraEffect const* effect, SpellInfo const& info)
{
    if (!effect->IsAffectedOnSpell(&info))
        return false;
    switch (effect->GetMiscValue())
    {
        case 4418:
        case 4554:
        case 4555:
        case 5142:
        case 5147:
        case 5148:
        case 6008:
        case 8627:
            return true;
        default:
            return false;
    }
}

bool BoundedNativeSum(Unit const& caster, AuraType type, auto const& selected, std::uint64_t& budget)
{
    auto const& effects = caster.GetAuraEffectsByType(type);
    if (effects.size() > 256)
        return false;
    for (auto const* effect : effects)
    {
        if (!effect || !effect->GetBase() || !effect->GetSpellInfo() || effect->GetEffIndex() >= MAX_SPELL_EFFECTS ||
            effect->GetSpellInfo()->Effects[effect->GetEffIndex()].ApplyAuraName != type)
            return false;
        if (selected(effect))
        {
            auto amount = static_cast<std::int64_t>(effect->GetAmount());
            budget += static_cast<std::uint64_t>(amount < 0 ? -amount : amount);
            if (budget > NativeLimit)
                return false;
        }
    }
    return true;
}
}  // namespace

std::optional<SupportMageDamageDoneStageRange> ObserveSupportMageDamageDoneStage(Player& caster, Creature& recipient,
                                                                                 SpellInfo const& info,
                                                                                 std::uint8_t effect)
{
    if (effect >= MAX_SPELL_EFFECTS || !info.Effects[effect].IsEffect(SPELL_EFFECT_SCHOOL_DAMAGE))
        return std::nullopt;
    auto percent = ObserveSupportMageDamagePercentDone(caster, recipient, info);
    auto base = ObserveSupportEffectBaseRange(caster, info, effect);
    if (!percent || !base || base->Minimum < 0 || base->Maximum < base->Minimum)
        return std::nullopt;
    if (info.HasAttribute(SPELL_ATTR3_IGNORE_CASTER_MODIFIERS))
        return SupportMageDamageDoneStageRange{static_cast<std::uint32_t>(base->Minimum),
                                               static_cast<std::uint32_t>(base->Maximum)};
    auto scaling = ObserveSupportSpellScalingInput(caster, info);
    if (!scaling || !scaling->OutputSpellModifiers ||
        (scaling->DatabaseOverride && scaling->DatabaseOverride->DirectAttackPower > 0))
        return std::nullopt;  // Positive AP-coefficient paths need their own recipient/AP qualification.
    auto power = ObserveSupportNativeDamagePower(caster, info);
    if (!power)
        return std::nullopt;
    auto creatureMask = recipient.GetCreatureTypeMask();  // Percent observer validated the native type shift.
    auto flatSelected = [creatureMask](auto const* aura) { return (aura->GetMiscValue() & creatureMask) != 0; };
    auto scriptSelected = [&info](auto const* aura) { return AdvertisedScript(aura, info); };
    std::int64_t done = 0;
    std::uint64_t flatBudget = 0;
    if (!info.HasAttribute(SPELL_ATTR6_IGNORE_CASTER_DAMAGE_MODIFIERS))
    {
        if (!BoundedNativeSum(caster, SPELL_AURA_MOD_FLAT_SPELL_DAMAGE_VERSUS, flatSelected, flatBudget))
            return std::nullopt;
        done = caster.GetTotalAuraModifierByMiscMask(SPELL_AURA_MOD_FLAT_SPELL_DAMAGE_VERSUS, creatureMask);
    }
    std::uint64_t advertisedBudget = 0;
    if (!BoundedNativeSum(caster, SPELL_AURA_OVERRIDE_CLASS_SCRIPTS, scriptSelected, advertisedBudget))
        return std::nullopt;
    auto widePower = static_cast<std::int64_t>(*power);
    advertisedBudget += static_cast<std::uint64_t>(widePower < 0 ? -widePower : widePower);
    if (advertisedBudget > NativeLimit)
        return std::nullopt;
    // Keep the native grouping-aware readonly getters; a simple aura sum can double-count stack groups.
    std::int64_t advertised =
        static_cast<std::int64_t>(caster.GetTotalAuraModifier(SPELL_AURA_OVERRIDE_CLASS_SCRIPTS, scriptSelected)) +
        *power;
    if (!FitsSigned(advertised))
        return std::nullopt;
    float coefficient = scaling->DatabaseOverride ? scaling->DatabaseOverride->DirectSpellPower
                                                  : scaling->EffectBonusMultipliers[effect];
    // Native guard precedes coefficient spellmods. A zero coefficient/advertised benefit skips this path.
    if (coefficient && advertised)
    {
        auto modified = scaling->OutputSpellModifiers->BonusCoefficient.Preview(coefficient * 100.0f);
        if (!modified)
            return std::nullopt;
        coefficient = *modified / 100.0f;
        float contribution = static_cast<std::int32_t>(advertised) * coefficient * scaling->LevelPenalty;
        if (!FitsSignedFloat(contribution))
            return std::nullopt;
        done += static_cast<std::int32_t>(contribution);
        if (!FitsSigned(done))
            return std::nullopt;
    }
    auto finish = [&](std::uint32_t amount) -> std::optional<std::uint32_t>
    {
        // Magic Done adds in float, unlike the signed-integer-before-float healing/melee paths.
        float nativeStage = (static_cast<float>(amount) + static_cast<std::int32_t>(done)) * *percent;
        auto modified = scaling->OutputSpellModifiers->Direct.Preview(nativeStage);
        if (!modified)
            return std::nullopt;
        float nonnegative = std::max(*modified, 0.0f);
        if (static_cast<double>(nonnegative) > std::numeric_limits<std::uint32_t>::max())
            return std::nullopt;
        return static_cast<std::uint32_t>(nonnegative);
    };
    auto minimum = finish(static_cast<std::uint32_t>(base->Minimum));
    auto maximum = finish(static_cast<std::uint32_t>(base->Maximum));
    if (!minimum || !maximum)
        return std::nullopt;
    return SupportMageDamageDoneStageRange{std::min(*minimum, *maximum), std::max(*minimum, *maximum)};
}
}  // namespace PlayerbotPve
