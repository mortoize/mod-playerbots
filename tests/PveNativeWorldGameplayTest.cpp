/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <thread>
#include <vector>

#include "AccountMgr.h"
#include "AiFactory.h"
#include "BattlegroundMgr.h"
#include "CharacterCache.h"
#include "CharacterChangeMgr.h"
#include "Config.h"
#include "DatabaseEnv.h"
#include "DatabaseLoader.h"
#include "FeatureAccessMgr.h"
#include "GameTime.h"
#include "Group.h"
#include "GroupMgr.h"
#include "Item.h"
#include "Log.h"
#include "MapMgr.h"
#include "ModuleMgr.h"
#include "MotionMaster.h"
#include "MySQLThreading.h"
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#include "OutdoorPvPMgr.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotFactory.h"
#include "PlayerbotMgr.h"
#include "PlayerbotsDatabase.h"
#include "PveReadinessRuntime.h"
#include "QueryCallback.h"
#include "RandomPlayerbotMgr.h"
#include "Realm.h"
#include "ScriptLoader.h"
#include "ScriptMgr.h"
#include "SecretMgr.h"
#include "Strategy.h"
#include "Timer.h"
#include "World.h"
#include "WorldSession.h"

// The generated module loader is linked into the same native test executable.
void AddModulesScripts();

#include <gtest/gtest.h>

namespace
{
// This suite uses the real World, scripts, original complete databases and real Player login.
// It must run alone in a fresh process. It starts no socket listener or client connection.
class PveNativeWorldGameplayTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        char const* config = std::getenv("PLAYERBOTS_NATIVE_FULL_WORLD_CONFIG");
        if (!config)
            GTEST_SKIP() << "Requires the isolated complete native world integration fixture";
        ASSERT_EQ(std::string_view(config), "/usr/local/etc/worldserver.conf");
        ASSERT_NE(dynamic_cast<World*>(sWorld.get()), nullptr);
        sConfigMgr->Configure(config, {"playerbots-native-world-integration"}, "playerbots.conf");
        ASSERT_TRUE(sConfigMgr->LoadAppConfigs());
        sLog->Initialize(nullptr);
        ASSERT_TRUE(sConfigMgr->LoadModulesConfigs());
        sLog->LoadAdditionalFromConfig();
        ASSERT_FALSE(sConfigMgr->isDryRun());
        for (auto const& [key, database] : std::initializer_list<std::pair<char const*, char const*>>{
                 {"Login", "auth"}, {"Character", "characters"}, {"World", "world"}, {"Playerbots", "playerbots"}})
            ASSERT_EQ(sConfigMgr->GetOption<std::string>(std::string(key) + "DatabaseInfo", ""),
                      std::string(".;/pve-db/mysql.sock;root;;playerbots_native_full_") + database + "_test");
        ASSERT_FALSE(sConfigMgr->GetOption<bool>("Playerbots.RandomBotAutologin", true));
        ASSERT_EQ(sConfigMgr->GetOption<uint32>("Playerbots.MaxRandomBots", 1), 0u);
        ASSERT_EQ(sConfigMgr->GetOption<uint32>("Playerbots.CommandServerPort", 8888), 0u);
        ASSERT_EQ(sConfigMgr->GetOption<std::string>("Playerbots.BotCheats", "unexpected"), "");
        ASSERT_FALSE(sConfigMgr->GetOption<bool>("Playerbots.AutonomousPve.Enabled", true));

        GameTime::UpdateGameTimers();
        sScriptMgr->SetScriptLoader(AddScripts);
        sScriptMgr->SetModulesLoader(AddModulesScripts);
        sScriptMgr->Initialize();
        _scripts = true;
        MySQL::Library_Init();
        _mysql = true;
        DatabaseLoader loader("server.worldserver", DatabaseLoader::DATABASE_MASK_ALL, "mod-playerbots");
        loader.AddDatabase(LoginDatabase, "Login")
            .AddDatabase(CharacterDatabase, "Character")
            .AddDatabase(WorldDatabase, "World");
        _databases = true;
        ASSERT_TRUE(loader.Load());
        ASSERT_TRUE(sScriptMgr->OnModuleDatabasesLoading());
        _moduleDatabase = true;
        realm.Id.Realm = 1;
        sWorld->LoadDBVersion();
        sScriptMgr->OnAfterDatabasesLoaded(loader.GetUpdateFlags());
        Acore::Module::SetEnableModulesList("mod-playerbots");
        sSecretMgr->Initialize();
        sWorld->SetInitialWorldSettings();
        _world = true;
        // A cold original item cache is populated asynchronously during native World startup.
        // Fence that fixture prerequisite before measuring character admission, with a real ACK
        // on its single native worker. QueueSize alone can be zero while a batch still executes.
        ASSERT_EQ(sConfigMgr->GetOption<uint8>("PlayerbotsDatabase.WorkerThreads", 1), 1u);
        bool startupAcknowledged = false;
        auto barrier = PlayerbotsDatabase.AsyncQuery("SELECT 1");
        barrier.WithCallback([&](QueryResult result)
                             { startupAcknowledged = result && result->Fetch()[0].Get<uint32>() == 1; });
        auto started = std::chrono::steady_clock::now();
        auto deadline = started + std::chrono::seconds(300);
        while (!barrier.InvokeIfReady() && std::chrono::steady_clock::now() < deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        ASSERT_TRUE(startupAcknowledged);
        RecordProperty("native_startup_module_db_barrier_milliseconds",
                       std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(
                                          std::chrono::steady_clock::now() - started)
                                          .count()));
        ASSERT_TRUE(sPlayerbotAIConfig.Enabled);
        ASSERT_TRUE(sObjectMgr->GetCreatureTemplate(23953));
        ASSERT_FALSE(World::IsStopped());
    }

    void TearDown() override
    {
        if (_group)
            if (auto* group = sGroupMgr->GetGroupByGUID(_group.GetCounter()))
                group->Disband();
        if (_started)
        {
            sScriptMgr->OnShutdown();
            FeatureAccessMgr::Instance().Shutdown();
            CharacterChangeMgr::Instance().Shutdown();
        }
        if (_world)
        {
            sWorld->SaveSessionEnd(true);
            sBattlegroundMgr->DeleteAllBattlegrounds();
            sOutdoorPvPMgr->Die();
            sMapMgr->UnloadAll();
            sScriptMgr->OnAfterUnloadAllMaps();
        }
        if (_moduleDatabase)
            sScriptMgr->OnModuleDatabasesClosing();
        if (_databases)
        {
            CharacterDatabase.Close();
            WorldDatabase.Close();
            LoginDatabase.Close();
        }
        if (_scripts)
            sScriptMgr->Unload();
        if (_mysql)
            MySQL::Library_End();
    }

    void Tick()
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
        GameTime::UpdateGameTimers();
        uint32 now = getMSTime();
        uint32 diff = getMSTimeDiff(_lastTick, now);
        _lastTick = now;
        sWorld->Update(diff);
    }

    template <class Predicate>
    bool WaitUntil(Predicate ready, std::chrono::seconds timeout)
    {
        auto deadline = std::chrono::steady_clock::now() + timeout;
        do
        {
            if (ready())
                return true;
            Tick();
        } while (std::chrono::steady_clock::now() < deadline && !World::IsStopped());
        return ready();
    }

    void CreateCharacter(uint32 account, std::string const& name, uint8 playerClass)
    {
        auto session =
            std::make_unique<WorldSession>(account, "", 0, nullptr, SEC_PLAYER, EXPANSION_WRATH_OF_THE_LICH_KING,
                                           time_t(0), LOCALE_enUS, 0, false, false, 0);
        session->SetSessionOrigin(SessionOrigin::Headless);
        auto cleanup = [](Player* player)
        {
            player->CleanupsBeforeDelete();
            delete player;
        };
        std::unique_ptr<Player, decltype(cleanup)> player(new Player(session.get()), cleanup);
        player->GetMotionMaster()->Initialize();
        CharacterCreateInfo info(name, RACE_HUMAN, playerClass, GENDER_MALE);
        ASSERT_TRUE(player->Create(sObjectMgr->GetGenerator<HighGuid::Player>().Generate(), &info));
        player->setCinematic(2);
        player->SetAtLoginFlag(AT_LOGIN_NONE);
        auto& changes = CharacterChangeMgr::Instance();
        auto operation = changes.Begin(account, 0, name);
        ASSERT_TRUE(operation);
        auto transaction = CharacterDatabase.BeginTransaction();
        player->SaveToDB(transaction, true, false);
        CharacterChangeSnapshot snapshot;
        snapshot.Guid = player->GetGUID().GetCounter();
        snapshot.AccountId = account;
        snapshot.Name = name;
        snapshot.Gender = player->getGender();
        snapshot.Race = player->getRace();
        snapshot.Class = playerClass;
        snapshot.Level = player->GetLevel();
        snapshot.Witness = CharacterChangeWitness::FreshGuid;
        auto committed = changes.CommitDirect(operation, transaction, std::move(snapshot), true);
        bool complete = committed.IsCommitted() && operation->IsComplete();
        _characters.push_back(player->GetGUID());
        ASSERT_TRUE(complete);
        ASSERT_EQ(sCharacterCache->GetCharacterAccountIdByGuid(_characters.back()), account);
    }

    void ConfigureLevel80Bot(Player* player, uint32 spec)
    {
        ASSERT_TRUE(player);
        auto* ai = sPlayerbotsMgr.GetPlayerbotAI(player);
        ASSERT_TRUE(ai);
        player->GiveLevel(80);
        player->InitTalentForLevel();
        ASSERT_EQ(player->GetFreeTalentPoints(), 71u);
        std::ifstream builds("/pve-class-builds.tsv");
        ASSERT_TRUE(builds);
        bool configured = false;
        for (std::string line; std::getline(builds, line);)
        {
            std::istringstream row(line);
            unsigned cls = 0, build = 0;
            std::string name, link;
            ASSERT_TRUE(row >> cls >> build);
            ASSERT_TRUE(std::getline(row, name, '\t'));
            ASSERT_TRUE(std::getline(row, name, '\t'));
            ASSERT_TRUE(std::getline(row, link));
            if (cls != player->getClass() || build != spec)
                continue;
            ASSERT_FALSE(configured);
            auto order = PlayerbotAIConfig::ParseTempTalentsOrder(cls, link);
            ASSERT_FALSE(order.empty());
            PlayerbotFactory::InitTalentsByParsedSpecLink(player, order, false);
            configured = true;
        }
        ASSERT_TRUE(configured);
        ASSERT_EQ(player->GetFreeTalentPoints(), 0u);
        PlayerbotFactory factory(player, 80, ITEM_QUALITY_RARE, 200);
        factory.InitClassSpells();
        bool stable = false;
        for (uint32 attempt = 0; attempt < 16; ++attempt)
        {
            auto count = player->GetSpellMap().size();
            factory.InitAvailableSpells();
            if (player->GetSpellMap().size() == count)
            {
                stable = true;
                break;
            }
        }
        ASSERT_TRUE(stable);
        auto maximumSkill = player->GetMaxSkillValueForLevel();
        std::vector<uint16> skills{SKILL_DEFENSE};
        if (player->getClass() == CLASS_WARRIOR)
        {
            skills.push_back(SKILL_SWORDS);
            player->SetSkill(SKILL_PLATE_MAIL, 0, 1, 1);
            player->SetSkill(SKILL_SHIELD, 0, 1, 1);
        }
        else
        {
            skills.insert(skills.end(), {SKILL_STAVES, SKILL_DAGGERS, SKILL_WANDS});
            skills.push_back(player->getClass() == CLASS_PRIEST ? SKILL_MACES : SKILL_SWORDS);
        }
        for (auto skill : skills)
            player->SetSkill(skill, player->HasSkill(skill) ? player->GetSkillStep(skill) : 1, maximumSkill,
                             maximumSkill);
        player->UpdateDefenseBonusesMod();
        std::ifstream gear("/pve-class-gear.tsv");
        ASSERT_TRUE(gear);
        std::map<uint8, uint32> slots;
        for (unsigned cls = 0, build = 0, slot = 0, item = 0; gear >> cls >> build >> slot >> item;)
            if (cls == player->getClass() && build == spec)
            {
                ASSERT_LT(slot, EQUIPMENT_SLOT_END);
                ASSERT_TRUE(slots.emplace(slot, item).second);
            }
        ASSERT_FALSE(slots.empty());
        auto oldHealth = player->GetMaxHealth();
        for (auto const& [slot, entry] : slots)
        {
            SCOPED_TRACE("slot=" + std::to_string(slot) + " entry=" + std::to_string(entry));
            if (player->GetItemByPos(INVENTORY_SLOT_BAG_0, slot))
                player->DestroyItem(INVENTORY_SLOT_BAG_0, slot, true);
            uint16 destination = 0;
            ASSERT_EQ(player->CanEquipNewItem(slot, destination, entry, false), EQUIP_ERR_OK);
            auto* item = player->EquipNewItem(destination, entry, true);
            ASSERT_TRUE(item);
            ASSERT_EQ(player->CanUseItem(item), EQUIP_ERR_OK);
            ASSERT_EQ(player->GetItemByPos(INVENTORY_SLOT_BAG_0, slot), item);
        }
        ASSERT_TRUE(player->UpdateAllStats());
        EXPECT_GT(player->GetMaxHealth(), oldHealth);
        // Explicit initial private-scene resources, never a refill during a fight.
        player->SetFullHealth();
        player->SetPower(player->getPowerType(), player->GetMaxPower(player->getPowerType()));
        ai->ResetStrategies();
        EXPECT_EQ(AiFactory::GetPlayerSpecTab(player), spec);
        EXPECT_EQ(ai->ContainsStrategy(STRATEGY_TYPE_TANK, BOT_STATE_COMBAT), player->getClass() == CLASS_WARRIOR);
        bool const groupedHealer = player->getClass() == CLASS_PRIEST && player->GetGroup();
        EXPECT_EQ(ai->ContainsStrategy(STRATEGY_TYPE_HEAL, BOT_STATE_COMBAT), groupedHealer);
        if (player->getClass() == CLASS_PRIEST && !player->GetGroup())
        {
            // The original random-bot defaults intentionally switch a solo healer to holy DPS.
            EXPECT_TRUE(ai->HasStrategy("holy dps", BOT_STATE_COMBAT));
            EXPECT_FALSE(ai->HasStrategy("disc", BOT_STATE_COMBAT));
        }
        if (player->getClass() == CLASS_MAGE)
            EXPECT_TRUE(ai->ContainsStrategy(STRATEGY_TYPE_DPS, BOT_STATE_COMBAT));
        PlayerbotPve::PveReadinessTicket ticket{
            PlayerbotPve::CapturePveActor(player, ai), {574, 1, {}, {}}, 1, 1, PlayerbotPve::MonotonicNow()};
        auto facts = PlayerbotPve::CapturePveReadiness(*player, ai, ticket);
        EXPECT_EQ(facts.Combat.Data, PlayerbotPve::Readiness::Ready);
        EXPECT_EQ(facts.ActiveTalentPoints, 71u);
        std::string prefix = "native_" + std::to_string(player->getClass()) + "_" + std::to_string(spec) + "_";
        RecordProperty(prefix + "maximum_health", std::to_string(facts.MaximumHealth));
        RecordProperty(prefix + "maximum_mana", std::to_string(facts.MaximumMana));
        RecordProperty(prefix + "armor", std::to_string(facts.Armor));
    }

    std::vector<ObjectGuid> _characters;
    ObjectGuid _group;
    bool _scripts = false;
    bool _mysql = false;
    bool _databases = false;
    bool _moduleDatabase = false;
    bool _world = false;
    bool _started = false;
    uint32 _lastTick = 0;
};

TEST_F(PveNativeWorldGameplayTest, FiveHeadlessCharactersUseNativeCreationIdentityAndLogin)
{
    std::string accountName = "PVEN" + std::to_string(getMSTime());
    ASSERT_EQ(sAccountMgr->CreateAccount(accountName, "NativeFixture1"), AOR_OK);
    // CreateAccount queues native Auth writes. Its AOR_OK is not a commit acknowledgement.
    // Do not start the world loop before OnStartup below; only the native DB worker runs here.
    uint32 account = 0;
    auto accountDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    do
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        account = sAccountMgr->GetId(accountName);
    } while (!account && std::chrono::steady_clock::now() < accountDeadline);
    ASSERT_NE(account, 0u);
    std::string suffix;
    for (uint32 remaining = account; remaining; remaining /= 26)
        suffix += static_cast<char>('a' + remaining % 26);
    for (auto const& [name, playerClass] :
         std::initializer_list<std::pair<char const*, uint8>>{{"Pveward", CLASS_WARRIOR},
                                                              {"Pvemend", CLASS_PRIEST},
                                                              {"Pvearc", CLASS_MAGE},
                                                              {"Pvefire", CLASS_MAGE},
                                                              {"Pvefrost", CLASS_MAGE}})
        ASSERT_NO_FATAL_FAILURE(CreateCharacter(account, name + suffix, playerClass));
    ASSERT_EQ(_characters.size(), 5u);
    ASSERT_EQ(sAccountMgr->GetCharactersCount(account), 5u);
    // Fixture input: this fresh owned account is a random-bot account. Admission and identity
    // bootstrap below are the production async path, with no supplied admission/identity result.
    auto* assignment = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_INS_ACCOUNT_TYPE);
    assignment->SetData(0, account);
    assignment->SetData(1, uint8(1));
    PlayerbotsDatabase.DirectExecute(assignment);
    sPlayerbotAIConfig.RandomBotAccounts.push_back(account);
    sScriptMgr->OnStartup();
    _started = true;
    _lastTick = getMSTime();
    ASSERT_TRUE(WaitUntil(
        [&]
        {
            return PlayerbotAdmin::Ready() && std::all_of(_characters.begin(), _characters.end(),
                                                          [](auto guid) { return PlayerbotAdmin::LoginAllowed(guid); });
        },
        std::chrono::seconds(60)));
    for (auto guid : _characters)
        ASSERT_TRUE(sRandomPlayerbotMgr.AddPlayerBot(guid, 0, true));
    ASSERT_TRUE(WaitUntil(
        [&]
        {
            return std::all_of(_characters.begin(), _characters.end(),
                               [](auto guid)
                               {
                                   auto* player = ObjectAccessor::FindConnectedPlayer(guid);
                                   return player && player->IsInWorld() && sPlayerbotsMgr.GetPlayerbotAI(player);
                               });
        },
        std::chrono::seconds(60)));
    for (auto guid : _characters)
    {
        auto* player = ObjectAccessor::FindConnectedPlayer(guid);
        ASSERT_TRUE(player);
        EXPECT_EQ(player->GetSession()->GetSessionOrigin(), SessionOrigin::Headless);
        EXPECT_TRUE(PlayerbotHolder::GetOwnedSession(guid));
        EXPECT_TRUE(PlayerbotAdmin::ValidateLoadedIdentity(player));
        EXPECT_FALSE(PlayerbotAdmin::GetCharacterIdentity(player).empty());
        EXPECT_TRUE(player->GetSocial());
        EXPECT_TRUE(player->GetMap());
    }
    std::array<uint32, 5> const specs{2, 0, 0, 1, 2};
    for (std::size_t index = 0; index < _characters.size(); ++index)
        ASSERT_NO_FATAL_FAILURE(
            ConfigureLevel80Bot(ObjectAccessor::FindConnectedPlayer(_characters[index]), specs[index]));
    auto group = std::make_unique<Group>();
    ASSERT_TRUE(group->Create(ObjectAccessor::FindConnectedPlayer(_characters.front())));
    _group = group->GetGUID();
    sGroupMgr->AddGroup(group.release());
    auto* nativeGroup = sGroupMgr->GetGroupByGUID(_group.GetCounter());
    ASSERT_TRUE(nativeGroup);
    for (std::size_t index = 1; index < _characters.size(); ++index)
        ASSERT_TRUE(
            nativeGroup->AddMember(ObjectAccessor::FindConnectedPlayer(_characters[index]), index == 1 ? 4 : 8));
    ASSERT_EQ(nativeGroup->GetMembersCount(), 5u);
    // No supplied strategy reset/master after group creation: the normal native Player.Update/AI path
    // must restore the healer role from the solo random-bot DPS mode on its own.
    ASSERT_TRUE(WaitUntil(
        [&]
        {
            for (std::size_t index = 0; index < _characters.size(); ++index)
            {
                auto* player = ObjectAccessor::FindConnectedPlayer(_characters[index]);
                auto* ai = sPlayerbotsMgr.GetPlayerbotAI(player);
                if (!player || player->GetGroup() != nativeGroup || !ai ||
                    ai->ContainsStrategy(STRATEGY_TYPE_TANK, BOT_STATE_COMBAT) != (index == 0) ||
                    ai->ContainsStrategy(STRATEGY_TYPE_HEAL, BOT_STATE_COMBAT) != (index == 1) ||
                    (index >= 2 && !ai->ContainsStrategy(STRATEGY_TYPE_DPS, BOT_STATE_COMBAT)))
                    return false;
            }
            return true;
        },
        std::chrono::seconds(15)));
    RecordProperty("native_bot_only_group_role_transition", 1);
    auto* healerAi = sPlayerbotsMgr.GetPlayerbotAI(ObjectAccessor::FindConnectedPlayer(_characters[1]));
    ASSERT_TRUE(healerAi);
    healerAi->ChangeStrategy("+stay", BOT_STATE_NON_COMBAT);
    ASSERT_TRUE(healerAi->HasStrategy("stay", BOT_STATE_NON_COMBAT));
    for (uint32 tick = 0; tick < 32; ++tick)
        Tick();
    EXPECT_TRUE(healerAi->HasStrategy("stay", BOT_STATE_NON_COMBAT));
    for (auto guid : _characters)
        EXPECT_EQ(sPlayerbotsMgr.GetPlayerbotAI(ObjectAccessor::FindConnectedPlayer(guid))->GetMaster(), nullptr);
    RecordProperty("native_created_and_logged_in_bots", 5);
    RecordProperty("native_trained_and_equipped_level80_bots", 5);
    RecordProperty("client_connections", 0);
    nativeGroup->Disband();
    _group.Clear();
    ASSERT_TRUE(WaitUntil(
        [&]
        {
            return healerAi->HasStrategy("holy dps", BOT_STATE_COMBAT) &&
                   !healerAi->ContainsStrategy(STRATEGY_TYPE_HEAL, BOT_STATE_COMBAT);
        },
        std::chrono::seconds(15)));
    RecordProperty("native_random_healer_returns_to_solo_defaults", 1);
    // Logout remains the real asynchronous persistence fence, before map/DB teardown.
    for (auto guid : _characters)
        PlayerbotAdmin::RequestLogout(guid);
    ASSERT_TRUE(WaitUntil(
        [&]
        {
            return std::all_of(_characters.begin(), _characters.end(),
                               [](auto guid) { return !PlayerbotHolder::GetOwnedSession(guid); });
        },
        std::chrono::seconds(60)));
}
}  // namespace
