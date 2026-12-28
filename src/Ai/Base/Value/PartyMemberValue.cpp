/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PartyMemberValue.h"

#include <algorithm>

#include "Corpse.h"
#include "Group.h"
#include "Map.h"
#include "NativeMapParty.h"
#include "Pet.h"
#include "PlayerbotAI.h"
#include "ServerFacade.h"
#include "Spell.h"

namespace
{
bool CurrentPartyUnit(Player* observer, Unit* unit)
{
    if (!observer || !unit || !observer->IsInWorld() || !observer->FindMap() || !unit->IsInWorld() ||
        unit->FindMap() != observer->FindMap() || !unit->InSamePhase(observer))
        return false;
    auto* player = unit->ToPlayer();
    return !player || (!player->IsGameMaster() && !player->IsDuringRemoveFromWorld() && !player->IsBeingTeleported());
}
}  // namespace

Unit* PartyMemberValue::FindPartyMember(std::vector<Player*>* party, FindPlayerPredicate& predicate)
{
    if (!party || party->size() > 40)
        return nullptr;
    for (auto* player : *party)
    {
        // Domain/presence precedes all role/spell/aura predicates, including corpse selection.
        if (!CurrentPartyUnit(bot, player))
            continue;
        if (Check(player) && predicate.Check(player))
            return player;
        if (auto* pet = player->GetPet(); CurrentPartyUnit(bot, pet) && Check(pet) && predicate.Check(pet))
            return pet;
    }
    return nullptr;
}

Unit* PartyMemberValue::FindPartyMember(FindPlayerPredicate& predicate, bool /*ignoreOutOfGroup*/)
{
    auto* group = bot->GetGroup();
    if (!group)
    {
        std::vector<Player*> solo{bot};
        return FindPartyMember(&solo, predicate);
    }
    auto* map = bot->FindMap();
    bool localInstance = map && map->IsDungeon();
    std::vector<Player*> current;
    if (localInstance)
    {
        auto observed = EncounterHelpers::ObserveCurrentMapParty(bot, 40);
        if (!observed)
            return nullptr;  // Unknown native membership never falls back to world group references.
        current = std::move(*observed);
        std::stable_partition(current.begin(), current.end(),
                              [&](auto* player) { return player->GetSubGroup() == bot->GetSubGroup(); });
    }
    else
    {
        GuidList nearest;
        std::size_t visited = 0;
        for (auto* reference = group->GetFirstMember(); reference; reference = reference->next())
        {
            if (++visited > 40)
                return nullptr;
            auto* player = reference->GetSource();
            if (!player)
                continue;
            if (reference->getSubGroup() == bot->GetSubGroup())
                nearest.push_front(player->GetGUID());
            else
                nearest.push_back(player->GetGUID());
        }
        for (auto guid : nearest)
            if (auto* player = botAI->GetPlayer(guid))
                current.push_back(player);
    }
    auto* master = GetMaster();
    if (localInstance && std::find(current.begin(), current.end(), master) == current.end())
        master = nullptr;
    std::vector<Player*> masters, healers, tanks, others;
    if (master && CurrentPartyUnit(bot, master))
        masters.push_back(master);
    for (auto* player : current)
    {
        if (!CurrentPartyUnit(bot, player) || player == master)
            continue;
        if (PlayerbotAI::IsHeal(player))
            healers.push_back(player);
        else if (PlayerbotAI::IsTank(player))
            tanks.push_back(player);
        else
            others.push_back(player);
    }
    for (auto* candidates : {&masters, &healers, &tanks, &others})
        if (auto* target = FindPartyMember(candidates, predicate))
            return target;
    return nullptr;
}

bool PartyMemberValue::Check(Unit* player)
{
    return CurrentPartyUnit(bot, player) && bot->GetDistance(player) < sPlayerbotAIConfig.SpellDistance * 2 &&
           bot->IsWithinLOSInMap(player);
}

bool PartyMemberValue::IsTargetOfSpellCast(Player* target, SpellEntryPredicate& predicate)
{
    if (target && (!target->IsInMap(bot) || !target->InSamePhase(bot)))
        return false;
    // GuidVector nearestPlayers = AI_VALUE(GuidVector, "nearest friendly players");
    ObjectGuid targetGuid = target ? target->GetGUID() : bot->GetGUID();
    ObjectGuid corpseGuid = target && target->GetCorpse() ? target->GetCorpse()->GetGUID() : ObjectGuid::Empty;

    Group* group = bot->GetGroup();
    if (!group)
    {
        return false;
    }
    std::vector<Player*> party;
    if (auto* map = bot->FindMap(); map && map->IsDungeon())
    {
        auto observed = EncounterHelpers::ObserveCurrentMapParty(bot, 40);
        if (!observed)
            return false;
        party = std::move(*observed);
    }
    else
    {
        std::size_t visited = 0;
        for (auto* reference = group->GetFirstMember(); reference; reference = reference->next())
        {
            if (++visited > 40)
                return false;
            party.push_back(reference->GetSource());
        }
    }
    for (auto* player : party)
    {
        if (!player || player == bot || !player->IsInMap(bot) || !player->InSamePhase(bot) ||
            player->GetGroup() != group || player->IsDuringRemoveFromWorld() || player->IsBeingTeleported())
            continue;

        if (player->IsNonMeleeSpellCast(true))
        {
            for (uint8 type = CURRENT_GENERIC_SPELL; type < CURRENT_MAX_SPELL; type++)
            {
                Spell* spell = player->GetCurrentSpell((CurrentSpellTypes)type);
                if (spell && predicate.Check(spell->m_spellInfo))
                {
                    ObjectGuid unitTarget = spell->m_targets.GetUnitTargetGUID();
                    if (unitTarget && unitTarget == targetGuid)
                        return true;
                    ObjectGuid corpseTarget = spell->m_targets.GetCorpseTargetGUID();
                    if (corpseTarget && corpseTarget == corpseGuid)
                        return true;
                }
            }
        }
    }

    return false;
}

class FindMainTankPlayer : public FindPlayerPredicate
{
public:
    virtual bool Check(Unit* unit)
    {
        Player* player = unit->ToPlayer();
        if (!player)
        {
            return false;
        }
        return PlayerbotAI::IsMainTank(player);
    }
};

Unit* PartyMemberMainTankValue::Calculate()
{
    FindMainTankPlayer findMainTankPlayer;
    return FindPartyMember(findMainTankPlayer);
}
