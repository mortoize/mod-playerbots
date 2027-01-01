/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <map>
#include <set>
#include <thread>

#include "AiObjectContext.h"
#include "DBCStores.h"
#include "DatabaseEnv.h"
#include "GameGraveyard.h"
#include "GameTime.h"
#include "Group.h"
#include "GroupMgr.h"
#include "GroupRosterStore.h"
#include "InstanceSaveMgr.h"
#include "LFGMgr.h"
#include "LFGPackets.h"
#include "LFGScripts.h"
#include "LfgActions.h"
#include "MapMgr.h"
#include "MySQLPreparedStatement.h"
#include "MySQLThreading.h"
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#include "Opcodes.h"
#include "PlayerbotAI.h"
#include "PlayerbotMgr.h"
#include "PlayerbotWorldThreadProcessor.h"
#include "PveContentCatalog.h"
#include "PveLfgDemand.h"
#include "PveLfgProposal.h"
#include "PveNativeAdmission.h"
#include "PveNativeBindings.h"
#include "PveNativeLfgState.h"
#include "PveNativeRunBridge.h"
#include "PveRdfHandoff.h"
#include "PveReadinessRuntime.h"
#include "PveRunControllerFixture.h"
#include "PveRunMapRuntime.h"
#include "PveRunMapStore.h"
#include "PveRunStatements.h"
#include "RBAC.h"
#include "RandomPlayerbotMgr.h"
#include "ScriptDefines/DatabaseScript.h"
#include "ScriptDefines/GlobalScript.h"
#include "ScriptMgr.h"
#include "SocialMgr.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "Strategy.h"
#include "SupportExecutionPolicy.h"
#include "WorldSession.h"

// Parse module declarations before the native fixture imports testing::Action.
#include "PlayerbotOwnedFixture.h"

void AddPlayerbotsPveLfgObserverScript();
void AddPlayerbotsPveCastObserverScripts();
void AddPlayerbotsPveGroupObserverScript();

using namespace PlayerbotPve;

namespace
{
class DurableRdfConnection : public PlayerbotsDatabaseConnection
{
public:
    explicit DurableRdfConnection(MySQLConnectionInfo& info) : PlayerbotsDatabaseConnection(info) {}
    DurableRdfConnection(ProducerConsumerQueue<SQLOperation*>* queue, MySQLConnectionInfo& info)
        : PlayerbotsDatabaseConnection(queue, info)
    {
    }

protected:
    void DoPrepareStatements() override
    {
        m_stmts.resize(MAX_PLAYERBOTS_STATEMENTS);
        for (auto const& definition : PveStatements)
            PrepareStatement(definition.Index, definition.Sql, CONNECTION_BOTH);
    }
};

class DurableRdfPool : public PlayerbotsDatabasePool
{
protected:
    MySQLConnection* CreateConnection(MySQLConnectionInfo& info) override { return new DurableRdfConnection(info); }
    MySQLConnection* CreateAsyncConnection(ProducerConsumerQueue<SQLOperation*>* queue,
                                           MySQLConnectionInfo& info) override
    {
        return new DurableRdfConnection(queue, info);
    }
};

class DurableRdfBridge : public PveNativeRunBridge
{
public:
    DurableRdfBridge() : PveNativeRunBridge([](Player*) { return true; }, [](PveRunProposal const&) { return true; }) {}
    std::function<void(std::uint64_t)> BeforeNative;
    std::uint32_t NativeCalls = 0;
    std::optional<std::uint64_t> ApplyGroupOperation(PveRunProposal const& proposal, PveGroupOperation const& operation,
                                                     std::uint64_t group) override
    {
        ++NativeCalls;
        BeforeNative(operation.Actor);
        return PveNativeRunBridge::ApplyGroupOperation(proposal, operation, group);
    }
    PveRdfNativeResult ApplyRdfOperation(PveRunProposal const& proposal, PveRdfOperation const& operation,
                                         std::uint64_t group, PveAuthorityWitness const& run,
                                         std::uint64_t now) override
    {
        ++NativeCalls;
        BeforeNative(operation.Actor);
        if (operation.Kind == PveRdfOperationKind::JoinQueue)
            for (auto const& binding : proposal.FormationBindings)
            {
                auto admission = CheckPveNativeAdmission(binding, group);
                EXPECT_EQ(admission.State, Readiness::Ready)
                    << "map=" << binding.Map << ";members=" << admission.Members.size()
                    << ";reason=" << (admission.Members.empty() ? -1 : admission.Members.back().NativeReason);
            }
        auto result = PveNativeRunBridge::ApplyRdfOperation(proposal, operation, group, run, now);
        EXPECT_TRUE(result.Acknowledged) << "rdfOperation=" << static_cast<int>(operation.Kind);
        return result;
    }
};

// Test-only access to the native owning raw-pointer table; never erase borrowed/pre-existing storage.
class NativeLfgBindingStorage : public InstanceSaveMgr
{
public:
    static bool Contains(ObjectGuid guid) { return playerBindStorage.contains(guid); }
    static bool EraseEmpty(ObjectGuid guid)
    {
        auto found = playerBindStorage.find(guid);
        if (found == playerBindStorage.end() || !found->second ||
            std::any_of(std::begin(found->second->m), std::end(found->second->m),
                        [](auto const& binds) { return !binds.empty(); }))
            return false;
        delete found->second;
        playerBindStorage.erase(found);
        return true;
    }
};

// Limit the destination sets of specific fixture actors. Never remove an original lock.
class NativeMixedDemandLocks : public GlobalScript
{
public:
    NativeMixedDemandLocks()
        : GlobalScript("playerbots_native_mixed_demand_locks", {GLOBALHOOK_ON_INITIALIZE_LOCKED_DUNGEONS})
    {
    }

    static inline std::map<ObjectGuid, std::set<std::uint32_t>> Maps;

    void OnInitializeLockedDungeons(Player* player, uint8&, uint32& lock, lfg::LFGDungeonData const* dungeon) override
    {
        if (lock || !player || !dungeon || dungeon->type != lfg::LFG_TYPE_DUNGEON ||
            dungeon->expansion != EXPANSION_WRATH_OF_THE_LICH_KING)
            return;
        auto found = Maps.find(player->GetGUID());
        if (found != Maps.end() && !found->second.contains(dungeon->map))
            lock = lfg::LFG_LOCKSTATUS_MISSING_ITEM;
    }
};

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
        // Native talent learning also needs the loader's derived talent/spell caches.
        // This isolated suite runs before its first native fixture map is constructed.
        ASSERT_EQ(sMapStore.GetNumRows(), 0u);
        LoadDBCStores("/pve-client-data/");
        TestMap::EnsureDBC();
        ScriptRegistry<DatabaseScript>::InitEnabledHooksIfNeeded(DATABASEHOOK_END);
        sSpellMgr->LoadSpellInfoStore();
        _spellsLoaded = true;
        sGraveyard->LoadGraveyardFromDB();
        ASSERT_TRUE(sGraveyard->GetGraveyard(1364));
        ASSERT_TRUE(sGraveyard->GetGraveyard(1365));
        sSpellMgr->LoadSpellInfoCorrections();
        sSpellMgr->LoadSpellRanks();
        sSpellMgr->LoadSpellSpecificAndAuraState();
        sSpellMgr->LoadSpellInfoCustomAttributes();
        sSpellMgr->LoadSpellLearnSkills();
        sGroupMgr->InitGroupIds();
        GameTime::UpdateGameTimers();
        _ready = true;
    }

    static void TearDownTestSuite()
    {
        if (_spellsLoaded)
            sSpellMgr->UnloadSpellInfoStore();
        if (_worldOpen)
            WorldDatabase.Close();
        if (_charactersOpen)
            CharacterDatabase.Close();
        _ready = _charactersOpen = _worldOpen = _spellsLoaded = false;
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
            sObjectMgr->LoadInstanceTemplate();
            sObjectMgr->LoadAccessRequirements();
            ASSERT_TRUE(sObjectMgr->GetInstanceTemplate(574));
            sObjectMgr->LoadAreaTriggers();
            sObjectMgr->LoadAreaTriggerTeleports();
            ASSERT_TRUE(sObjectMgr->GetMapEntranceTrigger(574));
            sLFGMgr->LoadLFGDungeons();
            lfg::AddSC_LFGScripts();
            std::make_unique<NativeMixedDemandLocks>().release();
            AddPlayerbotsPveLfgObserverScript();
            AddPlayerbotsPveCastObserverScripts();
            AddPlayerbotsPveGroupObserverScript();
            _lfgLoaded = true;
        }
        // Native WorldConfig default; the generic fixture returns zero for every unspecified integer.
        auto* fixtureWorld = dynamic_cast<WorldMock*>(sWorld.get());
        ASSERT_TRUE(fixtureWorld);
        ON_CALL(*fixtureWorld, getIntConfig(CONFIG_MAX_INSTANCES_PER_HOUR)).WillByDefault(::testing::Return(5));
        ON_CALL(*fixtureWorld, getIntConfig(CONFIG_MAX_PLAYER_LEVEL)).WillByDefault(::testing::Return(80));
        ON_CALL(*fixtureWorld, getIntConfig(CONFIG_EXPANSION)).WillByDefault(::testing::Return(2));
        auto* nativeData = std::getenv("PLAYERBOTS_NATIVE_LFG_TEST_DATA");
        ASSERT_TRUE(nativeData);
        ASSERT_EQ(std::string_view(nativeData), "/pve-client-data");
        _dataPath = std::string(nativeData) + "/";
        ON_CALL(*fixtureWorld, GetDataPath()).WillByDefault(::testing::ReturnRef(_dataPath));
        _oldInstanceStrategies = sPlayerbotAIConfig.ApplyInstanceStrategies;
        _oldRestrictHealer = sPlayerbotAIConfig.RestrictHealerDPS;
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
            if (_claimed.IsValid())
                SharedPveActorClaims()->Release(_claimed);
            ClearPveRandomDemand();
            NativeMixedDemandLocks::Maps.clear();
            PveReadinessStore::Instance().Clear();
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
            if (_nativeMaps)
            {
                // Fixture teardown only: detach native instance refs before unloading its real maps.
                // Gameplay assertions below occur before this cleanup and use the actual native location.
                for (auto* player : _players)
                {
                    auto* current = player->FindMap();
                    if (current && player->IsInWorld())
                    {
                        if (player->IsInGrid())
                            current->RemovePlayerFromMap(player, false);
                        else
                            player->RemoveFromWorld();
                    }
                    if (current && current != _originMap)
                    {
                        player->ResetMap();
                        player->SetMap(_originMap);
                    }
                    player->SetSocialForTest(nullptr);
                    sSocialMgr->RemovePlayerSocial(player->GetGUID());
                }
                sMapMgr->UnloadAll();
            }
            else
                for (auto* player : _players)
                    player->SetSocialForTest(nullptr);
            // Map refs must be gone before the last native unbind may release its instance save.
            // These are fixture-created actors/containers only, never a global manager reset.
            for (auto guid : _ownedBindingStorage)
            {
                for (std::uint8_t difficulty = 0; difficulty < MAX_DIFFICULTY; ++difficulty)
                {
                    auto bindings =
                        sInstanceSaveMgr->PlayerGetBoundInstances(guid, static_cast<Difficulty>(difficulty));
                    for (auto const& entry : bindings)
                        sInstanceSaveMgr->PlayerUnbindInstance(guid, entry.first, static_cast<Difficulty>(difficulty),
                                                               true);
                }
                EXPECT_TRUE(NativeLfgBindingStorage::EraseEmpty(guid));
            }
            _ownedBindingStorage.clear();
            sPlayerbotAIConfig.ApplyInstanceStrategies = _oldInstanceStrategies;
            sPlayerbotAIConfig.RestrictHealerDPS = _oldRestrictHealer;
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

    void AddActor(std::uint8_t role, bool human = false, std::uint8_t level = 80)
    {
        static std::uint32_t nextActor = 970000;
        auto* player = CreateTestPlayer(++nextActor, "NativeLfg" + std::to_string(_players.size()));
        if (!_originMap)
            _originMap = player->FindMap();
        // Match the native login initialization before RDF can unbind or create an instance save.
        if (!NativeLfgBindingStorage::Contains(player->GetGUID()))
            _ownedBindingStorage.push_back(player->GetGUID());
        sInstanceSaveMgr->PlayerCreateBoundInstancesMaps(player->GetGUID());
        player->GetSession()->SetSessionOrigin(human ? SessionOrigin::HumanClient : SessionOrigin::Headless);
        player->SetByteValue(UNIT_FIELD_BYTES_0, 0, RACE_HUMAN);
        player->SetByteValue(UNIT_FIELD_BYTES_0, 1,
                             role == lfg::PLAYER_ROLE_TANK     ? CLASS_WARRIOR
                             : role == lfg::PLAYER_ROLE_HEALER ? CLASS_PRIEST
                                                               : CLASS_MAGE);
        player->SetFactionForRace(RACE_HUMAN);
        ASSERT_GE(level, 10u);
        player->SetLevel(level);
        player->SetSpecsCount(1);
        player->SetActiveSpec(0);
        player->InitTalentForLevel();
        auto const talentPoints = static_cast<std::uint32_t>(level - 9);
        ASSERT_EQ(player->GetFreeTalentPoints(), talentPoints);
        // Minimal native role-build input for this protocol fixture, not a complete combat build.
        uint32 const tab = role == lfg::PLAYER_ROLE_HEALER ? 0 : 2;
        TalentEntry const* selected = nullptr;
        for (auto const* talent : sTalentStore)
            if (auto const* tree = sTalentTabStore.LookupEntry(talent->TalentTab))
                if ((tree->ClassMask & player->getClassMask()) && tree->tabpage == tab && !talent->Row &&
                    !talent->DependsOn && talent->RankID[0])
                {
                    selected = talent;
                    break;
                }
        ASSERT_TRUE(selected);
        player->LearnTalent(selected->TalentID, 0);
        ASSERT_TRUE(player->HasTalent(selected->RankID[0], player->GetActiveSpec()));
        ASSERT_EQ(player->GetFreeTalentPoints(), talentPoints - 1);
        if (role != lfg::PLAYER_ROLE_TANK)
        {
            // Explicit normal login resource input for this bare native actor fixture.
            player->SetMaxPower(POWER_MANA, 1000);
            player->SetPower(POWER_MANA, 1000);
        }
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
        if (_nativeMaps)
        {
            // Supply normal login social state and attach to the native grid before a real map transfer.
            auto const* race = sChrRacesStore.LookupEntry(RACE_HUMAN);
            ASSERT_TRUE(race);
            ASSERT_TRUE(sCreatureDisplayInfoStore.LookupEntry(race->model_m));
            player->SetDisplayId(race->model_m);
            player->SetNativeDisplayId(race->model_m);
            player->SetObjectScale(1.0f);
            player->SetSocialForTest(sSocialMgr->LoadFromDB(nullptr, player->GetGUID()));
            player->RemoveFromWorld();
            ASSERT_TRUE(_originMap->AddPlayerToMap(player));
            ASSERT_TRUE(player->IsInGrid());
            SupportExecutionPolicy::Refresh(*ai);
        }
        else
        {
            // Bare test sessions have no native login. Keep their social records local to this fixture.
            auto& social = _fixtureSocial[player->GetGUID()];
            social.SetPlayerGUID(player->GetGUID());
            player->SetSocialForTest(&social);
        }
    }

    void PrepareParty(Difficulty difficulty, bool healer = true, bool legacyJoin = true, std::uint8_t level = 80)
    {
        _category = Category(difficulty);
        ASSERT_NE(_category, 0u);
        sRandomPlayerbotMgr.LfgDungeons[TEAM_ALLIANCE] = {_category};
        ASSERT_NO_FATAL_FAILURE(AddActor(lfg::PLAYER_ROLE_TANK, false, level));
        ASSERT_NO_FATAL_FAILURE(AddActor(healer ? lfg::PLAYER_ROLE_HEALER : lfg::PLAYER_ROLE_DAMAGE, false, level));
        for (std::size_t index = 0; index < 3; ++index)
            ASSERT_NO_FATAL_FAILURE(AddActor(lfg::PLAYER_ROLE_DAMAGE, false, level));
        _players.front()->SetDungeonDifficulty(difficulty);
        _group = new Group();
        ASSERT_TRUE(_group->Create(_players.front()));
        sGroupMgr->AddGroup(_group);
        for (std::size_t index = 1; index < _players.size(); ++index)
            ASSERT_TRUE(_group->AddMember(_players[index]));
        ASSERT_EQ(_group->GetMembersCount(), 5u);
        if (!legacyJoin)
            return;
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

    PveRunProposal OwnedProtocolProposal(Difficulty difficulty)
    {
        auto proposal = Testing::Proposal();
        proposal.Reservation.Run.Map = 0;
        proposal.Reservation.Run.Difficulty = difficulty;
        proposal.ProfileId = _category;
        proposal.LeaderGuid = _players.front()->GetGUID().GetRawValue();
        auto category = CapturePveRandomCategory(_category);
        EXPECT_TRUE(category);
        if (!category)
            return {};
        auto uk = std::find_if(category->Slots.begin(), category->Slots.end(),
                               [](auto const& slot) { return slot.MapId == 574; });
        EXPECT_NE(uk, category->Slots.end());
        if (uk == category->Slots.end())
            return {};
        proposal.Random = PveRdfPlan{
            {_category,
             static_cast<std::uint8_t>(difficulty),
             {{uk->DungeonId, 574, uk->ProfileVersion, static_cast<std::uint8_t>(difficulty), Readiness::Ready}}},
            {{574, uk->ProfileVersion, static_cast<std::uint8_t>(difficulty), Readiness::Ready}}};
        proposal.Reservation.Participants.clear();
        proposal.Actors.clear();
        proposal.Roles.clear();
        proposal.Composition.Assignments.clear();
        std::vector<std::uint64_t> guids;
        auto now = MonotonicNow();
        for (std::size_t index = 0; index < _players.size(); ++index)
        {
            auto* player = _players[index];
            player->SetDungeonDifficulty(difficulty);
            auto actor = CapturePveActor(player, _ais[index].get());
            auto& store = PveReadinessStore::Instance();
            store.Request(actor, {_category, 1, {}, {}}, now);
            auto ticket = store.Begin(actor, now);
            EXPECT_TRUE(ticket);
            if (!ticket)
                return {};
            auto sample = CapturePveReadiness(*player, _ais[index].get(), *ticket);
            // The one native talent point survives normal map-side resampling. Content policy
            // is still injected to isolate the queue protocol; no full build/gear readiness proof.
            EXPECT_EQ(sample.ActiveTalentPoints, 1u);
            EXPECT_EQ(sample.CandidateRole, index == 0 ? Role::Tank : index == 1 ? Role::Healer : Role::Damage);
            EXPECT_TRUE(store.Publish(sample, now));
            PveLeaseParticipant member;
            member.Guid = actor.Guid;
            member.SessionEpoch = actor.SessionEpoch;
            member.AiEpoch = actor.AiEpoch;
            member.ControlEpoch = sample.AiControlEpoch;
            member.Role = index == 0 ? PveMemberRole::Tank : index == 1 ? PveMemberRole::Healer : PveMemberRole::Damage;
            if (_group)
                _group->SetLfgRoles(player->GetGUID(), index == 0   ? lfg::PLAYER_ROLE_TANK
                                                       : index == 1 ? lfg::PLAYER_ROLE_HEALER
                                                                    : lfg::PLAYER_ROLE_DAMAGE);
            auto role = index == 0 ? Role::Tank : index == 1 ? Role::Healer : Role::Damage;
            auto slot = static_cast<std::uint16_t>(index + 1);
            proposal.Roles.push_back({slot, role, {}, 0});
            proposal.Composition.Assignments.push_back({slot, actor.Guid, 0, role, false});
            proposal.Reservation.Participants.push_back(member);
            proposal.Actors.push_back(std::move(sample));
            guids.push_back(actor.Guid);
        }
        auto binding = CapturePveNativeBindings(574, difficulty, proposal.LeaderGuid, guids);
        EXPECT_TRUE(binding);
        if (binding)
            proposal.FormationBindings = {*binding};
        proposal.Reservation.Event.Detail = PveNativeBindingFingerprint(proposal.FormationBindings).value_or("");
        return proposal;
    }

    PveRunProposal CompleteNativeRdfPlan()
    {
        auto proposal = OwnedProtocolProposal(DUNGEON_DIFFICULTY_NORMAL);
        auto category = CapturePveRandomCategory(_category);
        EXPECT_TRUE(category);
        if (!category)
            return {};
        proposal.Random->Category = *category;
        proposal.Random->Coverage.clear();
        proposal.FormationBindings.clear();
        std::vector<std::uint64_t> members;
        for (auto const& member : proposal.Reservation.Participants)
            members.push_back(member.Guid);
        std::set<std::uint32_t> maps;
        for (auto& slot : proposal.Random->Category.Slots)
        {
            EXPECT_NE(slot.ProfileVersion, 0u);
            if (!slot.ProfileVersion)
                return {};
            slot.Content = Readiness::Ready;  // Supplied content policy; production profiles stay Declared.
            if (maps.insert(slot.MapId).second)
            {
                proposal.Random->Coverage.push_back(
                    {slot.MapId, slot.ProfileVersion, slot.Difficulty, Readiness::Ready});
                auto binding = CapturePveNativeBindings(slot.MapId, slot.Difficulty, proposal.LeaderGuid, members);
                EXPECT_TRUE(binding);
                if (!binding)
                    return {};
                proposal.FormationBindings.push_back(*binding);
            }
        }
        proposal.Reservation.Event.Detail = PveNativeBindingFingerprint(proposal.FormationBindings).value();
        return proposal;
    }

    void Claim(PveRunProposal const& proposal)
    {
        std::vector<std::uint64_t> actors;
        for (auto const& member : proposal.Reservation.Participants)
            actors.push_back(member.Guid);
        ASSERT_TRUE(SharedPveActorClaims()->Acquire(proposal.Reservation.Run.Control, actors));
        _claimed = proposal.Reservation.Run.Control;
    }

    std::string _dataPath;
    bool _nativeMaps = false;
    bool _oldInstanceStrategies = false;
    bool _oldRestrictHealer = false;
    Map* _originMap = nullptr;  // Borrowed fixture-owned map, used only while this fixture lives.
    PveControlFence _claimed;
    PveAuthoritySource _authority;
    PveNativeRunBridge _bridge{[](Player*) { return true; }, [](PveRunProposal const&) { return true; }};

    static inline bool _ready = false, _charactersOpen = false, _worldOpen = false, _lfgLoaded = false,
                       _spellsLoaded = false;
    bool _configured = false, _oldEnabled = false, _oldSupport = false, _oldJoin = false, _oldProcessor = false;
    std::uint32_t _oldOptions = 0, _category = 0;
    std::vector<std::uint32_t> _oldDemand;
    std::vector<ObjectGuid> _ownedBindingStorage;
    std::map<ObjectGuid, PlayerSocial> _fixtureSocial;
    std::vector<TestPlayer*> _players;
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
    ASSERT_NO_FATAL_FAILURE(AddActor(lfg::PLAYER_ROLE_HEALER, true));
    EXPECT_FALSE(LfgJoinAction(_ais.back().get()).Execute(Event()));
    WorldPackets::LFG::LFGJoin packet{WorldPacket(CMSG_LFG_JOIN)};
    packet.Roles = lfg::PLAYER_ROLE_HEALER;
    packet.Slots.push_back(_category);
    _players.back()->GetSession()->HandleLfgJoinOpcode(packet);  // Explicit fixture human input.
    EXPECT_EQ(sLFGMgr->GetState(_players.back()->GetGUID()), lfg::LFG_STATE_QUEUED);
    EXPECT_EQ(sLFGMgr->GetRoles(_players.back()->GetGUID()), lfg::PLAYER_ROLE_HEALER);
    ObservePveRandomDemand(*_players.back(), _category);
    auto* human = _players.back();
    auto* bot = _players.front();
    ASSERT_TRUE(CanFillPveRandomDemand(*bot, _category, lfg::PLAYER_ROLE_DAMAGE));
    EXPECT_FALSE(CanFillPveRandomDemand(*bot, _category, lfg::PLAYER_ROLE_HEALER));
    auto* social = human->GetSocial();
    ASSERT_TRUE(social && bot->GetSocial());
    human->SetSocialForTest(nullptr);
    EXPECT_FALSE(CanFillPveRandomDemand(*bot, _category, lfg::PLAYER_ROLE_DAMAGE));
    human->SetSocialForTest(bot->GetSocial());
    EXPECT_FALSE(CanFillPveRandomDemand(*bot, _category, lfg::PLAYER_ROLE_DAMAGE));
    human->SetSocialForTest(social);
    ASSERT_TRUE(LfgJoinAction(_ais.front().get()).Execute(Event()));
    social->SetSocialEntryForTest(bot->GetGUID(), SOCIAL_FLAG_IGNORED, "");
    ASSERT_TRUE(lfg::LFGMgr::HasIgnore(human->GetGUID(), bot->GetGUID()));
    PlayerbotWorldThreadProcessor::instance().Update(50);
    ASSERT_EQ(sLFGMgr->GetState(bot->GetGUID()), lfg::LFG_STATE_NONE);
    EXPECT_EQ(sLFGMgr->GetState(human->GetGUID()), lfg::LFG_STATE_QUEUED);
    ASSERT_FALSE(CanFillPveRandomDemand(*bot, _category, lfg::PLAYER_ROLE_DAMAGE));

    // The first human still ignores this bot. A second human can independently supply compatible demand.
    ASSERT_NO_FATAL_FAILURE(AddActor(lfg::PLAYER_ROLE_HEALER, true));
    auto* other = _players.back();
    WorldPackets::LFG::LFGJoin alternate{WorldPacket(CMSG_LFG_JOIN)};
    alternate.Roles = lfg::PLAYER_ROLE_HEALER;
    alternate.Slots.push_back(_category);
    other->GetSession()->HandleLfgJoinOpcode(alternate);
    ASSERT_EQ(sLFGMgr->GetState(other->GetGUID()), lfg::LFG_STATE_QUEUED);
    ObservePveRandomDemand(*other, _category);
    ASSERT_TRUE(CanFillPveRandomDemand(*bot, _category, lfg::PLAYER_ROLE_DAMAGE));
    ASSERT_TRUE(LfgJoinAction(_ais.front().get()).Execute(Event()));
    PlayerbotWorldThreadProcessor::instance().Update(50);
    EXPECT_EQ(sLFGMgr->GetState(_players.front()->GetGUID()), lfg::LFG_STATE_QUEUED);
    EXPECT_EQ(sLFGMgr->GetRoles(_players.front()->GetGUID()), lfg::PLAYER_ROLE_DAMAGE);
    EXPECT_EQ(sLFGMgr->GetSelectedDungeons(_players.front()->GetGUID()), lfg::LfgDungeonSet({_category}));
    EXPECT_FALSE(bot->GetGroup());
    EXPECT_FALSE(other->GetGroup());
    EXPECT_FALSE(human->GetGroup());
    EXPECT_EQ(sLFGMgr->GetState(human->GetGUID()), lfg::LFG_STATE_QUEUED);
    EXPECT_TRUE(lfg::LFGMgr::HasIgnore(human->GetGUID(), bot->GetGUID()));
    RecordProperty("native_random_ignore_late_and_alternate", 1);
}

TEST_F(PveNativeLfgDatabaseTest, DepartedHumanDoesNotLeaveAStaleRandomSlotForASoloBot)
{
    _category = Category(DUNGEON_DIFFICULTY_NORMAL);
    ASSERT_NE(_category, 0u);
    sRandomPlayerbotMgr.LfgDungeons[TEAM_ALLIANCE] = {_category};
    ASSERT_NO_FATAL_FAILURE(AddActor(lfg::PLAYER_ROLE_DAMAGE));
    ASSERT_NO_FATAL_FAILURE(AddActor(lfg::PLAYER_ROLE_HEALER, true));
    auto* human = _players.back();
    auto* bot = _players.front();
    WorldPackets::LFG::LFGJoin packet{WorldPacket(CMSG_LFG_JOIN)};
    packet.Roles = lfg::PLAYER_ROLE_HEALER;
    packet.Slots.push_back(_category);
    human->GetSession()->HandleLfgJoinOpcode(packet);
    ASSERT_EQ(sLFGMgr->GetState(human->GetGUID()), lfg::LFG_STATE_QUEUED);
    ObservePveRandomDemand(*human, _category);
    ASSERT_TRUE(CanFillPveRandomDemand(*bot, _category, lfg::PLAYER_ROLE_DAMAGE));
    ASSERT_TRUE(LfgJoinAction(_ais.front().get()).Execute(Event()));
    sLFGMgr->LeaveLfg(human->GetGUID());
    EXPECT_FALSE(CanFillPveRandomDemand(*bot, _category, lfg::PLAYER_ROLE_DAMAGE));
    PlayerbotWorldThreadProcessor::instance().Update(50);
    EXPECT_EQ(sLFGMgr->GetState(bot->GetGUID()), lfg::LFG_STATE_NONE);
    EXPECT_EQ(sLFGMgr->GetState(human->GetGUID()), lfg::LFG_STATE_NONE);

    // Supply a new native heroic request. The bare applicant has no gear.
    _category = Category(DUNGEON_DIFFICULTY_HEROIC);
    ASSERT_NE(_category, 0u);
    sRandomPlayerbotMgr.LfgDungeons[TEAM_ALLIANCE] = {_category};
    WorldPackets::LFG::LFGJoin heroic{WorldPacket(CMSG_LFG_JOIN)};
    heroic.Roles = lfg::PLAYER_ROLE_HEALER;
    heroic.Slots.push_back(_category);
    human->GetSession()->HandleLfgJoinOpcode(heroic);
    ASSERT_EQ(sLFGMgr->GetState(human->GetGUID()), lfg::LFG_STATE_QUEUED);
    ObservePveRandomDemand(*human, _category);
    ASSERT_TRUE(LfgJoinAction(_ais.front().get()).Execute(Event()));
    PlayerbotWorldThreadProcessor::instance().Update(50);
    EXPECT_FALSE(CanFillPveRandomDemand(*bot, _category, lfg::PLAYER_ROLE_DAMAGE));
    EXPECT_EQ(sLFGMgr->GetState(bot->GetGUID()), lfg::LFG_STATE_NONE);
    EXPECT_EQ(sLFGMgr->GetState(human->GetGUID()), lfg::LFG_STATE_QUEUED);
    auto const* uk = sLFGMgr->GetLFGDungeon(242);
    ASSERT_TRUE(uk);
    auto const& locks = sLFGMgr->GetLockedDungeons(bot->GetGUID());
    auto lock = locks.find(uk->Entry());
    ASSERT_NE(lock, locks.end());
    EXPECT_EQ(lock->second, lfg::LFG_LOCKSTATUS_TOO_LOW_GEAR_SCORE);
    RecordProperty("native_random_heroic_applicant_gear_blocked", 1);
}

TEST_F(PveNativeLfgDatabaseTest, NativePassiveTalentLearningRevokesAnAlreadyQueuedAutomaticRole)
{
    _category = Category(DUNGEON_DIFFICULTY_NORMAL);
    ASSERT_NE(_category, 0u);
    sRandomPlayerbotMgr.LfgDungeons[TEAM_ALLIANCE] = {_category};
    ASSERT_NO_FATAL_FAILURE(AddActor(lfg::PLAYER_ROLE_HEALER));
    auto* player = _players.front();
    ASSERT_EQ(player->GetTalentMap().size(), 1u);
    auto const* talent = sTalentStore.LookupEntry(player->GetTalentMap().begin()->second->talentID);
    ASSERT_TRUE(talent && talent->RankID[1]);
    auto const* info = sSpellMgr->GetSpellInfo(talent->RankID[1]);
    ASSERT_TRUE(info && info->HasAttribute(SPELL_ATTR0_PASSIVE));
    ASSERT_FALSE(info->HasEffect(SPELL_EFFECT_LEARN_SPELL));
    auto authority = _ais.front()->GetSupportState().CapturePveAuthority();
    ASSERT_TRUE(authority && authority->load());
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    auto spells = player->GetSpellMap().size();
    ASSERT_TRUE(LfgJoinAction(_ais.front().get()).Execute(Event()));
    ASSERT_EQ(processor.GetQueueSize(), 1u);
    player->LearnTalent(talent->TalentID, 1);
    ASSERT_TRUE(player->HasTalent(talent->RankID[1], player->GetActiveSpec()));
    EXPECT_EQ(player->GetSpellMap().size(), spells);
    EXPECT_FALSE(authority->load());
    processor.Update(50);
    EXPECT_EQ(sLFGMgr->GetState(player->GetGUID()), lfg::LFG_STATE_NONE);
    EXPECT_EQ(processor.GetStatistics().totalOperationsSkipped, before.totalOperationsSkipped + 1);
    EXPECT_EQ(processor.GetStatistics().totalOperationsProcessed, before.totalOperationsProcessed);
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
    // Each pair shares one map. The original two members can only enter Azjol-Nerub together.
    NativeMixedDemandLocks::Maps[_players.front()->GetGUID()] = {574, 601};
    NativeMixedDemandLocks::Maps[_players.back()->GetGUID()] = {576, 601};
    for (auto* member : _players)
        sLFGMgr->InitializeLockedDungeons(member, _group);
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

    // A human-led queued pair already includes a healer. Only a compatible
    // solo bot should reach the handler, without touching the leader's group.
    auto* human = _players.front();
    ObservePveRandomDemand(*human, _category);
    ASSERT_NO_FATAL_FAILURE(AddActor(lfg::PLAYER_ROLE_HEALER));
    auto* duplicate = _players.back();
    EXPECT_FALSE(CanFillPveRandomDemand(*duplicate, _category, lfg::PLAYER_ROLE_HEALER));
    ASSERT_TRUE(LfgJoinAction(_ais.back().get()).Execute(Event()));
    PlayerbotWorldThreadProcessor::instance().Update(50);
    EXPECT_EQ(sLFGMgr->GetState(duplicate->GetGUID()), lfg::LFG_STATE_NONE);
    ASSERT_NO_FATAL_FAILURE(AddActor(lfg::PLAYER_ROLE_TANK));
    auto* tank = _players.back();
    auto* healer = _players[1];
    ASSERT_TRUE(CanFillPveRandomDemand(*tank, _category, lfg::PLAYER_ROLE_TANK));
    ASSERT_TRUE(tank->GetSocial() && healer->GetSocial());
    tank->GetSocial()->SetSocialEntryForTest(healer->GetGUID(), SOCIAL_FLAG_IGNORED, "");
    ASSERT_TRUE(lfg::LFGMgr::HasIgnore(healer->GetGUID(), tank->GetGUID()));
    EXPECT_FALSE(CanFillPveRandomDemand(*tank, _category, lfg::PLAYER_ROLE_TANK));
    ASSERT_TRUE(LfgJoinAction(_ais.back().get()).Execute(Event()));
    PlayerbotWorldThreadProcessor::instance().Update(50);
    EXPECT_EQ(sLFGMgr->GetState(tank->GetGUID()), lfg::LFG_STATE_NONE);
    EXPECT_EQ(sLFGMgr->GetState(_group->GetGUID()), lfg::LFG_STATE_QUEUED);
    tank->GetSocial()->SetSocialEntryForTest(healer->GetGUID(), 0, "");
    healer->GetSocial()->SetSocialEntryForTest(tank->GetGUID(), SOCIAL_FLAG_IGNORED, "");
    EXPECT_FALSE(CanFillPveRandomDemand(*tank, _category, lfg::PLAYER_ROLE_TANK));
    healer->GetSocial()->SetSocialEntryForTest(tank->GetGUID(), 0, "");
    ASSERT_TRUE(CanFillPveRandomDemand(*tank, _category, lfg::PLAYER_ROLE_TANK));
    RecordProperty("native_random_nonleader_ignore_both_directions", 1);
    auto const leaderLocks = sLFGMgr->GetLockedDungeons(human->GetGUID());
    auto const healerLocks = sLFGMgr->GetLockedDungeons(healer->GetGUID());
    ASSERT_TRUE(LfgJoinAction(_ais.back().get()).Execute(Event()));
    NativeMixedDemandLocks::Maps[tank->GetGUID()] = {574, 576};
    PlayerbotWorldThreadProcessor::instance().Update(50);
    ASSERT_EQ(sLFGMgr->GetState(tank->GetGUID()), lfg::LFG_STATE_NONE);
    ASSERT_EQ(sLFGMgr->GetState(_group->GetGUID()), lfg::LFG_STATE_QUEUED);
    ASSERT_FALSE(CanFillPveRandomDemand(*tank, _category, lfg::PLAYER_ROLE_TANK));
    auto const& tankLocks = sLFGMgr->GetLockedDungeons(tank->GetGUID());
    auto const* uk = sLFGMgr->GetLFGDungeon(202);
    auto const* nexus = sLFGMgr->GetLFGDungeon(225);
    auto const* azjol = sLFGMgr->GetLFGDungeon(204);
    ASSERT_TRUE(uk && nexus && azjol);
    EXPECT_FALSE(tankLocks.contains(uk->Entry()) || leaderLocks.contains(uk->Entry()));
    EXPECT_FALSE(tankLocks.contains(nexus->Entry()) || healerLocks.contains(nexus->Entry()));
    EXPECT_FALSE(leaderLocks.contains(azjol->Entry()) || healerLocks.contains(azjol->Entry()));
    EXPECT_TRUE(tankLocks.contains(azjol->Entry()));
    EXPECT_TRUE(leaderLocks.contains(nexus->Entry()));
    EXPECT_TRUE(healerLocks.contains(uk->Entry()));
    NativeMixedDemandLocks::Maps.erase(tank->GetGUID());
    ASSERT_TRUE(LfgJoinAction(_ais.back().get()).Execute(Event()));
    PlayerbotWorldThreadProcessor::instance().Update(50);
    EXPECT_EQ(sLFGMgr->GetState(tank->GetGUID()), lfg::LFG_STATE_QUEUED);
    EXPECT_EQ(sLFGMgr->GetRoles(tank->GetGUID()), lfg::PLAYER_ROLE_TANK);
    EXPECT_FALSE(sLFGMgr->GetLockedDungeons(tank->GetGUID()).contains(azjol->Entry()));
    EXPECT_EQ(sLFGMgr->GetSelectedDungeons(tank->GetGUID()), lfg::LfgDungeonSet({_category}));
    EXPECT_EQ(sLFGMgr->GetLockedDungeons(human->GetGUID()), leaderLocks);
    EXPECT_EQ(sLFGMgr->GetLockedDungeons(healer->GetGUID()), healerLocks);
    RecordProperty("native_random_pairwise_without_common_map_blocked", 1);
    EXPECT_EQ(_group->GetMembersCount(), 2u);
    EXPECT_EQ(_group->GetLeaderGUID(), human->GetGUID());
    EXPECT_EQ(sLFGMgr->GetRoles(human->GetGUID()), lfg::PLAYER_ROLE_DAMAGE);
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

TEST_F(PveNativeLfgDatabaseTest, AnOwnedNormalQueueUsesNativeRoleSourcesAndExcludesLegacyAutomaticActions)
{
    ASSERT_NO_FATAL_FAILURE(PrepareParty(DUNGEON_DIFFICULTY_NORMAL, true, false));
    auto proposal = OwnedProtocolProposal(DUNGEON_DIFFICULTY_NORMAL);
    auto group = _group->GetGUID().GetRawValue();
    auto join = _bridge.PlanRdfOperation(proposal, group, false, false, MonotonicNow());
    ASSERT_TRUE(join);
    join->Id = Testing::Id(150);
    EXPECT_FALSE(_bridge.ApplyRdfOperation(proposal, *join, group, _authority.Capture(), MonotonicNow()).Acknowledged);
    EXPECT_EQ(sLFGMgr->GetState(_group->GetGUID()), lfg::LFG_STATE_NONE);
    ASSERT_NO_FATAL_FAILURE(Claim(proposal));
    auto permit = _bridge.ValidateRdf(proposal, group, _authority.Capture(), MonotonicNow(), false);
    ASSERT_TRUE(permit && permit->IsValid());
    auto admission = CheckPveNativeAdmission(proposal.FormationBindings.front(), group);
    ASSERT_EQ(admission.State, Readiness::Ready);
    // Delay the first dispatch beyond the original readiness snapshot. A different
    // role-check generation or evidence of an earlier queue must not be re-used.
    std::this_thread::sleep_for(std::chrono::milliseconds(PveReadinessStore::MaximumAge + 20));
    for (auto* player : _players)
        PublishRequestedPveReadiness(player);
    ASSERT_GT(MonotonicNow() - join->PlannedAt, PveReadinessStore::MaximumAge);
    auto replaced = *join;
    ++replaced.PreviousRoleNonce;
    EXPECT_FALSE(_bridge.ApplyRdfOperation(proposal, replaced, group, _authority.Capture(), MonotonicNow()).Acknowledged);
    replaced = *join;
    replaced.QueuePreviouslyObserved = true;
    EXPECT_FALSE(_bridge.ApplyRdfOperation(proposal, replaced, group, _authority.Capture(), MonotonicNow()).Acknowledged);
    ASSERT_EQ(sLFGMgr->GetState(_group->GetGUID()), lfg::LFG_STATE_NONE);
    auto result = _bridge.ApplyRdfOperation(proposal, *join, group, _authority.Capture(), MonotonicNow());
    ASSERT_TRUE(result.Acknowledged);
    EXPECT_FALSE(_bridge.ApplyRdfOperation(proposal, *join, group, _authority.Capture(), MonotonicNow()).Acknowledged);
    EXPECT_FALSE(result.QueueObserved);
    EXPECT_FALSE(LfgJoinAction(_ais.front().get()).Execute(Event()));
    bool queued = false;
    for (std::uint8_t index = 0; index < 4; ++index)
    {
        auto role = _bridge.PlanRdfOperation(proposal, group, true, queued, MonotonicNow());
        ASSERT_TRUE(role);
        ASSERT_EQ(role->Kind, PveRdfOperationKind::AnswerRole);
        ASSERT_TRUE(role->RoleSource);
        role->Id = Testing::Id(151 + index);
        result = _bridge.ApplyRdfOperation(proposal, *role, group, _authority.Capture(), MonotonicNow());
        ASSERT_TRUE(result.Acknowledged);
        queued = queued || result.QueueObserved;
        EXPECT_EQ(queued, index == 3);
        EXPECT_FALSE(
            _bridge.ApplyRdfOperation(proposal, *role, group, _authority.Capture(), MonotonicNow()).Acknowledged);
    }
    auto frameAt = MonotonicNow();
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    auto confirm = _bridge.PlanRdfOperation(proposal, group, true, queued, frameAt);
    ASSERT_TRUE(confirm);
    EXPECT_EQ(confirm->PlannedAt, frameAt);
    ASSERT_EQ(confirm->Kind, PveRdfOperationKind::ConfirmQueue);
    confirm->Id = Testing::Id(155);
    result = _bridge.ApplyRdfOperation(proposal, *confirm, group, _authority.Capture(), MonotonicNow());
    EXPECT_TRUE(result.Acknowledged);
    EXPECT_TRUE(result.QueueObserved);
    EXPECT_FALSE(_group->isLFGGroup());
    for (auto* player : _players)
    {
        EXPECT_EQ(sLFGMgr->GetState(player->GetGUID()), lfg::LFG_STATE_QUEUED);
        EXPECT_EQ(player->GetHealth(), 1000u);
    }
}

TEST_F(PveNativeLfgDatabaseTest, NativeHeroicAccessRejectsAnOwnedPartyWhoseActualEquipmentIsInsufficient)
{
    ASSERT_NO_FATAL_FAILURE(PrepareParty(DUNGEON_DIFFICULTY_HEROIC, true, false));
    auto proposal = OwnedProtocolProposal(DUNGEON_DIFFICULTY_HEROIC);
    ASSERT_NO_FATAL_FAILURE(Claim(proposal));
    auto group = _group->GetGUID().GetRawValue();
    auto join = _bridge.PlanRdfOperation(proposal, group, false, false, MonotonicNow());
    ASSERT_TRUE(join);
    join->Id = Testing::Id(150);
    auto permit = _bridge.ValidateRdf(proposal, group, _authority.Capture(), MonotonicNow(), false);
    ASSERT_TRUE(permit && permit->IsValid());
    auto admission = CheckPveNativeAdmission(proposal.FormationBindings.front(), group);
    // Native portal item-level checks default off; RDF's own fresh lock calculation still enforces them.
    ASSERT_EQ(admission.State, Readiness::Ready);
    EXPECT_EQ(_players.front()->GetAverageItemLevelForDF(), 0.0f);
    EXPECT_TRUE(sLFGMgr->GetLockedDungeons(_players.front()->GetGUID()).empty());
    EXPECT_FALSE(_bridge.ApplyRdfOperation(proposal, *join, group, _authority.Capture(), MonotonicNow()).Acknowledged);
    bool actualGearLock = false;
    for (auto const* entry : sLFGDungeonStore)
    {
        auto const* native = sLFGMgr->GetLFGDungeon(entry->ID);
        if (!native || native->map != 574 || native->difficulty != DUNGEON_DIFFICULTY_HEROIC)
            continue;
        auto const& locks = sLFGMgr->GetLockedDungeons(_players.front()->GetGUID());
        auto found = locks.find(native->Entry());
        ASSERT_NE(found, locks.end());
        EXPECT_EQ(found->second, lfg::LFG_LOCKSTATUS_TOO_LOW_GEAR_SCORE);
        actualGearLock = true;
    }
    EXPECT_TRUE(actualGearLock);
    EXPECT_EQ(sLFGMgr->GetState(_group->GetGUID()), lfg::LFG_STATE_NONE);
    for (auto* player : _players)
        EXPECT_EQ(sLFGMgr->GetState(player->GetGUID()), lfg::LFG_STATE_NONE);
}

TEST_F(PveNativeLfgDatabaseTest, AnOwnedRoleIntentCannotAnswerAReplacementNativeCheckInTheSameGroup)
{
    ASSERT_NO_FATAL_FAILURE(PrepareParty(DUNGEON_DIFFICULTY_NORMAL));
    auto proposal = OwnedProtocolProposal(DUNGEON_DIFFICULTY_NORMAL);
    ASSERT_NO_FATAL_FAILURE(Claim(proposal));
    auto group = _group->GetGUID().GetRawValue();
    auto role = _bridge.PlanRdfOperation(proposal, group, true, false, MonotonicNow());
    ASSERT_TRUE(role);
    ASSERT_EQ(role->Kind, PveRdfOperationKind::AnswerRole);
    role->Id = Testing::Id(150);
    sLFGMgr->LeaveLfg(_group->GetGUID());
    WorldPackets::LFG::LFGJoin replacement{WorldPacket(CMSG_LFG_JOIN)};
    replacement.Roles = lfg::PLAYER_ROLE_TANK;
    replacement.Slots.push_back(_category);
    _players.front()->GetSession()->HandleLfgJoinOpcode(replacement);
    EXPECT_EQ(sLFGMgr->GetState(_group->GetGUID()), lfg::LFG_STATE_ROLECHECK);
    EXPECT_FALSE(_bridge.ApplyRdfOperation(proposal, *role, group, _authority.Capture(), MonotonicNow()).Acknowledged);
    auto fresh = _bridge.PlanRdfOperation(proposal, group, true, false, MonotonicNow());
    ASSERT_TRUE(fresh);
    ASSERT_TRUE(fresh->RoleSource);
    EXPECT_NE(fresh->RoleSource->Nonce, role->RoleSource->Nonce);
    EXPECT_FALSE(fresh->RoleSource->Ready);
}

TEST_F(PveNativeLfgDatabaseTest, ActualNativeRandomMatchPublishesOneCommonPremadeProposalBeforeHandoff)
{
    ASSERT_NO_FATAL_FAILURE(CheckPremade(DUNGEON_DIFFICULTY_NORMAL));
    // The pinned native manager splits matchmaking and world-owned proposal publication into tasks1/2.
    sLFGMgr->Update(0, 1);
    sLFGMgr->Update(0, 2);
    std::uint32_t common = 0;
    std::map<std::uint32_t, std::size_t> roles;
    for (std::size_t index = 0; index < _players.size(); ++index)
    {
        auto actor = CapturePveActor(_players[index], _ais[index].get());
        auto source = ReadLatestPveLfgProposal(actor, MonotonicNow());
        ASSERT_TRUE(source);
        EXPECT_EQ(source->Actor, actor);
        EXPECT_EQ(source->GroupGuid, _group->GetGUID().GetRawValue());
        EXPECT_EQ(source->SameGroupMembers, 5u);
        EXPECT_EQ(source->DungeonEntry & 0x00ffffff, _category);
        EXPECT_FALSE(source->Answered);
        EXPECT_FALSE(source->Accepted);
        if (common)
            EXPECT_EQ(source->Id, common);
        common = source->Id;
        ++roles[source->Role & ~lfg::PLAYER_ROLE_LEADER];
        auto current = CapturePveNativeLfgState(actor);
        ASSERT_TRUE(current);
        EXPECT_EQ(current->PlayerState, lfg::LFG_STATE_PROPOSAL);
        EXPECT_EQ(current->GroupState, lfg::LFG_STATE_PROPOSAL);
        EXPECT_FALSE(current->NativeLfgGroup);
        EXPECT_FALSE(current->Destination);
    }
    EXPECT_NE(common, 0u);
    EXPECT_EQ(roles[lfg::PLAYER_ROLE_TANK], 1u);
    EXPECT_EQ(roles[lfg::PLAYER_ROLE_HEALER], 1u);
    EXPECT_EQ(roles[lfg::PLAYER_ROLE_DAMAGE], 3u);
    EXPECT_FALSE(_group->isLFGGroup());
}

TEST_F(PveNativeLfgDatabaseTest, ActualNativeRandomHandoffAndWorldportReachOneInstanceWithoutLosingTheirActorOwner)
{
    ASSERT_TRUE(std::filesystem::is_directory(_dataPath + "maps"));
    ASSERT_TRUE(std::filesystem::is_directory(_dataPath + "vmaps"));
    ASSERT_TRUE(std::filesystem::is_directory(_dataPath + "mmaps"));
    sMapMgr->InitInstanceIds();
    _nativeMaps = true;
    sPlayerbotAIConfig.ApplyInstanceStrategies = true;
    sPlayerbotAIConfig.RestrictHealerDPS = true;
    ASSERT_NO_FATAL_FAILURE(CheckPremade(DUNGEON_DIFFICULTY_NORMAL));
    sLFGMgr->Update(0, 1);
    sLFGMgr->Update(0, 2);
    auto group = _group->GetGUID().GetRawValue();
    std::vector<PveReadinessSnapshot> before;
    std::uint32_t commonProposal = 0;
    for (std::size_t index = 0; index < _players.size(); ++index)
    {
        auto actor = CapturePveActor(_players[index], _ais[index].get());
        auto source = ReadLatestPveLfgProposal(actor, MonotonicNow());
        ASSERT_TRUE(source);
        EXPECT_EQ(source->SameGroupMembers, 5u);
        if (commonProposal)
            EXPECT_EQ(source->Id, commonProposal);
        commonProposal = source->Id;
        PveReadinessTicket ticket{actor, {_category, 1, {}, {}}, 1, 1, MonotonicNow()};
        before.push_back(CapturePveReadiness(*_players[index], _ais[index].get(), ticket));
        ASSERT_TRUE(before.back().Authority && before.back().Authority->load());
        ASSERT_TRUE(before.back().ControlAuthority && before.back().ControlAuthority->load());
        WorldPacket answer(CMSG_LFG_PROPOSAL_RESULT);
        answer << source->Id << true;
        _players[index]->GetSession()->HandleLfgProposalResultOpcode(answer);
        EXPECT_TRUE(ObservePveLfgProposalAnswer(*source, true, MonotonicNow()));
    }
    ASSERT_TRUE(_group->isLFGGroup());
    ASSERT_EQ(_group->GetGUID().GetRawValue(), group);  // Full native premade converted in place.
    auto first = CapturePveNativeLfgState(before.front().Ticket.Actor);
    ASSERT_TRUE(first && first->Destination);
    auto destination = *first->Destination;
    EXPECT_NE(destination.Id, _category);
    std::uint32_t commonInstance = 0;
    for (std::size_t index = 0; index < _players.size(); ++index)
    {
        auto pending = CapturePveNativeLfgState(before[index].Ticket.Actor);
        ASSERT_TRUE(pending);
        EXPECT_EQ(pending->PlayerState, lfg::LFG_STATE_DUNGEON);
        EXPECT_TRUE(pending->NativeLfgGroup);
        EXPECT_TRUE(pending->Teleporting);
        EXPECT_FALSE(
            MatchesPveNativeLfgArrival(*pending, {before[index].Ticket.Actor, group, destination, 1}, MonotonicNow()));
        _ais[index]->HandleTeleportAck();
        auto arrived = CapturePveNativeLfgState(before[index].Ticket.Actor);
        ASSERT_TRUE(arrived);
        ASSERT_TRUE(arrived->InWorld);
        ASSERT_FALSE(arrived->Teleporting);
        ASSERT_TRUE(arrived->DungeonMap);
        EXPECT_EQ(arrived->Map, destination.Map);
        EXPECT_EQ(arrived->MapDifficulty, destination.Difficulty);
        ASSERT_NE(arrived->Instance, 0u);
        if (commonInstance)
            EXPECT_EQ(arrived->Instance, commonInstance);
        commonInstance = arrived->Instance;
        EXPECT_TRUE(MatchesPveNativeLfgArrival(
            *arrived, {before[index].Ticket.Actor, group, destination, commonInstance}, MonotonicNow()));
        EXPECT_EQ(arrived->ControlEpoch, before[index].AiControlEpoch);
        EXPECT_FALSE(before[index].Authority->load());
        EXPECT_TRUE(before[index].ControlAuthority->load());
    }
    // This proves native queue/proposal/handoff/worldport and physical instance membership, not a boss clear.
    // No dungeon creature population, role/gear admission or combined durable-controller acceptance is claimed.
}

TEST_F(PveNativeLfgDatabaseTest, AnOwnedRandomJoinCannotDiscardActualCompatibleNativeProgress)
{
    ASSERT_NO_FATAL_FAILURE(PrepareParty(DUNGEON_DIFFICULTY_NORMAL, true, false));
    auto proposal = OwnedProtocolProposal(DUNGEON_DIFFICULTY_NORMAL);
    auto group = _group->GetGUID().GetRawValue();
    auto earlier = _bridge.PlanRdfOperation(proposal, group, false, false, MonotonicNow());
    ASSERT_TRUE(earlier);
    earlier->Id = Testing::Id(170);
    ASSERT_NO_FATAL_FAILURE(Claim(proposal));
    auto* save = sInstanceSaveMgr->AddInstanceSave(574, 980001, DUNGEON_DIFFICULTY_NORMAL);
    ASSERT_TRUE(save);
    save->SetCompletedEncounterMask(1);  // Supplied progress marker, no boss-clear proof.
    std::vector<std::uint64_t> members;
    for (auto* player : _players)
    {
        ASSERT_TRUE(sInstanceSaveMgr->PlayerBindToInstance(player->GetGUID(), save, false, player));
        members.push_back(player->GetGUID().GetRawValue());
    }
    auto binding = CapturePveNativeBindings(574, DUNGEON_DIFFICULTY_NORMAL, proposal.LeaderGuid, members);
    ASSERT_TRUE(binding);
    ASSERT_EQ(binding->DestinationInstance, 980001u);
    proposal.FormationBindings = {*binding};
    proposal.Reservation.Event.Detail = PveNativeBindingFingerprint(proposal.FormationBindings).value();
    EXPECT_EQ(CheckPveNativeAdmission(*binding, group).State, Readiness::Ready);
    EXPECT_FALSE(_bridge.PlanRdfOperation(proposal, group, false, false, MonotonicNow()));
    EXPECT_FALSE(
        _bridge.ApplyRdfOperation(proposal, *earlier, group, _authority.Capture(), MonotonicNow()).Acknowledged);
    EXPECT_EQ(sLFGMgr->GetState(_group->GetGUID()), lfg::LFG_STATE_NONE);
    for (auto* player : _players)
    {
        auto* current = sInstanceSaveMgr->PlayerGetBoundInstance(player->GetGUID(), 574, DUNGEON_DIFFICULTY_NORMAL);
        ASSERT_TRUE(current && current->save);
        EXPECT_EQ(current->save, save);
        EXPECT_EQ(current->save->GetCompletedEncounterMask(), 1u);
        EXPECT_EQ(current->save->GetInstanceId(), 980001u);
    }
}

TEST_F(PveNativeLfgDatabaseTest, OwnedHandoffRequiresExactNativeSuccessAndFreshPhysicalArrival)
{
    sMapMgr->InitInstanceIds();
    _nativeMaps = true;
    sPlayerbotAIConfig.ApplyInstanceStrategies = true;
    sPlayerbotAIConfig.RestrictHealerDPS = true;
    ASSERT_NO_FATAL_FAILURE(CheckPremade(DUNGEON_DIFFICULTY_NORMAL));
    auto proposal = CompleteNativeRdfPlan();
    ASSERT_TRUE(ValidPveFormationBaseline(proposal));
    ASSERT_NO_FATAL_FAILURE(Claim(proposal));
    sLFGMgr->Update(0, 1);
    sLFGMgr->Update(0, 2);
    auto group = _group->GetGUID().GetRawValue();
    auto operation = Testing::Id(180);  // Observation fixture input; not proof of a committed DB intent.
    std::uint32_t common = 0;
    for (std::size_t index = 0; index < _players.size(); ++index)
    {
        auto source = ReadLatestPveLfgProposal(proposal.Actors[index].Ticket.Actor, MonotonicNow());
        ASSERT_TRUE(source);
        if (common)
            ASSERT_EQ(source->Id, common);
        common = source->Id;
        EXPECT_FALSE(ObserveOwnedPveRdfHandoff(proposal, operation, common, group));
        WorldPacket answer(CMSG_LFG_PROPOSAL_RESULT);
        answer << source->Id << true;  // Explicit native test input, not a controller-issued response.
        _players[index]->GetSession()->HandleLfgProposalResultOpcode(answer);
        EXPECT_TRUE(ObservePveLfgProposalAnswer(*source, true, MonotonicNow()));
    }
    auto handoff = ObserveOwnedPveRdfHandoff(proposal, operation, common, group);
    ASSERT_TRUE(handoff);
    ASSERT_EQ(handoff->Answers.size(), 5u);
    EXPECT_NE(handoff->Destination.Id, _category);
    auto transit = ValidateOwnedPveRdfTransit(proposal, *handoff, _authority.Capture());
    ASSERT_TRUE(transit && transit->IsValid());
    EXPECT_FALSE(ObserveOwnedPveRdfArrival(proposal, *handoff, _authority.Capture()));
    using Mutation = std::function<void(PveRdfHandoff&)>;
    std::vector<Mutation> changes{[](auto& value) { value.Operation = {}; },
                                  [](auto& value) { ++value.Control.AuthorityEpoch; },
                                  [](auto& value) { ++value.Proposal; },
                                  [](auto& value) { ++value.Group; },
                                  [](auto& value) { ++value.Destination.Map; },
                                  [](auto& value) { value.ObservedAt = MonotonicNow() + 30000; },
                                  [](auto& value) { value.ObservedAt = MonotonicNow() - 30001; },
                                  [](auto& value) { value.Answers.pop_back(); },
                                  [](auto& value) { ++value.Answers.front().Generation; },
                                  [](auto& value) { value.Answers.front().Accepted = false; },
                                  [](auto& value) { value.GroupAuthority = std::make_shared<std::atomic<bool>>(true); },
                                  [](auto& value) { ++value.RosterRevision; }};
    for (std::size_t index = 0; index < changes.size(); ++index)
    {
        SCOPED_TRACE(index);
        auto changed = *handoff;
        changes[index](changed);
        EXPECT_FALSE(ValidateOwnedPveRdfTransit(proposal, changed, _authority.Capture()));
    }
    auto unrelated = proposal;
    ++unrelated.Reservation.Participants.front().SessionEpoch;
    EXPECT_FALSE(ValidateOwnedPveRdfTransit(unrelated, *handoff, _authority.Capture()));
    for (auto& ai : _ais)
        ai->HandleTeleportAck();
    EXPECT_FALSE(ObserveOwnedPveRdfArrival(proposal, *handoff, _authority.Capture()));
    for (auto* player : _players)
        PublishRequestedPveReadiness(player);  // Actual owner-side capture; no supplied post-entry snapshot.
    auto arrival = ObserveOwnedPveRdfArrival(proposal, *handoff, _authority.Capture());
    ASSERT_TRUE(arrival);
    ASSERT_NE(arrival->Instance, 0u);
    ASSERT_EQ(arrival->Actors.size(), 5u);
    ASSERT_TRUE(arrival->ObservationPermit && arrival->ObservationPermit->IsValid());
    for (std::size_t index = 0; index < proposal.Actors.size(); ++index)
    {
        EXPECT_FALSE(proposal.Actors[index].Authority->load());
        EXPECT_TRUE(proposal.Actors[index].ControlAuthority->load());
        EXPECT_EQ(arrival->Actors[index].MapId, handoff->Destination.Map);
        EXPECT_EQ(arrival->Actors[index].InstanceId, arrival->Instance);
        EXPECT_NE(arrival->Actors[index].Ticket.Generation, proposal.Actors[index].Ticket.Generation);
    }
    GroupRosterStore::Instance().MarkDirty(group);
    EXPECT_FALSE(transit->IsValid());
    EXPECT_FALSE(arrival->ObservationPermit->IsValid());
    EXPECT_FALSE(ValidateOwnedPveRdfTransit(proposal, *handoff, _authority.Capture()));
    // Native source/control/physical-arrival observations only. No durable acceptance loop or clear proof.
}

TEST_F(PveNativeLfgDatabaseTest, OwnedNativeProposalOperationsAcknowledgeEachActorAndTheFinalHandoffWithoutReplay)
{
    sMapMgr->InitInstanceIds();
    _nativeMaps = true;
    sPlayerbotAIConfig.ApplyInstanceStrategies = true;
    sPlayerbotAIConfig.RestrictHealerDPS = true;
    ASSERT_NO_FATAL_FAILURE(CheckPremade(DUNGEON_DIFFICULTY_NORMAL));
    auto proposal = CompleteNativeRdfPlan();
    ASSERT_TRUE(ValidPveFormationBaseline(proposal));
    ASSERT_NO_FATAL_FAILURE(Claim(proposal));
    sLFGMgr->Update(0, 1);
    sLFGMgr->Update(0, 2);
    auto group = _group->GetGUID().GetRawValue();
    std::vector<PveLfgProposalReceipt> acknowledged;
    std::optional<PveRdfHandoff> handoff;
    for (std::size_t index = 0; index < _players.size(); ++index)
    {
        auto operation = _bridge.PlanRdfProposal(proposal, group, acknowledged, MonotonicNow());
        ASSERT_TRUE(operation && operation->ProposalSource);
        EXPECT_EQ(operation->Kind, PveRdfOperationKind::AnswerProposal);
        EXPECT_EQ(operation->CommittedAnswers.size(), index);
        operation->Id = Testing::Id(static_cast<std::uint8_t>(181 + index));
        if (index == 0)
        {
            // Simulate a delayed intent commit while the original five offers remain pending.
            std::this_thread::sleep_for(std::chrono::milliseconds(PveReadinessStore::MaximumAge + 20));
            for (auto* player : _players)
                PublishRequestedPveReadiness(player);
            ASSERT_GT(MonotonicNow() - operation->PlannedAt, PveReadinessStore::MaximumAge);
            auto replaced = *operation;
            ++replaced.ProposalSource->RosterRevision;
            EXPECT_FALSE(_bridge.ApplyRdfOperation(proposal, replaced, group, _authority.Capture(), MonotonicNow())
                             .Acknowledged);
        }
        auto malformed = *operation;
        ++malformed.ProposalSource->Generation;
        EXPECT_FALSE(
            _bridge.ApplyRdfOperation(proposal, malformed, group, _authority.Capture(), MonotonicNow()).Acknowledged);
        auto result = _bridge.ApplyRdfOperation(proposal, *operation, group, _authority.Capture(), MonotonicNow());
        ASSERT_TRUE(result.Acknowledged && result.ProposalAnswer);
        EXPECT_EQ(result.ProposalAnswer->Actor.Guid, operation->Actor);
        EXPECT_TRUE(result.ProposalAnswer->Answered && result.ProposalAnswer->Accepted);
        EXPECT_GT(result.ProposalAnswer->Generation, operation->ProposalSource->Generation);
        EXPECT_EQ(result.Handoff.has_value(), index == 4);
        auto generation = result.ProposalAnswer->Generation;
        EXPECT_FALSE(
            _bridge.ApplyRdfOperation(proposal, *operation, group, _authority.Capture(), MonotonicNow()).Acknowledged);
        auto unchanged =
            ReadPveLfgProposalStatus(result.ProposalAnswer->Actor, result.ProposalAnswer->Id, MonotonicNow());
        ASSERT_TRUE(unchanged);
        EXPECT_EQ(unchanged->Generation, generation);
        acknowledged.push_back(*result.ProposalAnswer);  // Simulated caller ACK history; no DB-commit proof here.
        if (result.Handoff)
            handoff = std::move(result.Handoff);
    }
    ASSERT_TRUE(handoff);
    EXPECT_FALSE(_bridge.ValidateRdf(proposal, group, _authority.Capture(), MonotonicNow(), true));
    auto transit = _bridge.ValidateRdfTransit(proposal, *handoff, _authority.Capture());
    ASSERT_TRUE(transit && transit->IsValid());
    auto destination = _bridge.ResolveRdfDestination(proposal, *handoff, _authority.Capture());
    ASSERT_TRUE(destination);
    EXPECT_EQ(destination->Map, handoff->Destination.Map);
    auto const* selectedProfile = FindPveContentProfile(handoff->Destination.Map);
    ASSERT_TRUE(selectedProfile);
    EXPECT_EQ(destination->Profile, selectedProfile->Code);
    EXPECT_EQ(destination->ProfileVersion, selectedProfile->Version);
    EXPECT_FALSE(_bridge.ObserveRdfArrival(proposal, *handoff, _authority.Capture(), &*destination));
    for (auto& ai : _ais)
        ai->HandleTeleportAck();
    for (auto* player : _players)
        PublishRequestedPveReadiness(player);
    auto arrival = _bridge.ObserveRdfArrival(proposal, *handoff, _authority.Capture(), &*destination);
    ASSERT_TRUE(arrival);
    EXPECT_NE(arrival->Instance, 0u);
    EXPECT_EQ(arrival->Actors.size(), 5u);
    for (auto const& actor : arrival->Actors)
    {
        EXPECT_EQ(actor.Ticket.Query.ProfileId, handoff->Destination.Map);
        EXPECT_EQ(actor.Ticket.Query.ProfileVersion, destination->ProfileVersion);
    }
    auto ownership = _bridge.ValidateRdfInstanceOwnership(proposal, *arrival, _authority.Capture());
    ASSERT_TRUE(ownership && ownership->IsValid());
    _ais.front()->GetSupportState().InvalidateContext(SupportReason::StaleContext);
    EXPECT_FALSE(arrival->ObservationPermit->IsValid());
    EXPECT_TRUE(ownership->IsValid());
    EXPECT_TRUE(_bridge.ValidateRdfInstanceOwnership(proposal, *arrival, _authority.Capture()));
    auto malformed = *arrival;
    ++malformed.Instance;
    EXPECT_FALSE(_bridge.ValidateRdfInstanceOwnership(proposal, malformed, _authority.Capture()));
    GroupRosterStore::Instance().MarkDirty(group);
    EXPECT_FALSE(ownership->IsValid());
    EXPECT_FALSE(_bridge.ValidateRdfInstanceOwnership(proposal, *arrival, _authority.Capture()));
    // Actual native effects/receipts with supplied content/talent and caller intent/ACK history.
    // Combined durable-controller sequencing and full gameplay admission are still separate work.
}

TEST_F(PveNativeLfgDatabaseTest, AnUntrackedNativePeerAcceptanceCannotBeAdoptedAsAnOwnedCommittedAnswer)
{
    ASSERT_NO_FATAL_FAILURE(CheckPremade(DUNGEON_DIFFICULTY_NORMAL));
    auto proposal = CompleteNativeRdfPlan();
    ASSERT_TRUE(ValidPveFormationBaseline(proposal));
    ASSERT_NO_FATAL_FAILURE(Claim(proposal));
    sLFGMgr->Update(0, 1);
    sLFGMgr->Update(0, 2);
    auto actor = proposal.Actors.front().Ticket.Actor;
    auto source = ReadLatestPveLfgProposal(actor, MonotonicNow());
    ASSERT_TRUE(source);
    WorldPacket answer(CMSG_LFG_PROPOSAL_RESULT);
    answer << source->Id << true;  // Explicit unrelated native input, absent from caller DB-ACK history.
    _players.front()->GetSession()->HandleLfgProposalResultOpcode(answer);
    auto group = _group->GetGUID().GetRawValue();
    EXPECT_FALSE(_bridge.PlanRdfProposal(proposal, group, {}, MonotonicNow()));
    auto receipt = ReadPveLfgProposalStatus(actor, source->Id, MonotonicNow());
    ASSERT_TRUE(receipt && receipt->Answered && receipt->Accepted);
    auto invalid = *receipt;
    ++invalid.Actor.SessionEpoch;
    std::vector<PveLfgProposalReceipt> unrelated{invalid};
    EXPECT_FALSE(_bridge.PlanRdfProposal(proposal, group, unrelated, MonotonicNow()));
    EXPECT_EQ(sLFGMgr->GetState(_group->GetGUID()), lfg::LFG_STATE_PROPOSAL);
    EXPECT_FALSE(_group->isLFGGroup());
    auto unchanged = ReadPveLfgProposalStatus(actor, source->Id, MonotonicNow());
    ASSERT_TRUE(unchanged);
    EXPECT_EQ(unchanged->Generation, receipt->Generation);
}

TEST_F(PveNativeLfgDatabaseTest, DurableControllerUsesRealCommitsAndNativeRdfUntilAllFiveActorsArriveAndStage)
{
    auto* connection = std::getenv("PLAYERBOTS_NATIVE_LFG_PVE_TEST_DB");
    ASSERT_TRUE(connection);
    ASSERT_EQ(std::string_view(connection), ".;/pve-db/mysql.sock;root;;playerbots_native_lfg_pve_test");
    DurableRdfPool pool;
    pool.SetConnectionInfo(connection, 2, 1);
    ASSERT_EQ(pool.Open(), 0u);
    ASSERT_TRUE(pool.PrepareStatements());
    sMapMgr->InitInstanceIds();
    _nativeMaps = true;
    sPlayerbotAIConfig.ApplyInstanceStrategies = true;
    sPlayerbotAIConfig.RestrictHealerDPS = true;
    _category = Category(DUNGEON_DIFFICULTY_NORMAL);
    ASSERT_NE(_category, 0u);
    ASSERT_NO_FATAL_FAILURE(AddActor(lfg::PLAYER_ROLE_TANK));
    ASSERT_NO_FATAL_FAILURE(AddActor(lfg::PLAYER_ROLE_HEALER));
    for (std::size_t index = 0; index < 3; ++index)
        ASSERT_NO_FATAL_FAILURE(AddActor(lfg::PLAYER_ROLE_DAMAGE));
    auto proposal = CompleteNativeRdfPlan();
    proposal.Reservation.Run.Profile = "rdf-random-normal";
    // A real producer refresh must preserve the formation facts. This deliberately crosses
    // one sampling interval before submission; initial injected facts must not hide an
    // untrained native actor when slower DB/instrumented execution reaches the next sample.
    std::this_thread::sleep_for(std::chrono::milliseconds(PveReadinessStore::SampleInterval));
    for (auto* player : _players)
        sScriptMgr->OnPlayerAfterUpdate(player, 50);
    for (auto const& initial : proposal.Actors)
    {
        auto current =
            PveReadinessStore::Instance().Read(initial.Ticket.Actor, initial.Ticket.Generation, MonotonicNow());
        ASSERT_TRUE(current);
        ASSERT_GT(current->ActiveTalentPoints, 0u) << "actor=" << initial.Ticket.Actor.Guid;
        ASSERT_EQ(current->CandidateRole, initial.CandidateRole);
    }
    proposal.GroupOperations = PlanPveGroupAssembly(proposal);
    std::uint8_t operation = 100;
    for (auto& step : proposal.GroupOperations)
        step.Id = Testing::Id(operation++);
    PveRunRepository repository(pool);
    DurableRdfBridge native;
    native.BeforeNative = [&](std::uint64_t actor)
    {
        auto last = pool.Query("SELECT event_kind,actor_guid FROM playerbots_pve_events ORDER BY seq DESC LIMIT 1");
        EXPECT_TRUE(last);
        if (last)
        {
            EXPECT_EQ(last->Fetch()[0].Get<std::uint8_t>(), 1u);
            EXPECT_EQ(last->Fetch()[1].Get<std::uint64_t>(), actor);
        }
    };
    {
        std::uint8_t next = 150;
        PveRunController controller(repository, native, 42, Testing::Id(99), {}, SharedPveActorClaims(),
                                    [&] { return Testing::Id(next++); });
        auto now = MonotonicNow();
        ASSERT_TRUE(controller.Submit(proposal, 20, now));
        _claimed = proposal.Reservation.Run.Control;
        auto run = proposal.Reservation.Run.Control.Run;
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
        std::uint32_t tick = 0;
        bool staged = false;
        do
        {
            auto previous = controller.Inspect(run);
            ASSERT_TRUE(controller.Update(MonotonicNow()));
            if (auto* group = _players.front()->GetGroup())
                _group = group;
            sLFGMgr->Update(0, ++tick);
            for (auto& ai : _ais)
                if (ai->GetBot()->IsBeingTeleported())
                    ai->HandleTeleportAck();
            for (auto* player : _players)
                sScriptMgr->OnPlayerAfterUpdate(player, 50);  // Registered production map-side producer.
            auto progress = controller.Inspect(run);
            ASSERT_TRUE(progress);
            ASSERT_NE(progress->Phase, PveAdmissionPhase::Quarantined)
                << "previous=" << (previous ? static_cast<int>(previous->Phase) : -1)
                << ";revision=" << progress->Run.Revision << ";confirmed=" << progress->ConfirmedOperations
                << ";nativeCalls=" << native.NativeCalls << ";group=" << progress->NativeGroup;
            staged = progress->Phase == PveAdmissionPhase::RdfStaged;
            if (!staged)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
        } while (!staged && std::chrono::steady_clock::now() < deadline);
        ASSERT_TRUE(staged);
        auto progress = controller.Inspect(run);
        ASSERT_TRUE(progress && progress->Run.Instance && progress->Run.Map);
        EXPECT_EQ(progress->Run.Revision, 45u);
        EXPECT_EQ(progress->Run.State, PveRunState::Staging);
        auto frame = PveRunMapStore::Instance().Read(progress->Run.GroupGuid, progress->Run.Map, progress->Run.Instance,
                                                     MonotonicNow());
        ASSERT_TRUE(frame);
        EXPECT_EQ(frame->Control, progress->Run.Control);
        EXPECT_EQ(frame->DatabaseRevision, 45u);
        auto& ownershipStore = PveRunOwnershipStore::Instance();
        auto owner =
            ownershipStore.Read(progress->Run.GroupGuid, frame->Members.front().Actor.Ticket.Actor, MonotonicNow());
        ASSERT_TRUE(owner);
        EXPECT_EQ(owner->Control, progress->Run.Control);
        EXPECT_EQ(owner->DatabaseRevision, 45u);
        EXPECT_EQ(owner->Instance, progress->Run.Instance);
        auto recovery =
            ownershipStore.ReadRecovery(progress->Run.GroupGuid, owner->Members.front().Actor, MonotonicNow());
        ASSERT_TRUE(recovery);
        EXPECT_EQ(recovery->Members.size(), 5u);
        for (auto const& member : recovery->Members)
        {
            EXPECT_TRUE(member.Alive);
            EXPECT_FALSE(member.Ghost);
            EXPECT_FALSE(member.InCombat);
        }
        EXPECT_EQ(frame->Members.size(), 5u);
        EXPECT_GT(frame->LeaseDeadline, MonotonicNow());
        ASSERT_TRUE(frame->Entrance);
        auto const& entrance = *frame->Entrance;
        auto const* nativeEntrance = sLFGMgr->GetLFGDungeon(entrance.Dungeon);
        ASSERT_TRUE(nativeEntrance);
        EXPECT_EQ(entrance.Map, progress->Run.Map);
        EXPECT_EQ(entrance.Difficulty, progress->Run.Difficulty);
        EXPECT_EQ(entrance.Position,
                  (std::array{nativeEntrance->x, nativeEntrance->y, nativeEntrance->z, nativeEntrance->o}));
        EXPECT_FALSE(CapturePveNativeEntrance({0, entrance.Map, entrance.Difficulty}));
        EXPECT_FALSE(CapturePveNativeEntrance({entrance.Dungeon, entrance.Map + 1, entrance.Difficulty}));
        EXPECT_FALSE(CapturePveNativeEntrance({entrance.Dungeon, entrance.Map, static_cast<std::uint8_t>(2)}));
        EXPECT_FALSE(CapturePveNativeEntrance(
            {entrance.Dungeon, entrance.Map, static_cast<std::uint8_t>(1 - entrance.Difficulty)}));
        auto* map = _players.front()->GetMap();
        auto readiness = ObservePveRunMapReadiness(*map, *frame, MonotonicNow());
        ASSERT_TRUE(readiness);
        EXPECT_EQ(readiness->Members.size(), 5u);
        EXPECT_EQ(readiness->Cohesion, Readiness::Ready);
        EXPECT_NE(readiness->State, Readiness::Ready);  // Bare fixture equipment/talents are not full readiness.
        auto& store = PveRunMapStore::Instance();
        ASSERT_TRUE(store.PublishReadiness(*readiness, MonotonicNow()));
        ASSERT_TRUE(store.ReadReadiness(frame->Control, MonotonicNow()));
        auto* tank = _players.front();
        auto health = tank->GetHealth();
        tank->SetHealth(1);
        auto injured = ObservePveRunMapReadiness(*map, *frame, MonotonicNow());
        ASSERT_TRUE(injured);
        auto member = std::find_if(injured->Members.begin(), injured->Members.end(), [&](auto const& value)
                                   { return value.Actor.Guid == tank->GetGUID().GetRawValue(); });
        ASSERT_NE(member, injured->Members.end());
        EXPECT_TRUE(std::any_of(member->Report.Issues.begin(), member->Report.Issues.end(),
                                [](auto const& issue) { return issue.Reason == PveReadinessReason::LowHealth; }));
        EXPECT_EQ(injured->State, Readiness::NotReady);
        ASSERT_TRUE(store.PublishReadiness(*injured, MonotonicNow()));
        EXPECT_TRUE(NeedsPveRunRest(*_ais.front(), PveRestResource::Health));
        ASSERT_TRUE(controller.Update(MonotonicNow()));
        frame = store.Read(progress->Run.GroupGuid, progress->Run.Map, progress->Run.Instance, MonotonicNow());
        ASSERT_TRUE(frame);
        EXPECT_GT(frame->Publication, injured->Publication);
        ASSERT_TRUE(store.ReadReadiness(frame->Control, MonotonicNow()));
        EXPECT_TRUE(NeedsPveRunRest(*_ais.front(), PveRestResource::Health));
        tank->SetHealth(health);
        EXPECT_FALSE(NeedsPveRunRest(*_ais.front(), PveRestResource::Health));
        auto* healer = _players[1];
        auto mana = healer->GetPower(POWER_MANA);
        healer->SetPower(POWER_MANA, 500);  // Above ordinary low mana, below the agreed70% healer readiness.
        auto depleted = ObservePveRunMapReadiness(*map, *frame, MonotonicNow());
        ASSERT_TRUE(depleted);
        ASSERT_TRUE(store.PublishReadiness(*depleted, MonotonicNow()));
        EXPECT_TRUE(NeedsPveRunRest(*_ais[1], PveRestResource::Mana));
        healer->SetPower(POWER_MANA, mana);
        EXPECT_FALSE(NeedsPveRunRest(*_ais[1], PveRestResource::Mana));
        auto foreign = *frame;
        ++foreign.Instance;
        EXPECT_FALSE(ObservePveRunMapReadiness(*map, foreign, MonotonicNow()));
        foreign = *frame;
        ++foreign.Members[0].Actor.Ticket.Actor.SessionEpoch;
        EXPECT_FALSE(ObservePveRunMapReadiness(*map, foreign, MonotonicNow()));
        foreign = *frame;
        foreign.Members[0].Actor.ControlAuthority = std::make_shared<std::atomic<bool>>(true);
        EXPECT_FALSE(ObservePveRunMapReadiness(*map, foreign, MonotonicNow()));
        EXPECT_EQ(native.NativeCalls, 17u);
        EXPECT_EQ(progress->ConfirmedOperations, 21u);
        auto events = pool.Query(
            "SELECT CAST(SUM(event_kind=1) AS UNSIGNED),CAST(SUM(event_kind=2) AS UNSIGNED),CAST(SUM(event_kind=5) AS "
            "UNSIGNED),COUNT(*) "
            "FROM playerbots_pve_events");
        ASSERT_TRUE(events);
        EXPECT_EQ(events->Fetch()[0].Get<std::uint64_t>(), 22u);  // Includes the reservation intent.
        EXPECT_EQ(events->Fetch()[1].Get<std::uint64_t>(), 21u);
        EXPECT_EQ(events->Fetch()[2].Get<std::uint64_t>(), 2u);
        EXPECT_EQ(events->Fetch()[3].Get<std::uint64_t>(), 45u);
        auto saved = pool.Query(
            "SELECT map_id,instance_id,profile_id,profile_version,state "
            "FROM playerbots_pve_runs");
        ASSERT_TRUE(saved);
        EXPECT_EQ(saved->Fetch()[0].Get<std::uint16_t>(), progress->Run.Map);
        EXPECT_EQ(saved->Fetch()[1].Get<std::uint32_t>(), progress->Run.Instance);
        EXPECT_EQ(saved->Fetch()[2].Get<std::string>(), progress->Run.Profile);
        EXPECT_EQ(saved->Fetch()[3].Get<std::uint32_t>(), progress->Run.ProfileVersion);
        EXPECT_EQ(saved->Fetch()[4].Get<std::uint8_t>(), 7u);
        for (auto* player : _players)
        {
            EXPECT_EQ(player->GetMapId(), progress->Run.Map);
            EXPECT_EQ(player->GetInstanceId(), progress->Run.Instance);
            EXPECT_EQ(player->GetGroup(), _group);
            EXPECT_TRUE(controller.Holds(player->GetGUID().GetRawValue()));
        }
        ASSERT_TRUE(controller.Update(MonotonicNow()));
        EXPECT_EQ(native.NativeCalls, 17u);
        // Spatial readiness may disappear during recovery, while the exact logical owner remains.
        auto originalSpatial = _ais.front()->GetSupportState().CapturePveAuthority();
        _ais.front()->GetSupportState().RevokePveAuthority();
        EXPECT_FALSE(originalSpatial->load());
        ASSERT_TRUE(controller.Update(MonotonicNow()));
        EXPECT_TRUE(ownershipStore.Read(progress->Run.GroupGuid, owner->Members.front().Actor, MonotonicNow()));
        EXPECT_FALSE(store.Read(progress->Run.GroupGuid, progress->Run.Map, progress->Run.Instance, MonotonicNow()));
        EXPECT_FALSE(
            ownershipStore.ReadRecovery(progress->Run.GroupGuid, owner->Members.front().Actor, MonotonicNow()));
        EXPECT_EQ(controller.Inspect(run)->Phase, PveAdmissionPhase::RdfStaged);
        _ais.front()->GetSupportState().SetPaused(true);
        ASSERT_TRUE(controller.Update(MonotonicNow()));
        EXPECT_EQ(controller.Inspect(run)->Phase, PveAdmissionPhase::Quarantined);
        EXPECT_FALSE(ownershipStore.Read(progress->Run.GroupGuid, owner->Members.front().Actor, MonotonicNow()));
        _ais.front()->GetSupportState().SetPaused(false);
        // Full admission uses supplied content/talent input; no NPC combat/clear/performance claim.
    }
    pool.Close();
}

TEST_F(PveNativeLfgDatabaseTest, ALevel68WrathNormalActorHasOnlyTheOriginalUkDestinationUnlocked)
{
    _category = Category(DUNGEON_DIFFICULTY_NORMAL);
    ASSERT_NE(_category, 0u);
    ASSERT_NO_FATAL_FAILURE(AddActor(lfg::PLAYER_ROLE_TANK, false, 68));
    auto* player = _players.front();
    auto category = CapturePveRandomCategory(_category);
    ASSERT_TRUE(category);
    sLFGMgr->InitializeLockedDungeons(player);
    auto const& locks = sLFGMgr->GetLockedDungeons(player->GetGUID());
    std::vector<std::uint32_t> eligible;
    bool nexusTooLow = false;
    for (auto const& slot : category->Slots)
    {
        auto const* native = sLFGMgr->GetLFGDungeon(slot.DungeonId);
        ASSERT_TRUE(native);
        auto found = locks.find(native->Entry());
        if (found == locks.end())
            eligible.push_back(native->map);
        else if (native->map == 576)
            nexusTooLow = found->second == lfg::LFG_LOCKSTATUS_TOO_LOW_LEVEL;
    }
    ASSERT_EQ(eligible, (std::vector<std::uint32_t>{574}));
    EXPECT_TRUE(nexusTooLow);
    EXPECT_EQ(player->GetLevel(), 68u);
    RecordProperty("native_normal_eligibility_level", 68);
    RecordProperty("native_normal_eligibility_only_map", 574);
    RecordProperty("native_normal_eligibility_override", "none; original DBC/native lock calculation");
    // Native eligibility only: no forced RNG result, queued match or complete role/gear readiness.
}

TEST_F(PveNativeLfgDatabaseTest, AnOwnedLevel68NormalPremadePreflightsNativeEligibleTargetsWithoutChangingItsCategory)
{
    ASSERT_NO_FATAL_FAILURE(PrepareParty(DUNGEON_DIFFICULTY_NORMAL, true, false, 68));
    auto proposal = CompleteNativeRdfPlan();
    ASSERT_TRUE(proposal.Random);
    auto category = proposal.Random->Category;
    ASSERT_GT(category.Slots.size(), 1u);  // Coverage stays the original conservative superset.
    auto excluded = std::find_if(proposal.FormationBindings.begin(), proposal.FormationBindings.end(),
                                 [](auto const& binding) { return binding.Map == 576; });
    ASSERT_NE(excluded, proposal.FormationBindings.end());
    auto nexus =
        std::find_if(category.Slots.begin(), category.Slots.end(), [](auto const& slot) { return slot.MapId == 576; });
    ASSERT_NE(nexus, category.Slots.end());
    auto const* nativeNexus = sLFGMgr->GetLFGDungeon(nexus->DungeonId);
    ASSERT_TRUE(nativeNexus);
    for (auto* player : _players)
    {
        sLFGMgr->InitializeLockedDungeons(player, _group);
        auto const& locks = sLFGMgr->GetLockedDungeons(player->GetGUID());
        auto lock = locks.find(nativeNexus->Entry());
        ASSERT_NE(lock, locks.end());
        ASSERT_EQ(lock->second, lfg::LFG_LOCKSTATUS_TOO_LOW_LEVEL);
    }
    // Native portal and RDF access requirements are distinct; only the actual RDF lock excludes this slot.
    auto eligible = std::find_if(proposal.FormationBindings.begin(), proposal.FormationBindings.end(),
                                 [](auto const& binding) { return binding.Map == 574; });
    ASSERT_NE(eligible, proposal.FormationBindings.end());
    ASSERT_EQ(CheckPveNativeAdmission(*eligible, _group->GetGUID().GetRawValue()).State, Readiness::Ready);
    ASSERT_NO_FATAL_FAILURE(Claim(proposal));
    auto join = _bridge.PlanRdfOperation(proposal, _group->GetGUID().GetRawValue(), false, false, MonotonicNow());
    ASSERT_TRUE(join);
    join->Id = Testing::Id(230);
    auto applied = _bridge.ApplyRdfOperation(proposal, *join, _group->GetGUID().GetRawValue(), _authority.Capture(),
                                             MonotonicNow());
    EXPECT_TRUE(applied.Acknowledged);
    EXPECT_EQ(sLFGMgr->GetState(_group->GetGUID()), lfg::LFG_STATE_ROLECHECK);
    EXPECT_EQ(proposal.Random->Category, category);
    for (auto* player : _players)
        EXPECT_EQ(player->GetLevel(), 68u);
    // Native queue/rolecheck only, not a match/arrival/combat or production content-readiness proof.
}
