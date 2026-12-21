/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#include "NewRpgInfo.h"
#include "PlayerbotSpawnCatalog.h"
#include "SpawnCatalogFixture.h"

class PlayerbotSpawnCatalogTest : public SpawnCatalogFixture
{
protected:
    void SetUp() override
    {
        SpawnCatalogFixture::SetUp();
        PlayerbotSpawnCatalog::Clear();
    }
    void TearDown() override
    {
        PlayerbotSpawnCatalog::Clear();
        SpawnCatalogFixture::TearDown();
    }
};

TEST_F(PlayerbotSpawnCatalogTest, IndexContainsEveryAlternativeAndPhysicalSpawnOnce)
{
    Creature();
    Creature(1);
    GameObject();
    Entries(SPAWN_TYPE_CREATURE, 0, {{Entry + 1, 0.0f}, {Entry + 1, 100.0f}, {Entry + 2, 1.0f}});
    GroupEntries(SPAWN_TYPE_GAMEOBJECT, 0, {{{Entry + 3, 0, 0, 0.0f}}, false});
    ASSERT_TRUE(PlayerbotSpawnCatalog::Refresh());
    EXPECT_FALSE(PlayerbotSpawnCatalog::Matches(SPAWN_TYPE_CREATURE, Spawn, Entry));
    EXPECT_TRUE(PlayerbotSpawnCatalog::Matches(SPAWN_TYPE_CREATURE, Spawn, Entry + 1));
    EXPECT_TRUE(PlayerbotSpawnCatalog::Matches(SPAWN_TYPE_GAMEOBJECT, Spawn, Entry + 3));
    auto ids = PlayerbotSpawnCatalog::CreatureSpawnIds(Entry + 1);
    ASSERT_EQ(ids.size(), 1u);
    EXPECT_EQ(ids.front(), Spawn);
    EXPECT_EQ(PlayerbotSpawnCatalog::FirstCreatureSpawnId(Entry), Spawn + 1);
    EXPECT_FALSE(PlayerbotSpawnCatalog::Refresh());
    EXPECT_EQ(PlayerbotSpawnCatalog::CreatureSpawnIds(Entry + 1).size(), 1u);
    EXPECT_EQ(sObjectMgr->GetCreatureData(Spawn)->id, Entry);
}

TEST_F(PlayerbotSpawnCatalogTest, DirtyReadsFailClosedAndRebuildReplacesOldTargets)
{
    Creature();
    ASSERT_TRUE(PlayerbotSpawnCatalog::Refresh());
    uint64 old = PlayerbotSpawnCatalog::GetRevision();
    Entries(SPAWN_TYPE_CREATURE, 0, {{Entry + 1, 1.0f}});
    EXPECT_FALSE(PlayerbotSpawnCatalog::IsReady());
    EXPECT_EQ(PlayerbotSpawnCatalog::GetRevision(), 0u);
    EXPECT_FALSE(PlayerbotSpawnCatalog::HasCreatureEntry(Entry));
    EXPECT_TRUE(PlayerbotSpawnCatalog::CreatureSpawnIds(Entry).empty());
    ASSERT_TRUE(PlayerbotSpawnCatalog::Refresh());
    EXPECT_GT(PlayerbotSpawnCatalog::GetRevision(), old);
    EXPECT_FALSE(PlayerbotSpawnCatalog::HasCreatureEntry(Entry));
    EXPECT_TRUE(PlayerbotSpawnCatalog::HasCreatureEntry(Entry + 1));
    sObjectMgr->DeleteCreatureData(Spawn);
    ASSERT_TRUE(PlayerbotSpawnCatalog::Refresh());
    EXPECT_FALSE(PlayerbotSpawnCatalog::HasCreatureEntry(Entry + 1));
    PlayerbotSpawnCatalog::Clear();
    EXPECT_FALSE(PlayerbotSpawnCatalog::IsReady());
    EXPECT_FALSE(PlayerbotSpawnCatalog::Matches(SPAWN_TYPE_MAX, Spawn, Entry));
}

TEST(PlayerbotRpgEpochTest, WalkingFlightTargetExpiresButAcceptedTaxiFinishes)
{
    NewRpgInfo info;
    info.catalogRevision = 10;
    NewRpgInfo::TravelFlight flight;
    flight.flightMaster.templateEntry = 123;
    flight.flightMaster.dbGuid = 456;
    flight.path = {1, 2};
    info.data = flight;
    info.InvalidateSpawnTargets(11);
    EXPECT_TRUE(std::holds_alternative<NewRpgInfo::Idle>(info.data));
    EXPECT_EQ(info.catalogRevision, 11u);
    flight.inFlight = true;
    info.data = flight;
    info.InvalidateSpawnTargets(12);
    ASSERT_TRUE(std::holds_alternative<NewRpgInfo::TravelFlight>(info.data));
    EXPECT_EQ(std::get<NewRpgInfo::TravelFlight>(info.data).path.size(), 2u);
    EXPECT_EQ(info.catalogRevision, 11u);
    std::get<NewRpgInfo::TravelFlight>(info.data).inFlight = false;
    info.InvalidateSpawnTargets(12);
    EXPECT_TRUE(std::holds_alternative<NewRpgInfo::Idle>(info.data));
}

TEST(PlayerbotRpgEpochTest, GatherRetainsOwnedStateForItsInteractionCleanup)
{
    NewRpgInfo info;
    info.catalogRevision = 10;
    NewRpgInfo::DoGather gather;
    gather.nodeSpawnId = 123;
    gather.nodeEntry = 456;
    gather.catalogRevision = 10;
    gather.visited.insert(123);
    info.data = gather;
    info.InvalidateSpawnTargets(11);
    ASSERT_TRUE(std::holds_alternative<NewRpgInfo::DoGather>(info.data));
    auto const& retained = std::get<NewRpgInfo::DoGather>(info.data);
    EXPECT_EQ(retained.nodeEntry, 456u);
    EXPECT_EQ(retained.catalogRevision, 10u);
    EXPECT_TRUE(retained.visited.contains(123));
    EXPECT_EQ(info.catalogRevision, 11u);
}
