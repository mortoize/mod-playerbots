/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_SUPPORT_SPELL_MODIFIER_ELIGIBILITY_H
#define PLAYERBOTS_SUPPORT_SPELL_MODIFIER_ELIGIBILITY_H

#include <optional>

class SpellInfo;
struct SpellModifier;

namespace PlayerbotPve
{
// Native eligibility without invoking a potentially mutating external GlobalScript hook.
// A known native early rejection is false; an active hook on the remaining path is Unknown.
std::optional<bool> ObserveSupportSpellModifierEligibility(SpellInfo const& info, SpellModifier const& modifier);
}  // namespace PlayerbotPve

#endif
