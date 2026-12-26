/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <thread>

#include "AiObjectContext.h"
#include "DBCStores.h"
#include "DBCfmt.h"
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
#include "PveLfgProposal.h"
#include "PveNativeAdmission.h"
#include "PveNativeBindings.h"
#include "PveNativeLfgState.h"
#include "PveNativeRunBridge.h"
#include "PveReadinessRuntime.h"
#include "PveRunControllerFixture.h"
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
        DBCStorage<MapDifficultyEntry> difficulties(MapDifficultyEntryfmt);
        ASSERT_TRUE(difficulties.Load((root / "MapDifficulty.dbc").string().c_str()));
        // Same value projection as native DBCStores initialization; all source rows are real client data.
        for (auto const* entry : difficulties)
            sMapDifficultyMap[MAKE_PAIR32(entry->MapId, entry->Difficulty)] =
                MapDifficulty(entry->resetTime, entry->maxPlayers, entry->areaTriggerText[0] != '\0');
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
            sObjectMgr->LoadInstanceTemplate();
            sObjectMgr->LoadAccessRequirements();
            ASSERT_TRUE(sObjectMgr->GetInstanceTemplate(574));
            sObjectMgr->LoadAreaTriggers();
            sObjectMgr->LoadAreaTriggerTeleports();
            ASSERT_TRUE(sObjectMgr->GetMapEntranceTrigger(574));
            sLFGMgr->LoadLFGDungeons();
            lfg::AddSC_LFGScripts();
            AddPlayerbotsPveLfgObserverScript();
            _lfgLoaded = true;
        }
        // Native WorldConfig default; the generic fixture returns zero for every unspecified integer.
        auto* fixtureWorld = dynamic_cast<WorldMock*>(sWorld.get());
        ASSERT_TRUE(fixtureWorld);
        ON_CALL(*fixtureWorld, getIntConfig(CONFIG_MAX_INSTANCES_PER_HOUR)).WillByDefault(::testing::Return(5));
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
        static std::uint32_t nextActor = 970000;
        auto* player = CreateTestPlayer(++nextActor, "NativeLfg" + std::to_string(_players.size()));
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

    void PrepareParty(Difficulty difficulty, bool healer = true, bool legacyJoin = true)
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
        proposal.Random = PveRdfPlan{{_category,
                                      static_cast<std::uint8_t>(difficulty),
                                      {{136, 574, 1, static_cast<std::uint8_t>(difficulty), Readiness::Ready}}},
                                     {{574, 1, static_cast<std::uint8_t>(difficulty), Readiness::Ready}}};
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
            // Supplied talent fact and injected content policy isolate the queue protocol. No gear/readiness proof.
            sample.ActiveTalentPoints = 1;
            EXPECT_TRUE(store.Publish(sample, now));
            PveLeaseParticipant member;
            member.Guid = actor.Guid;
            member.SessionEpoch = actor.SessionEpoch;
            member.AiEpoch = actor.AiEpoch;
            member.ControlEpoch = sample.AiControlEpoch;
            member.Role = index == 0 ? PveMemberRole::Tank : index == 1 ? PveMemberRole::Healer : PveMemberRole::Damage;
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

    PveControlFence _claimed;
    PveAuthoritySource _authority;
    PveNativeRunBridge _bridge{[](Player*) { return true; }, [](PveRunProposal const&) { return true; }};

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
    auto result = _bridge.ApplyRdfOperation(proposal, *join, group, _authority.Capture(), MonotonicNow());
    ASSERT_TRUE(result.Acknowledged);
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
