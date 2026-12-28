/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "UKTriggers.h"

#include <optional>
#include <vector>

#include "Group.h"
#include "InstanceScript.h"
#include "Playerbots.h"
#include "PveDungeonGoals.h"
#include "Spell.h"
#include "SpellAuras.h"
#include "TemporarySummon.h"
#include "ThreatHelpers.h"

namespace
{
std::optional<std::vector<Player*>> CurrentUtgardeKeepParty(Player* bot)
{
    auto* map = bot ? bot->FindMap() : nullptr;
    auto* group = bot ? bot->GetGroup() : nullptr;
    if (!map || !group || map->GetId() != 574 || !map->GetInstanceId() || !bot->IsInWorld() || !bot->IsAlive() ||
        bot->IsBeingTeleported())
        return std::nullopt;
    // These pointers are used only during this owner-map observation. Never follow the
    // world-owned group's member references into another map or retain a native actor.
    std::vector<Player*> party;
    std::size_t visited = 0;
    for (auto const& reference : map->GetPlayers())
    {
        if (++visited > 128)
            return std::nullopt;
        auto* member = reference.GetSource();
        if (!member || member->FindMap() != map || member->GetGroup() != group)
            continue;
        if (party.size() == 5)
            return std::nullopt;
        party.push_back(member);
    }
    if (std::find(party.begin(), party.end(), bot) == party.end())
        return std::nullopt;
    return party;
}
}  // namespace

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

Unit* FindUtgardeKeepFrostTomb(Player* bot)
{
    // The aura caster is the actual summoned tomb; a nearby creature with entry23965 is insufficient.
    auto* boss = FindUtgardeKeepThreatTarget(bot, 23953);
    auto* group = bot ? bot->GetGroup() : nullptr;
    auto* map = bot ? bot->FindMap() : nullptr;
    auto party = CurrentUtgardeKeepParty(bot);
    if (!party)
        return nullptr;
    if (!boss)
    {
        // A rescuer may be fighting adds without its own boss threat reference. Require an
        // ongoing native encounter and an actual engaged member of this same bounded party.
        // A prisoner-owned tomb can also outlive the exact completed native boss.
        auto* native = map->ToInstanceMap();
        auto* instance = native ? native->GetInstanceScript() : nullptr;
        auto content = instance ? PlayerbotPve::CapturePveContent(*instance) : std::nullopt;
        auto* profile = PlayerbotPve::FindPveContentProfile(574);
        if (!content || !profile || content->Values.size() != profile->Selectors.size())
            return nullptr;
        auto selector = std::find_if(profile->Selectors.begin(), profile->Selectors.end(),
                                     [](auto const& value) { return value.Symbol == "DATA_KELESETH"; });
        if (selector == profile->Selectors.end())
            return nullptr;
        auto const state = content->Values[std::distance(profile->Selectors.begin(), selector)];
        if (state == IN_PROGRESS)
        {
            for (auto* member : *party)
            {
                if (!member || member == bot || member->GetGroup() != group || !member->IsInWorld() ||
                    !member->IsAlive() || !member->IsInCombat() || member->FindMap() != map ||
                    !member->InSamePhase(bot) || member->IsBeingTeleported())
                    continue;
                auto* engaged = FindUtgardeKeepThreatTarget(member, 23953);
                if (engaged && engaged->IsEngaged() && engaged->InSamePhase(bot) &&
                    member->GetExactDist(engaged) <= 100.0f && bot->GetExactDist(engaged) <= 100.0f)
                {
                    boss = engaged;
                    break;
                }
            }
        }
        else if (state == DONE)
        {
            auto anchors = PlayerbotPve::ObservePveDungeonGoalAnchors(*map, 1, 1, bot->GetPhaseMask());
            if (!anchors || anchors->size() != 1 || anchors->front().Alive)
                return nullptr;
            boss = map->GetCreature(ObjectGuid(anchors->front().Guid));
        }
        if (!boss)
            return nullptr;
    }
    Unit* selected = nullptr;
    unsigned selectedPriority = 0;
    for (auto* member : *party)
    {
        if (!member || member->GetGroup() != group || !member->IsInWorld() || !member->IsAlive() ||
            member->FindMap() != map || !member->InSamePhase(bot) || member->IsBeingTeleported() ||
            member->GetExactDist(boss) > 100.0f)
            continue;
        auto* aura = member->GetAura(SPELL_FROST_TOMB);
        auto* tomb = aura ? bot->GetMap()->GetCreature(aura->GetCasterGUID()) : nullptr;
        auto* summon = tomb ? tomb->ToTempSummon() : nullptr;
        if (!summon || summon->GetEntry() != NPC_FROST_TOMB || !summon->IsInWorld() || !summon->IsAlive() ||
            !summon->InSamePhase(bot) || summon->GetSummonerGUID() != member->GetGUID() ||
            !summon->isTargetableForAttack() || !bot->IsValidAttackTarget(summon))
            continue;
        unsigned priority = PlayerbotAI::IsHeal(member) ? 3 : PlayerbotAI::IsTank(member) ? 2 : 1;
        if (!selected || priority > selectedPriority ||
            (priority == selectedPriority && summon->GetGUID() < selected->GetGUID()))
        {
            selected = summon;
            selectedPriority = priority;
        }
    }
    return selected;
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

std::optional<uint32> IngvarSmashCastRemaining(Player* bot)
{
    auto* boss = FindUtgardeKeepThreatTarget(bot, 23954);
    auto* spell = boss ? boss->GetCurrentSpell(CURRENT_GENERIC_SPELL) : nullptr;
    if (!spell || spell->getState() != SPELL_STATE_PREPARING || spell->GetCastTimeRemaining() <= 0)
        return std::nullopt;
    auto id = spell->GetSpellInfo()->Id;
    if (id != SPELL_SMASH_N && id != SPELL_SMASH_H && id != SPELL_DARK_SMASH_N && id != SPELL_DARK_SMASH_H)
        return std::nullopt;
    return static_cast<uint32>(spell->GetCastTimeRemaining());
}

namespace
{
Unit* CurrentIngvarTankTarget(PlayerbotAI* ai)
{
    auto* bot = ai ? ai->GetBot() : nullptr;
    auto* boss = FindUtgardeKeepThreatTarget(bot, 23954);
    auto* current = ai ? ai->GetAiObjectContext()->GetValue<Unit*>("current target") : nullptr;
    return boss && current && current->Get() == boss && PlayerbotAI::IsTank(bot) && bot->IsWithinMeleeRange(boss)
               ? boss
               : nullptr;
}
}  // namespace

bool NeedsIngvarTankDodge(PlayerbotAI* ai)
{
    auto* boss = CurrentIngvarTankTarget(ai);
    return boss && IngvarSmashCastRemaining(ai->GetBot()) && boss->HasInArc(static_cast<float>(M_PI), ai->GetBot());
}

bool NeedsIngvarTankReturn(PlayerbotAI* ai)
{
    auto* boss = CurrentIngvarTankTarget(ai);
    // A native roar after smash does not prevent returning. An active normal/heroic smash does.
    return boss && !IngvarSmashCastRemaining(ai->GetBot()) && !boss->HasInArc(static_cast<float>(M_PI), ai->GetBot());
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
    return !PlayerbotAI::IsTank(bot) && !PlayerbotAI::IsHeal(bot) && FindUtgardeKeepFrostTomb(bot);
}

bool DalronnDpsTrigger::IsActive()
{
    Unit* boss = FindUtgardeKeepThreatTarget(bot, 24201);
    if (!boss || !boss->isTargetableForAttack()) { return false; }

    return !PlayerbotAI::IsTank(bot) && !PlayerbotAI::IsHeal(bot);
}

bool IngvarDreadfulRoarTrigger::IsActive() { return NeedsIngvarCastStop(bot); }

bool IngvarSmashTankTrigger::IsActive() { return NeedsIngvarTankDodge(botAI); }

bool IngvarSmashTankReturnTrigger::IsActive() { return NeedsIngvarTankReturn(botAI); }

bool NotBehindIngvarTrigger::IsActive()
{
    auto* boss = FindUtgardeKeepThreatTarget(bot, 23954);
    // SetBehindTargetAction operates on the current melee target. Never move a ranged/healing bot
    // towards an unrelated target merely because Ingvar appears somewhere on its threat list.
    return boss && !PlayerbotAI::IsTank(bot) && AI_VALUE(Unit*, "current target") == boss &&
           bot->IsWithinMeleeRange(boss) && boss->HasInArc(static_cast<float>(M_PI), bot);
}
