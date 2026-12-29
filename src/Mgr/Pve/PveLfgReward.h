/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_LFG_REWARD_H
#define PLAYERBOTS_PVE_LFG_REWARD_H

#include <map>
#include <mutex>
#include <optional>
#include <tuple>
#include <vector>

#include "PveRunMapStore.h"

class PlayerbotAI;
class WorldPacket;

namespace PlayerbotPve
{
struct PveLfgRewardItem
{
    std::uint32_t Entry = 0;
    std::uint32_t Display = 0;
    std::uint32_t Count = 0;
    bool operator==(PveLfgRewardItem const&) const = default;
};

// Original outgoing notification payload, not a final currency/item delta or dungeon-clear grant.
struct PveLfgRewardNotification
{
    std::uint32_t RandomEntry = 0;
    std::uint32_t DungeonEntry = 0;
    bool Repeated = false;
    std::uint32_t AdvertisedMoney = 0;
    std::uint32_t AdvertisedExperience = 0;
    std::vector<PveLfgRewardItem> Items;
    bool IsConsistent() const;
    bool operator==(PveLfgRewardNotification const&) const = default;
};
std::optional<PveLfgRewardNotification> DecodePveLfgRewardNotification(WorldPacket const& packet);

// Historical source-bound fact. The current native cohort, completion, reward disposition and
// every exit prerequisite still require independent observation before any state/action dispatch.
struct PveLfgRewardObservation
{
    PveControlFence Control;
    std::uint64_t DatabaseRevision = 0;
    std::uint64_t Group = 0;
    std::uint32_t ProfileId = 0;
    std::uint32_t ProfileVersion = 0;
    std::uint32_t Instance = 0;
    std::uint8_t Difficulty = 0;
    PveOwnedRunMember Member;
    std::uint64_t SpatialEpoch = 0;
    Milliseconds ObservedAt = 0;
    PveLfgRewardNotification Notification;
    PveAuthorityWitness RunAuthority;
    PveAuthorityWitness Policy;
    PveAuthorityWitness GroupAuthority;
};

class PveLfgRewardStore
{
public:
    static constexpr std::size_t MaximumFacts = PveRunOwnershipStore::MaximumFrames * 5;
    static PveLfgRewardStore& Instance();
    bool Publish(PveOwnedRunFrame const& owner, PveLfgRewardObservation fact, Milliseconds now);
    std::optional<PveLfgRewardObservation> Read(PveOwnedRunFrame const& owner, PveActorIdentity const& actor,
                                                Milliseconds now) const;
    void Remove(PveControlFence const& control);
    void Prune();
    std::size_t Size() const;

private:
    using Key = std::tuple<std::uint32_t, PveId, std::uint64_t>;
    mutable std::mutex _mutex;
    std::map<Key, PveLfgRewardObservation> _facts;
};

// Current owner-map outgoing observation only; no native LFG manager reads, DB writes or actions.
// Dead/in-combat actors may legitimately receive native rewards and are not filtered as readiness.
void ObservePveNativeLfgReward(PlayerbotAI& ai, WorldPacket const& packet);
}  // namespace PlayerbotPve

#endif
