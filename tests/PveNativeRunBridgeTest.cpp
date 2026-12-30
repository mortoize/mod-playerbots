/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <chrono>
#include <thread>

#include "AiObjectContext.h"
#include "DBCStores.h"
#include "Group.h"
#include "GroupMgr.h"
#include "GroupRosterRuntime.h"
#include "GroupRosterStore.h"
#include "LFG.h"
#include "LFGMgr.h"
#include "LfgActions.h"
#include "ObjectAccessor.h"
#include "PlayerbotAI.h"
#include "PlayerbotMgr.h"
#include "PlayerbotNativeSpellObserver.h"
#include "PlayerbotWorldThreadProcessor.h"
#include "PveLfgDemand.h"
#include "PveLfgProposal.h"
#include "PveNativeRunBridge.h"
#include "PveReadinessRuntime.h"
#include "PveRunControllerFixture.h"
#include "RandomPlayerbotMgr.h"
#include "Strategy.h"
#include "SupportExecutionPolicy.h"
#include "World.h"

// Parse module declarations before the core fixture imports testing::Action and testing::Optional.
#include "PlayerbotOwnedFixture.h"

void AddPlayerbotsPveLfgObserverScript();

using namespace PlayerbotPve;

namespace
{
class ScopedLfgObserver
{
public:
    ScopedLfgObserver()
    {
        AddPlayerbotsPveLfgObserverScript();
        for (auto const& [id, script] : ScriptRegistry<ServerScript>::ScriptPointerList)
            if (script->GetName() == "PlayerbotPveLfgObserver")
                _script = script;
    }
    ~ScopedLfgObserver()
    {
        for (auto& hooks : ScriptRegistry<ServerScript>::EnabledHooks)
            std::erase(hooks, _script);
        std::erase_if(ScriptRegistry<ServerScript>::ScriptPointerList,
                      [&](auto const& item) { return item.second == _script; });
        delete _script;
    }

private:
    ServerScript* _script = nullptr;
};

class BindingGroup : public Group
{
public:
    explicit BindingGroup(Player* leader)
    {
        m_guid = ObjectGuid::Create<HighGuid::Group>(930050);
        m_leaderGuid = leader->GetGUID();
        MemberSlot slot;
        slot.guid = leader->GetGUID();
        slot.group = slot.flags = slot.roles = 0;
        m_memberSlots.push_back(slot);
    }
    void AddUnexpected(ObjectGuid guid)
    {
        MemberSlot slot;
        slot.guid = guid;
        slot.group = slot.flags = slot.roles = 0;
        m_memberSlots.push_back(slot);
    }
    void SetFixtureRole(ObjectGuid guid, std::uint8_t roles)
    {
        for (auto& slot : m_memberSlots)
            if (slot.guid == guid)
                slot.roles = roles;
    }
    void SetFixtureDifficulty(Difficulty difficulty) { m_dungeonDifficulty = difficulty; }
    void SetFixtureLeader(ObjectGuid guid) { m_leaderGuid = guid; }
};

class PveNativeRunBridgeTest : public PlayerbotOwnedFixture
{
protected:
    void SetUp() override
    {
        PlayerbotOwnedFixture::SetUp();
        _enabled = sPlayerbotAIConfig.Enabled;
        _support = sPlayerbotAIConfig.GroupSupportEnabled;
        sPlayerbotAIConfig.Enabled = sPlayerbotAIConfig.GroupSupportEnabled = true;
        if (!sChrRacesStore.LookupEntry(RACE_HUMAN))
        {
            auto race = std::make_unique<ChrRacesEntry>();
            race->RaceID = RACE_HUMAN;
            race->TeamID = 7;
            sChrRacesStore.SetEntry(RACE_HUMAN, race.release());
            _ownsHumanRace = true;
        }
        if (!sChrRacesStore.LookupEntry(RACE_ORC))
        {
            auto race = std::make_unique<ChrRacesEntry>();
            race->RaceID = RACE_ORC;
            race->TeamID = 1;
            sChrRacesStore.SetEntry(RACE_ORC, race.release());
            _ownsOrcRace = true;
        }
        AiObjectContext::BuildAllSharedContexts();
        auto base = Testing::Proposal();
        auto request = base.Reservation;
        request.Participants.clear();
        auto now = MonotonicNow();
        std::vector<PveReadinessSnapshot> samples;
        // Native LFG caches are GUID-keyed and outlive these short-lived fixture sessions.
        static std::uint32_t nextActor = 930100;
        for (std::uint32_t index = 0; index < 5; ++index)
        {
            auto* player = CreateTestPlayer(++nextActor);
            player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
            ObjectAccessor::AddObject<Player>(player);
            sPlayerbotsMgr.AddPlayerbotData(player, true);
            auto* ai = sPlayerbotsMgr.GetLifecycleAI(player);
            ASSERT_TRUE(ai);
            _ais.emplace_back(ai);
            _players.push_back(player);
            SupportExecutionPolicy::Refresh(*ai);
            auto actor = CapturePveActor(player, ai);
            auto& store = PveReadinessStore::Instance();
            ASSERT_NE(store.Request(actor, {574, 1, {}, {}}, now), 0u);
            auto ticket = store.Begin(actor, now);
            ASSERT_TRUE(ticket);
            auto sample = CapturePveReadiness(*player, ai, *ticket);
            // These fixtures supply role facts; this suite verifies native identity and ownership binding.
            sample.AiRoleMask = index == 0 ? STRATEGY_TYPE_TANK : index == 1 ? STRATEGY_TYPE_HEAL : STRATEGY_TYPE_DPS;
            sample.CandidateRole = index == 0 ? Role::Tank : index == 1 ? Role::Healer : Role::Damage;
            sample.ActiveTalentPoints = 1;
            sample.Alive = true;
            ASSERT_TRUE(store.Publish(sample, now));
            PveLeaseParticipant member;
            member.Guid = actor.Guid;
            member.SessionEpoch = actor.SessionEpoch;
            member.AiEpoch = actor.AiEpoch;
            member.ControlEpoch = sample.AiControlEpoch;
            member.Role = index == 0 ? PveMemberRole::Tank : index == 1 ? PveMemberRole::Healer : PveMemberRole::Damage;
            request.Participants.push_back(member);
            samples.push_back(std::move(sample));
        }
        _proposal = Testing::Proposal(std::move(request));
        _proposal.Actors = std::move(samples);
        _now = now;
    }

    void TearDown() override
    {
        if (_claimedControl.IsValid())
            SharedPveActorClaims()->Release(_claimedControl);
        if (_worldQueuePrepared)
        {
            auto& processor = PlayerbotWorldThreadProcessor::instance();
            processor.ClearQueue();
            processor.SetEnabled(_worldEnabled);
            if (_group)
            {
                if (_nativeProposalPrepared)
                {
                    sLFGMgr->LeaveLfg(_group->GetGUID());
                    for (auto* player : _players)
                        sLFGMgr->SetGroup(player->GetGUID(), ObjectGuid::Empty);
                }
                sLFGMgr->UpdateRoleCheck(_group->GetGUID());
                sLFGMgr->RemoveGroupData(_group->GetGUID());
            }
        }
        if (_joinPrepared)
        {
            sLFGMgr->SetOptions(_lfgOptions);
            sPlayerbotAIConfig.RandomBotJoinLfg = _joinEnabled;
            sRandomPlayerbotMgr.LfgDungeons[_players.front()->GetTeamId()] = std::move(_previousDemand);
            sLFGDungeonStore.SetEntry(lfg::RANDOM_DUNGEON_NORMAL_WOTLK, nullptr);
        }
        if (_group)
        {
            for (auto* player : _players)
                if (player->GetGroup() == _group.get())
                    player->SetGroup(nullptr);
            sGroupMgr->RemoveGroup(_group.get());
            _group.reset();
        }
        _lfgObserver.reset();
        _ais.clear();
        PveReadinessStore::Instance().Clear();
        GroupRosterStore::Instance().Clear();
        sPlayerbotAIConfig.Enabled = _enabled;
        sPlayerbotAIConfig.GroupSupportEnabled = _support;
        PlayerbotOwnedFixture::TearDown();
        if (_ownsOrcRace)
            sChrRacesStore.SetEntry(RACE_ORC, nullptr);
        if (_ownsHumanRace)
            sChrRacesStore.SetEntry(RACE_HUMAN, nullptr);
    }

    void PrepareWorldQueue()
    {
        auto& processor = PlayerbotWorldThreadProcessor::instance();
        _worldEnabled = processor.IsEnabled();
        _worldQueuePrepared = true;
        processor.ClearQueue();
        processor.SetEnabled(true);
    }

    void PrepareJoin(bool grouped = false)
    {
        ASSERT_FALSE(sLFGDungeonStore.LookupEntry(lfg::RANDOM_DUNGEON_NORMAL_WOTLK));
        PrepareWorldQueue();
        _joinPrepared = true;
        _lfgOptions = sLFGMgr->GetOptions();
        _joinEnabled = sPlayerbotAIConfig.RandomBotJoinLfg;
        sPlayerbotAIConfig.RandomBotJoinLfg = true;
        // Disabled native options let the fixture observe delivery without a live dungeon database.
        sLFGMgr->SetOptions(0);
        auto& demand = sRandomPlayerbotMgr.LfgDungeons[_players.front()->GetTeamId()];
        _previousDemand = demand;
        demand = {lfg::RANDOM_DUNGEON_NORMAL_WOTLK};
        auto dungeon = std::make_unique<LFGDungeonEntry>();
        dungeon->ID = lfg::RANDOM_DUNGEON_NORMAL_WOTLK;
        dungeon->Name[0] = "Fixture random normal";
        dungeon->MinLevel = 1;
        dungeon->MaxLevel = 80;
        dungeon->ExpansionLevel = EXPANSION_WRATH_OF_THE_LICH_KING;
        dungeon->TypeID = lfg::LFG_TYPE_RANDOM;
        sLFGDungeonStore.SetEntry(lfg::RANDOM_DUNGEON_NORMAL_WOTLK, dungeon.release());
        _players.front()->SetLevel(80);
        _ais.front()->ClearStrategies(BOT_STATE_COMBAT);
        _ais.front()->ChangeStrategy("+tank assist", BOT_STATE_COMBAT);
        if (grouped)
        {
            _group = std::make_unique<BindingGroup>(_players.front());
            _players.front()->SetGroup(_group.get(), 0);
            sGroupMgr->AddGroup(_group.get());
        }
    }

    void PrepareRoleCheck()
    {
        PrepareWorldQueue();
        _lfgObserver = std::make_unique<ScopedLfgObserver>();
        _group = std::make_unique<BindingGroup>(_players.front());
        for (auto* player : _players)
        {
            if (player != _players.front())
                _group->AddUnexpected(player->GetGUID());
            player->SetGroup(_group.get(), 0);
        }
        sGroupMgr->AddGroup(_group.get());
        _ais.front()->ClearStrategies(BOT_STATE_COMBAT);
        _ais.front()->ChangeStrategy("+tank assist", BOT_STATE_COMBAT);
        StartNativeRoleCheck();
    }

    void StartNativeRoleCheck()
    {
        lfg::LfgGuidSet members;
        for (auto* player : _players)
            members.insert(player->GetGUID());
        sLFGMgr->BeginRoleCheck(_group->GetGUID(), _players.front()->GetGUID(), lfg::PLAYER_ROLE_DAMAGE, members, {},
                                0);
    }

    void ClaimActor()
    {
        auto fence = Testing::Proposal().Reservation.Run.Control;
        ASSERT_TRUE(SharedPveActorClaims()->Acquire(fence, {_players.front()->GetGUID().GetRawValue()}));
        _claimedControl = fence;
    }

    void PrepareNativeProposal()
    {
        PrepareJoin(true);
        _lfgObserver = std::make_unique<ScopedLfgObserver>();
        _nativeProposalPrepared = true;
        _players.front()->SetMaxHealth(1000);
        _players.front()->SetHealth(1000);
        sLFGMgr->SetOptions(lfg::LFG_OPTION_ENABLE_DUNGEON_FINDER);
        StartNativeProposal();
    }

    void StartNativeProposal(bool samePremade = true)
    {
        sLFGMgr->Update(0, 1);
        lfg::LfgProposal proposal(lfg::RANDOM_DUNGEON_NORMAL_WOTLK);
        proposal.group = _group->GetGUID();
        proposal.leader = _players.front()->GetGUID();
        proposal.isNew = false;
        proposal.cancelTime = std::numeric_limits<time_t>::max();
        sLFGMgr->SetLeader(_group->GetGUID(), proposal.leader);
        for (auto* player : _players)
        {
            if (player->GetGroup() != _group.get())
            {
                _group->AddUnexpected(player->GetGUID());
                player->SetGroup(_group.get(), 0);
            }
            sLFGMgr->SetGroup(player->GetGUID(), _group->GetGUID());
            lfg::LfgProposalPlayer member;
            member.group = !samePremade && player == _players.back() ? ObjectGuid::Empty : _group->GetGUID();
            member.role = player == _players.front() ? lfg::PLAYER_ROLE_TANK
                          : player == _players[1]    ? lfg::PLAYER_ROLE_HEALER
                                                     : lfg::PLAYER_ROLE_DAMAGE;
            proposal.players.emplace(player->GetGUID(), member);
        }
        _nativeProposalId = sLFGMgr->AddProposal(proposal);
        sLFGMgr->Update(0, 2);
        ASSERT_EQ(sLFGMgr->GetState(_players.front()->GetGUID()), lfg::LFG_STATE_PROPOSAL);
        _ais.front()->GetAiObjectContext()->GetValue<uint32>("lfg proposal")->Set(_nativeProposalId);
    }

    PveNativeRunBridge _bridge{[](Player*) { return true; }, [](PveRunProposal const&) { return true; }};
    PveAuthoritySource _run;
    PveRunProposal _proposal;
    std::vector<std::unique_ptr<PlayerbotAI>> _ais;
    std::vector<Player*> _players;
    std::unique_ptr<BindingGroup> _group;
    std::uint64_t _now = 0;
    bool _enabled = false;
    bool _support = false;
    bool _worldQueuePrepared = false;
    bool _worldEnabled = false;
    bool _joinPrepared = false;
    bool _joinEnabled = false;
    std::uint32_t _lfgOptions = 0;
    std::vector<std::uint32_t> _previousDemand;
    PveControlFence _claimedControl;
    std::unique_ptr<ScopedLfgObserver> _lfgObserver;
    bool _nativeProposalPrepared = false;
    std::uint32_t _nativeProposalId = 0;
    bool _ownsOrcRace = false;
    bool _ownsHumanRace = false;
};

TEST_F(PveNativeRunBridgeTest, MissingLeaderIsRejectedBeforeAnyNativeCoreMutation)
{
    auto proposal = _proposal;
    proposal.LeaderGuid = 0;
    PveGroupOperation operation{Testing::Id(220), PveGroupOperationKind::CreateGroup, _proposal.LeaderGuid};
    auto result = _bridge.ApplyGroupOperationDetailed(proposal, operation, 0);
    EXPECT_EQ(result.Outcome, PveGroupNativeOutcome::NotApplied);
    EXPECT_EQ(result.Group, 0u);
    for (auto* player : _players)
        EXPECT_FALSE(player->GetGroup());
}

TEST_F(PveNativeRunBridgeTest, ARejectedNativeFormationPolicyCannotReserveCurrentActors)
{
    ASSERT_TRUE(_bridge.Validate(_proposal, 0, _run.Capture(), _now));
    std::uint32_t calls = 0;
    PveNativeRunBridge guarded([](Player*) { return true; },
                               [&](PveRunProposal const& current)
                               {
                                   ++calls;
                                   EXPECT_EQ(current.LeaderGuid, _proposal.LeaderGuid);
                                   return false;
                               });
    EXPECT_FALSE(guarded.Validate(_proposal, 0, _run.Capture(), _now));
    EXPECT_EQ(calls, 1u);
}

TEST_F(PveNativeRunBridgeTest, DefaultFormationPolicyRequiresNativeMapDifficultyAndBindEvidence)
{
    ASSERT_TRUE(_bridge.Validate(_proposal, 0, _run.Capture(), _now));
    PveNativeRunBridge guarded([](Player*) { return true; });
    EXPECT_FALSE(guarded.Validate(_proposal, 0, _run.Capture(), _now));
}

TEST_F(PveNativeRunBridgeTest, FormationRejectsOpposingFactionsWhenTheNativeGroupPolicyDisallowsThem)
{
    for (auto* player : _players)
        player->SetFactionForRace(RACE_HUMAN);
    ASSERT_EQ(_players.front()->GetTeamId(), TEAM_ALLIANCE);
    ASSERT_TRUE(_bridge.Validate(_proposal, 0, _run.Capture(), _now));
    _players.back()->SetFactionForRace(RACE_ORC);
    ASSERT_EQ(_players.back()->GetTeamId(), TEAM_HORDE);
    EXPECT_FALSE(_bridge.Validate(_proposal, 0, _run.Capture(), _now));
}

TEST_F(PveNativeRunBridgeTest, FormationFollowsTheNativeCrossFactionGroupConfiguration)
{
    for (auto* player : _players)
        player->SetFactionForRace(RACE_HUMAN);
    ASSERT_EQ(_players.front()->GetTeamId(), TEAM_ALLIANCE);
    _players.back()->SetFactionForRace(RACE_ORC);
    ASSERT_EQ(_players.back()->GetTeamId(), TEAM_HORDE);
    EXPECT_FALSE(_bridge.Validate(_proposal, 0, _run.Capture(), _now));
    ON_CALL(*GetWorldMock(), getBoolConfig(CONFIG_ALLOW_TWO_SIDE_INTERACTION_GROUP)).WillByDefault(Return(true));
    EXPECT_TRUE(_bridge.Validate(_proposal, 0, _run.Capture(), _now));
}

TEST_F(PveNativeRunBridgeTest, ACurrentRegisteredCohortBindsItsNativeSessionsAiInstancesAndPublishedFacts)
{
    auto permit = _bridge.Validate(_proposal, 0, _run.Capture(), _now);
    ASSERT_TRUE(permit);
    EXPECT_TRUE(permit->IsValid());
    EXPECT_FALSE(_bridge.Validate(_proposal, 0, _run.Capture(), _now + PveReadinessStore::MaximumAge + 1));
}

TEST_F(PveNativeRunBridgeTest, DefaultEligibilityRejectsPlayersOutsideTheActualRandomBotPool)
{
    PveNativeRunBridge native;
    EXPECT_FALSE(native.Validate(_proposal, 0, _run.Capture(), _now));
}

TEST_F(PveNativeRunBridgeTest, ChangedSessionAiEpochAndHumanClientOriginCannotAdoptTheCapturedAdmission)
{
    auto changed = _proposal;
    ++changed.Reservation.Participants.front().SessionEpoch;
    EXPECT_FALSE(_bridge.Validate(changed, 0, _run.Capture(), _now));
    changed = _proposal;
    ++changed.Reservation.Participants.front().AiEpoch;
    EXPECT_FALSE(_bridge.Validate(changed, 0, _run.Capture(), _now));
    _players.front()->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    EXPECT_FALSE(_bridge.Validate(_proposal, 0, _run.Capture(), _now));
}

TEST_F(PveNativeRunBridgeTest, OwnerRevocationStopsTheBoundPermitAndCannotBeReplacedByNewCopiedFacts)
{
    auto permit = _bridge.Validate(_proposal, 0, _run.Capture(), _now);
    ASSERT_TRUE(permit);
    _ais.front()->GetSupportState().Revoke(SupportReason::StaleControl);
    EXPECT_FALSE(permit->IsValid());
    EXPECT_FALSE(_bridge.Validate(_proposal, 0, _run.Capture(), _now));
}

TEST_F(PveNativeRunBridgeTest, ObservedNativeGroupMustHaveTheExactLeaderAndNoUnexpectedMembers)
{
    _group = std::make_unique<BindingGroup>(_players.front());
    _players.front()->SetGroup(_group.get(), 0);
    sGroupMgr->AddGroup(_group.get());
    auto guid = _group->GetGUID().GetRawValue();
    EXPECT_FALSE(_bridge.Validate(_proposal, 0, _run.Capture(), _now));
    EXPECT_TRUE(_bridge.ObserveGroup(_proposal, guid));
    auto permit = _bridge.Validate(_proposal, guid, _run.Capture(), _now);
    ASSERT_TRUE(permit);
    _group->SetFixtureRole(_players.front()->GetGUID(), lfg::PLAYER_ROLE_TANK);
    EXPECT_TRUE(_bridge.Validate(_proposal, guid, _run.Capture(), _now));
    EXPECT_FALSE(permit->IsValid());
    _group->AddUnexpected(ObjectGuid::Create<HighGuid::Player>(930099));
    EXPECT_FALSE(_bridge.ObserveGroup(_proposal, guid));
    EXPECT_FALSE(_bridge.Validate(_proposal, guid, _run.Capture(), _now));
}

TEST_F(PveNativeRunBridgeTest, NativeMembershipAndRoleObservationsRequireBothSlotsAndLiveGroupReferences)
{
    _group = std::make_unique<BindingGroup>(_players.front());
    _players.front()->SetGroup(_group.get(), 0);
    sGroupMgr->AddGroup(_group.get());
    auto guid = _group->GetGUID().GetRawValue();
    PveGroupOperation create{Testing::Id(100), PveGroupOperationKind::CreateGroup, _proposal.LeaderGuid};
    EXPECT_TRUE(_bridge.ObserveGroupOperation(_proposal, create, guid));
    PveGroupOperation configure{Testing::Id(101), PveGroupOperationKind::ConfigureMember, _proposal.LeaderGuid};
    EXPECT_FALSE(_bridge.ObserveGroupOperation(_proposal, configure, guid));
    _group->SetFixtureRole(_players.front()->GetGUID(), lfg::PLAYER_ROLE_TANK);
    EXPECT_TRUE(_bridge.ObserveGroupOperation(_proposal, configure, guid));
    auto member = _players[1]->GetGUID();
    PveGroupOperation join{Testing::Id(102), PveGroupOperationKind::JoinMember, member.GetRawValue()};
    EXPECT_FALSE(_bridge.ObserveGroupOperation(_proposal, join, guid));
    _group->AddUnexpected(member);
    EXPECT_FALSE(_bridge.ObserveGroupOperation(_proposal, join, guid));
    EXPECT_FALSE(_bridge.Validate(_proposal, guid, _run.Capture(), _now));
    EXPECT_FALSE(_bridge.ApplyGroupOperation(_proposal, join, guid));
    _players[1]->SetGroup(_group.get(), 0);
    EXPECT_TRUE(_bridge.ObserveGroupOperation(_proposal, join, guid));
    EXPECT_FALSE(_bridge.ObserveGroupOperation(_proposal, create, guid));
}

TEST_F(PveNativeRunBridgeTest, NativeLeaderAndGroupDifficultyMustMatchTheRequestedRunAndRevokeOldRosterCurrency)
{
    ASSERT_EQ(_players.front()->GetDungeonDifficulty(), DUNGEON_DIFFICULTY_NORMAL);
    auto heroic = _proposal;
    heroic.Reservation.Run.Difficulty = DUNGEON_DIFFICULTY_HEROIC;
    EXPECT_FALSE(_bridge.Validate(heroic, 0, _run.Capture(), _now));
    _group = std::make_unique<BindingGroup>(_players.front());
    _players.front()->SetGroup(_group.get(), 0);
    sGroupMgr->AddGroup(_group.get());
    auto guid = _group->GetGUID().GetRawValue();
    auto normal = _bridge.Validate(_proposal, guid, _run.Capture(), _now);
    ASSERT_TRUE(normal);
    _players.front()->SetDungeonDifficulty(DUNGEON_DIFFICULTY_HEROIC);
    EXPECT_FALSE(_bridge.Validate(heroic, guid, _run.Capture(), _now));
    _group->SetFixtureDifficulty(DUNGEON_DIFFICULTY_HEROIC);
    EXPECT_TRUE(_bridge.Validate(heroic, guid, _run.Capture(), _now));
    EXPECT_FALSE(normal->IsValid());
    EXPECT_FALSE(_bridge.ObserveGroup(_proposal, guid));
}

TEST_F(PveNativeRunBridgeTest, AnUnknownNativeBuildCannotAuthorizeTheOriginallyAssignedTank)
{
    auto& store = PveReadinessStore::Instance();
    auto const& captured = _proposal.Actors.front();
    auto now = _now + PveReadinessStore::SampleInterval;
    auto ticket = store.Begin(captured.Ticket.Actor, now);
    ASSERT_TRUE(ticket);
    auto changed = captured;
    changed.Ticket = *ticket;
    changed.CandidateRole = Role::Unknown;
    ASSERT_TRUE(store.Publish(changed, now));
    EXPECT_FALSE(_bridge.Validate(_proposal, 0, _run.Capture(), now));
}

TEST_F(PveNativeRunBridgeTest, ASoloHealerBuildCanFormAGroupBeforeItsCombatStrategyChanges)
{
    auto& store = PveReadinessStore::Instance();
    auto const& captured = _proposal.Actors[1];
    auto now = _now + PveReadinessStore::SampleInterval;
    auto ticket = store.Begin(captured.Ticket.Actor, now);
    ASSERT_TRUE(ticket);
    auto changed = captured;
    changed.Ticket = *ticket;
    changed.AiRoleMask = STRATEGY_TYPE_DPS;
    ASSERT_EQ(changed.CandidateRole, Role::Healer);
    ASSERT_TRUE(store.Publish(changed, now));
    EXPECT_TRUE(_bridge.Validate(_proposal, 0, _run.Capture(), now));
}

TEST_F(PveNativeRunBridgeTest, AChangedNativeBuildCannotKeepItsFormerHealerAssignment)
{
    auto& store = PveReadinessStore::Instance();
    auto const& captured = _proposal.Actors[1];
    auto now = _now + PveReadinessStore::SampleInterval;
    auto ticket = store.Begin(captured.Ticket.Actor, now);
    ASSERT_TRUE(ticket);
    auto changed = captured;
    changed.Ticket = *ticket;
    changed.CandidateRole = Role::Damage;
    ASSERT_TRUE(store.Publish(changed, now));
    EXPECT_FALSE(_bridge.Validate(_proposal, 0, _run.Capture(), now));
}

TEST_F(PveNativeRunBridgeTest, FormationOwnerWaitsForANewMapSnapshotWithoutReusingRetiredReadiness)
{
    auto& store = PveReadinessStore::Instance();
    auto const captured = _proposal.Actors.front();
    auto& state = _ais.front()->GetSupportState();
    auto owner = _bridge.ValidateFormationOwner(_proposal, 0, _run.Capture(), _now);
    ASSERT_TRUE(owner);
    state.InvalidateContext(SupportReason::StaleContext);
    store.MarkDirty(captured.Ticket.Actor.Guid);
    EXPECT_TRUE(owner->IsValid());
    EXPECT_FALSE(captured.Authority->load());
    EXPECT_FALSE(_bridge.Validate(_proposal, 0, _run.Capture(), _now + 1));
    EXPECT_FALSE(_bridge.RefreshFormationActors(_proposal, 0, _run.Capture(), _now + 1));
    auto ticket = store.Begin(captured.Ticket.Actor, _now + 1);
    ASSERT_TRUE(ticket);
    auto changed = captured;  // This fixture supplies role facts; actual native builds have separate coverage.
    changed.Ticket = *ticket;
    changed.Authority = state.CapturePveAuthority();
    changed.AiSpatialEpoch = state.SpatialEpoch();
    ASSERT_TRUE(store.Publish(changed, _now + 1));
    auto actors = _bridge.RefreshFormationActors(_proposal, 0, _run.Capture(), _now + 1);
    ASSERT_TRUE(actors);
    auto refreshed = _proposal;
    refreshed.Actors = *actors;
    EXPECT_TRUE(_bridge.Validate(refreshed, 0, _run.Capture(), _now + 1));
    EXPECT_NE(refreshed.Actors.front().Authority, captured.Authority);
    EXPECT_EQ(refreshed.Actors.front().ControlAuthority, captured.ControlAuthority);
    state.Revoke(SupportReason::StaleControl);
    EXPECT_FALSE(owner->IsValid());
    EXPECT_FALSE(_bridge.ValidateFormationOwner(refreshed, 0, _run.Capture(), _now + 1));
}

TEST_F(PveNativeRunBridgeTest, ManualCombatRoleChangesStillRevokeFormationOwnership)
{
    ASSERT_FALSE(_ais.front()->ContainsStrategy(STRATEGY_TYPE_TANK, BOT_STATE_COMBAT));
    auto owner = _bridge.ValidateFormationOwner(_proposal, 0, _run.Capture(), _now);
    ASSERT_TRUE(owner && owner->IsValid());
    _ais.front()->ChangeStrategy("+tank assist", BOT_STATE_COMBAT);
    ASSERT_TRUE(_ais.front()->ContainsStrategy(STRATEGY_TYPE_TANK, BOT_STATE_COMBAT));
    EXPECT_FALSE(owner->IsValid());
    EXPECT_FALSE(_bridge.ValidateFormationOwner(_proposal, 0, _run.Capture(), _now));
    EXPECT_FALSE(_bridge.RefreshFormationActors(_proposal, 0, _run.Capture(), _now));
}

TEST_F(PveNativeRunBridgeTest, FreshFormationFactsCannotCrossLocationSpecOrLogicalControlIdentity)
{
    auto& store = PveReadinessStore::Instance();
    auto const captured = _proposal.Actors.front();
    for (unsigned variant = 0; variant < 8; ++variant)
    {
        SCOPED_TRACE(variant);
        auto now = _now + variant + 1;
        store.MarkDirty(captured.Ticket.Actor.Guid);
        auto ticket = store.Begin(captured.Ticket.Actor, now);
        ASSERT_TRUE(ticket);
        auto changed = captured;  // Supplied source-fence facts, not native combat capacity.
        changed.Ticket = *ticket;
        switch (variant)
        {
            case 0:
                ++changed.MapId;
                break;
            case 1:
                ++changed.InstanceId;
                break;
            case 2:
                ++changed.PhaseMask;
                break;
            case 3:
                changed.ActiveSpec = !changed.ActiveSpec;
                break;
            case 4:
                ++changed.Class;
                break;
            case 5:
                ++changed.Race;
                break;
            case 6:
                ++changed.AiControlEpoch;
                break;
            case 7:
                changed.ControlAuthority = std::make_shared<std::atomic_bool>(true);
                break;
        }
        ASSERT_TRUE(store.Publish(changed, now));
        EXPECT_TRUE(_bridge.ValidateFormationOwner(_proposal, 0, _run.Capture(), now));
        EXPECT_FALSE(_bridge.RefreshFormationActors(_proposal, 0, _run.Capture(), now));
    }
}

TEST_F(PveNativeRunBridgeTest, ACurrentRoleResponseReachesTheNativeWorldHandlerThroughTheExistingQueue)
{
    PrepareRoleCheck();
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    ASSERT_TRUE(LfgRoleCheckAction(_ais.front().get()).Execute(Event()));
    ASSERT_EQ(processor.GetQueueSize(), 1u);
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(processor.GetQueueSize(), 0u);
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed + 1);
    EXPECT_EQ(after.totalOperationsFailed, before.totalOperationsFailed);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped);
}

TEST_F(PveNativeRunBridgeTest, AQueuedRoleResponseCannotOutliveTheActorsCombatRoleChange)
{
    PrepareRoleCheck();
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    ASSERT_TRUE(LfgRoleCheckAction(_ais.front().get()).Execute(Event()));
    auto source = _ais.front()->GetSupportState().CapturePveAuthority();
    ASSERT_TRUE(source);
    _ais.front()->ClearStrategies(BOT_STATE_COMBAT);
    EXPECT_FALSE(source->load());
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped + 1);
}

TEST_F(PveNativeRunBridgeTest, AQueuedRoleResponseCannotMoveToAnotherGroupWithoutActorRevocation)
{
    PrepareRoleCheck();
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    ASSERT_TRUE(LfgRoleCheckAction(_ais.front().get()).Execute(Event()));
    auto source = _ais.front()->GetSupportState().CapturePveAuthority();
    ASSERT_TRUE(source);
    _players.front()->SetGroup(nullptr);
    EXPECT_TRUE(source->load());
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped + 1);
}

TEST_F(PveNativeRunBridgeTest, AQueuedRoleResponseCannotUseAnotherRosterRevisionOfTheSameGroup)
{
    PrepareRoleCheck();
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    ASSERT_TRUE(LfgRoleCheckAction(_ais.front().get()).Execute(Event()));
    auto source = _ais.front()->GetSupportState().CapturePveAuthority();
    ASSERT_TRUE(source);
    GroupRosterStore::Instance().MarkDirty(_group->GetGUID().GetRawValue());
    EXPECT_TRUE(source->load());
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped + 1);
}

TEST_F(PveNativeRunBridgeTest, ACurrentGroupJoinRequestReachesTheNativeHandlerAndRetainsItsDisabledOptionsGate)
{
    PrepareJoin(true);
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    ASSERT_TRUE(LfgJoinAction(_ais.front().get()).Execute(Event()));
    ASSERT_EQ(processor.GetQueueSize(), 1u);
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(processor.GetQueueSize(), 0u);
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed + 1);
    EXPECT_EQ(after.totalOperationsFailed, before.totalOperationsFailed);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped);
    EXPECT_EQ(sLFGMgr->GetState(_players.front()->GetGUID()), lfg::LFG_STATE_NONE);
}

TEST_F(PveNativeRunBridgeTest, AQueuedJoinCannotSubmitAnEarlierCombatRole)
{
    PrepareJoin();
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    ASSERT_TRUE(LfgJoinAction(_ais.front().get()).Execute(Event()));
    auto source = _ais.front()->GetSupportState().CapturePveAuthority();
    _ais.front()->ClearStrategies(BOT_STATE_COMBAT);
    ASSERT_FALSE(source->load());
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped + 1);
}

TEST_F(PveNativeRunBridgeTest, AQueuedSoloJoinCannotBecomeAGroupJoinWithoutAnotherRequest)
{
    PrepareJoin();
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    ASSERT_TRUE(LfgJoinAction(_ais.front().get()).Execute(Event()));
    auto source = _ais.front()->GetSupportState().CapturePveAuthority();
    _group = std::make_unique<BindingGroup>(_players.front());
    _players.front()->SetGroup(_group.get(), 0);
    sGroupMgr->AddGroup(_group.get());
    ASSERT_TRUE(source->load());
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped + 1);
}

TEST_F(PveNativeRunBridgeTest, AQueuedGroupJoinCannotUseAnotherRosterRevision)
{
    PrepareJoin(true);
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    ASSERT_TRUE(LfgJoinAction(_ais.front().get()).Execute(Event()));
    GroupRosterStore::Instance().MarkDirty(_group->GetGUID().GetRawValue());
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped + 1);
}

TEST_F(PveNativeRunBridgeTest, AQueuedJoinCannotActForAGroupAfterItsLeaderChanged)
{
    PrepareJoin(true);
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    ASSERT_TRUE(LfgJoinAction(_ais.front().get()).Execute(Event()));
    _group->SetFixtureLeader(_players.back()->GetGUID());
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped + 1);
}

TEST_F(PveNativeRunBridgeTest, AQueuedJoinHonorsTheCurrentAutomaticJoinConfiguration)
{
    PrepareJoin();
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    ASSERT_TRUE(LfgJoinAction(_ais.front().get()).Execute(Event()));
    sPlayerbotAIConfig.RandomBotJoinLfg = false;
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped + 1);
}

TEST_F(PveNativeRunBridgeTest, AQueuedJoinCannotDriveAnActorWhoseSessionNowHasAHumanClient)
{
    PrepareJoin();
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    ASSERT_TRUE(LfgJoinAction(_ais.front().get()).Execute(Event()));
    _players.front()->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped + 1);
}

TEST_F(PveNativeRunBridgeTest, DungeonDemandIsResolvedOnTheWorldThreadAtDelivery)
{
    PrepareJoin();
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    ASSERT_TRUE(LfgJoinAction(_ais.front().get()).Execute(Event()));
    sRandomPlayerbotMgr.LfgDungeons[_players.front()->GetTeamId()].clear();
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped + 1);
}

TEST_F(PveNativeRunBridgeTest, AClaimedActorCannotUseAnyLegacyAutomaticLfgProducer)
{
    PrepareJoin();
    ClaimActor();
    auto epoch = _ais.front()->GetSupportState().ControlEpoch();
    _ais.front()->GetAiObjectContext()->GetValue<uint32>("lfg proposal")->Set(930001);
    EXPECT_FALSE(LfgJoinAction(_ais.front().get()).Execute(Event()));
    EXPECT_FALSE(LfgRoleCheckAction(_ais.front().get()).Execute(Event()));
    EXPECT_FALSE(LfgAcceptAction(_ais.front().get()).Execute(Event()));
    EXPECT_FALSE(LfgLeaveAction(_ais.front().get()).Execute(Event()));
    EXPECT_FALSE(LfgTeleportAction(_ais.front().get()).Execute(Event()));
    EXPECT_EQ(_ais.front()->GetSupportState().ControlEpoch(), epoch);
    EXPECT_EQ(_ais.front()->GetAiObjectContext()->GetValue<uint32>("lfg proposal")->Get(), 930001u);
    EXPECT_EQ(PlayerbotWorldThreadProcessor::instance().GetQueueSize(), 0u);
}

TEST_F(PveNativeRunBridgeTest, AJoinAlreadyInTheWorldQueueCannotCrossANewRunClaim)
{
    PrepareJoin();
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    ASSERT_TRUE(LfgJoinAction(_ais.front().get()).Execute(Event()));
    auto source = _ais.front()->GetSupportState().CapturePveAuthority();
    ClaimActor();
    ASSERT_TRUE(source->load());
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped + 1);
}

TEST_F(PveNativeRunBridgeTest, ARoleReplyAlreadyInTheWorldQueueCannotCrossANewRunClaim)
{
    PrepareRoleCheck();
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    ASSERT_TRUE(LfgRoleCheckAction(_ais.front().get()).Execute(Event()));
    auto source = _ais.front()->GetSupportState().CapturePveAuthority();
    ClaimActor();
    ASSERT_TRUE(source->load());
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped + 1);
}

TEST_F(PveNativeRunBridgeTest, RandomMaintenanceCannotHealRegenerateTeleportOrChangeAClaimedActor)
{
    PrepareJoin();
    ClaimActor();
    auto* player = _players.front();
    player->SetMaxHealth(1000);
    player->SetHealth(100);
    auto money = player->GetMoney();
    auto level = player->GetLevel();
    auto epoch = _ais.front()->GetSupportState().ControlEpoch();
    auto& manager = sRandomPlayerbotMgr;
    EXPECT_FALSE(manager.ProcessBot(player));
    manager.Refresh(player);
    manager.Revive(player);
    manager.Randomize(player);
    manager.RandomizeFirst(player);
    manager.RandomizeMin(player);
    manager.RandomTeleportForLevel(player);
    manager.RandomTeleportGrindForLevel(player);
    manager.RandomTeleportForRpg(player);
    manager.ChangeStrategy(player);
    manager.ChangeStrategyOnce(player);
    EXPECT_EQ(player->GetHealth(), 100u);
    EXPECT_EQ(player->GetMoney(), money);
    EXPECT_EQ(player->GetLevel(), level);
    EXPECT_EQ(_ais.front()->GetSupportState().ControlEpoch(), epoch);
}

TEST_F(PveNativeRunBridgeTest, LeaveAndTeleportRequestsUseNativeWorldHandlersWithoutClearingUnitState)
{
    PrepareJoin();
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    _players.front()->AddUnitState(UNIT_STATE_STUNNED | UNIT_STATE_ROOT);
    ASSERT_TRUE(LfgLeaveAction(_ais.front().get()).Execute(Event()));
    ASSERT_TRUE(LfgTeleportAction(_ais.front().get()).Execute(Event()));
    ASSERT_EQ(processor.GetQueueSize(), 2u);
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed + 2);
    EXPECT_EQ(after.totalOperationsFailed, before.totalOperationsFailed);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped);
    EXPECT_TRUE(_players.front()->HasUnitState(UNIT_STATE_STUNNED));
    EXPECT_TRUE(_players.front()->HasUnitState(UNIT_STATE_ROOT));
}

TEST_F(PveNativeRunBridgeTest, QueuedLeaveAndTeleportCannotCrossANewRunClaim)
{
    PrepareJoin();
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    ASSERT_TRUE(LfgLeaveAction(_ais.front().get()).Execute(Event()));
    ASSERT_TRUE(LfgTeleportAction(_ais.front().get()).Execute(Event()));
    ClaimActor();
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped + 2);
}

TEST_F(PveNativeRunBridgeTest, QueuedLeaveAndTeleportCannotMoveFromASoloActorToANewGroup)
{
    PrepareJoin();
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    ASSERT_TRUE(LfgLeaveAction(_ais.front().get()).Execute(Event()));
    ASSERT_TRUE(LfgTeleportAction(_ais.front().get()).Execute(Event()));
    _group = std::make_unique<BindingGroup>(_players.front());
    _players.front()->SetGroup(_group.get(), 0);
    sGroupMgr->AddGroup(_group.get());
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped + 2);
}

TEST_F(PveNativeRunBridgeTest, QueuedLeaveAndTeleportRejectRevokedActorAuthority)
{
    PrepareJoin();
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    ASSERT_TRUE(LfgLeaveAction(_ais.front().get()).Execute(Event()));
    ASSERT_TRUE(LfgTeleportAction(_ais.front().get()).Execute(Event()));
    _ais.front()->GetSupportState().Revoke(SupportReason::StaleControl);
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped + 2);
}

TEST_F(PveNativeRunBridgeTest, QueuedLeaveAndTeleportCannotDriveANewHumanClientSession)
{
    PrepareJoin();
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    ASSERT_TRUE(LfgLeaveAction(_ais.front().get()).Execute(Event()));
    ASSERT_TRUE(LfgTeleportAction(_ais.front().get()).Execute(Event()));
    _players.front()->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped + 2);
}

TEST_F(PveNativeRunBridgeTest, QueuedLeaveAndTeleportRejectAnotherRevisionOfTheSameGroup)
{
    PrepareJoin(true);
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    ASSERT_TRUE(LfgLeaveAction(_ais.front().get()).Execute(Event()));
    ASSERT_TRUE(LfgTeleportAction(_ais.front().get()).Execute(Event()));
    GroupRosterStore::Instance().MarkDirty(_group->GetGUID().GetRawValue());
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped + 2);
}

TEST_F(PveNativeRunBridgeTest, NativeProposalResponseDoesNotResetBeforeTheRestOfTheCohortAnswers)
{
    PrepareNativeProposal();
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    auto source = _ais.front()->GetSupportState().CapturePveAuthority();
    auto epoch = _ais.front()->GetSupportState().ControlEpoch();
    ASSERT_TRUE(LfgAcceptAction(_ais.front().get()).Execute(Event()));
    EXPECT_EQ(_ais.front()->GetSupportState().ControlEpoch(), epoch);
    EXPECT_TRUE(source->load());
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed + 1);
    EXPECT_EQ(after.totalOperationsFailed, before.totalOperationsFailed);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped);
    EXPECT_EQ(sLFGMgr->GetState(_players.front()->GetGUID()), lfg::LFG_STATE_PROPOSAL);
    EXPECT_EQ(_ais.front()->GetSupportState().ControlEpoch(), epoch);
    EXPECT_TRUE(source->load());
    EXPECT_FALSE(_group->isLFGGroup());
}

TEST_F(PveNativeRunBridgeTest, AQueuedProposalResponseCannotCrossANewRunClaim)
{
    PrepareNativeProposal();
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    ASSERT_TRUE(LfgAcceptAction(_ais.front().get()).Execute(Event()));
    ClaimActor();
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped + 1);
}

TEST_F(PveNativeRunBridgeTest, AQueuedProposalResponseCannotActAfterTheNativeProposalEnds)
{
    PrepareNativeProposal();
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    ASSERT_TRUE(LfgAcceptAction(_ais.front().get()).Execute(Event()));
    sLFGMgr->LeaveLfg(_group->GetGUID());
    ASSERT_EQ(sLFGMgr->GetState(_players.front()->GetGUID()), lfg::LFG_STATE_NONE);
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped + 1);
}

TEST_F(PveNativeRunBridgeTest, ACombatEntryHookInvalidatesAnAlreadyQueuedProposalAcceptance)
{
    PrepareNativeProposal();
    ScopedPlayerbotSpellObserver observers;
    ASSERT_TRUE(observers.IsRegistered());
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    ASSERT_TRUE(LfgAcceptAction(_ais.front().get()).Execute(Event()));
    sScriptMgr->OnPlayerEnterCombat(_players.front(), nullptr);
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped + 1);
}

TEST_F(PveNativeRunBridgeTest, ADeadActorsQueuedDeclineUsesTheNativeProposalRemovalWithoutAFreeRevive)
{
    PrepareNativeProposal();
    _players.front()->SetHealth(0);
    _players.front()->setDeathState(DeathState::Corpse);
    ASSERT_TRUE(_players.front()->isDead());
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    ASSERT_TRUE(LfgAcceptAction(_ais.front().get()).Execute(Event()));
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed + 1);
    EXPECT_EQ(sLFGMgr->GetState(_players.front()->GetGUID()), lfg::LFG_STATE_NONE);
    EXPECT_TRUE(_players.front()->isDead());
    EXPECT_EQ(_players.front()->GetHealth(), 0u);
}

TEST_F(PveNativeRunBridgeTest, AProposalIdWithoutItsNativeSourceCannotEnqueueAnAnswer)
{
    PrepareNativeProposal();
    _ais.front()->GetAiObjectContext()->GetValue<uint32>("lfg proposal")->Set(_nativeProposalId + 1);
    EXPECT_FALSE(LfgAcceptAction(_ais.front().get()).Execute(Event()));
    EXPECT_EQ(PlayerbotWorldThreadProcessor::instance().GetQueueSize(), 0u);
}

TEST_F(PveNativeRunBridgeTest, AnOldAnswerCannotCrossANewNativeProposalInTheSameGroup)
{
    PrepareNativeProposal();
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    ASSERT_TRUE(LfgAcceptAction(_ais.front().get()).Execute(Event()));
    auto oldId = _nativeProposalId;
    sLFGMgr->LeaveLfg(_group->GetGUID());
    StartNativeProposal();
    ASSERT_NE(_nativeProposalId, oldId);
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped + 1);
    EXPECT_EQ(sLFGMgr->GetState(_players.front()->GetGUID()), lfg::LFG_STATE_PROPOSAL);
}

TEST_F(PveNativeRunBridgeTest, ASecondQueuedAnswerCannotReplayAnAlreadyAnsweredNativeProposal)
{
    PrepareNativeProposal();
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    ASSERT_TRUE(LfgAcceptAction(_ais.front().get()).Execute(Event()));
    _ais.front()->GetAiObjectContext()->GetValue<uint32>("lfg proposal")->Set(_nativeProposalId);
    ASSERT_TRUE(LfgAcceptAction(_ais.front().get()).Execute(Event()));
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed + 1);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped + 1);
}

TEST_F(PveNativeRunBridgeTest, AQueuedAcceptanceCannotAcceptAfterTheActorDies)
{
    PrepareNativeProposal();
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    ASSERT_TRUE(LfgAcceptAction(_ais.front().get()).Execute(Event()));
    _players.front()->SetHealth(0);
    _players.front()->setDeathState(DeathState::Corpse);
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped + 1);
    EXPECT_EQ(sLFGMgr->GetState(_players.front()->GetGUID()), lfg::LFG_STATE_PROPOSAL);
    EXPECT_TRUE(_players.front()->isDead());
}

TEST_F(PveNativeRunBridgeTest, AHumanPeersNativeAnswerDoesNotInvalidateTheBotsQueuedAnswer)
{
    PrepareNativeProposal();
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    auto actor = CapturePveActor(_players.front(), _ais.front().get());
    auto source = ReadPveLfgProposal(actor, _nativeProposalId, MonotonicNow());
    ASSERT_TRUE(source);
    ASSERT_TRUE(LfgAcceptAction(_ais.front().get()).Execute(Event()));
    _players.back()->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    // Explicit human input is native; the observer must not automate that session.
    sLFGMgr->UpdateProposal(_nativeProposalId, _players.back()->GetGUID(), true);
    EXPECT_TRUE(IsCurrentPveLfgProposal(*source, MonotonicNow()));
    EXPECT_FALSE(LfgAcceptAction(_ais.back().get()).Execute(Event()));
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed + 1);
    EXPECT_TRUE(ObservePveLfgProposalAnswer(*source, true, MonotonicNow()));
    EXPECT_FALSE(IsCurrentPveLfgProposal(*source, MonotonicNow()));
    EXPECT_FALSE(LfgAcceptAction(_ais.front().get()).Execute(Event()));
    EXPECT_EQ(sLFGMgr->GetState(_players.front()->GetGUID()), lfg::LFG_STATE_PROPOSAL);
}

TEST_F(PveNativeRunBridgeTest, NativeProposalSourceExpiresAndCannotBeReboundToANewActorOrRoster)
{
    PrepareNativeProposal();
    auto now = MonotonicNow();
    auto actor = CapturePveActor(_players.front(), _ais.front().get());
    auto source = ReadPveLfgProposal(actor, _nativeProposalId, now);
    ASSERT_TRUE(source);
    EXPECT_FALSE(IsCurrentPveLfgProposal(*source, source->ReceivedAt + 45001));
    auto other = actor;
    ++other.SessionEpoch;
    EXPECT_FALSE(ReadPveLfgProposal(other, _nativeProposalId, now));
    other = actor;
    ++other.AiEpoch;
    EXPECT_FALSE(ReadPveLfgProposal(other, _nativeProposalId, now));
    other = actor;
    other.Human = true;
    other.AiEpoch = 0;
    EXPECT_FALSE(ReadPveLfgProposal(other, _nativeProposalId, now));
    ASSERT_TRUE(LfgAcceptAction(_ais.front().get()).Execute(Event()));
    auto before = PlayerbotWorldThreadProcessor::instance().GetStatistics();
    GroupRosterStore::Instance().MarkDirty(_group->GetGUID().GetRawValue());
    PlayerbotWorldThreadProcessor::instance().Update(50);
    auto after = PlayerbotWorldThreadProcessor::instance().GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped + 1);
}

TEST_F(PveNativeRunBridgeTest, AnActualNativeProposalAnswerPreservesStunAndRoot)
{
    PrepareNativeProposal();
    auto* player = _players.front();
    player->AddUnitState(UNIT_STATE_STUNNED | UNIT_STATE_ROOT);
    auto source = ReadPveLfgProposal(CapturePveActor(player, _ais.front().get()), _nativeProposalId, MonotonicNow());
    ASSERT_TRUE(source);
    ASSERT_TRUE(LfgAcceptAction(_ais.front().get()).Execute(Event()));
    PlayerbotWorldThreadProcessor::instance().Update(50);
    EXPECT_TRUE(ObservePveLfgProposalAnswer(*source, true, MonotonicNow()));
    EXPECT_TRUE(player->HasUnitState(UNIT_STATE_STUNNED));
    EXPECT_TRUE(player->HasUnitState(UNIT_STATE_ROOT));
}

TEST_F(PveNativeRunBridgeTest, ANewControlEpochCannotRefreshAnOlderNativeProposalSource)
{
    PrepareNativeProposal();
    auto oldEpoch = _ais.front()->GetSupportState().ControlEpoch();
    _ais.front()->GetSupportState().Revoke(SupportReason::StaleControl);
    SupportExecutionPolicy::Refresh(*_ais.front());
    ASSERT_NE(_ais.front()->GetSupportState().ControlEpoch(), oldEpoch);
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    ASSERT_TRUE(LfgAcceptAction(_ais.front().get()).Execute(Event()));
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped + 1);
}

TEST_F(PveNativeRunBridgeTest, AChangedCombatRoleCannotAcceptThePreviousNativeTankAssignment)
{
    PrepareNativeProposal();
    _ais.front()->ClearStrategies(BOT_STATE_COMBAT);
    _ais.front()->ChangeStrategy("+dps aoe", BOT_STATE_COMBAT);
    ASSERT_TRUE(_ais.front()->ContainsStrategy(STRATEGY_TYPE_DPS, BOT_STATE_COMBAT));
    ASSERT_FALSE(_ais.front()->ContainsStrategy(STRATEGY_TYPE_TANK, BOT_STATE_COMBAT));
    // A native update after the role change observes the new scalar epochs but retains its tank assignment.
    sLFGMgr->UpdateProposal(_nativeProposalId, _players.back()->GetGUID(), true);
    auto source =
        ReadPveLfgProposal(CapturePveActor(_players.front(), _ais.front().get()), _nativeProposalId, MonotonicNow());
    ASSERT_TRUE(source);
    ASSERT_EQ(source->ControlEpoch, _ais.front()->GetSupportState().ControlEpoch());
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    ASSERT_TRUE(LfgAcceptAction(_ais.front().get()).Execute(Event()));
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped + 1);
}

TEST_F(PveNativeRunBridgeTest, AQueuedRoleAnswerCannotCrossASecondNativeRolecheckInTheSameGroup)
{
    PrepareRoleCheck();
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    ASSERT_TRUE(LfgRoleCheckAction(_ais.front().get()).Execute(Event()));
    sLFGMgr->UpdateRoleCheck(_group->GetGUID());
    StartNativeRoleCheck();
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped + 1);
}

TEST_F(PveNativeRunBridgeTest, ASecondQueuedRoleAnswerCannotReplayItsNativeAcknowledgedSelection)
{
    PrepareRoleCheck();
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    ASSERT_TRUE(LfgRoleCheckAction(_ais.front().get()).Execute(Event()));
    ASSERT_TRUE(LfgRoleCheckAction(_ais.front().get()).Execute(Event()));
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed + 1);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped + 1);
}

TEST_F(PveNativeRunBridgeTest, AQueuedRoleAnswerCannotRunAfterItsNativeRolecheckWasAborted)
{
    PrepareRoleCheck();
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    ASSERT_TRUE(LfgRoleCheckAction(_ais.front().get()).Execute(Event()));
    sLFGMgr->UpdateRoleCheck(_group->GetGUID());
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped + 1);
}

TEST_F(PveNativeRunBridgeTest, AnAlreadyReadyNativeRoleMatchingTheAiCannotBeSubmittedAgain)
{
    PrepareRoleCheck();
    ASSERT_TRUE(LfgRoleCheckAction(_ais.front().get()).Execute(Event()));
    PlayerbotWorldThreadProcessor::instance().Update(50);
    EXPECT_FALSE(LfgRoleCheckAction(_ais.front().get()).Execute(Event()));
    EXPECT_EQ(PlayerbotWorldThreadProcessor::instance().GetQueueSize(), 0u);
}

TEST_F(PveNativeRunBridgeTest, AnotherMembersNativeRoleChoiceDoesNotInvalidateAnAlreadyQueuedRoleAnswer)
{
    PrepareRoleCheck();
    auto& processor = PlayerbotWorldThreadProcessor::instance();
    auto before = processor.GetStatistics();
    ASSERT_TRUE(LfgRoleCheckAction(_ais.front().get()).Execute(Event()));
    sLFGMgr->UpdateRoleCheck(_group->GetGUID(), _players.back()->GetGUID(), lfg::PLAYER_ROLE_DAMAGE);
    processor.Update(50);
    auto after = processor.GetStatistics();
    EXPECT_EQ(after.totalOperationsProcessed, before.totalOperationsProcessed + 1);
    EXPECT_EQ(after.totalOperationsFailed, before.totalOperationsFailed);
    EXPECT_EQ(after.totalOperationsSkipped, before.totalOperationsSkipped);
}

TEST_F(PveNativeRunBridgeTest, FreshProposalIngressCanReadOnlyItsCurrentNativePendingActorSource)
{
    PrepareNativeProposal();
    _ais.front()->GetAiObjectContext()->GetValue<uint32>("lfg proposal")->Set(0);
    auto actor = CapturePveActor(_players.front(), _ais.front().get());
    auto source = ReadLatestPveLfgProposal(actor, MonotonicNow());
    ASSERT_TRUE(source);
    EXPECT_EQ(source->Id, _nativeProposalId);
    EXPECT_FALSE(ReadPveLfgProposal(actor, 0, MonotonicNow()));
    auto changed = actor;
    ++changed.SessionEpoch;
    EXPECT_FALSE(ReadLatestPveLfgProposal(changed, MonotonicNow()));
    auto oldId = source->Id;
    sLFGMgr->LeaveLfg(_group->GetGUID());
    StartNativeProposal();
    EXPECT_FALSE(ReadPveLfgProposal(actor, oldId, MonotonicNow()));
    auto next = ReadLatestPveLfgProposal(actor, MonotonicNow());
    ASSERT_TRUE(next);
    EXPECT_EQ(next->Id, _nativeProposalId);
    EXPECT_NE(next->Id, oldId);
}

TEST(PveLfgDemandTest, EachRandomCategoryIsSubmittedOnItsOwn)
{
    std::vector<PveLfgDemand> demand{{lfg::RANDOM_DUNGEON_NORMAL_WOTLK, PveLfgDemandKind::Random},
                                     {lfg::RANDOM_DUNGEON_HEROIC_WOTLK, PveLfgDemandKind::Random},
                                     {1, PveLfgDemandKind::Party}};
    EXPECT_EQ(SelectPveLfgDemand(demand, 1), std::vector<std::uint32_t>{lfg::RANDOM_DUNGEON_NORMAL_WOTLK});
    EXPECT_EQ(SelectPveLfgDemand(demand, 2), std::vector<std::uint32_t>{lfg::RANDOM_DUNGEON_HEROIC_WOTLK});
}

TEST(PveLfgDemandTest, SpecificPartyDungeonsKeepTheirCombinedCoverageWithoutRaidOrRandomSlots)
{
    std::vector<PveLfgDemand> demand{{261, PveLfgDemandKind::Random},
                                     {30, PveLfgDemandKind::Raid},
                                     {11, PveLfgDemandKind::Party},
                                     {10, PveLfgDemandKind::Party}};
    std::vector<std::uint32_t> expected{10, 11};
    EXPECT_EQ(SelectPveLfgDemand(demand, 0), expected);
    EXPECT_EQ(SelectPveLfgDemand(demand, 1), expected);
}

TEST(PveLfgDemandTest, RaidBrowserSlotsDoNotMixWithPartyDungeons)
{
    std::vector<PveLfgDemand> demand{{261, PveLfgDemandKind::Random},
                                     {31, PveLfgDemandKind::Raid},
                                     {30, PveLfgDemandKind::Raid},
                                     {10, PveLfgDemandKind::Party}};
    std::vector<std::uint32_t> expected{30, 31};
    EXPECT_EQ(SelectPveLfgDemand(demand, 1), expected);
    EXPECT_EQ(SelectPveLfgDemand(demand, 2), expected);
}

TEST(PveLfgDemandTest, DuplicatePlayerDemandAndInputOrderDoNotChangeTheSelectionDomain)
{
    std::vector<PveLfgDemand> demand{{262, PveLfgDemandKind::Random},
                                     {10, PveLfgDemandKind::Party},
                                     {261, PveLfgDemandKind::Random},
                                     {262, PveLfgDemandKind::Random}};
    auto expected = SelectPveLfgDemand(demand, 1);
    ASSERT_EQ(expected, std::vector<std::uint32_t>{261});
    std::reverse(demand.begin(), demand.end());
    EXPECT_EQ(SelectPveLfgDemand(demand, 1), expected);
    EXPECT_TRUE(SelectPveLfgDemand(demand, 3).empty());
}

TEST(PveLfgDemandTest, MissingConflictingOrUnknownDemandCannotProduceASelection)
{
    EXPECT_TRUE(SelectPveLfgDemand({}, 0).empty());
    EXPECT_TRUE(SelectPveLfgDemand({{0, PveLfgDemandKind::Party}}, 0).empty());
    EXPECT_TRUE(SelectPveLfgDemand({{10, PveLfgDemandKind::Unknown}}, 0).empty());
    EXPECT_TRUE(SelectPveLfgDemand({{10, static_cast<PveLfgDemandKind>(255)}}, 0).empty());
    EXPECT_TRUE(SelectPveLfgDemand({{10, PveLfgDemandKind::Party}, {10, PveLfgDemandKind::Random}}, 0).empty());
    EXPECT_TRUE(SelectPveLfgDemand({{10, PveLfgDemandKind::Party}}, 1).empty());
}

TEST(PveLfgDemandTest, AnOversizedBatchIsNotSilentlyTruncatedOrEncodedBeyondNativeCapacity)
{
    std::vector<PveLfgDemand> demand;
    for (std::uint32_t id = 1; id <= 50; ++id)
        demand.push_back({id, PveLfgDemandKind::Party});
    EXPECT_EQ(SelectPveLfgDemand(demand, 0).size(), 50u);
    demand.push_back({51, PveLfgDemandKind::Party});
    EXPECT_TRUE(SelectPveLfgDemand(demand, 0).empty());
    demand.push_back({262, PveLfgDemandKind::Random});
    EXPECT_EQ(SelectPveLfgDemand(demand, 51), std::vector<std::uint32_t>{262});
}
}  // namespace

TEST_F(PveNativeRunBridgeTest, ExactNativeProposalStatusDoesNotReopenAnAnsweredRequestOrAdoptAnotherId)
{
    PrepareNativeProposal();
    auto actor = CapturePveActor(_players.front(), _ais.front().get());
    auto now = MonotonicNow();
    auto pending = ReadLatestPveLfgProposal(actor, now);
    ASSERT_TRUE(pending);
    EXPECT_EQ(pending->SameGroupMembers, 5u);
    EXPECT_FALSE(ReadPveLfgProposalStatus(actor, 0, now));
    EXPECT_FALSE(ReadPveLfgProposalStatus(actor, pending->Id + 1, now));
    auto foreign = actor;
    ++foreign.SessionEpoch;
    EXPECT_FALSE(ReadPveLfgProposalStatus(foreign, pending->Id, now));
    ASSERT_TRUE(LfgAcceptAction(_ais.front().get()).Execute(Event()));
    PlayerbotWorldThreadProcessor::instance().Update(50);
    now = MonotonicNow();
    auto status = ReadPveLfgProposalStatus(actor, pending->Id, now);
    ASSERT_TRUE(status);
    EXPECT_TRUE(status->Answered);
    EXPECT_TRUE(status->Accepted);
    EXPECT_EQ(status->SameGroupMembers, 5u);
    EXPECT_GT(status->Generation, pending->Generation);
    EXPECT_FALSE(ReadPveLfgProposal(actor, pending->Id, now));
    EXPECT_FALSE(ReadLatestPveLfgProposal(actor, now));
    EXPECT_FALSE(IsCurrentPveLfgProposal(*pending, now));
    EXPECT_TRUE(ObservePveLfgProposalAnswer(*pending, true, now));
    EXPECT_FALSE(ReadPveLfgProposalStatus(actor, pending->Id, now + 45001));
}

TEST_F(PveNativeRunBridgeTest, NativePremadeConfirmationRequiresAllFiveProposalRowsToShareItsOwnedGroup)
{
    PrepareNativeProposal();
    // Supplied complete category coverage and binding seal isolate the native proposal-row contract.
    _proposal = Testing::RandomProposal(_proposal.Reservation);
    auto group = _group->GetGUID().GetRawValue();
    auto confirmed = _bridge.PlanRdfOperation(_proposal, group, true, true, MonotonicNow());
    ASSERT_TRUE(confirmed);
    EXPECT_EQ(confirmed->Kind, PveRdfOperationKind::ConfirmQueue);
    auto oldId = _nativeProposalId;
    sLFGMgr->LeaveLfg(_group->GetGUID());
    StartNativeProposal(false);
    EXPECT_NE(_nativeProposalId, oldId);
    auto actor = CapturePveActor(_players.front(), _ais.front().get());
    auto source = ReadLatestPveLfgProposal(actor, MonotonicNow());
    ASSERT_TRUE(source);
    EXPECT_EQ(source->SameGroupMembers, 4u);
    EXPECT_FALSE(ReadPveLfgProposalStatus(actor, oldId, MonotonicNow()));
    EXPECT_FALSE(_bridge.PlanRdfOperation(_proposal, group, true, true, MonotonicNow()));
}

TEST_F(PveNativeRunBridgeTest, ANewerNativeRosterPublicationInsideTheTickDoesNotBackdateTheAckPermit)
{
    _group = std::make_unique<BindingGroup>(_players.front());
    _players.front()->SetGroup(_group.get(), 0);
    sGroupMgr->AddGroup(_group.get());
    auto group = _group->GetGUID().GetRawValue();
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    auto observed = MonotonicNow();
    ASSERT_GT(observed, _now);
    ASSERT_TRUE(PublishWorldGroupRoster(_group.get(), observed));
    auto permit = _bridge.Validate(_proposal, group, _run.Capture(), _now);
    ASSERT_TRUE(permit && permit->IsValid());
    auto roster = GroupRosterStore::Instance().Snapshot(group, MonotonicNow());
    ASSERT_TRUE(roster);
    EXPECT_GE(roster->PublishedAt, observed);
    EXPECT_FALSE(_bridge.Validate(_proposal, group, _run.Capture(), _now + PveReadinessStore::MaximumAge + 1));
}

TEST_F(PveNativeRunBridgeTest, ANewRunCannotTakeOverAnActorsAlreadyActiveMovement)
{
    ASSERT_TRUE(_bridge.Validate(_proposal, 0, _run.Capture(), _now));
    auto* player = _players.front();
    player->AddUnitState(UNIT_STATE_ROAMING_MOVE);
    player->AddUnitMovementFlag(MOVEMENTFLAG_FORWARD);
    EXPECT_FALSE(_bridge.Validate(_proposal, 0, _run.Capture(), _now));
    EXPECT_TRUE(player->HasUnitState(UNIT_STATE_ROAMING_MOVE));
    EXPECT_TRUE(player->HasUnitMovementFlag(MOVEMENTFLAG_FORWARD));
    player->ClearUnitState(UNIT_STATE_ROAMING_MOVE);
    player->RemoveUnitMovementFlag(MOVEMENTFLAG_FORWARD);
    EXPECT_TRUE(_bridge.Validate(_proposal, 0, _run.Capture(), _now));
}

TEST(PveLfgDemandTest, FlexibleHumanRolesAreNotDoubleCountedOrOverwritten)
{
    using namespace PlayerbotPve;
    std::array<std::uint8_t, 4> roles{7, 8, 8, 8};
    EXPECT_TRUE(PveLfgRoleFits(roles, 2));
    EXPECT_TRUE(PveLfgRoleFits(roles, 4));
    EXPECT_FALSE(PveLfgRoleFits(roles, 8));
    roles[0] = 5;
    EXPECT_TRUE(PveLfgRoleFits(roles, 2));
    EXPECT_FALSE(PveLfgRoleFits(roles, 4));
    EXPECT_FALSE(PveLfgRoleFits(roles, 6));
}

TEST(PveLfgDemandTest, FullMalformedOrUnselectedGroupsCannotRequestAnExtraBot)
{
    using namespace PlayerbotPve;
    EXPECT_FALSE(PveLfgRoleFits({}, 8));
    EXPECT_FALSE(PveLfgRoleFits(std::array<std::uint8_t, 5>{2, 4, 8, 8, 8}, 8));
    EXPECT_FALSE(PveLfgRoleFits(std::array<std::uint8_t, 2>{2, 2}, 4));
    EXPECT_FALSE(PveLfgRoleFits(std::array<std::uint8_t, 1>{1}, 2));
    EXPECT_FALSE(PveLfgRoleFits(std::array<std::uint8_t, 1>{24}, 2));
    EXPECT_TRUE(PveLfgRoleFits(std::array<std::uint8_t, 2>{2, 4}, 8));
}
