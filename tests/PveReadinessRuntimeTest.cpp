/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <memory>
#include <sstream>

#include "AiObjectContext.h"
#include "DBCStores.h"
#include "Engine.h"
#include "InstanceScript.h"
#include "LFG.h"
#include "LfgActions.h"
#include "ObjectAccessor.h"
#include "Opcodes.h"
#include "PlayerbotAI.h"
#include "PlayerbotAccess.h"
#include "PlayerbotMgr.h"
#include "PlayerbotNativeSpellObserver.h"
#include "PveContentCatalog.h"
#include "PveReadinessRuntime.h"
#include "PveRunRepository.h"
#include "SpellHistory.h"
#include "SpellInfoTestHelper.h"
#include "SpellMgr.h"
#include "SupportExecutionPolicy.h"

// The core fixture imports testing::Action and testing::Optional. Keep it after the module declarations.
#include "PlayerbotOwnedFixture.h"

using namespace PlayerbotPve;

namespace
{
class VaultSaveProbe : public InstanceScript
{
public:
    explicit VaultSaveProbe(Map* map) : InstanceScript(map) { SetHeaders("VA"); }

protected:
    void WriteSaveDataMore(std::ostringstream& data) override
    {
        // The native Vault stores uint32 slots. Streaming the uint8 enum itself writes control characters.
        data << static_cast<std::uint32_t>(DONE) << ' ' << static_cast<std::uint32_t>(NOT_STARTED) << ' '
             << static_cast<std::uint32_t>(FAIL) << ' ' << static_cast<std::uint32_t>(SPECIAL);
    }
};

class LfgRoleProbe : public LfgJoinAction
{
public:
    using LfgJoinAction::GetRoles;
    using LfgJoinAction::LfgJoinAction;
};

class PveReadinessRuntimeTest : public PlayerbotOwnedFixture
{
protected:
    static std::unique_ptr<PlayerbotAI> CreateAi(Player* player)
    {
        AiObjectContext::BuildAllSharedContexts();
        return std::make_unique<PlayerbotAI>(player);
    }
    static PveReadinessTicket Ticket(Player const* player, PlayerbotAI* ai)
    {
        return {CapturePveActor(player, ai), {574, 1, {}, {}}, 1, 1, MonotonicNow()};
    }
};

struct ReadinessRuntimeConfig
{
    bool Enabled = sPlayerbotAIConfig.Enabled;
    bool Support = sPlayerbotAIConfig.GroupSupportEnabled;
    ReadinessRuntimeConfig()
    {
        sPlayerbotAIConfig.Enabled = true;
        sPlayerbotAIConfig.GroupSupportEnabled = true;
    }
    ~ReadinessRuntimeConfig()
    {
        sPlayerbotAIConfig.Enabled = Enabled;
        sPlayerbotAIConfig.GroupSupportEnabled = Support;
        PveReadinessStore::Instance().Clear();
    }
};

TEST_F(PveReadinessRuntimeTest, NonCombatAndDeadAssistsCannotPublishACombatTankRole)
{
    auto* player = CreateTestPlayer();
    player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
    auto ai = CreateAi(player);
    for (auto state : {BOT_STATE_COMBAT, BOT_STATE_NON_COMBAT, BOT_STATE_DEAD})
        ai->ClearStrategies(state);
    ai->ChangeStrategy("+tank assist", BOT_STATE_NON_COMBAT);
    ai->ChangeStrategy("+tank assist", BOT_STATE_DEAD);
    ASSERT_TRUE(ai->ContainsStrategy(STRATEGY_TYPE_TANK));
    EXPECT_FALSE(ai->ContainsStrategy(STRATEGY_TYPE_TANK, BOT_STATE_COMBAT));
    EXPECT_FALSE(ai->ContainsStrategy(STRATEGY_TYPE_TANK, BOT_STATE_MAX));
    EXPECT_EQ(CapturePveReadiness(*player, ai.get(), Ticket(player, ai.get())).AiRoleMask, 0u);
    LfgRoleProbe role(ai.get());
    EXPECT_EQ(role.GetRoles(), lfg::PLAYER_ROLE_NONE);
    EXPECT_FALSE(role.Execute(Event()));
}

TEST_F(PveReadinessRuntimeTest, AnEngineHasNoRoleBeforeInitializationAndSupportsAnEmptyOwnerlessContext)
{
    Engine engine(nullptr, nullptr);
    EXPECT_FALSE(engine.HasStrategyType(STRATEGY_TYPE_TANK));
    EXPECT_FALSE(engine.HasStrategyType(STRATEGY_TYPE_HEAL));
    EXPECT_FALSE(engine.HasStrategyType(STRATEGY_TYPE_DPS));
    engine.Init();
    EXPECT_FALSE(engine.HasStrategyType(STRATEGY_TYPE_TANK));
    EXPECT_FALSE(engine.HasStrategyType(STRATEGY_TYPE_HEAL));
    EXPECT_FALSE(engine.HasStrategyType(STRATEGY_TYPE_DPS));
}

TEST_F(PveReadinessRuntimeTest, LegacyLfgRolesFollowTheActiveDeathKnightCombatStrategy)
{
    auto* player = CreateTestPlayer();
    player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_DEATH_KNIGHT);
    player->InitRunes();
    player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
    auto ai = CreateAi(player);
    ai->ClearStrategies(BOT_STATE_COMBAT);
    ai->ChangeStrategy("+frost", BOT_STATE_COMBAT);
    ASSERT_TRUE(ai->ContainsStrategy(STRATEGY_TYPE_DPS, BOT_STATE_COMBAT));
    LfgRoleProbe role(ai.get());
    EXPECT_EQ(role.GetRoles(), lfg::PLAYER_ROLE_DAMAGE);
    ai->ClearStrategies(BOT_STATE_COMBAT);
    ai->ChangeStrategy("+blood,+dps assist", BOT_STATE_COMBAT);
    ASSERT_TRUE(ai->ContainsStrategy(STRATEGY_TYPE_TANK, BOT_STATE_COMBAT));
    EXPECT_EQ(role.GetRoles(), lfg::PLAYER_ROLE_TANK);
    auto snapshot = CapturePveReadiness(*player, ai.get(), Ticket(player, ai.get()));
    EXPECT_NE(snapshot.AiRoleMask & STRATEGY_TYPE_TANK, 0u);
    EXPECT_EQ(snapshot.AiRoleMask & STRATEGY_TYPE_HEAL, 0u);
}

TEST_F(PveReadinessRuntimeTest, HealerDpsIsCompatibleButConflictingTankAndHealerRolesStayUnassigned)
{
    auto* player = CreateTestPlayer();
    player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_PRIEST);
    player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
    auto ai = CreateAi(player);
    ai->ClearStrategies(BOT_STATE_COMBAT);
    ai->ChangeStrategy("+heal,+dps assist", BOT_STATE_COMBAT);
    ASSERT_TRUE(ai->ContainsStrategy(STRATEGY_TYPE_HEAL, BOT_STATE_COMBAT));
    LfgRoleProbe role(ai.get());
    EXPECT_EQ(role.GetRoles(), lfg::PLAYER_ROLE_HEALER);
    ai->ChangeStrategy("+tank assist", BOT_STATE_COMBAT);
    ASSERT_TRUE(ai->ContainsStrategy(STRATEGY_TYPE_TANK, BOT_STATE_COMBAT));
    EXPECT_EQ(role.GetRoles(), lfg::PLAYER_ROLE_NONE);
    EXPECT_FALSE(role.Execute(Event()));
}

TEST_F(PveReadinessRuntimeTest, AClientSessionDoesNotReceiveAnAutomaticLfgRoleOrJoin)
{
    auto* player = CreateTestPlayer();
    player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_MAGE);
    player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
    auto ai = CreateAi(player);
    ai->ClearStrategies(BOT_STATE_COMBAT);
    ai->ChangeStrategy("+frost", BOT_STATE_COMBAT);
    ASSERT_TRUE(ai->ContainsStrategy(STRATEGY_TYPE_DPS, BOT_STATE_COMBAT));
    LfgRoleProbe role(ai.get());
    ASSERT_EQ(role.GetRoles(), lfg::PLAYER_ROLE_DAMAGE);
    player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    EXPECT_EQ(role.GetRoles(), lfg::PLAYER_ROLE_NONE);
    EXPECT_FALSE(role.Execute(Event()));
    EXPECT_FALSE(LfgAcceptAction(ai.get()).Execute(Event()));
    EXPECT_FALSE(LfgLeaveAction(ai.get()).Execute(Event()));
    EXPECT_FALSE(LfgTeleportAction(ai.get()).Execute(Event()));
    EXPECT_FALSE(LfgRoleCheckAction(ai.get()).Execute(Event()));
}

TEST_F(PveReadinessRuntimeTest, NativeLfgTeleportRequestsDoNotClearStunAndRoot)
{
    auto* player = CreateTestPlayer();
    player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
    auto ai = CreateAi(player);
    player->AddUnitState(UNIT_STATE_STUNNED | UNIT_STATE_ROOT);
    EXPECT_TRUE(LfgTeleportAction(ai.get()).Execute(Event()));
    EXPECT_TRUE(player->HasUnitState(UNIT_STATE_STUNNED));
    EXPECT_TRUE(player->HasUnitState(UNIT_STATE_ROOT));
}

TEST_F(PveReadinessRuntimeTest, NativeLfgStoredProposalSubmissionDoesNotClearStunAndRoot)
{
    auto* player = CreateTestPlayer();
    player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
    auto ai = CreateAi(player);
    player->SetMaxHealth(1000);
    player->SetHealth(1000);
    ai->GetAiObjectContext()->GetValue<uint32>("lfg proposal")->Set(930001);
    player->AddUnitState(UNIT_STATE_STUNNED | UNIT_STATE_ROOT);
    EXPECT_TRUE(LfgAcceptAction(ai.get()).Execute(Event()));
    EXPECT_TRUE(player->HasUnitState(UNIT_STATE_STUNNED));
    EXPECT_TRUE(player->HasUnitState(UNIT_STATE_ROOT));
}

TEST_F(PveReadinessRuntimeTest, NativeLfgProposalPacketSubmissionDoesNotClearStunAndRoot)
{
    auto* player = CreateTestPlayer();
    player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
    auto ai = CreateAi(player);
    player->SetMaxHealth(1000);
    player->SetHealth(1000);
    WorldPacket packet(SMSG_LFG_PROPOSAL_UPDATE);
    packet << uint32(lfg::RANDOM_DUNGEON_NORMAL_WOTLK) << uint8(0) << uint32(930002);
    player->AddUnitState(UNIT_STATE_STUNNED | UNIT_STATE_ROOT);
    EXPECT_TRUE(LfgAcceptAction(ai.get()).Execute(Event("lfg proposal", packet)));
    EXPECT_TRUE(player->HasUnitState(UNIT_STATE_STUNNED));
    EXPECT_TRUE(player->HasUnitState(UNIT_STATE_ROOT));
}

TEST_F(PveReadinessRuntimeTest, ACombatRoleChangeRevokesPublishedAuthorityBeforeAnotherSampleCanArrive)
{
    ReadinessRuntimeConfig config;
    auto* player = CreateTestPlayer();
    player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
    auto ai = CreateAi(player);
    ai->ClearStrategies(BOT_STATE_COMBAT);
    ai->ChangeStrategy("+dps assist", BOT_STATE_COMBAT);
    SupportExecutionPolicy::Refresh(*ai);
    auto actor = CapturePveActor(player, ai.get());
    auto now = MonotonicNow();
    auto& store = PveReadinessStore::Instance();
    auto generation = store.Request(actor, {574, 1, {}, {}}, now);
    auto ticket = store.Begin(actor, now);
    ASSERT_TRUE(ticket);
    auto sample = CapturePveReadiness(*player, ai.get(), *ticket);
    ASSERT_TRUE(sample.Authority);
    ASSERT_TRUE(store.Publish(sample, now));
    auto permit = PveWritePermit::ForWitnesses({sample.Authority});
    ASSERT_TRUE(permit);
    ai->ChangeStrategy("+tank assist", BOT_STATE_COMBAT);
    EXPECT_FALSE(permit->IsValid());
    EXPECT_FALSE(store.Read(actor, generation, now));
    auto replacement = store.Request(actor, {574, 1, {}, {}}, now + 1);
    EXPECT_NE(replacement, generation);
    auto next = store.Begin(actor, now + 1);
    ASSERT_TRUE(next);
    auto changed = CapturePveReadiness(*player, ai.get(), *next);
    ASSERT_TRUE(changed.Authority);
    EXPECT_GT(changed.AiControlEpoch, sample.AiControlEpoch);
    EXPECT_NE(changed.Authority, sample.Authority);
    EXPECT_TRUE(changed.Authority->load());
    EXPECT_TRUE(store.Publish(changed, now + 1));
    EXPECT_FALSE(permit->IsValid());
}

TEST_F(PveReadinessRuntimeTest, AuxiliaryDpsAndNonCombatAssistsPreserveTheCurrentHealerAuthority)
{
    auto* player = CreateTestPlayer();
    player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_PRIEST);
    player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
    auto ai = CreateAi(player);
    ai->ClearStrategies(BOT_STATE_COMBAT);
    ai->ChangeStrategy("+heal", BOT_STATE_COMBAT);
    SupportExecutionPolicy::Refresh(*ai);
    auto sample = CapturePveReadiness(*player, ai.get(), Ticket(player, ai.get()));
    ASSERT_TRUE(sample.Authority);
    auto permit = PveWritePermit::ForWitnesses({sample.Authority});
    ASSERT_TRUE(permit);
    ai->ChangeStrategy("+dps assist", BOT_STATE_COMBAT);
    EXPECT_TRUE(permit->IsValid());
    ai->ChangeStrategy("+tank assist", BOT_STATE_NON_COMBAT);
    EXPECT_TRUE(permit->IsValid());
    ai->ChangeStrategy("+tank assist", BOT_STATE_COMBAT);
    EXPECT_FALSE(permit->IsValid());
}

TEST_F(PveReadinessRuntimeTest, NativeHealthAndEmptyTalentsDoNotInventAHealerOrRaidReadyGear)
{
    auto* player = CreateTestPlayer();
    auto ai = CreateAi(player);
    player->SetLevel(80);
    player->SetMaxHealth(1000);
    player->SetHealth(800);
    player->SetMaxPower(POWER_MANA, 100);
    player->SetPower(POWER_MANA, 40);
    auto snapshot = CapturePveReadiness(*player, ai.get(), Ticket(player, ai.get()));
    EXPECT_EQ(snapshot.Level, 80u);
    EXPECT_EQ(snapshot.Health, 800u);
    EXPECT_EQ(snapshot.MaximumHealth, 1000u);
    EXPECT_EQ(snapshot.Mana, 40u);
    EXPECT_EQ(snapshot.MaximumMana, 100u);
    EXPECT_FALSE(snapshot.Ticket.Actor.Human);
    EXPECT_EQ(snapshot.Ticket.Actor.AiEpoch, ai->GetInstanceEpoch());
    EXPECT_EQ(snapshot.ActiveTalentPoints, 0u);
    EXPECT_TRUE(snapshot.Talents.empty());
    EXPECT_EQ(snapshot.TalentData, Readiness::Ready);
    EXPECT_EQ(snapshot.Equipment[0].Entry, 0u);
    EXPECT_EQ(snapshot.Spells.size(), SupportAbilityDefinitions.size());
}

TEST_F(PveReadinessRuntimeTest, DifferentSessionOrPlayerCannotFillAnIssuedTicket)
{
    auto* player = CreateTestPlayer();
    auto ai = CreateAi(player);
    auto ticket = Ticket(player, ai.get());
    ++ticket.Actor.SessionEpoch;
    EXPECT_FALSE(CapturePveReadiness(*player, ai.get(), ticket).Ticket.Actor.IsValid());
    auto* other = CreateTestPlayer(2);
    EXPECT_FALSE(CapturePveReadiness(*other, ai.get(), Ticket(player, ai.get())).Ticket.Actor.IsValid());
}

TEST_F(PveReadinessRuntimeTest, NativeLearnedSpellCooldownAndMissingReagentRemainSeparateFacts)
{
    constexpr std::uint32_t spellId = 900032;
    ASSERT_FALSE(sSpellMgr->GetSpellInfo(spellId));
    auto* info = SpellInfoBuilder().WithId(spellId).Build();
    info->Reagent[0] = 17030;
    info->ReagentCount[0] = 1;
    sSpellMgr->SetSpellInfoForTest(spellId, info);
    auto* player = CreateTestPlayer();
    auto ai = CreateAi(player);
    player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
    ASSERT_TRUE(player->addSpell(spellId, SPEC_MASK_ALL, true));
    player->GetSpellHistory()->AddCooldown(spellId, 0, std::chrono::milliseconds(30000));
    auto ticket = Ticket(player, ai.get());
    ticket.Query.Spells = {spellId, spellId + 1};
    ticket.Query.Items = {17030};
    auto snapshot = CapturePveReadiness(*player, ai.get(), ticket);
    ASSERT_EQ(snapshot.Spells.size(), SupportAbilityDefinitions.size() + 2);
    auto const& learned = snapshot.Spells[snapshot.Spells.size() - 2];
    EXPECT_EQ(learned.Knowledge, Readiness::Ready);
    EXPECT_EQ(learned.LearnedSpell, spellId);
    EXPECT_EQ(learned.CooldownRemaining, 30000u);
    EXPECT_EQ(learned.Reagents, Readiness::NotReady);
    EXPECT_EQ(snapshot.Spells.back().Knowledge, Readiness::Unknown);
    ASSERT_EQ(snapshot.Items.size(), 1u);
    EXPECT_EQ(snapshot.Items[0].second, 0u);
    EXPECT_EQ(player->GetSpellHistory()->GetSpellCooldowns().size(), 1u);
    player->GetSpellHistory()->ResetCooldown(spellId, false);
    sSpellMgr->SetSpellInfoForTest(spellId, nullptr);
}

TEST_F(PveReadinessRuntimeTest, PassiveTalentsNeedNoSpellbookEntryAndRemovedOrOffspecRanksDoNotCount)
{
    constexpr std::uint32_t talentId = 920032;
    ASSERT_FALSE(sTalentStore.LookupEntry(talentId));
    auto* entry = new TalentEntry{};
    entry->TalentID = talentId;
    entry->TalentTab = 201;
    entry->RankID = {900032, 900033, 900034, 0, 0};
    sTalentStore.SetEntry(talentId, entry);
    auto* player = CreateTestPlayer();
    auto ai = CreateAi(player);
    auto& talents = const_cast<PlayerTalentMap&>(player->GetTalentMap());
    ASSERT_TRUE(talents.empty());
    talents[900032] = new PlayerTalent{PLAYERSPELL_REMOVED, player->GetActiveSpecMask(), talentId, false};
    talents[900033] = new PlayerTalent{PLAYERSPELL_NEW, player->GetActiveSpecMask(), talentId, false};
    talents[900034] =
        new PlayerTalent{PLAYERSPELL_NEW, static_cast<std::uint8_t>(2 >> player->GetActiveSpec()), talentId, false};
    auto snapshot = CapturePveReadiness(*player, ai.get(), Ticket(player, ai.get()));
    EXPECT_EQ(snapshot.ActiveTalentPoints, 2u);
    EXPECT_EQ(snapshot.TalentData, Readiness::Ready);
    ASSERT_EQ(snapshot.Talents.size(), 1u);
    EXPECT_EQ(snapshot.Talents[0].Spell, 900033u);
    EXPECT_FALSE(player->HasSpell(900033));
    for (auto const& [id, talent] : talents)
        delete talent;
    talents.clear();
    sTalentStore.SetEntry(talentId, nullptr);
}

TEST_F(PveReadinessRuntimeTest, RequestedNativePublicationUsesRegisteredAiAndResetImmediatelyInvalidatesIt)
{
    ReadinessRuntimeConfig config;
    auto* player = CreateTestPlayer(920033);
    AiObjectContext::BuildAllSharedContexts();
    ObjectAccessor::AddObject<Player>(player);
    sPlayerbotsMgr.AddPlayerbotData(player, true);
    std::unique_ptr<PlayerbotAI> ai(sPlayerbotsMgr.GetLifecycleAI(player));
    ASSERT_TRUE(ai);
    auto actor = CapturePveActor(player, ai.get());
    PveReadinessQuery query{574, 1, {}, {}};
    auto& store = PveReadinessStore::Instance();
    ASSERT_NE(store.Request(actor, query, MonotonicNow()), 0u);
    PublishRequestedPveReadiness(player);
    auto generation = store.Request(actor, query, MonotonicNow());
    auto snapshot = store.Read(actor, generation, MonotonicNow());
    ASSERT_TRUE(snapshot);
    EXPECT_EQ(snapshot->AiControlEpoch, ai->GetSupportState().ControlEpoch());
    EXPECT_EQ(snapshot->Ticket.Actor, actor);
    EXPECT_EQ(snapshot->Spells.size(), SupportAbilityDefinitions.size());
    auto permit = PveWritePermit::ForWitnesses({snapshot->Authority});
    ASSERT_TRUE(permit);
    EXPECT_TRUE(permit->IsValid());
    player->AddUnitState(UNIT_STATE_IN_FLIGHT);
    ai->Reset();
    player->ClearUnitState(UNIT_STATE_IN_FLIGHT);
    EXPECT_FALSE(permit->IsValid());
    EXPECT_FALSE(store.Read(actor, generation, MonotonicNow()));
    EXPECT_FALSE(store.Publish(*snapshot, MonotonicNow()));
    ai.reset();
    ObjectAccessor::RemoveObject<Player>(player);
}

TEST_F(PveReadinessRuntimeTest, AnUnregisteredHeadlessPlayerCannotFillABotRequest)
{
    ReadinessRuntimeConfig config;
    auto* player = CreateTestPlayer(920034);
    auto ai = CreateAi(player);
    auto actor = CapturePveActor(player, ai.get());
    auto& store = PveReadinessStore::Instance();
    auto generation = store.Request(actor, {574, 1, {}, {}}, MonotonicNow());
    ASSERT_NE(generation, 0u);
    PublishRequestedPveReadiness(player);
    EXPECT_FALSE(store.Read(actor, generation, MonotonicNow()));
    EXPECT_FALSE(CapturePveActor(player, nullptr).IsValid());
}

TEST_F(PveReadinessRuntimeTest, AChangedNativeMasterRevokesThePublishedPermitBeforeAnotherReadinessSample)
{
    ReadinessRuntimeConfig config;
    auto* player = CreateTestPlayer(920035);
    auto* master = CreateTestPlayer(920036);
    master->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
    ASSERT_TRUE(PlayerbotAccess::CanUse(master));
    auto ai = CreateAi(player);
    SupportExecutionPolicy::Refresh(*ai);
    auto snapshot = CapturePveReadiness(*player, ai.get(), Ticket(player, ai.get()));
    auto permit = PveWritePermit::ForWitnesses({snapshot.Authority});
    ASSERT_TRUE(permit);
    ai->SetMaster(master);
    ASSERT_EQ(ai->GetMaster(), master);
    EXPECT_FALSE(permit->IsValid());
    SupportExecutionPolicy::Refresh(*ai);
    auto next = CapturePveReadiness(*player, ai.get(), Ticket(player, ai.get()));
    EXPECT_NE(next.Authority, snapshot.Authority);
    auto current = PveWritePermit::ForWitnesses({next.Authority});
    ASSERT_TRUE(current);
    EXPECT_TRUE(current->IsValid());
    ai->SetMaster(master);
    EXPECT_TRUE(current->IsValid());
}

TEST_F(PveReadinessRuntimeTest, NativeAiDestructionRevokesAuthorityWhileTheSnapshotAndPermitRemainAlive)
{
    auto* player = CreateTestPlayer(920037);
    auto ai = CreateAi(player);
    SupportExecutionPolicy::Refresh(*ai);
    auto snapshot = CapturePveReadiness(*player, ai.get(), Ticket(player, ai.get()));
    auto permit = PveWritePermit::ForWitnesses({snapshot.Authority});
    ASSERT_TRUE(permit);
    ai.reset();
    EXPECT_FALSE(permit->IsValid());
    EXPECT_FALSE(snapshot.Authority->load());
}

TEST_F(PveReadinessRuntimeTest, NativeLearnAndBeforeLogoutHooksRevokeAuthorityWithoutAnotherWorldOrMapUpdate)
{
    ReadinessRuntimeConfig config;
    ScopedPlayerbotSpellObserver observers;
    ASSERT_TRUE(observers.IsRegistered());
    auto* player = CreateTestPlayer(920038);
    AiObjectContext::BuildAllSharedContexts();
    ObjectAccessor::AddObject<Player>(player);
    sPlayerbotsMgr.AddPlayerbotData(player, true);
    std::unique_ptr<PlayerbotAI> ai(sPlayerbotsMgr.GetLifecycleAI(player));
    ASSERT_TRUE(ai);
    for (bool logout : {false, true})
    {
        SupportExecutionPolicy::Refresh(*ai);
        auto snapshot = CapturePveReadiness(*player, ai.get(), Ticket(player, ai.get()));
        auto permit = PveWritePermit::ForWitnesses({snapshot.Authority});
        ASSERT_TRUE(permit);
        if (logout)
            sScriptMgr->OnPlayerBeforeLogout(player);
        else
            sScriptMgr->OnPlayerLearnSpell(player, 900032);
        EXPECT_FALSE(permit->IsValid());
    }
}

TEST_F(PveReadinessRuntimeTest, NativeCombatAndResurrectionHooksRevokeReadinessWithoutChangingSupportControl)
{
    ReadinessRuntimeConfig config;
    ScopedPlayerbotSpellObserver observers;
    ASSERT_TRUE(observers.IsRegistered());
    auto* player = CreateTestPlayer(920039);
    ObjectAccessor::AddObject<Player>(player);
    AiObjectContext::BuildAllSharedContexts();
    sPlayerbotsMgr.AddPlayerbotData(player, true);
    std::unique_ptr<PlayerbotAI> ai(sPlayerbotsMgr.GetLifecycleAI(player));
    ASSERT_TRUE(ai);
    for (auto event : {0, 1, 2})
    {
        SupportExecutionPolicy::Refresh(*ai);
        auto snapshot = CapturePveReadiness(*player, ai.get(), Ticket(player, ai.get()));
        auto permit = PveWritePermit::ForWitnesses({snapshot.Authority});
        ASSERT_TRUE(permit);
        auto epoch = ai->GetSupportState().ControlEpoch();
        if (event == 0)
            sScriptMgr->OnPlayerEnterCombat(player, nullptr);
        else if (event == 1)
            sScriptMgr->OnPlayerLeaveCombat(player);
        else
        {
            bool sickness = false;
            sScriptMgr->OnPlayerResurrect(player, 0.5f, sickness);
        }
        EXPECT_FALSE(permit->IsValid());
        EXPECT_EQ(ai->GetSupportState().ControlEpoch(), epoch);
    }
}

TEST_F(PveReadinessRuntimeTest, NativeDeathHookRevokesThePublishedReadinessSourceImmediately)
{
    ReadinessRuntimeConfig config;
    ScopedPlayerbotSpellObserver observers(true);
    ASSERT_TRUE(observers.IsRegistered());
    auto* player = CreateTestPlayer(920040);
    ObjectAccessor::AddObject<Player>(player);
    AiObjectContext::BuildAllSharedContexts();
    sPlayerbotsMgr.AddPlayerbotData(player, true);
    std::unique_ptr<PlayerbotAI> ai(sPlayerbotsMgr.GetLifecycleAI(player));
    ASSERT_TRUE(ai);
    SupportExecutionPolicy::Refresh(*ai);
    auto snapshot = CapturePveReadiness(*player, ai.get(), Ticket(player, ai.get()));
    auto permit = PveWritePermit::ForWitnesses({snapshot.Authority});
    ASSERT_TRUE(permit);
    auto epoch = ai->GetSupportState().ControlEpoch();
    sScriptMgr->OnUnitDeath(player, nullptr);
    EXPECT_FALSE(permit->IsValid());
    EXPECT_EQ(ai->GetSupportState().ControlEpoch(), epoch);
}

TEST_F(PveReadinessRuntimeTest, MapPublicationInvalidatesChangedVitalsBeforeTheOrdinarySampleInterval)
{
    ReadinessRuntimeConfig config;
    auto* player = CreateTestPlayer(920041);
    ObjectAccessor::AddObject<Player>(player);
    AiObjectContext::BuildAllSharedContexts();
    sPlayerbotsMgr.AddPlayerbotData(player, true);
    std::unique_ptr<PlayerbotAI> ai(sPlayerbotsMgr.GetLifecycleAI(player));
    ASSERT_TRUE(ai);
    SupportExecutionPolicy::Refresh(*ai);
    auto actor = CapturePveActor(player, ai.get());
    auto& store = PveReadinessStore::Instance();
    PveReadinessQuery query{574, 1, {}, {}};
    auto generation = store.Request(actor, query, MonotonicNow());
    ASSERT_NE(generation, 0u);
    PublishRequestedPveReadiness(player);
    auto snapshot = store.Read(actor, generation, MonotonicNow());
    ASSERT_TRUE(snapshot);
    auto permit = PveWritePermit::ForWitnesses({snapshot->Authority});
    ASSERT_TRUE(permit);
    PublishRequestedPveReadiness(player);
    EXPECT_TRUE(permit->IsValid());
    EXPECT_EQ(store.Request(actor, query, MonotonicNow()), generation);
    player->SetPlayerFlag(PLAYER_FLAGS_GHOST);
    PublishRequestedPveReadiness(player);
    EXPECT_FALSE(permit->IsValid());
    EXPECT_FALSE(store.Read(actor, generation, MonotonicNow()));
    auto next = store.Request(actor, query, MonotonicNow());
    EXPECT_NE(next, generation);
    auto changed = store.Read(actor, next, MonotonicNow());
    ASSERT_TRUE(changed);
    EXPECT_TRUE(changed->Ghost);
    EXPECT_NE(changed->Authority, snapshot->Authority);
}

TEST_F(PveReadinessRuntimeTest, PublicNativeSerializationProducesTheVaultHeaderAndFourLegacySlots)
{
    auto* player = CreateTestPlayer(920042);
    ASSERT_TRUE(player->GetMap());
    VaultSaveProbe native(player->GetMap());
    auto saved = native.GetSaveData();
    EXPECT_EQ(saved, "V A 3 0 2 4");
    auto states = ParsePveVaultSave(saved);
    ASSERT_TRUE(states);
    EXPECT_EQ(*states, (std::array<std::uint32_t, 4>{DONE, NOT_STARTED, FAIL, SPECIAL}));
}

TEST_F(PveReadinessRuntimeTest, AnUnknownNativeMapCannotProduceAnInstanceCompletionObservation)
{
    auto* player = CreateTestPlayer(920043);
    ASSERT_TRUE(player->GetMap());
    ASSERT_FALSE(FindPveContentProfile(player->GetMapId()));
    InstanceScript native(player->GetMap());
    EXPECT_FALSE(CapturePveContent(native));
}
}  // namespace
