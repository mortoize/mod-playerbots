/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "UKTriggers.h"

#include "Playerbots.h"
#include "PveDungeonGoals.h"
#include "Spell.h"
#include "ThreatHelpers.h"

Unit* FindUtgardeKeepThreatTarget(Player* bot, uint32 entry)
{
    auto* map = bot ? bot->FindMap() : nullptr;
    if (!map || map->GetId() != 574 || !map->GetInstanceId() || !bot->IsInWorld() || !bot->IsAlive() ||
        bot->IsBeingTeleported() || !bot->GetGroup())
        return nullptr;
    for (auto const& goal : PlayerbotPve::FindPveDungeonEncounterGoals(574, 1))
        if (std::any_of(goal.Anchors.begin(), goal.Anchors.end(),
                        [entry](auto const& anchor) { return anchor.Entry == entry; }))
        {
            auto anchors = PlayerbotPve::ObservePveDungeonGoalAnchors(*map, 1, goal.Id, bot->GetPhaseMask());
            if (!anchors)
                return nullptr;
            for (auto const& anchor : *anchors)
                if (anchor.Source.Entry == entry && anchor.Alive && anchor.Targetable)
                {
                    ObjectGuid guid(anchor.Guid);
                    auto const& threatened = bot->GetThreatMgr().GetThreatenedByMeList();
                    auto found = threatened.find(guid);
                    auto* creature = map->GetCreature(guid);
                    return found != threatened.end() && creature && found->second->GetOwner() == creature ? creature
                                                                                                          : nullptr;
                }
            return nullptr;
        }
    return nullptr;
}

std::optional<uint32> IngvarRoarCastRemaining(Player* bot)
{
    auto* boss = FindUtgardeKeepThreatTarget(bot, 23954);
    auto* spell = boss ? boss->GetCurrentSpell(CURRENT_GENERIC_SPELL) : nullptr;
    if (!spell || spell->getState() != SPELL_STATE_PREPARING || spell->GetCastTimeRemaining() <= 0)
        return std::nullopt;
    auto id = spell->GetSpellInfo()->Id;
    if (id != SPELL_STAGGERING_ROAR_N && id != SPELL_STAGGERING_ROAR_H && id != SPELL_DREADFUL_ROAR_N &&
        id != SPELL_DREADFUL_ROAR_H)
        return std::nullopt;
    return static_cast<uint32>(spell->GetCastTimeRemaining());
}

bool NeedsIngvarCastStop(Player* bot)
{
    auto incoming = IngvarRoarCastRemaining(bot);
    if (!incoming)
        return false;
    for (auto kind : {CURRENT_GENERIC_SPELL, CURRENT_CHANNELED_SPELL})
        if (auto* spell = bot->GetCurrentSpell(kind))
            if ((spell->getState() == SPELL_STATE_PREPARING || spell->getState() == SPELL_STATE_CASTING) &&
                spell->GetCastTimeRemaining() > 0 &&
                std::int64_t(spell->GetCastTimeRemaining()) + IngvarCastStopMargin >= *incoming)
                return true;
    return false;
}

bool KelesethFrostTombTrigger::IsActive()
{
    GuidVector members = AI_VALUE(GuidVector, "group members");
    for (auto& member : members)
    {
        Unit* unit = botAI->GetUnit(member);
        if (unit && unit->HasAura(SPELL_FROST_TOMB))
        {
            return true;
        }
    }
    return false;
}

bool DalronnDpsTrigger::IsActive()
{
    Unit* boss = FindThreatTarget(bot, "dalronn the controller");
    if (!boss || !boss->isTargetableForAttack()) { return false; }

    // This doesn't cause issues with healers currently and they will continue to heal even when included here
    return !PlayerbotAI::IsTank(bot);
}

bool IngvarDreadfulRoarTrigger::IsActive() { return NeedsIngvarCastStop(bot); }

bool IngvarSmashTankTrigger::IsActive()
{
    Unit* boss = FindThreatTarget(bot, "ingvar the plunderer");
    if (!boss || !PlayerbotAI::IsTank(bot)) { return false; }

    if (boss->FindCurrentSpellBySpellId(SPELL_SMASH) ||
        boss->FindCurrentSpellBySpellId(SPELL_DARK_SMASH))
    {
        return true;
    }
    return false;
}

bool IngvarSmashTankReturnTrigger::IsActive()
{
    // Ignore casting state as Ingvar will sometimes chain-cast a roar after a smash..
    // We don't want this to prevent our tank from repositioning properly.
    return FindThreatTarget(bot, "ingvar the plunderer") && PlayerbotAI::IsTank(bot);
}

bool NotBehindIngvarTrigger::IsActive()
{
    auto* boss = FindUtgardeKeepThreatTarget(bot, 23954);
    // SetBehindTargetAction operates on the current melee target. Never move a ranged/healing bot
    // towards an unrelated target merely because Ingvar appears somewhere on its threat list.
    return boss && !PlayerbotAI::IsTank(bot) && AI_VALUE(Unit*, "current target") == boss &&
           bot->IsWithinMeleeRange(boss) && boss->HasInArc(static_cast<float>(M_PI), bot);
}
