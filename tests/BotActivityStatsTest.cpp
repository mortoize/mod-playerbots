/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "BotActivityLocation.h"
#include "BotActivityStore.h"

using namespace PlayerbotPve;

namespace
{
BotActivityRecord MakeSample(BotIdentity identity, Place place = Place::World, Milliseconds stamp = 10000)
{
    BotActivityRecord result;
    result.Identity = identity;
    result.Sequence = 1;
    result.SampledAt = stamp;
    result.Location.Kind = place;
    result.Alive = true;
    return result;
}
}  // namespace

TEST(BotActivityStatsTest, AQueuedWorldBotIsNotInsideADungeon)
{
    BotIdentity const id{1, 2, 3};
    BotActivityStore store;
    ASSERT_TRUE(store.Register(id));
    ASSERT_TRUE(store.Publish(MakeSample(id)));
    BotWorldActivity world;
    world.Identity = id;
    world.SampledAt = 10000;
    world.Queued = true;
    ASSERT_TRUE(store.PublishWorld(world));
    auto summary = SummarizeActivity(store.Snapshot(), 10001);
    EXPECT_EQ(summary.World, 1u);
    EXPECT_EQ(summary.Dungeon, 0u);
    EXPECT_EQ(summary.Queued, 1u);
}

TEST(BotActivityStatsTest, DeathRetainsTheInstanceLocation)
{
    BotActivityStore store;
    BotIdentity const id{1, 2, 3};
    ASSERT_TRUE(store.Register(id));
    auto sample = MakeSample(id, Place::Dungeon);
    sample.Alive = false;
    sample.Ghost = true;
    sample.State = Activity::Recovery;
    sample.Location.MapId = 668;
    sample.Location.InstanceId = 17;
    ASSERT_TRUE(store.Publish(sample));
    auto summary = SummarizeActivity(store.Snapshot(), 10001);
    EXPECT_EQ(summary.Dungeon, 1u);
    EXPECT_EQ(summary.Recovery, 1u);
    EXPECT_EQ(summary.World, 0u);
    ASSERT_EQ(summary.Locations.size(), 1u);
    EXPECT_EQ(summary.Locations.begin()->first.InstanceId, 17u);
}

TEST(BotActivityStatsTest, MissingStaleAndFutureSamplesAreSeparateFromFreshPlaces)
{
    BotActivityStore store;
    for (std::uint64_t guid = 1; guid <= 4; ++guid)
        ASSERT_TRUE(store.Register({guid, 1, guid}));
    ASSERT_TRUE(store.Publish(MakeSample({2, 1, 2}, Place::Raid, 1000)));
    ASSERT_TRUE(store.Publish(MakeSample({3, 1, 3}, Place::Raid, 10001)));
    ASSERT_TRUE(store.Publish(MakeSample({4, 1, 4}, Place::Other)));
    auto summary = SummarizeActivity(store.Snapshot(), 10000);
    EXPECT_EQ(summary.Tracked, 4u);
    EXPECT_EQ(summary.Fresh, 1u);
    EXPECT_EQ(summary.Stale, 1u);
    EXPECT_EQ(summary.Unknown, 2u);
    EXPECT_EQ(summary.Other, 1u);
    EXPECT_EQ(summary.Raid, 0u);
    EXPECT_EQ(summary.Tracked, summary.Fresh + summary.Stale + summary.Unknown);
    EXPECT_EQ(summary.Fresh, summary.World + summary.Dungeon + summary.Raid + summary.Other);
}

TEST(BotActivityStatsTest, LateOldSessionCannotReplaceOrDeleteTheCurrentBot)
{
    BotActivityStore store;
    BotIdentity const oldIdentity{7, 11, 12};
    BotIdentity const current{7, 21, 22};
    ASSERT_TRUE(store.Register(oldIdentity));
    ASSERT_TRUE(store.Publish(MakeSample(oldIdentity, Place::Dungeon)));
    ASSERT_TRUE(store.Register(current));
    EXPECT_FALSE(store.Register(oldIdentity));
    EXPECT_FALSE(store.Publish(MakeSample(oldIdentity, Place::Raid)));
    EXPECT_FALSE(store.Remove(oldIdentity));
    auto summary = SummarizeActivity(store.Snapshot(), 10001);
    EXPECT_EQ(summary.Tracked, 1u);
    EXPECT_EQ(summary.Unknown, 1u);
    ASSERT_TRUE(store.Publish(MakeSample(current, Place::World)));
    EXPECT_EQ(SummarizeActivity(store.Snapshot(), 10001).World, 1u);
}

TEST(BotActivityStatsTest, ARemovedBotCannotReturnThroughALatePublication)
{
    BotActivityStore store;
    BotIdentity const id{1, 2, 3};
    ASSERT_TRUE(store.Register(id));
    ASSERT_TRUE(store.Remove(id));
    EXPECT_FALSE(store.Publish(MakeSample(id)));
    EXPECT_FALSE(store.PublishWorld({id, 10000}));
    EXPECT_TRUE(store.Snapshot().empty());
}

TEST(BotActivityStatsTest, ADelayedMapSampleDoesNotUndoANewMapLocation)
{
    BotActivityStore store;
    BotIdentity const id{1, 2, 3};
    ASSERT_TRUE(store.Register(id));
    auto old = MakeSample(id, Place::Dungeon);
    ASSERT_TRUE(store.Publish(old));
    auto newer = MakeSample(id, Place::Raid, 11000);
    newer.Sequence = 2;
    newer.Location.MapId = 631;
    newer.Location.Difficulty = 3;
    ASSERT_TRUE(store.Publish(newer));
    EXPECT_FALSE(store.Publish(old));
    old.Sequence = 3;
    EXPECT_FALSE(store.Publish(old));
    auto summary = SummarizeActivity(store.Snapshot(), 11001);
    EXPECT_EQ(summary.Dungeon, 0u);
    EXPECT_EQ(summary.Raid, 1u);
    EXPECT_EQ(summary.Locations.begin()->first.Difficulty, 3u);
}

TEST(BotActivityStatsTest, MixedRaidOnTwoMapsCountsOneGroupAndTwoLocations)
{
    BotActivityStore store;
    for (std::uint64_t guid = 1; guid <= 2; ++guid)
    {
        BotIdentity const id{guid, 1, guid};
        ASSERT_TRUE(store.Register(id));
        auto local = MakeSample(id, guid == 1 ? Place::Raid : Place::World);
        local.Location.MapId = guid == 1 ? 631 : 571;
        ASSERT_TRUE(store.Publish(local));
        BotWorldActivity world;
        world.Identity = id;
        world.SampledAt = 10000;
        world.GroupGuid = 100;
        world.GroupBots = 2;
        world.GroupHumans = 1;
        world.RaidGroup = true;
        ASSERT_TRUE(store.PublishWorld(world));
    }
    auto summary = SummarizeActivity(store.Snapshot(), 10001);
    EXPECT_EQ(summary.MixedGroups, 1u);
    EXPECT_EQ(summary.RaidGroups, 1u);
    EXPECT_EQ(summary.Raid, 1u);
    EXPECT_EQ(summary.World, 1u);
    EXPECT_EQ(summary.Locations.size(), 2u);
}

TEST(BotActivityStatsTest, AnOfflineUnknownMemberDoesNotProduceABotOnlyClaim)
{
    BotActivityStore store;
    BotIdentity const id{1, 2, 3};
    ASSERT_TRUE(store.Register(id));
    ASSERT_TRUE(store.Publish(MakeSample(id, Place::Dungeon)));
    BotWorldActivity world;
    world.Identity = id;
    world.SampledAt = 10000;
    world.GroupGuid = 100;
    world.GroupBots = 1;
    world.GroupUnknown = 1;
    ASSERT_TRUE(store.PublishWorld(world));
    auto summary = SummarizeActivity(store.Snapshot(), 10001);
    EXPECT_EQ(summary.BotOnlyGroups, 0u);
    EXPECT_EQ(summary.UnknownGroups, 1u);
}

TEST(BotActivityStatsTest, SameIdentityRegistrationDoesNotDiscardItsSample)
{
    BotActivityStore store;
    BotIdentity const id{1, 2, 3};
    ASSERT_TRUE(store.Register(id));
    ASSERT_TRUE(store.Publish(MakeSample(id)));
    ASSERT_TRUE(store.Register(id));
    EXPECT_EQ(SummarizeActivity(store.Snapshot(), 10001).Fresh, 1u);
}

TEST(BotActivityStatsTest, InvalidIdentitiesAndZeroSequencesCannotPublish)
{
    BotActivityStore store;
    EXPECT_FALSE(store.Register({1, 0, 3}));
    BotIdentity const id{1, 2, 3};
    ASSERT_TRUE(store.Register(id));
    auto sample = MakeSample(id);
    sample.Sequence = 0;
    EXPECT_FALSE(store.Publish(sample));
    sample.Sequence = 1;
    sample.SampledAt = 0;
    EXPECT_FALSE(store.Publish(sample));
}

TEST(BotActivityStatsTest, PlaceDetailsKeepMixedBotOnlyAndUnknownRosterSeparatePerInstance)
{
    std::vector<BotActivityEntry> entries;
    for (std::uint64_t guid = 1; guid <= 6; ++guid)
    {
        BotIdentity id{guid, 1, guid};
        auto local = MakeSample(id, Place::Raid, guid == 6 ? 1 : 10000);
        local.Location.MapId = 631;
        local.Location.InstanceId = guid == 5 ? 2 : 1;
        local.InCombat = guid == 1;
        local.Ghost = guid == 2;
        BotWorldActivity world;
        world.Identity = id;
        world.SampledAt = guid == 4 ? 1 : 10000;
        world.GroupGuid = guid;
        world.GroupBots = 1;
        world.GroupHumans = guid == 1 || guid == 4;
        world.GroupUnknown = guid == 3;
        entries.push_back({id, local, world});
    }
    auto rows = DescribeBotLocations(entries, 10001);
    ASSERT_EQ(rows.size(), 2u);
    auto const& row = rows.at(entries.front().Local->Location);
    EXPECT_EQ(row.Combat, 1u);
    EXPECT_EQ(row.Recovery, 1u);
    EXPECT_EQ(row.Mixed, 1u);
    EXPECT_EQ(row.BotOnly, 1u);
    EXPECT_EQ(row.Unclassified, 2u);
    EXPECT_EQ(rows.at(entries[4].Local->Location).BotOnly, 1u);
}

TEST(BotActivityStatsTest, ModeLabelsDistinguishDungeonAndRaidDifficultyNumbers)
{
    EXPECT_EQ(ActivityMode(Place::Dungeon, 1), "heroic");
    EXPECT_EQ(ActivityMode(Place::Raid, 1), "normal");
    EXPECT_EQ(ActivityMode(Place::Raid, 2), "heroic");
    EXPECT_EQ(ActivityMode(Place::Raid, 3), "heroic");
    EXPECT_EQ(ActivityMode(Place::Dungeon, 2), "n/a");
    EXPECT_EQ(ActivityMode(Place::World, 0), "n/a");
}
