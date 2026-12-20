/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "IccLichKingMechanics.h"
#include "Creature.h"
#include "ICCEncounterContext.h"
#include "ICCShared.h"
#include "ICCTriggers.h"
#include "IccLichKingPolicy.h"
#include "Map.h"
#include "Player.h"
#include "Playerbots.h"
#include "SpellAuras.h"

Unit* IccLichKingSpellAction::GetTarget()
{
    auto const state = AI_VALUE(IccLichKingBotState, "icc lich king state");
    if (!state.Group || state.Group->Phase == IccLichKingPolicy::Outro)
        return nullptr;

    switch (_kind)
    {
        case IccLichKingSpellKind::Plague:
            if (bot->getClass() != CLASS_PALADIN && bot->getClass() != CLASS_PRIEST && bot->getClass() != CLASS_SHAMAN)
                return nullptr;

            {
                Unit* target = botAI->GetUnit(state.Dispel);
                if (!target)
                    return nullptr;
                auto task = state.Group->Plagues.find(target->GetGUID());
                return task != state.Group->Plagues.end() && IccLichKingMayDispelPlague(botAI, target, task->second.Add)
                           ? target
                           : nullptr;
            }
        case IccLichKingSpellKind::Enrage:
        {
            Unit* target = state.Group->Hunter == bot->GetGUID() ? botAI->GetUnit(state.Group->Enrage) : nullptr;
            return target && botAI->HasAura("Enrage", target) ? target : nullptr;
        }
        case IccLichKingSpellKind::Infest:
        {
            if (!PlayerbotAI::IsHeal(bot))
                return nullptr;
            for (ObjectGuid guid : state.Group->InfestTargets)
            {
                Unit* target = botAI->GetUnit(guid);
                if (target && target->IsAlive() && target->GetMap() == bot->GetMap() &&
                    IccLichKingPolicy::NeedsInfestHeal(botAI->HasAura("Infest", target), target->GetHealthPct()) &&
                    botAI->CanCastSpell(spell, target))
                    return target;
            }
            return nullptr;
        }
        case IccLichKingSpellKind::ReaperSelf:
        case IccLichKingSpellKind::ReaperSupport:
        {
            Unit* victim = botAI->GetUnit(state.Group->BossVictim);
            Aura* reaper = victim ? botAI->GetAura("Soul Reaper", victim) : nullptr;
            if (!reaper || reaper->GetDuration() > 2000)
                return nullptr;

            if (_kind == IccLichKingSpellKind::ReaperSelf && victim != bot)
                return nullptr;

            if (_kind == IccLichKingSpellKind::ReaperSupport && bot->HealthBelowPct(70))
                return nullptr;

            return botAI->HasAura(spell, victim) ? nullptr : victim;
        }
        case IccLichKingSpellKind::RoomHeal:
        {
            Creature* terenas = bot->GetMap()->GetCreature(state.Terenas);
            return PlayerbotAI::IsHeal(bot) && terenas && terenas->HealthBelowPct(95) ? terenas : nullptr;
        }
        case IccLichKingSpellKind::HorrorControl:
            for (auto const& [guid, owner] : state.Group->AddOwners)
            {
                Unit* add = botAI->GetUnit(guid);
                if (add && add->IsAlive() && !add->HasUnitState(UNIT_STATE_STUNNED) &&
                    (botAI->HasAura("Enrage", add) || botAI->HasAura("Frenzy", add)) &&
                    (botAI->HasAura("Frenzy", add) || state.Group->Hunter.IsEmpty() || state.Group->Enrage != guid) &&
                    botAI->CanCastSpell(spell, add))
                    return add;
            }
            return nullptr;
        case IccLichKingSpellKind::ReplaceCleansing:
            return bot->getClass() == CLASS_SHAMAN && AI_VALUE2(bool, "has totem", "cleansing") ? bot : nullptr;
        case IccLichKingSpellKind::RoomInterrupt:
        {
            Creature* warden = bot->GetMap()->GetCreature(state.Warden);
            return warden && warden->IsNonMeleeSpellCast(false) ? warden : nullptr;
        }
        case IccLichKingSpellKind::RoomDispel:
        {
            Creature* terenas = bot->GetMap()->GetCreature(state.Terenas);
            return terenas && botAI->HasAura("Soul Rip", terenas) ? terenas : nullptr;
        }
    }
    return nullptr;
}

bool IccLichKingSpellAction::isUseful()
{
    Unit* target = GetTarget();
    return target && target->IsAlive() && target->GetMap() == bot->GetMap() && CastSpellAction::isUseful();
}

bool IccLichKingFrostmourneAction::Execute(Event /*event*/)
{
    auto const state = AI_VALUE(IccLichKingBotState, "icc lich king state");
    if (state.Terenas.IsEmpty() || PlayerbotAI::IsHeal(bot))
        return false;

    Creature* warden = bot->GetMap()->GetCreature(state.Warden);
    return warden && warden->IsAlive() && bot->GetVictim() != warden && Attack(warden);
}

bool IccLichKingInfestReachAction::Execute(Event /*event*/)
{
    auto const state = AI_VALUE(IccLichKingBotState, "icc lich king state");
    if (!state.Group || !PlayerbotAI::IsHeal(bot) || !state.Terenas.IsEmpty() ||
        botAI->HasAura("Necrotic Plague", bot) || state.Group->Phase == IccLichKingPolicy::Outro)
        return false;

    for (ObjectGuid guid : state.Group->InfestTargets)
    {
        Unit* target = botAI->GetUnit(guid);
        if (!target || !target->IsAlive() || target->GetMap() != bot->GetMap() ||
            !IccLichKingPolicy::NeedsInfestHeal(botAI->HasAura("Infest", target), target->GetHealthPct()))
            continue;
        if (bot->GetDistance(target) <= botAI->GetRange("heal") - 3.0f && bot->IsWithinLOSInMap(target))
            return false;
        return MoveTo(target->GetMapId(), target->GetPositionX(), target->GetPositionY(), target->GetPositionZ(), false,
                      false, false, true, MovementPriority::MOVEMENT_COMBAT);
    }
    return false;
}
