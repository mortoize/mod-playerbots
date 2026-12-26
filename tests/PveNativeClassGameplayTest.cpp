/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <cstdlib>
#include <fstream>
#include <sstream>

#include "AiFactory.h"
#include "DBCStores.h"
#include "DatabaseEnv.h"
#include "GameGraveyard.h"
#include "MySQLThreading.h"
#include "ObjectMgr.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotFactory.h"
#include "PveReadinessRuntime.h"
#include "RaceMgr.h"
#include "SpellMgr.h"

// Parse native/module declarations before the core fixture imports testing::Action and testing::Optional.
#include "PlayerbotOwnedFixture.h"

using namespace PlayerbotPve;

namespace
{
class PveNativeClassGameplayTest : public PlayerbotOwnedFixture
{
public:
    static void SetUpTestSuite()
    {
        auto* builds = std::getenv("PLAYERBOTS_NATIVE_CLASS_BUILDS");
        if (!builds)
            return;
        ASSERT_EQ(std::string_view(builds), "/pve-class-builds.tsv");
        auto* characters = std::getenv("PLAYERBOTS_NATIVE_GROUP_TEST_DB");
        auto* world = std::getenv("PLAYERBOTS_NATIVE_ENCOUNTER_TEST_WORLD_DB");
        ASSERT_TRUE(characters);
        ASSERT_TRUE(world);
        ASSERT_EQ(std::string_view(characters), ".;/pve-db/mysql.sock;root;;playerbots_native_characters_test");
        ASSERT_EQ(std::string_view(world), ".;/pve-db/mysql.sock;root;;playerbots_native_world_test");
        ASSERT_FALSE(CharacterDatabase.GetConnectionInfo());
        ASSERT_FALSE(WorldDatabase.GetConnectionInfo());
        MySQL::Library_Init();
        CharacterDatabase.SetConnectionInfo(characters, 1, 1);
        ASSERT_EQ(CharacterDatabase.Open(), 0u);
        _charactersOpen = true;
        ASSERT_TRUE(CharacterDatabase.PrepareStatements());
        WorldDatabase.SetConnectionInfo(world, 1, 1);
        ASSERT_EQ(WorldDatabase.Open(), 0u);
        _worldOpen = true;
        // Unlike a subset DBC.Load, the native loader also builds the talent/spell/skill caches.
        // This suite runs in its own process before the core fixture creates its first map.
        ASSERT_EQ(sMapStore.GetNumRows(), 0u);
        LoadDBCStores("/pve-client-data/");
        TestMap::EnsureDBC();
        sSpellMgr->LoadSpellInfoStore();
        // Native corrections adjust these two original graveyards; follow the production load order.
        sGraveyard->LoadGraveyardFromDB();
        ASSERT_TRUE(sGraveyard->GetGraveyard(1364));
        ASSERT_TRUE(sGraveyard->GetGraveyard(1365));
        sSpellMgr->LoadSpellInfoCorrections();
        sSpellMgr->LoadSpellRanks();
        sSpellMgr->LoadSpellSpecificAndAuraState();
        sSpellMgr->LoadSpellInfoCustomAttributes();
        sSpellMgr->LoadSpellLearnSkills();
        _ready = true;
    }

    static void TearDownTestSuite()
    {
        if (_ready)
            sSpellMgr->UnloadSpellInfoStore();
        if (_worldOpen)
            WorldDatabase.Close();
        if (_charactersOpen)
            CharacterDatabase.Close();
        _ready = _worldOpen = _charactersOpen = false;
    }

protected:
    void SetUp() override
    {
        PlayerbotOwnedFixture::SetUp();
        if (!_ready)
            GTEST_SKIP() << "Requires the isolated original class-build database/DBC process";
        ON_CALL(*GetWorldMock(), getIntConfig(CONFIG_EXPANSION)).WillByDefault(::testing::Return(2));
        ON_CALL(*GetWorldMock(), getIntConfig(CONFIG_MAX_PLAYER_LEVEL)).WillByDefault(::testing::Return(80));
        ON_CALL(*GetWorldMock(), getIntConfig(CONFIG_START_PLAYER_LEVEL)).WillByDefault(::testing::Return(1));
        ON_CALL(*GetWorldMock(), getIntConfig(CONFIG_START_HEROIC_PLAYER_LEVEL)).WillByDefault(::testing::Return(55));
        sRaceMgr->LoadRaces();
        sObjectMgr->LoadPlayerInfo();
    }

    static inline bool _ready = false;
    static inline bool _worldOpen = false;
    static inline bool _charactersOpen = false;
};
}  // namespace

TEST_F(PveNativeClassGameplayTest, NativeConfiguredPveTalentsUseActualLevel80PointsAndPrerequisites)
{
    std::ifstream input("/pve-class-builds.tsv");
    ASSERT_TRUE(input);
    std::array<std::uint8_t, MAX_CLASSES> races{};
    for (auto cls :
         {CLASS_WARRIOR, CLASS_PALADIN, CLASS_ROGUE, CLASS_PRIEST, CLASS_DEATH_KNIGHT, CLASS_MAGE, CLASS_WARLOCK})
        races[cls] = RACE_HUMAN;
    races[CLASS_HUNTER] = RACE_DWARF;
    races[CLASS_SHAMAN] = RACE_ORC;
    races[CLASS_DRUID] = RACE_NIGHTELF;
    std::size_t builds = 0;
    for (std::string line; std::getline(input, line);)
    {
        std::istringstream row(line);
        unsigned cls = 0;
        unsigned spec = 0;
        std::string name;
        std::string link;
        ASSERT_TRUE(row >> cls >> spec);
        ASSERT_TRUE(std::getline(row, name, '\t'));
        ASSERT_TRUE(std::getline(row, name, '\t'));
        ASSERT_TRUE(std::getline(row, link));
        ASSERT_LT(cls, races.size());
        ASSERT_NE(races[cls], 0u);
        SCOPED_TRACE("class=" + std::to_string(cls) + " spec=" + std::to_string(spec) + " " + name);
        auto* player = CreateTestPlayer(961000 + ++builds);
        player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        player->SetRaceForTest(races[cls]);
        player->SetFactionForRace(races[cls]);
        player->SetByteValue(UNIT_FIELD_BYTES_0, 1, cls);
        player->InitRunes();
        player->SetLevel(80);
        player->SetSpecsCount(1);
        player->SetActiveSpec(0);
        player->InitStatsForLevel();
        player->SetCanModifyStats(true);
        ASSERT_TRUE(player->UpdateAllStats());
        player->InitTalentForLevel();
        ASSERT_EQ(player->CalculateTalentsPoints(), 71u);
        ASSERT_EQ(player->GetFreeTalentPoints(), 71u);
        auto order = PlayerbotAIConfig::ParseTempTalentsOrder(cls, link);
        ASSERT_FALSE(order.empty());
        // Exercise the product allocator as well as native LearnTalent. It prepares declared
        // dependencies; unlike InitTalentsBySpecNo, this entry point has no module DB SetValue.
        PlayerbotFactory::InitTalentsByParsedSpecLink(player, order, false);
        std::uint32_t expected = 0;
        std::map<std::uint8_t, std::uint32_t> expectedTrees{{0, 0}, {1, 0}, {2, 0}};
        for (auto const& selection : order)
        {
            ASSERT_EQ(selection.size(), 4u);
            TalentEntry const* wanted = nullptr;
            for (auto const* talent : sTalentStore)
                if (auto const* tab = sTalentTabStore.LookupEntry(talent->TalentTab))
                    if ((tab->ClassMask & player->getClassMask()) && tab->tabpage == selection[0] &&
                        talent->Row == selection[1] && talent->Col == selection[2])
                    {
                        ASSERT_FALSE(wanted);
                        wanted = talent;
                    }
            ASSERT_TRUE(wanted);
            ASSERT_GE(selection[3], 1u);
            ASSERT_LE(selection[3], static_cast<std::uint32_t>(MAX_TALENT_RANK));
            auto spell = wanted->RankID[selection[3] - 1];
            ASSERT_NE(spell, 0u);
            ASSERT_TRUE(GetTalentSpellPos(spell));  // Built by the actual native full DBC loader.
            ASSERT_EQ(GetTalentSpellCost(spell), selection[3]);
            EXPECT_TRUE(player->HasTalent(spell, player->GetActiveSpec()))
                << "talent=" << wanted->TalentID << " spell=" << spell << " parent=" << wanted->DependsOn
                << " parentRankIndex=" << wanted->DependsOnRank;
            expected += selection[3];
            expectedTrees[selection[0]] += selection[3];
        }
        EXPECT_EQ(expected, 71u);
        // The existing AI map omits some empty trees. Compare the three point values,
        // not storage shape; an absent tree carries zero points for native spec selection.
        auto aiTrees = AiFactory::GetPlayerSpecTabs(player);
        for (auto const& [tree, points] : expectedTrees)
            EXPECT_EQ(aiTrees[tree], points);
        auto dominant =
            std::max_element(expectedTrees.begin(), expectedTrees.end(),
                             [](auto const& left, auto const& right) { return left.second < right.second; });
        EXPECT_EQ(AiFactory::GetPlayerSpecTab(player), dominant->first);
        EXPECT_EQ(player->GetFreeTalentPoints(), 0u);
        auto actor = CapturePveActor(player, nullptr);
        PveReadinessTicket ticket{actor, {574, 1, {}, {}}, 1, 1, MonotonicNow()};
        auto observed = CapturePveReadiness(*player, nullptr, ticket);
        EXPECT_EQ(observed.ActiveTalentPoints, 71u);
        EXPECT_EQ(observed.TalentData, Readiness::Ready);
        EXPECT_EQ(observed.Combat.Data, Readiness::Ready);
    }
    EXPECT_GE(builds, 30u);
}
