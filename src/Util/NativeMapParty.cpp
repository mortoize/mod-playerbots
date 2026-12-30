/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "NativeMapParty.h"

#include <algorithm>

#include "Creature.h"
#include "EncounterMarkers.h"
#include "EncounterTank.h"
#include "Group.h"
#include "GroupRosterStore.h"
#include "Map.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "SupportExecutionPolicy.h"
#include "WorldSession.h"

namespace EncounterHelpers
{
bool IsFreeEncounterTank(Player* player)
{
    auto* ai = player ? sPlayerbotsMgr.GetLifecycleAI(player) : nullptr;
    return ai && player->IsAlive() && PlayerbotAI::IsTank(player) && !ai->GetMaster() && player->GetSession() &&
           player->GetSession()->GetSessionOrigin() == SessionOrigin::Headless && !ai->GetSupportState().IsPaused() &&
           !ai->GetSupportState().Intent() && !ai->GetSupportState().DueIntent() && !player->GetCharmerGUID() &&
           !player->GetVehicle() && !PlayerbotAdmin::IsBlocked(player->GetGUID()) &&
           !PlayerbotAdmin::IsHeld(player->GetGUID()) && !PlayerbotAdmin::IsSaving(player->GetGUID());
}

std::uint32_t EncounterTauntSpell(Player const& player)
{
    switch (player.getClass())
    {
        case CLASS_WARRIOR:
            return 355;
        case CLASS_DRUID:
            return 6795;
        case CLASS_PALADIN:
            return 62124;
        case CLASS_DEATH_KNIGHT:
            return 56222;
        default:
            return 0;
    }
}

// A missing member can be a human marking targets from another map.
// Only a completely observed bot party may update shared raid icons.
bool MayMarkEncounter(Player& bot)
{
    Group* group = bot.GetGroup();
    if (!group || !group->IsMember(bot.GetGUID()) || group->GetMembersCount() > 40)
        return false;
    for (auto const& slot : group->GetMemberSlots())
    {
        auto* member = ObjectAccessor::GetPlayer(bot, slot.guid);
        if (!member || member->GetGroup() != group || !member->IsInWorld() || !member->InSamePhase(&bot) ||
            member->IsDuringRemoveFromWorld() || member->IsBeingTeleported() || !member->GetSession() ||
            member->GetSession()->IsLoggingOut() || member->GetSession()->GetSessionOrigin() != SessionOrigin::Headless)
            return false;
        auto* ai = sPlayerbotsMgr.GetLifecycleAI(member);
        if (!ai || ai->GetMaster())
            return false;
    }
    return true;
}

bool SetBotEncounterIcon(Player* bot, Group* group, std::uint8_t icon, ObjectGuid target)
{
    if (!bot || !group || bot->GetGroup() != group || icon >= 8 || !MayMarkEncounter(*bot))
        return false;
    if (group->GetTargetIcon(icon) != target)
        group->SetTargetIcon(icon, bot->GetGUID(), target);
    return true;
}

Creature* FindNativeMainGuardian(Player const& owner)
{
    auto pet = owner.GetPetGUID();
    if (!pet || !owner.FindMap() || !owner.IsInWorld() || owner.IsDuringRemoveFromWorld() || owner.IsBeingTeleported())
        return nullptr;
    // Unit::GetGuardianPet clears an unresolved slot. Observation must preserve the slot.
    auto* guardian = ObjectAccessor::GetCreatureOrPetOrVehicle(owner, pet);
    if (!guardian || guardian->GetGUID() != pet || !guardian->HasUnitTypeMask(UNIT_MASK_GUARDIAN) ||
        !guardian->IsInWorld() || guardian->IsDuringRemoveFromWorld() || !guardian->IsAlive() ||
        guardian->FindMap() != owner.FindMap() || !guardian->InSamePhase(&owner) ||
        guardian->GetOwnerGUID() != owner.GetGUID() || guardian->GetCharmerGUID() ||
        !owner.m_Controlled.contains(guardian))
        return nullptr;
    return guardian;
}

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

std::optional<NativeTankSource> CurrentNativeTankSource(Player* observer)
{
    auto* group = observer ? observer->GetGroup() : nullptr;
    if (!group)
        return std::nullopt;
    auto party = ObserveCurrentMapParty(observer, 40);
    auto roster = PlayerbotPve::GroupRosterStore::Instance().Snapshot(group->GetGUID().GetRawValue(),
                                                                      PlayerbotPve::MonotonicNow());
    if (!party || !roster || !roster->Authority || !roster->Authority->load(std::memory_order_acquire))
        return std::nullopt;
    for (auto* player : *party)
    {
        auto* session = player->GetSession();
        auto record = std::find_if(roster->Members.begin(), roster->Members.end(),
                                   [&](auto const& value) { return value.Guid == player->GetGUID().GetRawValue(); });
        if (!session || record == roster->Members.end() || !record->SessionEpoch ||
            record->SessionEpoch != session->GetSessionEpoch())
            return std::nullopt;
    }
    NativeTankSource result;
    for (auto const& record : roster->Members)
    {
        if (record.Flags & MEMBER_FLAG_MAINTANK)
        {
            if (!result.Main.IsEmpty())
                return std::nullopt;  // Ambiguous nomination is not an implicit tank assignment.
            result.Main = ObjectGuid(record.Guid);
            result.ExplicitMain = true;
        }
        auto player = std::find_if(party->begin(), party->end(),
                                   [&](auto* value) { return value->GetGUID().GetRawValue() == record.Guid; });
        if (player != party->end())
            result.Members.push_back({*player, record.Flags});
    }
    // Snapshot members are GUID-ordered, making an unmarked local fallback stable across
    // native reference insertion order. An explicit but absent/dead nomination is not replaced.
    if (result.Main.IsEmpty())
        for (auto const& member : result.Members)
            if (member.Actor->IsAlive() && PlayerbotAI::IsTank(member.Actor))
            {
                result.Main = member.Actor->GetGUID();
                break;
            }
    return result;
}

std::int32_t NativeTankSource::AssistIndex(Player const* player, bool livingOnly) const
{
    if (!player || Main.IsEmpty())
        return -1;
    std::int32_t index = 0;
    // Keep assistant flags first and GUID order within each partition.
    for (bool assistant : {true, false})
        for (auto const& member : Members)
        {
            auto* actor = member.Actor;
            if (actor->GetGUID() == Main || !PlayerbotAI::IsTank(actor) || (livingOnly && !actor->IsAlive()) ||
                static_cast<bool>(member.Flags & MEMBER_FLAG_ASSISTANT) != assistant)
                continue;
            if (actor == player)
                return index;
            ++index;
        }
    return -1;
}

}  // namespace EncounterHelpers
