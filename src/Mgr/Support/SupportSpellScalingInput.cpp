/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "SupportSpellScalingInput.h"

#include <algorithm>
#include <cmath>

#include "Player.h"
#include "SpellInfo.h"
#include "SpellMgr.h"

namespace PlayerbotPve
{
std::optional<SupportSpellScalingInput> ObserveSupportSpellScalingInput(Player const& player, SpellInfo const& info)
{
    static_assert(MAX_SPELL_EFFECTS == 3 && SPELL_DAMAGE_CLASS_NONE == 0 && SPELL_DAMAGE_CLASS_RANGED == 3);
    if (!player.GetLevel() || !info.Id || sSpellMgr->GetSpellInfo(info.Id) != &info || !info.SchoolMask ||
        (info.SchoolMask & ~127u) || info.DmgClass > SPELL_DAMAGE_CLASS_RANGED)
        return std::nullopt;
    SupportSpellScalingInput result;
    result.Spell = info.Id;
    result.CasterLevel = player.GetLevel();
    result.SchoolMask = info.SchoolMask;
    result.DamageClass = info.DmgClass;
    result.SpellFamily = info.SpellFamilyName;
    for (std::size_t index = 0; index < result.EffectBonusMultipliers.size(); ++index)
    {
        auto value = info.Effects[index].BonusMultiplier;
        if (!std::isfinite(value))
            return std::nullopt;
        result.EffectBonusMultipliers[index] = value;
        result.EffectTypes[index] = info.Effects[index].Effect;
    }
    result.LevelPenalty = player.CalculateLevelPenalty(&info);
    if (!std::isfinite(result.LevelPenalty) || result.LevelPenalty < 0 || result.LevelPenalty > 1)
        return std::nullopt;
    if (auto const* native = sSpellMgr->GetSpellBonusData(info.Id))
    {
        std::array values{native->direct_damage, native->dot_damage, native->ap_bonus, native->ap_dot_bonus};
        if (!std::all_of(values.begin(), values.end(), [](auto value) { return std::isfinite(value); }))
            return std::nullopt;
        result.DatabaseOverride = SupportSpellBonusInput{values[0], values[1], values[2], values[3]};
    }
    result.OutputSpellModifiers = ObserveSupportOutputSpellModifiers(player, info);
    return result;
}
}  // namespace PlayerbotPve
