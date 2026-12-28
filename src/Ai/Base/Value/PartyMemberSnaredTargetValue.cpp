/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PartyMemberSnaredTargetValue.h"

#include <limits>

#include "Map.h"
#include "NativeMapParty.h"
#include "PlayerbotAIAware.h"
#include "Playerbots.h"

class PartyMemberSnaredTargetPredicate : public FindPlayerPredicate, public PlayerbotAIAware
{
public:
    PartyMemberSnaredTargetPredicate(PlayerbotAI* botAI)
        : PlayerbotAIAware(botAI)
    {
    }

    bool Check(Unit* unit) override
    {
        if (!unit || !unit->IsAlive() || !unit->IsInWorld() || unit == botAI->GetBot())
            return false;

        auto* observer = botAI->GetBot();
        if (!observer || !observer->IsInWorld() || !observer->FindMap() || observer->IsDuringRemoveFromWorld() ||
            observer->IsBeingTeleported() || unit->FindMap() != observer->FindMap() || !unit->InSamePhase(observer))
            return false;
        if (auto* player = unit->ToPlayer();
            player && (player->IsDuringRemoveFromWorld() || player->IsBeingTeleported()))
            return false;
        if (!observer->IsWithinLOSInMap(unit))
            return false;

        return botAI->IsMovementImpaired(unit) && !botAI->HasAnyAuraOf(unit, "stealth", "prowl", nullptr);
    }
};

Unit* PartyMemberSnaredTargetValue::Calculate()
{
    Group* group = bot->GetGroup();
    if (!group)
        return nullptr;

    PartyMemberSnaredTargetPredicate predicate(botAI);
    Player* bestTarget = nullptr;
    float closestDistanceSq = std::numeric_limits<float>::max();

    std::vector<Player*> party;
    if (auto* map = bot->FindMap(); map && map->IsDungeon())
    {
        auto observed = EncounterHelpers::ObserveCurrentMapParty(bot, 40);
        if (!observed)
            return nullptr;
        party = std::move(*observed);
    }
    else
    {
        std::size_t visited = 0;
        for (auto* reference = group->GetFirstMember(); reference; reference = reference->next())
        {
            if (++visited > 40)
                return nullptr;
            if (auto* member = reference->GetSource())
                party.push_back(member);
        }
    }
    for (auto* member : party)
    {
        if (!predicate.Check(member))
            continue;

        float const distanceSq = bot->GetExactDist2dSq(member->GetPositionX(), member->GetPositionY());
        if (distanceSq < closestDistanceSq)
        {
            closestDistanceSq = distanceSq;
            bestTarget = member;
        }
    }

    return bestTarget;
}
