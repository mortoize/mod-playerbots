/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <cstdlib>
#include <filesystem>

#include "AiObjectContext.h"
#include "DBCStores.h"
#include "DatabaseEnv.h"
#include "GameTime.h"
#include "Group.h"
#include "GroupMgr.h"
#include "LFGMgr.h"
#include "LFGPackets.h"
#include "LFGScripts.h"
#include "LfgActions.h"
#include "MySQLThreading.h"
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#include "Opcodes.h"
#include "PlayerbotAI.h"
#include "PlayerbotMgr.h"
#include "PlayerbotWorldThreadProcessor.h"
#include "PveNativeLfgState.h"
#include "PveReadinessRuntime.h"
#include "RBAC.h"
#include "RandomPlayerbotMgr.h"
#include "Strategy.h"
#include "SupportExecutionPolicy.h"
#include "WorldSession.h"

// Parse module declarations before the native fixture imports testing::Action.
#include "PlayerbotOwnedFixture.h"

void AddPlayerbotsPveLfgObserverScript();

using namespace PlayerbotPve;

namespace
{
class PveNativeLfgDatabaseTest : public PlayerbotOwnedFixture
{
public:
    static void SetUpTestSuite()
    {
        auto* characters = std::getenv("PLAYERBOTS_NATIVE_GROUP_TEST_DB");
        auto* world = std::getenv("PLAYERBOTS_NATIVE_LFG_TEST_WORLD_DB");
        auto* dbc = std::getenv("PLAYERBOTS_NATIVE_LFG_TEST_DBC");
        if (!characters || !world || !dbc)
            return;
        ASSERT_EQ(std::string_view(characters), ".;/pve-db/mysql.sock;root;;playerbots_native_characters_test");
        ASSERT_EQ(std::string_view(world), ".;/pve-db/mysql.sock;root;;playerbots_native_lfg_world_test");
        ASSERT_EQ(std::string_view(dbc), "/pve-dbc");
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
        std::filesystem::path root(dbc);
        ASSERT_TRUE(sMapStore.Load((root / "Map.dbc").string().c_str()));
        ASSERT_TRUE(sChrRacesStore.Load((root / "ChrRaces.dbc").string().c_str()));
        ASSERT_TRUE(sLFGDungeonStore.Load((root / "LFGDungeons.dbc").string().c_str()));
        sGroupMgr->InitGroupIds();
        GameTime::UpdateGameTimers();
        _ready = true;
    }

    static void TearDownTestSuite()
    {
        if (_worldOpen)
            WorldDatabase.Close();
        if (_charactersOpen)
            CharacterDatabase.Close();
        _ready = _charactersOpen = _worldOpen = false;
    }

protected:
    void SetUp() override
    {
        PlayerbotOwnedFixture::SetUp();
        if (!_ready)
            GTEST_SKIP() << "Requires the isolated actual DBC/native LFG database fixture";
        if (!_lfgLoaded)
        {
            // Construct the native manager after the fixture's world configuration is installed.
            sObjectMgr->LoadAreaTriggers();
            sObjectMgr->LoadAreaTriggerTeleports();
            ASSERT_TRUE(sObjectMgr->GetMapEntranceTrigger(574));
            sLFGMgr->LoadLFGDungeons();
            lfg::AddSC_LFGScripts();
            AddPlayerbotsPveLfgObserverScript();
            _lfgLoaded = true;
        }
        _oldEnabled = sPlayerbotAIConfig.Enabled;
        _oldSupport = sPlayerbotAIConfig.GroupSupportEnabled;
        _oldJoin = sPlayerbotAIConfig.RandomBotJoinLfg;
        _oldOptions = sLFGMgr->GetOptions();
        _oldDemand = sRandomPlayerbotMgr.LfgDungeons[TEAM_ALLIANCE];
        _oldProcessor = PlayerbotWorldThreadProcessor::instance().IsEnabled();
        sPlayerbotAIConfig.Enabled = sPlayerbotAIConfig.GroupSupportEnabled = true;
        sPlayerbotAIConfig.RandomBotJoinLfg = true;
        sLFGMgr->SetOptions(lfg::LFG_OPTION_ENABLE_DUNGEON_FINDER);
        PlayerbotWorldThreadProcessor::instance().ClearQueue();
        PlayerbotWorldThreadProcessor::instance().SetEnabled(true);
        AiObjectContext::BuildAllSharedContexts();
        _configured = true;
    }

    void TearDown() override
    {
        if (_configured)
        {
            PlayerbotWorldThreadProcessor::instance().ClearQueue();
            if (_group)
            {
                sLFGMgr->LeaveLfg(_group->GetGUID());
                _group->Disband(true);
                _group = nullptr;
            }
            for (auto* player : _players)
                sLFGMgr->LeaveLfg(player->GetGUID());
            _ais.clear();
            sPlayerbotAIConfig.Enabled = _oldEnabled;
            sPlayerbotAIConfig.GroupSupportEnabled = _oldSupport;
            sPlayerbotAIConfig.RandomBotJoinLfg = _oldJoin;
            sLFGMgr->SetOptions(_oldOptions);
            sRandomPlayerbotMgr.LfgDungeons[TEAM_ALLIANCE] = std::move(_oldDemand);
            PlayerbotWorldThreadProcessor::instance().SetEnabled(_oldProcessor);
        }
        PlayerbotOwnedFixture::TearDown();
    }

    std::uint32_t Category(Difficulty difficulty)
    {
        std::vector<std::uint32_t> found;
        for (auto const* dbc : sLFGDungeonStore)
        {
            auto const* native = sLFGMgr->GetLFGDungeon(dbc->ID);
            if (native && native->type == lfg::LFG_TYPE_RANDOM &&
                native->expansion == EXPANSION_WRATH_OF_THE_LICH_KING && native->difficulty == difficulty &&
                native->group && !native->seasonal && native->minlevel <= 80 && native->maxlevel >= 80)
                found.push_back(native->id);
        }
        EXPECT_EQ(found.size(), 1u);
        return found.size() == 1 ? found.front() : 0;
    }

    void AddActor(std::uint8_t role, bool human = false)
    {
        auto* player = CreateTestPlayer(static_cast<std::uint32_t>(970000 + _players.size()),
                                        "NativeLfg" + std::to_string(_players.size()));
        player->GetSession()->SetSessionOrigin(human ? SessionOrigin::HumanClient : SessionOrigin::Headless);
        player->SetByteValue(UNIT_FIELD_BYTES_0, 0, RACE_HUMAN);
        player->SetByteValue(UNIT_FIELD_BYTES_0, 1,
                             role == lfg::PLAYER_ROLE_TANK     ? CLASS_WARRIOR
                             : role == lfg::PLAYER_ROLE_HEALER ? CLASS_PRIEST
                                                               : CLASS_MAGE);
        player->SetFactionForRace(RACE_HUMAN);
        player->SetLevel(80);
        player->SetMaxHealth(1000);
        player->SetHealth(1000);
        // Same session-local permission input used by the pinned native LFGQueueJoinTest.
        auto& permissions =
            const_cast<rbac::RBACPermissionContainer&>(player->GetSession()->GetRBACData()->GetPermissions());
        permissions.insert(rbac::RBAC_PERM_JOIN_DUNGEON_FINDER);
        ObjectAccessor::AddObject<Player>(player);
        sPlayerbotsMgr.AddPlayerbotData(player, true);
        auto* ai = sPlayerbotsMgr.GetLifecycleAI(player);
        ASSERT_TRUE(ai);
        _ais.emplace_back(ai);
        _players.push_back(player);
        ai->ClearStrategies(BOT_STATE_COMBAT);
        ai->ChangeStrategy(role == lfg::PLAYER_ROLE_TANK     ? "+tank assist"
                           : role == lfg::PLAYER_ROLE_HEALER ? "+heal"
                                                             : "+frost",
                           BOT_STATE_COMBAT);
        SupportExecutionPolicy::Refresh(*ai);
        sLFGMgr->SetTeam(player->GetGUID(), player->GetTeamId());
    }

    void PrepareParty(Difficulty difficulty, bool healer = true)
    {
        _category = Category(difficulty);
        ASSERT_NE(_category, 0u);
        sRandomPlayerbotMgr.LfgDungeons[TEAM_ALLIANCE] = {_category};
        ASSERT_NO_FATAL_FAILURE(AddActor(lfg::PLAYER_ROLE_TANK));
        ASSERT_NO_FATAL_FAILURE(AddActor(healer ? lfg::PLAYER_ROLE_HEALER : lfg::PLAYER_ROLE_DAMAGE));
        for (std::size_t index = 0; index < 3; ++index)
            ASSERT_NO_FATAL_FAILURE(AddActor(lfg::PLAYER_ROLE_DAMAGE));
        _players.front()->SetDungeonDifficulty(difficulty);
        _group = new Group();
        ASSERT_TRUE(_group->Create(_players.front()));
        sGroupMgr->AddGroup(_group);
        for (std::size_t index = 1; index < _players.size(); ++index)
            ASSERT_TRUE(_group->AddMember(_players[index]));
        ASSERT_EQ(_group->GetMembersCount(), 5u);
        ASSERT_TRUE(LfgJoinAction(_ais.front().get()).Execute(Event()));
        PlayerbotWorldThreadProcessor::instance().Update(50);
        ASSERT_EQ(sLFGMgr->GetState(_group->GetGUID()), lfg::LFG_STATE_ROLECHECK);
        for (auto* player : _players)
        {
            EXPECT_EQ(sLFGMgr->GetGroup(player->GetGUID()), _group->GetGUID());
            EXPECT_EQ(sLFGMgr->GetSelectedDungeons(player->GetGUID()), lfg::LfgDungeonSet({_category}));
        }
    }

    void Reply(std::size_t index)
    {
        ASSERT_TRUE(LfgRoleCheckAction(_ais[index].get()).Execute(Event()));
        PlayerbotWorldThreadProcessor::instance().Update(50);
    }

    void CheckPremade(Difficulty difficulty)
    {
        ASSERT_NO_FATAL_FAILURE(PrepareParty(difficulty));
        for (std::size_t index = 1; index < 4; ++index)
        {
            ASSERT_NO_FATAL_FAILURE(Reply(index));
            EXPECT_EQ(sLFGMgr->GetState(_group->GetGUID()), lfg::LFG_STATE_ROLECHECK);
        }
        ASSERT_NO_FATAL_FAILURE(Reply(4));
        EXPECT_EQ(sLFGMgr->GetState(_group->GetGUID()), lfg::LFG_STATE_QUEUED);
        std::map<std::uint8_t, std::size_t> roles;
        for (auto* player : _players)
        {
            EXPECT_EQ(sLFGMgr->GetState(player->GetGUID()), lfg::LFG_STATE_QUEUED);
            EXPECT_EQ(sLFGMgr->GetSelectedDungeons(player->GetGUID()), lfg::LfgDungeonSet({_category}));
            ++roles[sLFGMgr->GetRoles(player->GetGUID()) & ~lfg::PLAYER_ROLE_LEADER];
        }
        EXPECT_EQ(roles[lfg::PLAYER_ROLE_TANK], 1u);
        EXPECT_EQ(roles[lfg::PLAYER_ROLE_HEALER], 1u);
        EXPECT_EQ(roles[lfg::PLAYER_ROLE_DAMAGE], 3u);
        EXPECT_FALSE(_group->isLFGGroup());  // Matching/formation has not yet happened.
    }

    static inline bool _ready = false, _charactersOpen = false, _worldOpen = false, _lfgLoaded = false;
    bool _configured = false, _oldEnabled = false, _oldSupport = false, _oldJoin = false, _oldProcessor = false;
    std::uint32_t _oldOptions = 0, _category = 0;
    std::vector<std::uint32_t> _oldDemand;
    std::vector<Player*> _players;
    std::vector<std::unique_ptr<PlayerbotAI>> _ais;
    Group* _group = nullptr;  // GroupMgr owns native destruction.
};

TEST_F(PveNativeLfgDatabaseTest, ActualRandomNormalPremadeQueuesOnlyAfterItsCompleteNativeRolecheck)
{
    CheckPremade(DUNGEON_DIFFICULTY_NORMAL);
}

TEST_F(PveNativeLfgDatabaseTest, ActualRandomHeroicPremadeQueuesOnlyAfterItsCompleteNativeRolecheck)
{
    CheckPremade(DUNGEON_DIFFICULTY_HEROIC);
}

TEST_F(PveNativeLfgDatabaseTest, APartyWithoutAHealerCannotTurnItsNativeRolecheckIntoAQueueAck)
{
    ASSERT_NO_FATAL_FAILURE(PrepareParty(DUNGEON_DIFFICULTY_NORMAL, false));
    for (std::size_t index = 1; index < 5; ++index)
        ASSERT_NO_FATAL_FAILURE(Reply(index));
    EXPECT_EQ(sLFGMgr->GetState(_group->GetGUID()), lfg::LFG_STATE_NONE);
    for (auto* player : _players)
        EXPECT_EQ(sLFGMgr->GetState(player->GetGUID()), lfg::LFG_STATE_NONE);
}

TEST_F(PveNativeLfgDatabaseTest, ASingleBotAndAnExplicitHumanInputUseTheActualNativeRandomQueueSeparately)
{
    _category = Category(DUNGEON_DIFFICULTY_NORMAL);
    ASSERT_NE(_category, 0u);
    sRandomPlayerbotMgr.LfgDungeons[TEAM_ALLIANCE] = {_category};
    ASSERT_NO_FATAL_FAILURE(AddActor(lfg::PLAYER_ROLE_DAMAGE));
    ASSERT_TRUE(LfgJoinAction(_ais.front().get()).Execute(Event()));
    PlayerbotWorldThreadProcessor::instance().Update(50);
    EXPECT_EQ(sLFGMgr->GetState(_players.front()->GetGUID()), lfg::LFG_STATE_QUEUED);
    EXPECT_EQ(sLFGMgr->GetRoles(_players.front()->GetGUID()), lfg::PLAYER_ROLE_DAMAGE);
    EXPECT_EQ(sLFGMgr->GetSelectedDungeons(_players.front()->GetGUID()), lfg::LfgDungeonSet({_category}));
    ASSERT_NO_FATAL_FAILURE(AddActor(lfg::PLAYER_ROLE_HEALER, true));
    EXPECT_FALSE(LfgJoinAction(_ais.back().get()).Execute(Event()));
    WorldPackets::LFG::LFGJoin packet{WorldPacket(CMSG_LFG_JOIN)};
    packet.Roles = lfg::PLAYER_ROLE_HEALER;
    packet.Slots.push_back(_category);
    _players.back()->GetSession()->HandleLfgJoinOpcode(packet);  // Explicit fixture human input.
    EXPECT_EQ(sLFGMgr->GetState(_players.back()->GetGUID()), lfg::LFG_STATE_QUEUED);
    EXPECT_EQ(sLFGMgr->GetRoles(_players.back()->GetGUID()), lfg::PLAYER_ROLE_HEALER);
    EXPECT_FALSE(_players.front()->GetGroup());
    EXPECT_FALSE(_players.back()->GetGroup());
}
TEST_F(PveNativeLfgDatabaseTest, AHumanLedPartialGroupKeepsHumanInputNativeWhileItsBotSuppliesItsRole)
{
    _category = Category(DUNGEON_DIFFICULTY_NORMAL);
    ASSERT_NE(_category, 0u);
    sRandomPlayerbotMgr.LfgDungeons[TEAM_ALLIANCE] = {_category};
    ASSERT_NO_FATAL_FAILURE(AddActor(lfg::PLAYER_ROLE_DAMAGE, true));
    ASSERT_NO_FATAL_FAILURE(AddActor(lfg::PLAYER_ROLE_HEALER));
    _group = new Group();
    ASSERT_TRUE(_group->Create(_players.front()));
    sGroupMgr->AddGroup(_group);
    ASSERT_TRUE(_group->AddMember(_players.back()));
    ASSERT_EQ(_group->GetMembersCount(), 2u);
    EXPECT_FALSE(LfgJoinAction(_ais.front().get()).Execute(Event()));
    WorldPackets::LFG::LFGJoin packet{WorldPacket(CMSG_LFG_JOIN)};
    packet.Roles = lfg::PLAYER_ROLE_DAMAGE;
    packet.Slots.push_back(_category);
    _players.front()->GetSession()->HandleLfgJoinOpcode(packet);  // Explicit human leader input.
    ASSERT_EQ(sLFGMgr->GetState(_group->GetGUID()), lfg::LFG_STATE_ROLECHECK);
    EXPECT_FALSE(LfgRoleCheckAction(_ais.front().get()).Execute(Event()));
    ASSERT_TRUE(LfgRoleCheckAction(_ais.back().get()).Execute(Event()));
    PlayerbotWorldThreadProcessor::instance().Update(50);
    EXPECT_EQ(sLFGMgr->GetState(_group->GetGUID()), lfg::LFG_STATE_QUEUED);
    EXPECT_EQ(sLFGMgr->GetRoles(_players.front()->GetGUID()), lfg::PLAYER_ROLE_DAMAGE);
    EXPECT_EQ(sLFGMgr->GetRoles(_players.back()->GetGUID()), lfg::PLAYER_ROLE_HEALER);
    for (auto* player : _players)
    {
        EXPECT_EQ(sLFGMgr->GetState(player->GetGUID()), lfg::LFG_STATE_QUEUED);
        EXPECT_EQ(sLFGMgr->GetSelectedDungeons(player->GetGUID()), lfg::LfgDungeonSet({_category}));
    }
    EXPECT_EQ(_group->GetMembersCount(), 2u);  // A partial native queue is not a full autonomous cohort.
    EXPECT_FALSE(_group->isLFGGroup());
}

TEST_F(PveNativeLfgDatabaseTest, NativeWorldViewSeparatesRolecheckQueueAndActualArrival)
{
    ASSERT_NO_FATAL_FAILURE(PrepareParty(DUNGEON_DIFFICULTY_NORMAL));
    auto actor = CapturePveActor(_players.front(), _ais.front().get());
    PveNativeLfgQueueExpectation queue{actor, _group->GetGUID().GetRawValue(), _category, DUNGEON_DIFFICULTY_NORMAL,
                                       lfg::PLAYER_ROLE_TANK};
    auto pending = CapturePveNativeLfgState(actor);
    ASSERT_TRUE(pending);
    EXPECT_EQ(pending->GroupState, lfg::LFG_STATE_ROLECHECK);
    EXPECT_FALSE(MatchesPveNativeLfgQueue(*pending, queue, MonotonicNow()));
    for (std::size_t index = 1; index < 5; ++index)
        ASSERT_NO_FATAL_FAILURE(Reply(index));
    auto queued = CapturePveNativeLfgState(actor);
    ASSERT_TRUE(queued);
    EXPECT_TRUE(MatchesPveNativeLfgQueue(*queued, queue, MonotonicNow()));
    EXPECT_FALSE(MatchesPveNativeLfgQueue(*queued, queue, queued->ObservedAt + PveReadinessStore::MaximumAge + 1));
    auto changed = queue;
    ++changed.Actor.SessionEpoch;
    EXPECT_FALSE(MatchesPveNativeLfgQueue(*queued, changed, MonotonicNow()));
    EXPECT_FALSE(CapturePveNativeLfgState(changed.Actor));
    std::uint32_t dungeon = 0;
    for (auto const* entry : sLFGDungeonStore)
        if (auto const* native = sLFGMgr->GetLFGDungeon(entry->ID))
            if (native->map == 574 && native->difficulty == DUNGEON_DIFFICULTY_NORMAL &&
                native->type == lfg::LFG_TYPE_DUNGEON)
                dungeon = native->id;
    ASSERT_NE(dungeon, 0u);
    PveNativeLfgArrivalExpectation arrival{actor, queue.GroupGuid, {dungeon, 574, DUNGEON_DIFFICULTY_NORMAL}, 1};
    EXPECT_FALSE(MatchesPveNativeLfgArrival(*queued, arrival, MonotonicNow()));
    EXPECT_FALSE(queued->Destination);
}

}  // namespace
