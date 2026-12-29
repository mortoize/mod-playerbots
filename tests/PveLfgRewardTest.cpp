/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <functional>
#include <limits>

#include "LFGMgr.h"
#include "Opcodes.h"
#include "PveLfgReward.h"
#include "PveNativeLfgState.h"
#include "QuestDef.h"
#include "WorldPacket.h"
#include "gtest/gtest.h"

using namespace PlayerbotPve;

namespace
{
PveLfgRewardNotification Notification(bool heroic = false)
{
    PveLfgRewardNotification value;
    value.RandomEntry = (static_cast<std::uint32_t>(lfg::LFG_TYPE_RANDOM) << 24) | (heroic ? 262u : 261u);
    value.DungeonEntry = (static_cast<std::uint32_t>(heroic ? lfg::LFG_TYPE_HEROIC : lfg::LFG_TYPE_DUNGEON) << 24) |
                         (heroic ? 242u : 202u);
    value.AdvertisedMoney = 100;
    value.AdvertisedExperience = 50;
    return value;
}

WorldPacket RewardPacket(PveLfgRewardNotification const& value)
{
    WorldPacket packet(SMSG_LFG_PLAYER_REWARD);
    packet << value.RandomEntry << value.DungeonEntry << std::uint8_t(value.Repeated) << std::uint32_t{1}
           << value.AdvertisedMoney << value.AdvertisedExperience << std::uint32_t{0} << std::uint32_t{0}
           << static_cast<std::uint8_t>(value.Items.size());
    for (auto const& item : value.Items)
        packet << item.Entry << item.Display << item.Count;
    return packet;
}

PveOwnedRunFrame Owner(std::uint8_t run = 1, PlayerbotPve::Milliseconds now = 1000)
{
    PveOwnedRunFrame owner;
    owner.Control.Realm = 42;
    owner.Control.Run.Bytes.back() = run;
    owner.Control.Boot.Bytes.back() = 77;
    owner.Control.ParticipantRevision = owner.Control.AuthorityEpoch = 1;
    owner.DatabaseRevision = 45;
    owner.Group = 333 + run;
    owner.ProfileId = 574;
    owner.ProfileVersion = 1;
    owner.Instance = 61;
    owner.PublishedAt = now;
    owner.LeaseDeadline = now + 35000;
    owner.RunAuthority = std::make_shared<std::atomic<bool>>(true);
    owner.Policy = std::make_shared<std::atomic<bool>>(true);
    owner.GroupAuthority = std::make_shared<std::atomic<bool>>(true);
    for (std::size_t index = 0; index < 5; ++index)
        owner.Members.push_back({{100 + index, 1, 1, false},
                                 index == 0   ? Role::Tank
                                 : index == 1 ? Role::Healer
                                              : Role::Damage,
                                 1,
                                 std::make_shared<std::atomic<bool>>(true),
                                 0});
    return owner;
}

PveLfgRewardObservation Observation(PveOwnedRunFrame const& owner, std::size_t member = 2,
                                    PlayerbotPve::Milliseconds now = 1000)
{
    PveLfgRewardObservation value;
    value.Control = owner.Control;
    value.DatabaseRevision = owner.DatabaseRevision;
    value.Group = owner.Group;
    value.ProfileId = owner.ProfileId;
    value.ProfileVersion = owner.ProfileVersion;
    value.Instance = owner.Instance;
    value.Difficulty = owner.Difficulty;
    value.Member = owner.Members[member];
    value.SpatialEpoch = 7;
    value.ObservedAt = now;
    value.Notification = Notification(owner.Difficulty == 1);
    value.RunAuthority = owner.RunAuthority;
    value.Policy = owner.Policy;
    value.GroupAuthority = owner.GroupAuthority;
    return value;
}
}  // namespace

TEST(PveLfgRewardTest, DecodeOriginalNormalHeroicRepeatedAndMaximumItemSchema)
{
    unsigned references = 0;
    for (bool heroic : {false, true})
        for (bool repeated : {false, true})
            for (unsigned count : {0u, static_cast<unsigned>(QUEST_REWARDS_COUNT)})
            {
                auto source = Notification(heroic);
                source.Repeated = repeated;
                for (unsigned index = 0; index < count; ++index)
                    source.Items.push_back({40752 + index, 123 + index, 1 + index});
                auto packet = RewardPacket(source);
                EXPECT_EQ(packet.size(), 30 + 12 * count);
                packet.rpos(9);
                auto result = DecodePveLfgRewardNotification(packet);
                ASSERT_TRUE(result);
                EXPECT_EQ(*result, source);
                EXPECT_EQ(packet.rpos(), 9u);
                ++references;
            }
    RecordProperty("native_lfg_reward_schema_references", references);
}

TEST(PveLfgRewardTest, DecodeRejectsEveryTruncatedPayloadAndTrailingData)
{
    auto source = Notification();
    source.Items = {{40752, 0, 1}, {45624, 0, 2}};
    auto packet = RewardPacket(source);
    auto bytes = packet.size();
    for (std::size_t size = 0; size < bytes; ++size)
    {
        WorldPacket truncated(SMSG_LFG_PLAYER_REWARD);
        if (size)
            truncated.append(packet.contents(), size);
        EXPECT_FALSE(DecodePveLfgRewardNotification(truncated)) << size;
    }
    packet << std::uint8_t{0};
    EXPECT_FALSE(DecodePveLfgRewardNotification(packet));
    RecordProperty("native_lfg_reward_truncation_rejections", bytes);
}

TEST(PveLfgRewardTest, DecodeRejectsWrongOpcodeAndInvalidEntryTypesAndIds)
{
    auto value = Notification();
    WorldPacket other(RewardPacket(value));
    other.SetOpcode(SMSG_SPELL_FAILURE);
    EXPECT_FALSE(DecodePveLfgRewardNotification(other));
    using Mutation = std::function<void(PveLfgRewardNotification&)>;
    std::vector<Mutation> changes{[](auto& v) { v.RandomEntry = 261; },
                                  [](auto& v) { v.RandomEntry = 6u << 24; },
                                  [](auto& v) { v.DungeonEntry = 202; },
                                  [](auto& v) { v.DungeonEntry = 1u << 24; },
                                  [](auto& v) { v.DungeonEntry = (6u << 24) | 202u; },
                                  [](auto& v) { v.RandomEntry = (255u << 24) | 261u; }};
    for (std::size_t index = 0; index < changes.size(); ++index)
    {
        auto changed = value;
        changes[index](changed);
        EXPECT_FALSE(DecodePveLfgRewardNotification(RewardPacket(changed))) << index;
    }
}

TEST(PveLfgRewardTest, DecodeRejectsMalformedFixedFieldsAndOversizedItemCount)
{
    auto packet = RewardPacket(Notification());
    for (auto [offset, value] :
         std::array{std::pair{8u, 2u}, std::pair{9u, 0u}, std::pair{21u, 1u}, std::pair{25u, 1u}, std::pair{29u, 5u}})
    {
        auto changed = packet;
        changed.put<std::uint8_t>(offset, static_cast<std::uint8_t>(value));
        EXPECT_FALSE(DecodePveLfgRewardNotification(changed)) << offset;
    }
    auto oversized = Notification();
    oversized.Items.resize(QUEST_REWARDS_COUNT + 1, {40752, 0, 1});
    EXPECT_FALSE(DecodePveLfgRewardNotification(RewardPacket(oversized)));
}

TEST(PveLfgRewardTest, DecodeKeepsAdvertisedAmountsOpaqueAndRequiresNonzeroItemIdentity)
{
    auto value = Notification();
    value.AdvertisedMoney = std::numeric_limits<std::uint32_t>::max();
    value.AdvertisedExperience = std::numeric_limits<std::uint32_t>::max();
    value.Items = {{40752, 0, 0}};  // Native display/money/count data is not a final inventory or gain claim.
    auto parsed = DecodePveLfgRewardNotification(RewardPacket(value));
    ASSERT_TRUE(parsed);
    EXPECT_EQ(*parsed, value);
    value.Items[0].Entry = 0;
    EXPECT_FALSE(DecodePveLfgRewardNotification(RewardPacket(value)));
    RecordProperty("native_lfg_reward_currency_or_item_gain_granted", 0);
}

TEST(PveLfgRewardTest, StoreCopiesSourceAndNotificationValuesWithoutNativeAuthority)
{
    auto owner = Owner();
    ASSERT_TRUE(owner.IsCurrent(1000));
    auto fact = Observation(owner);
    fact.Notification.Items = {{40752, 123, 2}};
    PveLfgRewardStore store;
    ASSERT_TRUE(store.Publish(owner, fact, 1000));
    fact.Notification.Items[0].Count = 99;
    auto read = store.Read(owner, owner.Members[2].Actor, 1000);
    ASSERT_TRUE(read);
    EXPECT_EQ(read->Notification.Items[0].Count, 2u);
    read->Notification.Items[0].Count = 77;
    EXPECT_EQ(store.Read(owner, owner.Members[2].Actor, 1000)->Notification.Items[0].Count, 2u);
    EXPECT_EQ(store.Size(), 1u);
    RecordProperty("native_lfg_reward_completion_or_exit_granted", 0);
}

TEST(PveLfgRewardTest, StoreRejectsForeignRunActorDomainRoleAndWitnessSubstitution)
{
    auto owner = Owner();
    auto source = Observation(owner);
    using Mutation = std::function<void(PveLfgRewardObservation&)>;
    std::vector<Mutation> changes{[](auto& f) { ++f.Control.Realm; },
                                  [](auto& f) { ++f.Control.Boot.Bytes.back(); },
                                  [](auto& f) { ++f.Control.AuthorityEpoch; },
                                  [](auto& f) { ++f.Control.ParticipantRevision; },
                                  [](auto& f) { ++f.DatabaseRevision; },
                                  [](auto& f) { ++f.Group; },
                                  [](auto& f) { ++f.ProfileId; },
                                  [](auto& f) { ++f.ProfileVersion; },
                                  [](auto& f) { ++f.Instance; },
                                  [](auto& f) { ++f.Difficulty; },
                                  [](auto& f) { ++f.Member.Actor.Guid; },
                                  [](auto& f) { ++f.Member.Actor.SessionEpoch; },
                                  [](auto& f) { ++f.Member.Actor.AiEpoch; },
                                  [](auto& f) { f.Member.Actor.Human = true; },
                                  [](auto& f) { f.Member.AssignedRole = Role::Healer; },
                                  [](auto& f) { ++f.Member.ControlEpoch; },
                                  [](auto& f) { ++f.Member.Subgroup; },
                                  [](auto& f) { f.SpatialEpoch = 0; },
                                  [](auto& f) { f.ObservedAt = 0; },
                                  [](auto& f) { ++f.ObservedAt; },
                                  [](auto& f) { f.RunAuthority = std::make_shared<std::atomic<bool>>(true); },
                                  [](auto& f) { f.Policy = std::make_shared<std::atomic<bool>>(true); },
                                  [](auto& f) { f.GroupAuthority = std::make_shared<std::atomic<bool>>(true); },
                                  [](auto& f)
                                  { f.Member.ControlAuthority = std::make_shared<std::atomic<bool>>(true); }};
    for (std::size_t index = 0; index < changes.size(); ++index)
    {
        PveLfgRewardStore store;
        auto changed = source;
        changes[index](changed);
        EXPECT_FALSE(store.Publish(owner, std::move(changed), 1000)) << index;
        EXPECT_EQ(store.Size(), 0u);
    }
    RecordProperty("native_lfg_reward_source_rejections", changes.size());
}

TEST(PveLfgRewardTest, StoreRetainsHistoricalTimestampAcrossRefreshAndDuplicateNotifications)
{
    auto owner = Owner();
    PveLfgRewardStore store;
    auto original = Observation(owner);
    ASSERT_TRUE(store.Publish(owner, original, 1000));
    owner.PublishedAt = 5000;
    ++owner.DatabaseRevision;  // A later durable revision does not replay the native notification.
    auto read = store.Read(owner, owner.Members[2].Actor, 5000);
    ASSERT_TRUE(read);
    EXPECT_EQ(read->ObservedAt, 1000u);
    EXPECT_EQ(read->DatabaseRevision, 45u);
    auto duplicate = Observation(owner, 2, 5000);
    ++duplicate.SpatialEpoch;  // Historical reward evidence is not current movement/action readiness.
    ASSERT_TRUE(store.Publish(owner, duplicate, 5000));
    EXPECT_EQ(store.Read(owner, owner.Members[2].Actor, 5000)->ObservedAt, 1000u);
    ++duplicate.Notification.AdvertisedMoney;
    EXPECT_FALSE(store.Publish(owner, duplicate, 5000));
    EXPECT_EQ(store.Read(owner, owner.Members[2].Actor, 5000)->Notification.AdvertisedMoney, 100u);
    RecordProperty("native_lfg_reward_duplicate_new_occurrences", 0);
}

TEST(PveLfgRewardTest, StoreRevokesAllFourSourceWitnessesAndPrunesFacts)
{
    for (unsigned index = 0; index < 4; ++index)
    {
        auto owner = Owner();
        auto alive = std::make_shared<std::atomic<bool>>(true);
        if (index == 0)
            owner.RunAuthority = alive;
        else if (index == 1)
            owner.Policy = alive;
        else if (index == 2)
            owner.GroupAuthority = alive;
        else
            owner.Members[2].ControlAuthority = alive;
        PveLfgRewardStore store;
        ASSERT_TRUE(store.Publish(owner, Observation(owner), 1000));
        alive->store(false);
        EXPECT_FALSE(store.Read(owner, owner.Members[2].Actor, 1000));
        store.Prune();
        EXPECT_EQ(store.Size(), 0u);
    }
}

TEST(PveLfgRewardTest, StoreRemovalCannotEraseAnotherLogicalRun)
{
    auto first = Owner(1);
    auto second = Owner(2);
    PveLfgRewardStore store;
    ASSERT_TRUE(store.Publish(first, Observation(first), 1000));
    ASSERT_TRUE(store.Publish(second, Observation(second), 1000));
    auto wrong = first.Control;
    ++wrong.AuthorityEpoch;
    store.Remove(wrong);
    EXPECT_EQ(store.Size(), 2u);
    store.Remove(first.Control);
    EXPECT_FALSE(store.Read(first, first.Members[2].Actor, 1000));
    EXPECT_TRUE(store.Read(second, second.Members[2].Actor, 1000));
    store.Remove(second.Control);
    EXPECT_EQ(store.Size(), 0u);
}

TEST(PveLfgRewardTest, StoreBoundsFiveActorFactsForAllSupportedConcurrentFrames)
{
    PveLfgRewardStore store;
    std::vector<PveOwnedRunFrame> owners;
    for (unsigned run = 1; run <= PveRunOwnershipStore::MaximumFrames; ++run)
    {
        owners.push_back(Owner(static_cast<std::uint8_t>(run)));
        ASSERT_TRUE(owners.back().IsCurrent(1000));
        for (std::size_t member = 0; member < 5; ++member)
            ASSERT_TRUE(store.Publish(owners.back(), Observation(owners.back(), member), 1000));
    }
    EXPECT_EQ(store.Size(), PveLfgRewardStore::MaximumFacts);
    auto extra = Owner(65);
    EXPECT_FALSE(store.Publish(extra, Observation(extra), 1000));
    auto revoke = std::make_shared<std::atomic<bool>>(true);
    auto replacement = Owner(66);
    replacement.RunAuthority = revoke;
    store.Remove(owners.front().Control);
    ASSERT_TRUE(store.Publish(replacement, Observation(replacement), 1000));
    revoke->store(false);
    store.Prune();
    EXPECT_EQ(store.Size(), PveLfgRewardStore::MaximumFacts - 5);
    EXPECT_TRUE(store.Publish(extra, Observation(extra), 1000));
    RecordProperty("native_lfg_reward_maximum_facts", PveLfgRewardStore::MaximumFacts);
}

TEST(PveLfgRewardTest, StoreRequiresFreshOwnerAndDoesNotTransferOldActorOrControlEpoch)
{
    auto owner = Owner();
    PveLfgRewardStore store;
    ASSERT_TRUE(store.Publish(owner, Observation(owner), 1000));
    EXPECT_TRUE(store.Read(owner, owner.Members[2].Actor, 2500));
    EXPECT_FALSE(store.Read(owner, owner.Members[2].Actor, 2501));
    owner.PublishedAt = 2501;
    EXPECT_TRUE(store.Read(owner, owner.Members[2].Actor, 2501));
    auto actor = owner.Members[2].Actor;
    ++owner.Members[2].Actor.SessionEpoch;
    EXPECT_FALSE(store.Read(owner, owner.Members[2].Actor, 2501));
    owner.Members[2].Actor = actor;
    ++owner.Members[2].ControlEpoch;
    EXPECT_FALSE(store.Read(owner, actor, 2501));
    --owner.Members[2].ControlEpoch;
    --owner.DatabaseRevision;
    EXPECT_FALSE(store.Read(owner, actor, 2501));
}

TEST(PveLfgRewardTest, OwnedRoleRecognizesOnlyOriginalFinishedCleanupAndUnchangedNativeGroupAssignment)
{
    unsigned references = 0;
    for (auto role : {lfg::PLAYER_ROLE_TANK, lfg::PLAYER_ROLE_HEALER, lfg::PLAYER_ROLE_DAMAGE})
    {
        PveNativeLfgSnapshot value;
        value.PlayerState = value.GroupState = lfg::LFG_STATE_DUNGEON;
        value.Roles = role | lfg::PLAYER_ROLE_LEADER;
        EXPECT_TRUE(MatchesPveNativeLfgOwnedRole(value, role));
        ++references;
        value.Roles = 0;
        EXPECT_FALSE(MatchesPveNativeLfgOwnedRole(value, role));
        ++references;
        value.PlayerState = value.GroupState = lfg::LFG_STATE_FINISHED_DUNGEON;
        value.GroupMemberRoles = role | lfg::PLAYER_ROLE_LEADER;
        EXPECT_TRUE(MatchesPveNativeLfgOwnedRole(value, role));
        ++references;
        value.Selected.push_back({261});
        EXPECT_FALSE(MatchesPveNativeLfgOwnedRole(value, role));
        ++references;
        value.Selected.clear();
        value.Roles = role;
        EXPECT_FALSE(MatchesPveNativeLfgOwnedRole(value, role));
        ++references;
        value.Roles = 0;
        value.GroupMemberRoles = role == lfg::PLAYER_ROLE_TANK ? lfg::PLAYER_ROLE_HEALER : lfg::PLAYER_ROLE_TANK;
        EXPECT_FALSE(MatchesPveNativeLfgOwnedRole(value, role));
        ++references;
        value.GroupMemberRoles = role;
        value.GroupState = lfg::LFG_STATE_DUNGEON;
        EXPECT_FALSE(MatchesPveNativeLfgOwnedRole(value, role));
        ++references;
        value.GroupState = lfg::LFG_STATE_FINISHED_DUNGEON;
        value.PlayerState = lfg::LFG_STATE_NONE;
        EXPECT_FALSE(MatchesPveNativeLfgOwnedRole(value, role));
        ++references;
    }
    EXPECT_FALSE(MatchesPveNativeLfgOwnedRole({}, lfg::PLAYER_ROLE_NONE));
    EXPECT_FALSE(MatchesPveNativeLfgOwnedRole({}, lfg::PLAYER_ROLE_TANK | lfg::PLAYER_ROLE_HEALER));
    RecordProperty("native_lfg_finished_role_contract_references", references);
}

TEST(PveLfgRewardTest, OwnedGroupRecognizesOnlyOriginalFinishedBackendFlagCleanup)
{
    PveNativeLfgSnapshot value;
    value.NativeLfgGroup = value.BackendLfgGroup = true;
    value.PlayerState = value.GroupState = lfg::LFG_STATE_DUNGEON;
    EXPECT_TRUE(MatchesPveNativeLfgOwnedGroup(value, false));
    EXPECT_TRUE(MatchesPveNativeLfgOwnedGroup(value, true));
    value.BackendLfgGroup = false;
    EXPECT_FALSE(MatchesPveNativeLfgOwnedGroup(value, false));
    EXPECT_FALSE(MatchesPveNativeLfgOwnedGroup(value, true));
    value.GroupState = lfg::LFG_STATE_FINISHED_DUNGEON;
    EXPECT_FALSE(MatchesPveNativeLfgOwnedGroup(value, false));
    EXPECT_TRUE(MatchesPveNativeLfgOwnedGroup(value, true));  // Native group changes before player loop.
    value.PlayerState = lfg::LFG_STATE_FINISHED_DUNGEON;
    EXPECT_FALSE(MatchesPveNativeLfgOwnedGroup(value, false));
    EXPECT_TRUE(MatchesPveNativeLfgOwnedGroup(value, true));
    value.BackendLfgGroup = true;
    EXPECT_FALSE(MatchesPveNativeLfgOwnedGroup(value, true));
    value.BackendLfgGroup = false;
    value.NativeLfgGroup = false;
    EXPECT_FALSE(MatchesPveNativeLfgOwnedGroup(value, true));
    value.NativeLfgGroup = value.BackendLfgGroup = true;
    value.GroupState = lfg::LFG_STATE_DUNGEON;
    EXPECT_FALSE(MatchesPveNativeLfgOwnedGroup(value, true));  // Not the original group-first cleanup order.
    value.PlayerState = value.GroupState = lfg::LFG_STATE_QUEUED;
    EXPECT_FALSE(MatchesPveNativeLfgOwnedGroup(value, true));
    RecordProperty("native_lfg_finished_group_contract_references", 12);
}
