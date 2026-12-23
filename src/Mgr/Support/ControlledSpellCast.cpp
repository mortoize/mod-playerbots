/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "ControlledSpellCast.h"

#include "Creature.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "SpellDefines.h"
#include "SpellHistory.h"
#include "SpellMgr.h"
#include "SupportExecutionPolicy.h"

namespace PlayerbotPve
{
bool CastCharmedSpell(PlayerbotAI& ai, Unit& caster, std::uint32_t spellId, Unit& target)
{
    Player* bot = ai.GetBot();
    auto* creature = caster.ToCreature();
    if (!spellId || !bot || !bot->IsAlive() || !bot->IsInWorld() || bot->IsBeingTeleported() || !creature ||
        !creature->IsInWorld() || !caster.IsAlive() || !target.IsInWorld() || !target.IsAlive() ||
        bot->GetMap() != caster.GetMap() || caster.GetMap() != target.GetMap() || !bot->InSamePhase(&caster) ||
        !caster.InSamePhase(&target) || bot->GetCharm() != &caster || caster.GetCharmerGUID() != bot->GetGUID() ||
        !caster.GetCharmInfo() || !creature->HasSpell(spellId) ||
        !SupportExecutionPolicy::AllowSpell(ai, spellId, &target))
        return false;
    auto const* info = sSpellMgr->GetSpellInfo(spellId);
    if (!info || !caster.GetSpellHistory()->IsReady(info) || caster.GetSpellHistory()->HasGlobalCooldown(info))
        return false;
    return caster.CastSpell(&target, spellId, TRIGGERED_NONE) == SPELL_CAST_OK;
}
}  // namespace PlayerbotPve
