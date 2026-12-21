/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <array>
#include <memory>
#include <set>
#include <tuple>

#include "DBCStores.h"
#include "DatabaseResultFixture.h"
#include "Field.h"
#include "GameEventMgr.h"
#include "GatherNodeMgr.h"
#include "MapMgr.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotSpawnCatalog.h"
#include "SpawnCatalogFixture.h"
#include "TestMap.h"
#include "TravelMgr.h"

class PlayerbotServiceCatalogTest : public SpawnCatalogFixture
{
protected:
    static constexpr uint32 DbcId = 60001;
    TravelMgr::DestinationCache PreviousDestinations;
    decltype(TravelMgr::questGiverTeleportIndex) PreviousQuests;
    decltype(TravelMgr::zone2LevelBracket) PreviousBrackets;
    decltype(GatherNodeMgr::_nodes) PreviousNodes;
    decltype(GatherNodeMgr::_zoneHints) PreviousHints;
    decltype(GameEventMgr::GameEventCreatureGuids) PreviousEvents;
    std::vector<uint32> PreviousMaps;
    std::array<uint64, 3> PreviousRevisions{};
    bool PreviousEnabled = false, PreviousInitialized = false, PreviousHintsLoaded = false;
    uint32 PreviousLinkedZone = 0;
    bool OwnMap = false, Active = false;

    void SetUp() override
    {
        SpawnCatalogFixture::SetUp();
        ASSERT_TRUE(Installed);
        ASSERT_EQ(sAreaTableStore.LookupEntry(DbcId), nullptr);
        ASSERT_EQ(sFactionTemplateStore.LookupEntry(DbcId), nullptr);
        ASSERT_EQ(sLockStore.LookupEntry(DbcId), nullptr);
        ASSERT_EQ(sLockStore.LookupEntry(DbcId + 1), nullptr);
        TestMap::EnsureDBC();
        auto& travel = sTravelMgr;
        auto& gather = sGatherNodeMgr;
        PreviousDestinations = std::move(travel._destinations);
        PreviousQuests = std::move(travel.questGiverTeleportIndex);
        PreviousBrackets = std::move(travel.zone2LevelBracket);
        PreviousNodes = std::move(gather._nodes);
        PreviousHints = std::move(gather._zoneHints);
        PreviousEvents = std::move(sGameEventMgr->GameEventCreatureGuids);
        PreviousRevisions = {travel._destinationRevision, travel._questRevision, gather._revision};
        PreviousInitialized = travel._spawnCachesInitialized;
        PreviousHintsLoaded = gather._zoneHintsLoaded;
        PreviousMaps = std::move(sPlayerbotAIConfig.RandomBotMaps);
        PreviousEnabled = sPlayerbotAIConfig.Enabled;
        sPlayerbotAIConfig.Enabled = true;
        sPlayerbotAIConfig.RandomBotMaps = {0};
        travel._destinationRevision = travel._questRevision = gather._revision = 0;
        travel._spawnCachesInitialized = true;
        travel.zone2LevelBracket = {{DbcId, {10, 10}}};
        gather._zoneHintsLoaded = true;
        PlayerbotSpawnCatalog::Clear();
        auto area = std::make_unique<AreaTableEntry>();
        area->ID = DbcId;
        sAreaTableStore.SetEntry(DbcId, area.release());
        auto faction = std::make_unique<FactionTemplateEntry>();
        faction->ID = DbcId;
        sFactionTemplateStore.SetEntry(DbcId, faction.release());
        Active = true;
    }

    void TearDown() override
    {
        if (Active)
        {
            if (OwnMap)
            {
                sMapMgr->UnloadAll();
                const_cast<MapEntry*>(sMapStore.LookupEntry(0))->linked_zone = PreviousLinkedZone;
            }
            auto& travel = sTravelMgr;
            auto& gather = sGatherNodeMgr;
            travel._destinations = std::move(PreviousDestinations);
            travel.questGiverTeleportIndex = std::move(PreviousQuests);
            travel.zone2LevelBracket = std::move(PreviousBrackets);
            gather._nodes = std::move(PreviousNodes);
            gather._zoneHints = std::move(PreviousHints);
            sGameEventMgr->GameEventCreatureGuids = std::move(PreviousEvents);
            travel._destinationRevision = PreviousRevisions[0];
            travel._questRevision = PreviousRevisions[1];
            gather._revision = PreviousRevisions[2];
            travel._spawnCachesInitialized = PreviousInitialized;
            gather._zoneHintsLoaded = PreviousHintsLoaded;
            sPlayerbotAIConfig.Enabled = PreviousEnabled;
            sPlayerbotAIConfig.RandomBotMaps = std::move(PreviousMaps);
            sAreaTableStore.SetEntry(DbcId, nullptr);
            sFactionTemplateStore.SetEntry(DbcId, nullptr);
            sLockStore.SetEntry(DbcId, nullptr);
            sLockStore.SetEntry(DbcId + 1, nullptr);
            PlayerbotSpawnCatalog::Clear();
        }
        SpawnCatalogFixture::TearDown();
    }

    void InstallMap()
    {
        size_t maps = 0;
        sMapMgr->DoForAllMaps([&maps](Map*) { ++maps; });
        ASSERT_EQ(maps, 0u);
        auto* entry = const_cast<MapEntry*>(sMapStore.LookupEntry(0));
        PreviousLinkedZone = entry->linked_zone;
        entry->linked_zone = DbcId;
        OwnMap = true;
        ASSERT_NE(sMapMgr->CreateBaseMap(0), nullptr);
    }

    void BuildDestinations()
    {
        PlayerbotSpawnCatalog::Refresh();
        sTravelMgr.PrepareDestinationCache();
    }
    std::set<std::pair<uint32, uint32>> Flights()
    {
        std::set<std::pair<uint32, uint32>> result;
        for (auto const& [key, value] : sTravelMgr._destinations.allianceFlightMasterCache)
            result.emplace(value.dbGuid, value.templateEntry);
        return result;
    }
    size_t Hubs() { return sTravelMgr._destinations.allianceHubsPerLevelCache.at(10).size(); }
    size_t Bankers() { return sTravelMgr._destinations.bankerLocsPerLevelCache.at(10).size(); }

    void Quest(uint32 offset, uint32 giverOffset, uint32 flags = 0)
    {
        std::vector<std::string> values(104, "0");
        std::vector<DatabaseFieldTypes> types(104, DatabaseFieldTypes::Int32);
        values[0] = std::to_string(Entry + offset);
        values[2] = "10";
        values[3] = "8";
        values[22] = std::to_string(flags);
        for (uint32 index : {66u, 67u, 68u, 69u, 70u, 100u, 101u, 102u, 103u})
        {
            values[index].clear();
            types[index] = DatabaseFieldTypes::Binary;
        }
        DatabaseResultFixture fields(std::move(values), std::move(types));
        auto quest = std::make_unique<::Quest>(fields.Fetch());
        if (flags & QUEST_FLAGS_DAILY)
            quest->SetSpecialFlag(QUEST_SPECIAL_FLAGS_REPEATABLE);
        InstallQuest(std::move(quest), giverOffset);
    }
    void BuildQuests() { sTravelMgr.PrepareQuestGiverTeleportIndex(); }
    std::set<std::tuple<uint32, uint32, uint32>> QuestTargets(uint32 level)
    {
        std::set<std::tuple<uint32, uint32, uint32>> result;
        auto found = sTravelMgr.questGiverTeleportIndex.find(level);
        if (found != sTravelMgr.questGiverTeleportIndex.end())
            for (auto const& row : found->second[TEAM_ALLIANCE])
                result.emplace(row.spawnId, row.giverEntry, row.questId);
        return result;
    }
    void MakeEventSpawn(uint32 spawnId)
    {
        auto& events = sGameEventMgr->GameEventCreatureGuids;
        events.resize(sGameEventMgr->GetEventMap().size() + 1);
        events.back().push_back(spawnId);
    }
    void Lock(uint32 offset, LockType type, uint32 requirement)
    {
        auto lock = std::make_unique<LockEntry>();
        lock->ID = DbcId + offset;
        lock->Type[0] = LOCK_KEY_SKILL;
        lock->Index[0] = type;
        lock->Skill[0] = requirement;
        sLockStore.SetEntry(DbcId + offset, lock.release());
    }
    void BuildGather()
    {
        for (auto const& [id, data] : sObjectMgr->GetAllGOData())
            sGatherNodeMgr._zoneHints[id] = {data.mapid, data.posX, data.posY, data.posZ, DbcId};
        sGatherNodeMgr.Load();
    }
    std::vector<GatherNodeSpawn> GatherNodes()
    {
        auto* rows = sGatherNodeMgr.GetZoneNodes(0, DbcId);
        return rows ? *rows : std::vector<GatherNodeSpawn>{};
    }
};

TEST_F(PlayerbotServiceCatalogTest, FlightHubAndBankerBuildersUseAllPhysicalAlternatives)
{
    InstallMap();
    Creature();
    Creature(1);
    for (uint32 i = 1; i != 4; ++i)
    {
        auto& info = Template(i);
        info.minlevel = info.maxlevel = 10;
        info.faction = DbcId;
        info.npcflag = i == 1 ? UNIT_NPC_FLAG_FLIGHTMASTER : i == 2 ? UNIT_NPC_FLAG_BANKER : UNIT_NPC_FLAG_INNKEEPER;
    }
    Entries(SPAWN_TYPE_CREATURE, 0, {{Entry + 1, 0.0f}, {Entry + 2, 1.0f}, {Entry + 3, 1.0f}});
    Entries(SPAWN_TYPE_CREATURE, 1, {{Entry + 1, 1.0f}});
    BuildDestinations();
    EXPECT_EQ(Flights(), (std::set<std::pair<uint32, uint32>>{{Spawn, Entry + 1}, {Spawn + 1, Entry + 1}}));
    EXPECT_EQ(Hubs(), 1u);
    EXPECT_EQ(Bankers(), 1u);
    BuildDestinations();
    EXPECT_EQ(Flights().size(), 2u);
    EXPECT_EQ(Hubs(), 1u);
    Entries(SPAWN_TYPE_CREATURE, 0, {{Entry + 2, 1.0f}});
    EXPECT_EQ(sTravelMgr.GetSpawnCacheRevision(), 0u);
    BuildDestinations();
    EXPECT_EQ(Flights(), (std::set<std::pair<uint32, uint32>>{{Spawn + 1, Entry + 1}}));
    EXPECT_EQ(Hubs(), 0u);
    EXPECT_EQ(sObjectMgr->GetCreatureData(Spawn)->id, Entry);
}

TEST_F(PlayerbotServiceCatalogTest, QuestGiverBuilderPreservesLevelAndPositiveEventFilters)
{
    Creature();
    Creature(1);
    Template(1).faction = DbcId;
    Quest(0, 1);
    Quest(1, 1, QUEST_FLAGS_DAILY);
    Entries(SPAWN_TYPE_CREATURE, 0, {{Entry + 1, 0.0f}});
    Entries(SPAWN_TYPE_CREATURE, 1, {{Entry + 1, 1.0f}});
    MakeEventSpawn(Spawn + 1);
    BuildQuests();
    EXPECT_TRUE(QuestTargets(7).empty());
    EXPECT_EQ(QuestTargets(10), (std::set<std::tuple<uint32, uint32, uint32>>{{Spawn, Entry + 1, Entry}}));
    BuildQuests();
    EXPECT_EQ(QuestTargets(10).size(), 1u);
    GroupEntries(SPAWN_TYPE_CREATURE, 0, {{{Entry + 2, 0, 0, 0.0f}}, false});
    BuildQuests();
    EXPECT_TRUE(QuestTargets(10).empty());
}

TEST_F(PlayerbotServiceCatalogTest, GatherBuilderKeepsAlternativeSkillAndExcludesQuestOnlyLoot)
{
    GameObject();
    Lock(0, LOCKTYPE_HERBALISM, 75);
    Lock(1, LOCKTYPE_MINING, 125);
    for (uint32 i = 1; i != 4; ++i)
    {
        auto& object = ObjectTemplate(i);
        object.type = GAMEOBJECT_TYPE_CHEST;
        object.chest.lockId = DbcId + (i == 2 ? 1 : 0);
        object.chest.lootId = Entry + i;
        ObjectLoot(i, i == 3);
    }
    Entries(SPAWN_TYPE_GAMEOBJECT, 0, {{Entry + 1, 0.0f}, {Entry + 2, 1.0f}, {Entry + 3, 1.0f}});
    BuildGather();
    auto rows = GatherNodes();
    ASSERT_EQ(rows.size(), 2u);
    EXPECT_EQ(rows[0].entry, Entry + 1);
    EXPECT_EQ(rows[0].skillId, SKILL_HERBALISM);
    EXPECT_EQ(rows[0].reqSkillValue, 75u);
    EXPECT_EQ(rows[1].entry, Entry + 2);
    EXPECT_EQ(rows[1].skillId, SKILL_MINING);
    EXPECT_EQ(rows[1].reqSkillValue, 125u);
    BuildGather();
    EXPECT_EQ(GatherNodes().size(), 2u);
    Entries(SPAWN_TYPE_GAMEOBJECT, 0, {{Entry + 2, 1.0f}});
    EXPECT_TRUE(GatherNodes().empty());
    BuildGather();
    rows = GatherNodes();
    ASSERT_EQ(rows.size(), 1u);
    EXPECT_EQ(rows[0].entry, Entry + 2);
    EXPECT_EQ(rows[0].spawnId, Spawn);
    EXPECT_EQ(sObjectMgr->GetGameObjectData(Spawn)->id, Entry);
}
