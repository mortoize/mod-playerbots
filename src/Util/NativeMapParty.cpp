/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "NativeMapParty.h"

#include <algorithm>

#include "Map.h"
#include "Player.h"

namespace EncounterHelpers
{
std::optional<std::vector<Player*>> ObserveCurrentMapParty(Player* observer, std::uint8_t maximumMembers)
{
    auto* map = observer ? observer->FindMap() : nullptr;
    auto* group = observer ? observer->GetGroup() : nullptr;
    if (!map || !group || !maximumMembers || maximumMembers > 40 || !observer->IsInWorld() ||
        observer->IsDuringRemoveFromWorld() || observer->IsBeingTeleported())
        return std::nullopt;
    std::vector<Player*> party;
    std::size_t visited = 0, localMembers = 0;
    for (auto const& reference : map->GetPlayers())
    {
        if (++visited > 128)
            return std::nullopt;
        auto* member = reference.GetSource();
        if (!member || member->FindMap() != map || member->GetGroup() != group)
            continue;
        if (++localMembers > maximumMembers)
            return std::nullopt;
        if (member->IsInWorld() && !member->IsDuringRemoveFromWorld() && !member->IsBeingTeleported() &&
            member->InSamePhase(observer))
            party.push_back(member);
    }
    if (std::find(party.begin(), party.end(), observer) == party.end())
        return std::nullopt;
    return party;
}
}  // namespace EncounterHelpers
