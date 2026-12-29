/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveLfgReward.h"

#include <algorithm>

#include "DBCStores.h"
#include "Group.h"
#include "LFGMgr.h"
#include "Map.h"
#include "Opcodes.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PveActorClaims.h"
#include "PveReadinessRuntime.h"
#include "QuestDef.h"
#include "WorldPacket.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
constexpr std::size_t HeaderBytes = 30;
constexpr std::size_t ItemBytes = 12;
constexpr std::uint32_t EntryIdMask = 0x00ffffffu;

bool Alive(PveAuthorityWitness const& witness) { return witness && witness->load(std::memory_order_acquire); }

bool Live(PveLfgRewardObservation const& fact)
{
    return Alive(fact.RunAuthority) && Alive(fact.Policy) && Alive(fact.GroupAuthority) &&
           Alive(fact.Member.ControlAuthority);
}

bool Matches(PveOwnedRunFrame const& owner, PveLfgRewardObservation const& fact, Milliseconds now)
{
    if (!owner.IsCurrent(now) || owner.Members.size() != 5 || owner.Difficulty > 1 || !Live(fact) ||
        fact.Control != owner.Control || !fact.DatabaseRevision || fact.DatabaseRevision > owner.DatabaseRevision ||
        fact.Group != owner.Group || fact.ProfileId != owner.ProfileId || fact.ProfileVersion != owner.ProfileVersion ||
        fact.Instance != owner.Instance || fact.Difficulty != owner.Difficulty || !fact.SpatialEpoch ||
        !fact.ObservedAt || fact.ObservedAt > now || fact.RunAuthority != owner.RunAuthority ||
        fact.Policy != owner.Policy || fact.GroupAuthority != owner.GroupAuthority || !fact.Notification.IsConsistent())
        return false;
    auto member = std::find_if(owner.Members.begin(), owner.Members.end(),
                               [&](auto const& value) { return value.Actor == fact.Member.Actor; });
    return member != owner.Members.end() && member->AssignedRole == fact.Member.AssignedRole &&
           member->ControlEpoch == fact.Member.ControlEpoch &&
           member->ControlAuthority == fact.Member.ControlAuthority && member->Subgroup == fact.Member.Subgroup;
}
}  // namespace

bool PveLfgRewardNotification::IsConsistent() const
{
    auto randomType = RandomEntry >> 24;
    auto dungeonType = DungeonEntry >> 24;
    return (RandomEntry & EntryIdMask) && (DungeonEntry & EntryIdMask) && randomType == lfg::LFG_TYPE_RANDOM &&
           (dungeonType == lfg::LFG_TYPE_DUNGEON || dungeonType == lfg::LFG_TYPE_HEROIC) &&
           Items.size() <= QUEST_REWARDS_COUNT &&
           std::all_of(Items.begin(), Items.end(), [](auto const& item) { return item.Entry != 0; });
}

std::optional<PveLfgRewardNotification> DecodePveLfgRewardNotification(WorldPacket const& packet)
{
    if (packet.GetOpcode() != SMSG_LFG_PLAYER_REWARD || packet.size() < HeaderBytes ||
        packet.size() > HeaderBytes + QUEST_REWARDS_COUNT * ItemBytes)
        return std::nullopt;
    WorldPacket input(packet);
    input.rpos(0);
    PveLfgRewardNotification result;
    std::uint8_t repeated = 0, count = 0;
    std::uint32_t marker = 0, reservedFirst = 0, reservedSecond = 0;
    input >> result.RandomEntry >> result.DungeonEntry >> repeated >> marker >> result.AdvertisedMoney >>
        result.AdvertisedExperience >> reservedFirst >> reservedSecond >> count;
    if (repeated > 1 || marker != 1 || reservedFirst || reservedSecond || count > QUEST_REWARDS_COUNT ||
        packet.size() != HeaderBytes + count * ItemBytes)
        return std::nullopt;
    result.Repeated = repeated != 0;
    result.Items.reserve(count);
    for (std::uint8_t index = 0; index < count; ++index)
    {
        PveLfgRewardItem item;
        input >> item.Entry >> item.Display >> item.Count;
        result.Items.push_back(item);
    }
    return result.IsConsistent() ? std::optional{std::move(result)} : std::nullopt;
}

PveLfgRewardStore& PveLfgRewardStore::Instance()
{
    static PveLfgRewardStore store;
    return store;
}

bool PveLfgRewardStore::Publish(PveOwnedRunFrame const& owner, PveLfgRewardObservation fact, Milliseconds now)
{
    if (fact.ObservedAt != now || !Matches(owner, fact, now))
        return false;
    std::lock_guard lock(_mutex);
    std::erase_if(_facts, [](auto const& entry) { return !Live(entry.second); });
    Key key{owner.Control.Realm, owner.Control.Run, fact.Member.Actor.Guid};
    auto old = _facts.find(key);
    if (old != _facts.end())
    {
        // Duplicate notification retains its original receipt and timestamp. Changed source/payload
        // is not a new reward occurrence, and cannot overwrite a previously observed fact.
        return Matches(owner, old->second, now) && old->second.Notification == fact.Notification;
    }
    if (_facts.size() >= MaximumFacts)
        return false;
    _facts.emplace(std::move(key), std::move(fact));
    return true;
}

std::optional<PveLfgRewardObservation> PveLfgRewardStore::Read(PveOwnedRunFrame const& owner,
                                                               PveActorIdentity const& actor, Milliseconds now) const
{
    std::lock_guard lock(_mutex);
    auto found = _facts.find(Key{owner.Control.Realm, owner.Control.Run, actor.Guid});
    return found != _facts.end() && found->second.Member.Actor == actor && Matches(owner, found->second, now)
               ? std::optional{found->second}
               : std::nullopt;
}

void PveLfgRewardStore::Remove(PveControlFence const& control)
{
    std::lock_guard lock(_mutex);
    std::erase_if(_facts, [&](auto const& entry) { return entry.second.Control == control; });
}

void PveLfgRewardStore::Prune()
{
    std::lock_guard lock(_mutex);
    std::erase_if(_facts, [](auto const& entry) { return !Live(entry.second); });
}

std::size_t PveLfgRewardStore::Size() const
{
    std::lock_guard lock(_mutex);
    return _facts.size();
}

void ObservePveNativeLfgReward(PlayerbotAI& ai, WorldPacket const& packet)
{
    if (packet.GetOpcode() != SMSG_LFG_PLAYER_REWARD || !sPlayerbotAIConfig.AutonomousPveEnabled)
        return;
    auto notification = DecodePveLfgRewardNotification(packet);
    auto* player = ai.GetBot();
    auto* map = player ? player->FindMap() : nullptr;
    auto* group = player ? player->GetGroup() : nullptr;
    if (!notification || !player || !map || !group || !group->isLFGGroup() || !map->IsDungeon() || map->IsRaid() ||
        !player->IsInWorld() || player->IsDuringRemoveFromWorld() || !player->GetSession() ||
        player->GetSession()->IsLoggingOut())
        return;
    // Immutable original DBC identity is safe on the owner map; world-owned LFG state is
    // observed separately. A foreign destination/category cannot become this run's receipt.
    auto const* destination = sLFGDungeonStore.LookupEntry(notification->DungeonEntry & EntryIdMask);
    auto const* category = sLFGDungeonStore.LookupEntry(notification->RandomEntry & EntryIdMask);
    auto expectedCategory = map->GetDifficulty() == DUNGEON_DIFFICULTY_HEROIC ? lfg::RANDOM_DUNGEON_HEROIC_WOTLK
                                                                              : lfg::RANDOM_DUNGEON_NORMAL_WOTLK;
    if (!destination || !category || destination->Entry() != notification->DungeonEntry ||
        category->Entry() != notification->RandomEntry || category->ID != expectedCategory ||
        destination->MapID != map->GetId() || destination->Difficulty != map->GetDifficulty() ||
        destination->GroupID != category->GroupID)
        return;
    auto now = MonotonicNow();
    auto actor = CapturePveActor(player, &ai);
    auto groupGuid = group->GetGUID().GetRawValue();
    auto owner = PveRunOwnershipStore::Instance().Read(groupGuid, actor, now);
    if (!owner || owner->ProfileId != map->GetId() || owner->Instance != map->GetInstanceId() ||
        owner->Difficulty != map->GetDifficulty() || !SharedPveActorClaims()->Owns(owner->Control, actor.Guid))
        return;
    auto member = std::find_if(owner->Members.begin(), owner->Members.end(),
                               [&](auto const& value) { return value.Actor == actor; });
    auto const& state = ai.GetSupportState();
    if (member == owner->Members.end() || member->ControlEpoch != state.ControlEpoch() || !state.SpatialEpoch())
        return;
    PveLfgRewardObservation fact;
    fact.Control = owner->Control;
    fact.DatabaseRevision = owner->DatabaseRevision;
    fact.Group = owner->Group;
    fact.ProfileId = owner->ProfileId;
    fact.ProfileVersion = owner->ProfileVersion;
    fact.Instance = owner->Instance;
    fact.Difficulty = owner->Difficulty;
    fact.Member = *member;
    fact.SpatialEpoch = state.SpatialEpoch();
    fact.ObservedAt = now;
    fact.Notification = std::move(*notification);
    fact.RunAuthority = owner->RunAuthority;
    fact.Policy = owner->Policy;
    fact.GroupAuthority = owner->GroupAuthority;
    PveLfgRewardStore::Instance().Publish(*owner, std::move(fact), now);
}
}  // namespace PlayerbotPve
