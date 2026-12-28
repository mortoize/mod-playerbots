/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "SupportSpellModifierEligibility.h"

#include <cstddef>

#include "Player.h"
#include "ScriptMgr.h"
#include "SpellInfo.h"
#include "SpellMgr.h"

namespace PlayerbotPve
{
std::optional<bool> ObserveSupportSpellModifierEligibility(SpellInfo const& info, SpellModifier const& modifier)
{
    // Preserve the pinned native early exits before its global hook dispatch.
    if (modifier.op != SPELLMOD_DURATION && !info.IsAffectedBySpellMods())
        return false;
    auto const* source = sSpellMgr->GetSpellInfo(modifier.spellId);
    if (!source)
        return false;
    auto const& hooks = ScriptRegistry<GlobalScript>::EnabledHooks;
    auto hook = static_cast<std::size_t>(GLOBALHOOK_ON_IS_AFFECTED_BY_SPELL_MOD_CHECK);
    if ((hooks.size() <= hook && !ScriptRegistry<GlobalScript>::ScriptPointerList.empty()) ||
        (hooks.size() > hook && !hooks[hook].empty()))
        return std::nullopt;
    // Native no-hook continuation reads only spell family and the copied modifier mask.
    return info.IsAffected(source->SpellFamilyName, modifier.mask);
}
}  // namespace PlayerbotPve
