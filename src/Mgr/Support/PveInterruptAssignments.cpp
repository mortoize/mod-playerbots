/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveInterruptAssignments.h"

#include <algorithm>

#include "AutomaticManaSupport.h"
#include "Group.h"
#include "GroupRosterStore.h"
#include "GroupSupportMgr.h"
#include "Map.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "Spell.h"
#include "SpellHistory.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "SupportEffectObserver.h"
#include "SupportExecutionPolicy.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
bool PveInterruptAssignments::Offer(InterruptSource source, InterruptVolunteer bot, std::uint64_t group,
                                    std::uint64_t revision, std::uint64_t now, bool late, bool execute)
{
    if (!source.Guid || !source.Spell || !source.Cookie || !bot.Guid || !bot.Session || !bot.Control || !bot.Spatial ||
        !bot.Spell || !group || !revision || !now)
        return false;

    auto key = std::pair{source.Guid, source.Slot};
    auto found = _casts.find(key);
    if (found == _casts.end() || found->second.Source != source || found->second.Group != group ||
        found->second.Revision != revision)
    {
        if (execute || (found == _casts.end() && _casts.size() >= 128))
            return false;

        _casts[key] = Pair{source, bot, {}, group, revision, now};
        return true;
    }

    auto& pair = found->second;
    if (now < pair.LastSeen)
        return false;

    pair.LastSeen = now;
    if (bot == pair.Primary)
    {
        if (pair.PrimaryTried || pair.BackupTried)
            return false;

        pair.PrimaryTried = execute;
        return true;
    }
    if (bot.Guid == pair.Primary.Guid || pair.BackupTried)
        return false;

    if (!pair.Backup.Guid && !execute)
        pair.Backup = bot;

    if (bot != pair.Backup || (!late && !pair.PrimaryFailed))
        return false;

    pair.BackupTried = execute;
    return true;
}

void PveInterruptAssignments::Failed(InterruptSource source, InterruptVolunteer bot)
{
    auto found = _casts.find({source.Guid, source.Slot});
    if (found != _casts.end() && found->second.Source == source && found->second.Primary == bot &&
        found->second.PrimaryTried)
        found->second.PrimaryFailed = true;
}

void PveInterruptAssignments::Retire(std::uint64_t source, std::uint8_t slot) { _casts.erase({source, slot}); }

void PveInterruptAssignments::Expire(std::uint64_t now)
{
    std::erase_if(_casts, [now](auto const& entry)
                  { return now < entry.second.LastSeen || now - entry.second.LastSeen > 120000; });
}

bool IsInterruptClassSpell(std::string const& spell)
{
    return spell == "kick" || spell == "pummel" || spell == "shield bash" || spell == "mind freeze" ||
           spell == "counterspell" || spell == "wind shear";
}

// Paired core Spell::EffectInterruptCast and Unit::InterruptSpell. Silence/stun alone is not a kick.
bool InterruptibleCreatureSpell(SpellInfo const& info, bool channel)
{
    return info.PreventionType == SPELL_PREVENTION_TYPE_SILENCE &&
           (channel ? (info.ChannelInterruptFlags & CHANNEL_INTERRUPT_FLAG_INTERRUPT) != 0
                    : (info.InterruptFlags & SPELL_INTERRUPT_FLAG_INTERRUPT) != 0);
}

namespace
{
Spell* ActiveCast(Unit& enemy)
{
    for (auto slot : {CURRENT_GENERIC_SPELL, CURRENT_CHANNELED_SPELL})
    {
        auto* active = enemy.GetCurrentSpell(slot);
        if (!active || active->GetCaster() != &enemy || !active->IsInterruptable() || active->IsTriggered() ||
            active->GetCurrentContainer() != slot || active->GetCastTimeRemaining() <= 0 ||
            (active->getState() != SPELL_STATE_CASTING &&
             (active->getState() != SPELL_STATE_PREPARING || active->GetCastTime() <= 0)))
            continue;

        auto const* info = active->GetSpellInfo();
        if (info && InterruptibleCreatureSpell(*info, slot == CURRENT_CHANNELED_SPELL))
            return active;
    }
    return nullptr;
}

bool Ready(Player& bot, Unit& enemy, SpellInfo const& info)
{
    if (!bot.HasActiveSpell(info.Id) || info.IsChanneled() || info.Speed ||
        bot.IsNonMeleeSpellCast(false, false, true) || bot.HasUnitState(UNIT_STATE_LOST_CONTROL) ||
        bot.GetSpellHistory()->HasGlobalCooldown(&info) || !bot.IsWithinLOSInMap(&enemy) ||
        enemy.IsImmunedToSpell(&info, &bot))
        return false;

    auto cooldown = ObserveSupportCooldown(bot, info);
    auto budget = ForecastAvailableSupportBudget(bot, info.Id);
    if (!cooldown || *cooldown || !budget || budget->CastOccupancy > 1 ||
        (info.CastTimeEntry && info.CastTimeEntry->CastTime > 0))
        return false;

    if (info.RangeEntry && (info.RangeEntry->Flags & SPELL_RANGE_MELEE))
    {
        if (!bot.IsWithinMeleeRange(&enemy))
            return false;
    }
    else
    {
        auto range = ObserveSupportSpellMaximumRange(bot, enemy, info);
        if (!range || *range <= 0 || !bot.IsWithinDistInMap(&enemy, *range))
            return false;
    }

    for (auto const& effect : info.GetEffects())
        if (effect.Effect == SPELL_EFFECT_INTERRUPT_CAST &&
            !enemy.IsImmunedToSpellEffect(&info, effect.EffectIndex, &bot))
            return true;

    return false;
}

bool PendingInterrupt(Player& bot, Unit& enemy, GroupRosterSnapshot const& roster)
{
    for (auto const& member : roster.Members)
    {
        auto* actor = ObjectAccessor::GetPlayer(bot, ObjectGuid(member.Guid));
        if (!actor || !actor->GetSession() || actor->GetSession()->GetSessionEpoch() != member.SessionEpoch ||
            actor->GetGroup() != bot.GetGroup())
            continue;

        auto* spell = actor->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        if (spell && spell->getState() == SPELL_STATE_PREPARING && spell->m_targets.GetUnitTarget() == &enemy &&
            spell->GetSpellInfo()->HasEffect(SPELL_EFFECT_INTERRUPT_CAST))
            return true;
    }
    return false;
}
}  // namespace

std::optional<bool> CoordinatePveInterrupt(PlayerbotAI& ai, Unit* enemy, std::string const& spell, std::uint32_t id,
                                           bool execute, bool healerAction)
{
    auto* bot = ai.GetBot();
    if (!sPlayerbotAIConfig.GroupSupportEnabled || !bot || !bot->GetGroup() || !bot->GetSession() ||
        bot->GetSession()->GetSessionOrigin() != SessionOrigin::Headless || !bot->GetMap() ||
        bot->GetMap()->IsBattlegroundOrArena() || !enemy || !enemy->IsCreature() || enemy->IsControlledByPlayer() ||
        !IsInterruptClassSpell(spell))
        return std::nullopt;

    auto& state = ai.GetSupportState();
    if (auto const& intent = state.Intent(); intent && intent->Origin != ExecutionOrigin::Automatic)
        return std::nullopt;

    auto ledger = state.Reservations();
    if (!ledger || !ledger->Context().IsValid())
        return std::nullopt;

    auto now = MonotonicNow();
    auto group = bot->GetGroup()->GetGUID().GetRawValue();
    auto roster = GroupRosterStore::Instance().Snapshot(group, now);
    auto observer = GroupSupportMgr::Instance().Observer(bot->GetMap());
    auto const* info = sSpellMgr->GetSpellInfo(id);
    if (!observer || !roster || !roster->Authority || !roster->Authority->load(std::memory_order_acquire) || !info ||
        ledger->Context().GroupGuid != group || ledger->Context().WorldRosterRevision != roster->Revision ||
        !bot->IsInWorld() || bot->IsDuringRemoveFromWorld() || bot->IsBeingTeleported() || !enemy->IsAlive() ||
        !enemy->IsInWorld() || bot->GetMap() != enemy->GetMap() || !bot->InSamePhase(enemy) ||
        !bot->IsInCombatWith(enemy) || !bot->IsValidAttackTarget(enemy) || state.DueIntent() ||
        FindAutomaticManaCaster(*bot, *roster, *ledger) != &ai)
        return false;

    auto* active = ActiveCast(*enemy);
    if (!active || !Ready(*bot, *enemy, *info) || PendingInterrupt(*bot, *enemy, *roster))
        return false;

    InterruptSource source{enemy->GetGUID().GetRawValue(), active->GetSpellInfo()->Id,
                           reinterpret_cast<std::uintptr_t>(active),
                           static_cast<std::uint8_t>(active->GetCurrentContainer())};
    InterruptVolunteer volunteer{bot->GetGUID().GetRawValue(), bot->GetSession()->GetSessionEpoch(),
                                 state.ControlEpoch(), state.SpatialEpoch(), id};
    auto& assignments = observer->Interrupts();
    auto duration =
        active->getState() == SPELL_STATE_CASTING ? active->GetSpellInfo()->GetDuration() : active->GetCastTime();
    bool late = duration > 0 && active->GetCastTimeRemaining() <= duration / 2;
    // Enemy-healer target selection happens in a value, not InterruptSpellTrigger.
    if (execute && healerAction && !assignments.Offer(source, volunteer, group, roster->Revision, now, late, false))
        return false;

    if (!assignments.Offer(source, volunteer, group, roster->Revision, now, late, execute))
        return false;

    if (!execute)
        return true;

    if (ActiveCast(*enemy) == active && SupportExecutionPolicy::AllowSpell(ai, id, enemy) && ai.CastSpell(spell, enemy))
        return true;

    assignments.Failed(source, volunteer);
    return false;
}
}  // namespace PlayerbotPve
