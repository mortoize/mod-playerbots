/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "SupportOutputSpellModifiers.h"

#include <cmath>
#include <cstddef>
#include <limits>

#include "Player.h"
#include "SpellAuras.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "SupportSpellModifierEligibility.h"

namespace PlayerbotPve
{
namespace
{
std::optional<SupportOutputModifier> ObserveOperation(Player const& player, SpellInfo const& info, SpellModOp operation)
{
    SupportOutputModifier result;
    std::int64_t flat = 0;
    std::size_t visited = 0;
    for (auto const* mod : player.GetSpellModList(operation))
    {
        if (++visited > 256 || !mod || mod->op != operation)
            return std::nullopt;
        auto affected = ObserveSupportSpellModifierEligibility(info, *mod);
        if (!affected)
            return std::nullopt;
        if (!*affected)
            continue;
        if (mod->ownerAura && mod->ownerAura->IsUsingCharges())
            return std::nullopt;
        if (mod->type == SPELLMOD_FLAT)
        {
            flat += mod->value;
            if (flat < std::numeric_limits<std::int32_t>::min() || flat > std::numeric_limits<std::int32_t>::max())
                return std::nullopt;
        }
        else if (mod->type == SPELLMOD_PCT)
        {
            // Native zero-multiplier skips apply to both additive and multiplicative ops.
            if (result.Multiplier != 0.0f)
            {
                if (operation == SPELLMOD_BONUS_MULTIPLIER || operation == SPELLMOD_CRIT_DAMAGE_BONUS)
                    result.Multiplier += static_cast<float>(mod->value) / 100.0f;
                else
                    result.Multiplier *= (100.0f + mod->value) / 100.0f;
            }
        }
        else
            return std::nullopt;
        if (!std::isfinite(result.Multiplier))
            return std::nullopt;
    }
    result.Flat = static_cast<std::int32_t>(flat);
    return result;
}
}  // namespace

std::optional<float> SupportOutputModifier::Preview(float base) const
{
    if (!std::isfinite(base) || !std::isfinite(Multiplier))
        return std::nullopt;
    float result = base * Multiplier + Flat;
    return std::isfinite(result) ? std::optional<float>(result) : std::nullopt;
}

std::optional<SupportOutputSpellModifiers> ObserveSupportOutputSpellModifiers(Player const& player,
                                                                              SpellInfo const& info)
{
    if (!info.Id || sSpellMgr->GetSpellInfo(info.Id) != &info)
        return std::nullopt;
    auto coefficient = ObserveOperation(player, info, SPELLMOD_BONUS_MULTIPLIER);
    auto direct = ObserveOperation(player, info, SPELLMOD_DAMAGE);
    auto periodic = ObserveOperation(player, info, SPELLMOD_DOT);
    if (!coefficient || !direct || !periodic)
        return std::nullopt;
    return SupportOutputSpellModifiers{info.Id, *coefficient, *direct, *periodic};
}
std::optional<SupportOutputModifier> ObserveSupportCriticalHealingModifier(Player const& player, SpellInfo const& info)
{
    if (!info.Id || sSpellMgr->GetSpellInfo(info.Id) != &info)
        return std::nullopt;
    return ObserveOperation(player, info, SPELLMOD_CRIT_DAMAGE_BONUS);
}
}  // namespace PlayerbotPve
