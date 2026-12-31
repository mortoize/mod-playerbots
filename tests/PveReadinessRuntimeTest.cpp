/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <chrono>
#include <cmath>
#include <limits>
#include <memory>
#include <sstream>
#include <thread>

#include "AiObjectContext.h"
#include "BotActivityRuntime.h"
#include "ChooseTargetActions.h"
#include "DBCStores.h"
#include "Engine.h"
#include "GameTime.h"
#include "GenericTriggers.h"
#include "Group.h"
#include "InstanceScript.h"
#include "LFG.h"
#include "LfgActions.h"
#include "MotionMaster.h"
#include "MovementGenerator.h"
#include "ObjectAccessor.h"
#include "Opcodes.h"
#include "PlayerbotAI.h"
#include "PlayerbotAccess.h"
#include "PlayerbotMgr.h"
#include "PlayerbotNativeSpellObserver.h"
#include "PveContentCatalog.h"
#include "PveDamageWorkload.h"
#include "PveHealingTarget.h"
#include "PveNativeWorldport.h"
#include "PveNpcCombatInput.h"
#include "PveReadinessRuntime.h"
#include "PveRunMapStore.h"
#include "PveRunRepository.h"
#include "PveRunRuntime.h"
#include "PveUkForgeHealing.h"
#include "PveUkWeaponsmithWindow.h"
#include "ScriptMgr.h"
#include "SmartAI.h"
#include "SmartScript.h"
#include "Spell.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SpellHistory.h"
#include "SpellInfoTestHelper.h"
#include "SpellMgr.h"
#include "SupportAttackInterval.h"
#include "SupportCapability.h"
#include "SupportCriticalHealStage.h"
#include "SupportDirectHealStage.h"
#include "SupportDirectHealTakenStage.h"
#include "SupportExecutionPolicy.h"
#include "SupportHealHealthStage.h"
#include "SupportHealingPercent.h"
#include "SupportMageDamageDoneStage.h"
#include "SupportMageDamagePercent.h"
#include "SupportMageDamageTakenStage.h"
#include "SupportNativeAttackPower.h"
#include "SupportNativeDamagePower.h"
#include "SupportNativeHealingPower.h"
#include "TargetlessHealing.h"
#include "Util.h"
#include "World.h"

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

class ActivityFixtureGroup : public Group
{
public:
    explicit ActivityFixtureGroup(std::span<Player* const> members) : _members(members.begin(), members.end())
    {
        m_guid = ObjectGuid::Create<HighGuid::Group>(920045);
        m_leaderGuid = members.front()->GetGUID();
        for (auto* player : members)
        {
            MemberSlot slot;
            slot.guid = player->GetGUID();
            slot.group = slot.flags = slot.roles = 0;
            m_memberSlots.push_back(slot);
            player->SetGroup(this, 0);
        }
    }

    ~ActivityFixtureGroup()
    {
        for (auto* player : _members)
            player->SetGroup(nullptr);
    }

private:
    std::vector<Player*> _members;
};

class PveReadinessRuntimeTest : public PlayerbotOwnedFixture
{
protected:
    static std::unique_ptr<PlayerbotAI> CreateAi(Player* player)
    {
        if (player->GetSession()->GetSessionOrigin() == SessionOrigin::Unknown)
            player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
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

TEST_F(PveReadinessRuntimeTest, DefenseObservationIncludesTheActualNativeRatingConversion)
{
    constexpr uint32 ratingIndex = CR_DEFENSE_SKILL * GT_MAX_LEVEL + 80 - 1;
    constexpr uint32 classIndex = (CLASS_WARRIOR - 1) * GT_MAX_RATING + CR_DEFENSE_SKILL + 1;
    ASSERT_FALSE(sGtCombatRatingsStore.LookupEntry(ratingIndex));
    ASSERT_FALSE(sGtOCTClassCombatRatingScalarStore.LookupEntry(classIndex));
    bool const addSkill = !sSkillLineStore.LookupEntry(SKILL_DEFENSE);
    struct RatingRows
    {
        bool AddedSkill = false;
        ~RatingRows()
        {
            if (AddedSkill)
                sSkillLineStore.SetEntry(SKILL_DEFENSE, nullptr);
            sGtCombatRatingsStore.SetEntry(ratingIndex, nullptr);
            sGtOCTClassCombatRatingScalarStore.SetEntry(classIndex, nullptr);
        }
    } cleanup{addSkill};
    if (addSkill)
    {
        auto* skill = new SkillLineEntry{};
        skill->id = SKILL_DEFENSE;
        skill->categoryId = SKILL_CATEGORY_WEAPON;
        sSkillLineStore.SetEntry(SKILL_DEFENSE, skill);
    }
    auto* rating = new GtCombatRatingsEntry{};
    rating->ratio = 2.0f;
    sGtCombatRatingsStore.SetEntry(ratingIndex, rating);
    auto* scalar = new GtOCTClassCombatRatingScalarEntry{};
    scalar->ratio = 1.0f;
    sGtOCTClassCombatRatingScalarStore.SetEntry(classIndex, scalar);
    auto* player = CreateTestPlayer();
    player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_WARRIOR);
    player->SetLevel(80);
    player->SetSkill(SKILL_DEFENSE, 0, 400, 400);
    player->SetUInt32Value(static_cast<uint16>(PLAYER_FIELD_COMBAT_RATING_1) + CR_DEFENSE_SKILL, 280);
    ASSERT_EQ(player->GetSkillValue(SKILL_DEFENSE), 400u);
    ASSERT_EQ(player->GetDefenseSkillValue(), 540u);
    auto observed = CapturePveReadiness(*player, nullptr, Ticket(player, nullptr));
    EXPECT_EQ(observed.DefenseSkill, 540u);
    player->SetUInt32Value(static_cast<uint16>(PLAYER_FIELD_COMBAT_RATING_1) + CR_DEFENSE_SKILL, 0);
    observed = CapturePveReadiness(*player, nullptr, Ticket(player, nullptr));
    EXPECT_EQ(observed.DefenseSkill, 400u);
}

TEST_F(PveReadinessRuntimeTest, FreeBotPoolRequiresAHeadlessSessionBetweenWorldports)
{
    EXPECT_FALSE(IsPvePoolSessionAvailable(nullptr));
    auto* player = CreateTestPlayer();
    auto* session = player->GetSession();
    session->SetSessionOrigin(SessionOrigin::Headless);
    ASSERT_TRUE(IsPvePoolSessionAvailable(player));
    player->SetSemaphoreTeleportNear(1);
    EXPECT_FALSE(IsPvePoolSessionAvailable(player));
    player->SetSemaphoreTeleportFar(1);
    player->SetSemaphoreTeleportNear(0);
    EXPECT_FALSE(IsPvePoolSessionAvailable(player));
    player->SetSemaphoreTeleportFar(0);
    EXPECT_TRUE(IsPvePoolSessionAvailable(player));
    session->SetSessionOrigin(SessionOrigin::HumanClient);
    EXPECT_FALSE(IsPvePoolSessionAvailable(player));
    session->SetSessionOrigin(SessionOrigin::Unknown);
    EXPECT_FALSE(IsPvePoolSessionAvailable(player));
    session->SetSessionOrigin(SessionOrigin::Headless);
    player->RemoveFromWorld();
    EXPECT_FALSE(IsPvePoolSessionAvailable(player));
    player->AddToWorld();
    EXPECT_TRUE(IsPvePoolSessionAvailable(player));
}

TEST_F(PveReadinessRuntimeTest, WorldMaintenanceRetiresExpiredRequestsWhileAutonomousRunsAreDisabled)
{
    ReadinessRuntimeConfig config;
    auto& store = PveReadinessStore::Instance();
    auto* player = CreateTestPlayer();
    player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    auto actor = CapturePveActor(player, nullptr);
    auto now = MonotonicNow();
    ASSERT_GT(now, PveReadinessStore::RequestLifetime);
    ASSERT_NE(store.Request(actor, {574, 1, {}, {}}, now - PveReadinessStore::RequestLifetime), 0u);
    ASSERT_TRUE(store.HasRequests());
    auto enabled = sPlayerbotAIConfig.AutonomousPveEnabled;
    sPlayerbotAIConfig.AutonomousPveEnabled = false;
    UpdateAutonomousPveRuns();
    // An earlier world tick can have used the maintenance interval already.
    if (store.HasRequests())
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(PveReadinessStore::SampleInterval + 1));
        UpdateAutonomousPveRuns();
    }
    sPlayerbotAIConfig.AutonomousPveEnabled = enabled;
    EXPECT_FALSE(store.HasRequests());
    EXPECT_FALSE(store.MayObserve(actor.Guid, MonotonicNow()));
}

TEST_F(PveReadinessRuntimeTest, FormalSessionOriginControlsHumanAndBotReadinessIdentity)
{
    auto* player = CreateTestPlayer();
    auto ai = CreateAi(player);
    auto bot = CapturePveActor(player, ai.get());
    ASSERT_TRUE(bot.IsValid());
    EXPECT_FALSE(bot.Human);
    EXPECT_EQ(bot.AiEpoch, ai->GetInstanceEpoch());
    EXPECT_FALSE(CapturePveActor(player, nullptr).IsValid());
    player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    auto human = CapturePveActor(player, ai.get());
    ASSERT_TRUE(human.IsValid());
    EXPECT_TRUE(human.Human);
    EXPECT_EQ(human.AiEpoch, 0u);
    EXPECT_EQ(CapturePveActor(player, nullptr), human);
    player->GetSession()->SetSessionOrigin(SessionOrigin::Unknown);
    EXPECT_FALSE(CapturePveActor(player, ai.get()).IsValid());
    EXPECT_FALSE(CapturePveActor(player, nullptr).IsValid());
}

TEST_F(PveReadinessRuntimeTest, WorldActivityTracksFormalHumanUnknownAndBotOriginsWithTheSameNativeSession)
{
    ReadinessRuntimeConfig config;
    auto* bot = CreateTestPlayer(920045, "ActivityBot");
    auto* peer = CreateTestPlayer(920046, "ActivityPeer");
    std::vector<std::unique_ptr<PlayerbotAI>> actors;
    for (auto* player : {bot, peer})
    {
        player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
        ObjectAccessor::AddObject<Player>(player);
        AiObjectContext::BuildAllSharedContexts();
        sPlayerbotsMgr.AddPlayerbotData(player, true);
        actors.emplace_back(sPlayerbotsMgr.GetLifecycleAI(player));
        ASSERT_TRUE(actors.back());
    }
    std::array<Player*, 2> members{bot, peer};
    ActivityFixtureGroup group(members);
    std::uint64_t sequence = 0;
    for (auto origin : {SessionOrigin::HumanClient, SessionOrigin::Unknown, SessionOrigin::Headless})
    {
        peer->GetSession()->SetSessionOrigin(origin);
        // Keep the real producer's two-second timer; no private sampler state is changed.
        std::this_thread::sleep_for(std::chrono::milliseconds(ActivitySampleInterval + 1));
        auto now = MonotonicNow();
        for (auto const& ai : actors)
        {
            // Local map facts are fixture inputs. This case checks native world roster publication.
            BotActivityRecord local;
            local.Identity = CaptureIdentity(ai->GetBot(), ai.get());
            local.SampledAt = now;
            local.Sequence = ++sequence;
            local.Location.Kind = Place::Dungeon;
            local.Alive = true;
            ASSERT_TRUE(BotActivityStore::Instance().Publish(local));
        }
        UpdateWorldActivity();
        auto samples = BotActivityStore::Instance().Snapshot();
        std::erase_if(samples,
                      [&](auto const& entry)
                      {
                          return entry.Identity.Guid != bot->GetGUID().GetRawValue() &&
                                 entry.Identity.Guid != peer->GetGUID().GetRawValue();
                      });
        ASSERT_EQ(samples.size(), 2u);
        for (auto const& entry : samples)
        {
            ASSERT_TRUE(entry.World);
            EXPECT_EQ(entry.World->GroupGuid, group.GetGUID().GetRawValue());
            EXPECT_EQ(entry.World->GroupBots, origin == SessionOrigin::Headless ? 2u : 1u);
            EXPECT_EQ(entry.World->GroupHumans, origin == SessionOrigin::HumanClient ? 1u : 0u);
            EXPECT_EQ(entry.World->GroupUnknown, origin == SessionOrigin::Unknown ? 1u : 0u);
            if (entry.Identity.Guid == peer->GetGUID().GetRawValue())
                EXPECT_EQ(entry.World->Kind, origin == SessionOrigin::HumanClient ? BotKind::Self
                                             : origin == SessionOrigin::Unknown   ? BotKind::Unknown
                                                                                  : BotKind::Controlled);
        }
        auto report = SummarizeActivity(samples, MonotonicNow());
        EXPECT_EQ(report.MixedGroups, origin == SessionOrigin::HumanClient ? 1u : 0u);
        EXPECT_EQ(report.UnknownGroups, origin == SessionOrigin::Unknown ? 1u : 0u);
        EXPECT_EQ(report.BotOnlyGroups, origin == SessionOrigin::Headless ? 1u : 0u);
    }
}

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

TEST_F(PveReadinessRuntimeTest, ActiveCombatStrategiesExposePassiveBehaviorWithoutChangingTheHealerRole)
{
    auto* player = CreateTestPlayer();
    player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_PRIEST);
    auto ai = CreateAi(player);
    ai->ClearStrategies(BOT_STATE_COMBAT);
    ai->ChangeStrategy("+heal,+dps assist", BOT_STATE_COMBAT);
    auto first = CapturePveReadiness(*player, ai.get(), Ticket(player, ai.get()));
    ASSERT_EQ(first.CombatStrategyData, Readiness::Ready);
    ASSERT_NE(first.AiRoleMask & STRATEGY_TYPE_HEAL, 0u);
    // Native priest factory resolves the heal alias to the disc strategy.
    EXPECT_TRUE(std::binary_search(first.CombatStrategies.begin(), first.CombatStrategies.end(), "disc"));
    EXPECT_FALSE(std::binary_search(first.CombatStrategies.begin(), first.CombatStrategies.end(), "passive"));
    ai->ChangeStrategy("+passive", BOT_STATE_COMBAT);
    auto passive = CapturePveReadiness(*player, ai.get(), Ticket(player, ai.get()));
    ASSERT_EQ(passive.CombatStrategyData, Readiness::Ready);
    EXPECT_EQ(passive.AiRoleMask, first.AiRoleMask);
    EXPECT_TRUE(std::binary_search(passive.CombatStrategies.begin(), passive.CombatStrategies.end(), "passive"));
    EXPECT_FALSE(std::binary_search(first.CombatStrategies.begin(), first.CombatStrategies.end(), "passive"));
    ai->ClearStrategies(BOT_STATE_COMBAT);
    auto empty = CapturePveReadiness(*player, ai.get(), Ticket(player, ai.get()));
    EXPECT_EQ(empty.CombatStrategyData, Readiness::Ready);
    EXPECT_TRUE(empty.CombatStrategies.empty());
    player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    auto human = CapturePveReadiness(*player, ai.get(), Ticket(player, ai.get()));
    EXPECT_EQ(human.CombatStrategyData, Readiness::Unknown);
    EXPECT_TRUE(human.CombatStrategies.empty());
}

TEST_F(PveReadinessRuntimeTest, ManaObservationKeepsRecentUseRatesAndWorldScalingSeparate)
{
    auto* player = CreateTestPlayer();
    player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_PRIEST);
    player->SetLevel(80);
    player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
    // Supplied native field/configuration boundary; no spell or performance result is asserted.
    player->SetFloatValue(UNIT_FIELD_POWER_REGEN_FLAT_MODIFIER, 80.0f);
    player->SetFloatValue(UNIT_FIELD_POWER_REGEN_INTERRUPTED_FLAT_MODIFIER, 25.0f);
    ON_CALL(*GetWorldMock(), getRate(RATE_POWER_MANA)).WillByDefault(::testing::Return(2.0f));
    ON_CALL(*GetWorldMock(), getBoolConfig(CONFIG_LOW_LEVEL_REGEN_BOOST)).WillByDefault(::testing::Return(true));
    auto original = CapturePveReadiness(*player, nullptr, Ticket(player, nullptr));
    ASSERT_EQ(original.Combat.Data, Readiness::Ready);
    EXPECT_FLOAT_EQ(original.Combat.ManaRegenPerSecond, 80.0f);
    EXPECT_FLOAT_EQ(original.Combat.ManaRegenInterruptedPerSecond, 25.0f);
    EXPECT_FLOAT_EQ(original.Combat.ManaRegenWorldMultiplier, 2.0f);
    EXPECT_EQ(original.Combat.RecentManaUse, player->IsUnderLastManaUseEffect());
    player->SetLevel(10);
    auto low = CapturePveReadiness(*player, nullptr, Ticket(player, nullptr));
    EXPECT_FLOAT_EQ(low.Combat.ManaRegenWorldMultiplier, 2.812f);
    ON_CALL(*GetWorldMock(), getRate(RATE_POWER_MANA)).WillByDefault(::testing::Return(0.0f));
    auto disabled = CapturePveReadiness(*player, nullptr, Ticket(player, nullptr));
    EXPECT_EQ(disabled.Combat.Data, Readiness::Ready);
    EXPECT_FLOAT_EQ(disabled.Combat.ManaRegenWorldMultiplier, 0.0f);
    player->SetFloatValue(UNIT_FIELD_POWER_REGEN_INTERRUPTED_FLAT_MODIFIER, std::numeric_limits<float>::quiet_NaN());
    EXPECT_EQ(CapturePveReadiness(*player, nullptr, Ticket(player, nullptr)).Combat.Data, Readiness::Unknown);
    EXPECT_FLOAT_EQ(original.Combat.ManaRegenInterruptedPerSecond, 25.0f);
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

TEST_F(PveReadinessRuntimeTest, AnUnbackedStoredLfgProposalCannotSubmitOrClearStunAndRoot)
{
    auto* player = CreateTestPlayer();
    player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
    auto ai = CreateAi(player);
    player->SetMaxHealth(1000);
    player->SetHealth(1000);
    ai->GetAiObjectContext()->GetValue<uint32>("lfg proposal")->Set(930001);
    player->AddUnitState(UNIT_STATE_STUNNED | UNIT_STATE_ROOT);
    EXPECT_FALSE(LfgAcceptAction(ai.get()).Execute(Event()));
    EXPECT_TRUE(player->HasUnitState(UNIT_STATE_STUNNED));
    EXPECT_TRUE(player->HasUnitState(UNIT_STATE_ROOT));
}

TEST_F(PveReadinessRuntimeTest, AnUnbackedLfgProposalPacketCannotSubmitOrClearStunAndRoot)
{
    auto* player = CreateTestPlayer();
    player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
    auto ai = CreateAi(player);
    player->SetMaxHealth(1000);
    player->SetHealth(1000);
    WorldPacket packet(SMSG_LFG_PROPOSAL_UPDATE);
    packet << uint32(lfg::RANDOM_DUNGEON_NORMAL_WOTLK) << uint8(0) << uint32(930002);
    player->AddUnitState(UNIT_STATE_STUNNED | UNIT_STATE_ROOT);
    EXPECT_FALSE(LfgAcceptAction(ai.get()).Execute(Event("lfg proposal", packet)));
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

TEST_F(PveReadinessRuntimeTest, CombatPassiveChangesRevokeAuthorityImmediatelyWithoutChangingTheHealerRole)
{
    ReadinessRuntimeConfig config;
    auto* player = CreateTestPlayer();
    player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_PRIEST);
    auto ai = CreateAi(player);
    ai->ClearStrategies(BOT_STATE_COMBAT);
    ai->ChangeStrategy("+heal,+dps assist", BOT_STATE_COMBAT);
    SupportExecutionPolicy::Refresh(*ai);
    auto actor = CapturePveActor(player, ai.get());
    auto now = MonotonicNow();
    auto& store = PveReadinessStore::Instance();
    auto generation = store.Request(actor, {574, 1, {}, {}}, now);
    auto ticket = store.Begin(actor, now);
    ASSERT_TRUE(ticket);
    auto first = CapturePveReadiness(*player, ai.get(), *ticket);
    ASSERT_TRUE(store.Publish(first, now));
    auto permit = PveWritePermit::ForWitnesses({first.Authority});
    ASSERT_TRUE(permit);
    ai->ChangeStrategy("+passive", BOT_STATE_NON_COMBAT);
    EXPECT_TRUE(permit->IsValid());
    ai->ChangeStrategy("+passive", BOT_STATE_COMBAT);
    ASSERT_FALSE(permit->IsValid());
    EXPECT_FALSE(first.ControlAuthority->load());
    EXPECT_FALSE(store.Read(actor, generation, now));
    auto replacement = store.Request(actor, {574, 1, {}, {}}, now + 1);
    EXPECT_NE(replacement, generation);
    ticket = store.Begin(actor, now + 1);
    ASSERT_TRUE(ticket);
    auto passive = CapturePveReadiness(*player, ai.get(), *ticket);
    EXPECT_EQ(passive.AiRoleMask, first.AiRoleMask);
    EXPECT_GT(passive.AiControlEpoch, first.AiControlEpoch);
    auto nextPermit = PveWritePermit::ForWitnesses({passive.Authority});
    ASSERT_TRUE(nextPermit);
    ai->ChangeStrategy("-passive", BOT_STATE_COMBAT);
    EXPECT_FALSE(nextPermit->IsValid());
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

TEST_F(PveReadinessRuntimeTest, AvailableSupportBudgetRejectsAnActiveSchoolLockWithoutASpellCooldown)
{
    GameTime::UpdateGameTimers();
    constexpr std::uint32_t spellId = 900122;
    ASSERT_FALSE(sSpellMgr->GetSpellInfo(spellId));
    auto* info = SpellInfoBuilder()
                     .WithId(spellId)
                     .WithSchoolMask(SPELL_SCHOOL_MASK_HOLY)
                     .WithDmgClass(SPELL_DAMAGE_CLASS_MAGIC)
                     .Build();
    info->PreventionType = SPELL_PREVENTION_TYPE_SILENCE;
    sSpellMgr->SetSpellInfoForTest(spellId, info);
    struct ReleaseSpell
    {
        ~ReleaseSpell() { sSpellMgr->SetSpellInfoForTest(spellId, nullptr); }
    } cleanup;
    auto* player = CreateTestPlayer();
    player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_PRIEST);
    player->SetLevel(80);
    player->setPowerType(POWER_MANA);
    player->SetCreateMana(1000);
    player->SetMaxPower(POWER_MANA, 1000);
    player->SetPower(POWER_MANA, 1000);
    player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
    ASSERT_TRUE(ForecastAvailableSupportBudget(*player, spellId));
    auto* history = player->GetSpellHistory();
    ASSERT_TRUE(history->IsReady(info));
    ASSERT_FALSE(history->IsSchoolLocked(SPELL_SCHOOL_MASK_HOLY));
    // The core school lock exists independently of a per-spell cooldown. A spell
    // learned after the interruption is not in LockSpellSchool's original spellbook scan.
    history->LockSpellSchool(SPELL_SCHOOL_MASK_HOLY, 5000);
    ASSERT_TRUE(player->addSpell(spellId, SPEC_MASK_ALL, true));
    ASSERT_TRUE(history->IsSchoolLocked(SPELL_SCHOOL_MASK_HOLY));
    ASSERT_FALSE(history->HasCooldown(spellId));
    ASSERT_FALSE(history->IsReady(info));
    EXPECT_FALSE(ForecastAvailableSupportBudget(*player, spellId));
    EXPECT_EQ(ObserveSupportCooldown(*player, *info), 0u);
    EXPECT_TRUE(history->GetSpellCooldowns().empty());
    history->ResetSchoolLockouts();
    EXPECT_TRUE(ForecastAvailableSupportBudget(*player, spellId));
}

TEST_F(PveReadinessRuntimeTest, NativeSchoolObservationMatchesMasksPreventionAndIndependentRelease)
{
    GameTime::UpdateGameTimers();
    constexpr std::uint32_t spellId = 900123;
    ASSERT_FALSE(sSpellMgr->GetSpellInfo(spellId));
    auto* info = SpellInfoBuilder().WithId(spellId).WithSchoolMask(SPELL_SCHOOL_MASK_HOLY).Build();
    info->PreventionType = SPELL_PREVENTION_TYPE_SILENCE;
    sSpellMgr->SetSpellInfoForTest(spellId, info);
    struct ReleaseSpell
    {
        ~ReleaseSpell() { sSpellMgr->SetSpellInfoForTest(spellId, nullptr); }
    } cleanup;
    auto* player = CreateTestPlayer();
    auto* history = player->GetSpellHistory();
    history->LockSpellSchool(SPELL_SCHOOL_MASK_HOLY, 5000);
    std::uint32_t references = 0;
    for (auto mask : {SPELL_SCHOOL_MASK_NORMAL, SPELL_SCHOOL_MASK_HOLY, SPELL_SCHOOL_MASK_FIRE,
                      SPELL_SCHOOL_MASK_NATURE, SPELL_SCHOOL_MASK_FROST, SPELL_SCHOOL_MASK_SHADOW,
                      SPELL_SCHOOL_MASK_ARCANE, SPELL_SCHOOL_MASK_MAGIC, SPELL_SCHOOL_MASK_ALL})
        for (auto prevention :
             {SPELL_PREVENTION_TYPE_NONE, SPELL_PREVENTION_TYPE_SILENCE, SPELL_PREVENTION_TYPE_PACIFY})
        {
            info->SchoolMask = mask;
            info->PreventionType = prevention;
            for (unsigned repeat = 0; repeat < 100; ++repeat)
                EXPECT_EQ(ObserveSupportSchoolAvailability(*player, *info), history->IsReady(info));
            ++references;
        }
    EXPECT_TRUE(history->IsSchoolLocked(SPELL_SCHOOL_MASK_HOLY));
    EXPECT_TRUE(history->GetSpellCooldowns().empty());
    info->SchoolMask = SPELL_SCHOOL_MASK_HOLY;
    info->PreventionType = SPELL_PREVENTION_TYPE_SILENCE;
    EXPECT_EQ(ObserveSupportSchoolAvailability(*player, *info), false);
    history->ResetSchoolLockouts();
    EXPECT_EQ(ObserveSupportSchoolAvailability(*player, *info), true);
    RecordProperty("native_school_reference_combinations", references);
    RecordProperty("native_school_read_only_observations", references * 100);
}

TEST_F(PveReadinessRuntimeTest, NativeSchoolObservationKeepsMalformedOrForeignMetadataUnknown)
{
    GameTime::UpdateGameTimers();
    constexpr std::uint32_t spellId = 900124;
    ASSERT_FALSE(sSpellMgr->GetSpellInfo(spellId));
    auto* info = SpellInfoBuilder().WithId(spellId).WithSchoolMask(SPELL_SCHOOL_MASK_HOLY).Build();
    sSpellMgr->SetSpellInfoForTest(spellId, info);
    struct ReleaseSpell
    {
        ~ReleaseSpell() { sSpellMgr->SetSpellInfoForTest(spellId, nullptr); }
    } cleanup;
    auto* player = CreateTestPlayer();
    auto foreign = SpellInfoBuilder().WithId(spellId).WithSchoolMask(SPELL_SCHOOL_MASK_HOLY).BuildUnique();
    EXPECT_FALSE(ObserveSupportSchoolAvailability(*player, *foreign));
    info->SchoolMask = 0;
    EXPECT_FALSE(ObserveSupportSchoolAvailability(*player, *info));
    info->SchoolMask = 0x80;
    EXPECT_FALSE(ObserveSupportSchoolAvailability(*player, *info));
    info->SchoolMask = SPELL_SCHOOL_MASK_ALL | 0x80;
    EXPECT_FALSE(ObserveSupportSchoolAvailability(*player, *info));
    info->SchoolMask = SPELL_SCHOOL_MASK_HOLY;
    info->PreventionType = SPELL_PREVENTION_TYPE_PACIFY + 1;
    EXPECT_FALSE(ObserveSupportSchoolAvailability(*player, *info));
    info->PreventionType = SPELL_PREVENTION_TYPE_NONE;
    EXPECT_EQ(ObserveSupportSchoolAvailability(*player, *info), true);
}

TEST_F(PveReadinessRuntimeTest, NativeSchoolLockSnapshotKeepsCooldownAndKnowledgeIndependent)
{
    GameTime::UpdateGameTimers();
    constexpr std::uint32_t spellId = 900125;
    ASSERT_FALSE(sSpellMgr->GetSpellInfo(spellId));
    auto* info = SpellInfoBuilder().WithId(spellId).WithSchoolMask(SPELL_SCHOOL_MASK_HOLY).Build();
    info->PreventionType = SPELL_PREVENTION_TYPE_SILENCE;
    sSpellMgr->SetSpellInfoForTest(spellId, info);
    struct ReleaseSpell
    {
        ~ReleaseSpell() { sSpellMgr->SetSpellInfoForTest(spellId, nullptr); }
    } cleanup;
    auto* player = CreateTestPlayer();
    auto ai = CreateAi(player);
    auto* history = player->GetSpellHistory();
    history->LockSpellSchool(SPELL_SCHOOL_MASK_HOLY, 5000);
    ASSERT_TRUE(player->addSpell(spellId, SPEC_MASK_ALL, true));
    auto ticket = Ticket(player, ai.get());
    ticket.Query.Spells = {spellId};
    auto snapshot = CapturePveReadiness(*player, ai.get(), ticket);
    ASSERT_FALSE(snapshot.Spells.empty());
    auto const& fact = snapshot.Spells.back();
    ASSERT_EQ(fact.RequestedSpell, spellId);
    EXPECT_EQ(fact.Knowledge, Readiness::Ready);
    EXPECT_EQ(fact.CooldownRemaining, 0u);
    EXPECT_EQ(fact.SchoolAvailability, Readiness::NotReady);
    history->ResetSchoolLockouts();
    auto released = CapturePveReadiness(*player, ai.get(), ticket);
    EXPECT_EQ(released.Spells.back().SchoolAvailability, Readiness::Ready);
    EXPECT_EQ(fact.SchoolAvailability, Readiness::NotReady);
    EXPECT_TRUE(history->GetSpellCooldowns().empty());
    RecordProperty("native_school_snapshot_independent_cooldown_controls", 1);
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
    player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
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
    ASSERT_TRUE(snapshot.ControlAuthority);
    EXPECT_FALSE(snapshot.ControlAuthority->load());
}

TEST_F(PveReadinessRuntimeTest, NativeLearnAndBeforeLogoutHooksRevokeAuthorityWithoutAnotherWorldOrMapUpdate)
{
    ReadinessRuntimeConfig config;
    ScopedPlayerbotSpellObserver observers;
    ASSERT_TRUE(observers.IsRegistered());
    auto* player = CreateTestPlayer(920038);
    player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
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
    player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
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
    player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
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
    player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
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

TEST_F(PveReadinessRuntimeTest, SpatialReadinessInvalidationDoesNotInventAChangeOfActorOwner)
{
    auto* player = CreateTestPlayer(920090);
    auto ai = CreateAi(player);
    SupportExecutionPolicy::Refresh(*ai);
    auto before = CapturePveReadiness(*player, ai.get(), Ticket(player, ai.get()));
    ASSERT_TRUE(before.Authority && before.Authority->load());
    ASSERT_TRUE(before.ControlAuthority && before.ControlAuthority->load());
    auto control = before.AiControlEpoch;
    ai->GetSupportState().RefreshSpatial({574, 123, 1, 0, 0, 0, 0, 1});
    EXPECT_FALSE(before.Authority->load());
    EXPECT_TRUE(before.ControlAuthority->load());
    EXPECT_EQ(ai->GetSupportState().ControlEpoch(), control);
    EXPECT_GT(ai->GetSupportState().SpatialEpoch(), before.AiSpatialEpoch);
    // A logical owner witness cannot make the already revoked readiness witness valid.
    EXPECT_FALSE(PveWritePermit::ForWitnesses({before.Authority, before.ControlAuthority}));
    EXPECT_TRUE(ai->GetSupportState().SetPaused(true));
    EXPECT_FALSE(before.ControlAuthority->load());
    EXPECT_FALSE(ai->GetSupportState().CaptureControlAuthority());
}

TEST_F(PveReadinessRuntimeTest, AManualNativeResetStillRevokesTheIndependentActorOwnerWitness)
{
    auto* player = CreateTestPlayer(920091);
    auto ai = CreateAi(player);
    SupportExecutionPolicy::Refresh(*ai);
    auto before = CapturePveReadiness(*player, ai.get(), Ticket(player, ai.get()));
    ASSERT_TRUE(before.ControlAuthority && before.ControlAuthority->load());
    auto control = before.AiControlEpoch;
    ai->Reset();
    EXPECT_FALSE(before.Authority->load());
    EXPECT_FALSE(before.ControlAuthority->load());
    EXPECT_GT(ai->GetSupportState().ControlEpoch(), control);
}

TEST_F(PveReadinessRuntimeTest, NativeWorldportOwnerContinuityCannotAdoptAChangedActorControlOrIncompleteAttachment)
{
    PveNativeWorldportProof proof;
    proof.Before = proof.After = {1, 2, 3, false};
    proof.BeforeControlEpoch = proof.AfterControlEpoch = 7;
    proof.RequestedMap = proof.AttachedMap = 574;
    proof.NativeDestinationKnown = proof.InWorld = true;
    proof.Teleporting = proof.Blocked = false;
    ASSERT_TRUE(PreservesPveWorldportOwner(proof));
    using Mutation = std::function<void(PveNativeWorldportProof&)>;
    std::vector<Mutation> changes{
        [](auto& p) { ++p.After.Guid; },        [](auto& p) { ++p.After.SessionEpoch; },
        [](auto& p) { ++p.After.AiEpoch; },     [](auto& p) { p.After.Human = true; },
        [](auto& p) { ++p.AfterControlEpoch; }, [](auto& p) { p.BeforeControlEpoch = 0; },
        [](auto& p) { ++p.AttachedMap; },       [](auto& p) { p.NativeDestinationKnown = false; },
        [](auto& p) { p.InWorld = false; },     [](auto& p) { p.Teleporting = true; },
        [](auto& p) { p.Blocked = true; }};
    for (std::size_t index = 0; index < changes.size(); ++index)
    {
        SCOPED_TRACE(index);
        auto changed = proof;
        changes[index](changed);
        EXPECT_FALSE(PreservesPveWorldportOwner(changed));
    }
    proof.RequestedMap = proof.AttachedMap = 0;  // Eastern Kingdoms is a real native destination.
    EXPECT_TRUE(PreservesPveWorldportOwner(proof));
}

TEST_F(PveReadinessRuntimeTest, WeaponDamagePartsFollowNativeRollsAndPreserveTimersAcrossModifiersAndDisarms)
{
    auto* player = CreateTestPlayer();
    player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_WARRIOR);
    player->SetLevel(80);
    player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
    player->SetInt32Value(UNIT_FIELD_ATTACK_POWER, 1400);
    player->SetInt32Value(UNIT_FIELD_RANGED_ATTACK_POWER, 700);
    std::array mods{UNIT_MOD_DAMAGE_MAINHAND, UNIT_MOD_DAMAGE_OFFHAND, UNIT_MOD_DAMAGE_RANGED};
    unsigned references = 0;
    for (unsigned context = 0; context < 4; ++context)
    {
        SCOPED_TRACE(context);
        player->RemoveUnitFlag(UNIT_FLAG_DISARMED);
        player->RemoveUnitFlag2(UNIT_FLAG2_DISARM_OFFHAND | UNIT_FLAG2_DISARM_RANGED);
        if (context == 1)
            player->SetUnitFlag(UNIT_FLAG_DISARMED);
        if (context == 2)
            player->SetUnitFlag2(UNIT_FLAG2_DISARM_OFFHAND | UNIT_FLAG2_DISARM_RANGED);
        for (std::uint8_t weapon = 0; weapon < MAX_ATTACK; ++weapon)
        {
            auto attack = static_cast<WeaponAttackType>(weapon);
            player->SetAttackTime(attack, 1800 + weapon * 300);
            player->SetBaseWeaponDamage(attack, MINDAMAGE, 11.25f + context);
            player->SetBaseWeaponDamage(attack, MAXDAMAGE, 23.75f + context);
            player->SetBaseWeaponDamage(attack, MINDAMAGE, 3.25f, 1);
            player->SetBaseWeaponDamage(attack, MAXDAMAGE, 7.75f, 1);
            player->SetStatPctModifier(mods[weapon], TOTAL_PCT, context == 3 ? 1.5f : 1.0f);
            player->setAttackTimer(attack, 911 + weapon);
        }
        auto snapshot = CapturePveReadiness(*player, nullptr, Ticket(player, nullptr));
        ASSERT_EQ(snapshot.Combat.Data, Readiness::Ready);
        auto const& mainParts = snapshot.Combat.Weapons[BASE_ATTACK].NativeDamageParts;
        ASSERT_TRUE(mainParts);
        if (context == 0)
        {
            EXPECT_FLOAT_EQ((*mainParts)[0].MinimumDamage, 191.25f);
            EXPECT_FLOAT_EQ((*mainParts)[0].MaximumDamage, 203.75f);
            EXPECT_FLOAT_EQ((*mainParts)[1].MinimumDamage, 3.25f);
            EXPECT_FLOAT_EQ((*mainParts)[1].MaximumDamage, 7.75f);
        }
        if (context == 1)
        {
            EXPECT_EQ((*mainParts)[1].MinimumRoll, 0u);
            EXPECT_EQ((*mainParts)[1].MaximumRoll, 0u);
        }
        if (context == 3)
        {
            EXPECT_FLOAT_EQ((*mainParts)[1].MinimumDamage, 3.25f);
            EXPECT_FLOAT_EQ((*mainParts)[1].MaximumDamage, 7.75f);
        }
        for (std::uint8_t weapon = 0; weapon < MAX_ATTACK; ++weapon)
        {
            SCOPED_TRACE(static_cast<unsigned>(weapon));
            auto attack = static_cast<WeaponAttackType>(weapon);
            auto const& parts = snapshot.Combat.Weapons[weapon].NativeDamageParts;
            ASSERT_TRUE(parts);
            for (std::uint8_t index = 0; index < MAX_ITEM_PROTO_DAMAGES; ++index)
            {
                auto const& part = (*parts)[index];
                ASSERT_TRUE(part.IsConsistent());
                EXPECT_EQ(part.SchoolMask, player->GetMeleeDamageSchoolMask(attack, index));
                for (unsigned sample = 0; sample < 32; ++sample)
                {
                    auto native =
                        player->CalculateDamage(attack, false, (part.SchoolMask & SPELL_SCHOOL_MASK_NORMAL) != 0,
                                                static_cast<std::uint8_t>(1u << index));
                    EXPECT_GE(native, part.MinimumRoll);
                    EXPECT_LE(native, part.MaximumRoll);
                    ++references;
                }
            }
            EXPECT_EQ(player->getAttackTimer(attack), 911u + weapon);
        }
    }
    player->RemoveUnitFlag(UNIT_FLAG_DISARMED);
    player->RemoveUnitFlag2(UNIT_FLAG2_DISARM_OFFHAND | UNIT_FLAG2_DISARM_RANGED);
    RecordProperty("native_weapon_part_roll_references", references);
}

TEST_F(PveReadinessRuntimeTest, WeaponDamagePartUnknownRetainsFiniteRawStatisticsAndDoesNotMutateNativeInput)
{
    auto* player = CreateTestPlayer();
    player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_WARRIOR);
    player->SetLevel(80);
    player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
    player->SetAttackTime(BASE_ATTACK, 2000);
    player->SetBaseWeaponDamage(BASE_ATTACK, MINDAMAGE, std::numeric_limits<float>::quiet_NaN(), 1);
    player->setAttackTimer(BASE_ATTACK, 919);
    auto unknown = CapturePveReadiness(*player, nullptr, Ticket(player, nullptr));
    ASSERT_EQ(unknown.Combat.Data, Readiness::Ready);
    EXPECT_FALSE(unknown.Combat.Weapons[BASE_ATTACK].NativeDamageParts);
    EXPECT_EQ(player->getAttackTimer(BASE_ATTACK), 919u);
    EXPECT_TRUE(std::isnan(player->GetWeaponDamageRange(BASE_ATTACK, MINDAMAGE, 1)));
    player->SetBaseWeaponDamage(BASE_ATTACK, MINDAMAGE, 0.0f, 1);
    player->SetBaseWeaponDamage(BASE_ATTACK, MAXDAMAGE, 0.0f, 1);
    auto known = CapturePveReadiness(*player, nullptr, Ticket(player, nullptr));
    ASSERT_TRUE(known.Combat.Weapons[BASE_ATTACK].NativeDamageParts);
    EXPECT_FALSE(unknown.Combat.Weapons[BASE_ATTACK].NativeDamageParts);
    player->SetFloatValue(UNIT_FIELD_BASEATTACKTIME, 0.5f);
    auto unavailable = CapturePveReadiness(*player, nullptr, Ticket(player, nullptr));
    EXPECT_EQ(unavailable.Combat.Data, Readiness::Ready);
    EXPECT_FALSE(unavailable.Combat.Weapons[BASE_ATTACK].NativeDamageParts);
    EXPECT_EQ(player->getAttackTimer(BASE_ATTACK), 919u);
}

TEST_F(PveReadinessRuntimeTest, WeaponDamagePartValueContractsRejectUnsafeConversionsAndInvalidSchools)
{
    PveWeaponDamagePart good{1, 10.25f, 20.75f, 10, 20};
    ASSERT_TRUE(good.IsConsistent());
    std::array invalid{good, good, good, good, good, good, good};
    invalid[0].SchoolMask = 0;
    invalid[1].SchoolMask = 3;
    invalid[2].SchoolMask = 128;
    invalid[3].MinimumDamage = std::numeric_limits<float>::quiet_NaN();
    invalid[4].MaximumDamage = std::numeric_limits<float>::infinity();
    invalid[5].MinimumDamage = -1;
    invalid[6].MinimumRoll = 11;
    for (auto const& part : invalid)
        EXPECT_FALSE(part.IsConsistent());
    good.MaximumDamage = std::numeric_limits<float>::max();
    EXPECT_FALSE(good.IsConsistent());
}

TEST_F(PveReadinessRuntimeTest, CombatStatisticsSeparateNativeBaseAndHastedAttackIntervals)
{
    auto* player = CreateTestPlayer();
    player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_WARRIOR);
    player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
    player->SetInt32Value(UNIT_FIELD_ATTACK_POWER, 1200);
    player->SetFloatValue(UNIT_FIELD_ATTACK_POWER_MULTIPLIER, 0.25f);
    player->SetFloatValue(UNIT_FIELD_MINDAMAGE, 100.0f);
    player->SetFloatValue(UNIT_FIELD_MAXDAMAGE, 150.0f);
    player->SetAttackTime(BASE_ATTACK, 2400);
    player->ApplyAttackTimePercentMod(BASE_ATTACK, 100.0f, true);
    // The native combat cache is updated from rating/auras, not the client display field.
    player->SetLevel(80);
    ASSERT_FALSE(sGtCombatRatingsStore.LookupEntry(CR_EXPERTISE * GT_MAX_LEVEL + 80 - 1));
    ASSERT_FALSE(
        sGtOCTClassCombatRatingScalarStore.LookupEntry((CLASS_WARRIOR - 1) * GT_MAX_RATING + CR_EXPERTISE + 1));
    player->SetUInt32Value(static_cast<uint16>(PLAYER_FIELD_COMBAT_RATING_1) + CR_EXPERTISE, 26);
    player->UpdateExpertise(BASE_ATTACK);  // Native absent-row coefficient is 1 in this isolated fixture.
    ASSERT_FLOAT_EQ(player->GetExpertiseDodgeOrParryReduction(BASE_ATTACK), 6.5f);
    player->SetUInt32Value(PLAYER_EXPERTISE, 0);  // Display-only changes cannot replace native combat data.
    player->SetFloatValue(PLAYER_DODGE_PERCENTAGE, 17.5f);
    player->m_modMeleeHitChance = 7.5f;
    auto snapshot = CapturePveReadiness(*player, nullptr, Ticket(player, nullptr));
    ASSERT_EQ(snapshot.Combat.Data, Readiness::Ready);
    EXPECT_FLOAT_EQ(snapshot.Combat.Weapons[BASE_ATTACK].AttackPower, 1500.0f);
    EXPECT_EQ(snapshot.Combat.Weapons[BASE_ATTACK].BaseIntervalMs, 2400u);
    EXPECT_FLOAT_EQ(snapshot.Combat.Weapons[BASE_ATTACK].EffectiveIntervalMs, 1200.0f);
    EXPECT_FLOAT_EQ(snapshot.Combat.Weapons[BASE_ATTACK].SpeedMultiplier, 0.5f);
    EXPECT_FLOAT_EQ(snapshot.Combat.Weapons[BASE_ATTACK].ExpertiseReduction, 6.5f);
    EXPECT_FLOAT_EQ(snapshot.Combat.Weapons[BASE_ATTACK].HitChance, 7.5f);
    EXPECT_FLOAT_EQ(snapshot.Combat.DodgeChance, 17.5f);
    EXPECT_FLOAT_EQ(snapshot.Combat.Weapons[BASE_ATTACK].MinimumDamage, 100.0f);
    EXPECT_FLOAT_EQ(snapshot.Combat.Weapons[BASE_ATTACK].MaximumDamage, 150.0f);
    player->ApplyAttackTimePercentMod(BASE_ATTACK, 100.0f, false);
    auto restored = CapturePveReadiness(*player, nullptr, Ticket(player, nullptr));
    EXPECT_FLOAT_EQ(restored.Combat.Weapons[BASE_ATTACK].EffectiveIntervalMs, 2400.0f);
    EXPECT_FLOAT_EQ(snapshot.Combat.Weapons[BASE_ATTACK].EffectiveIntervalMs, 1200.0f);
}

TEST_F(PveReadinessRuntimeTest, CombatStatisticsObserveNativeSchoolDamageHealingAndModifierRemoval)
{
    auto* player = CreateTestPlayer();
    player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_PRIEST);
    player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
    player->ApplySpellPowerBonus(900, true);
    player->ApplySpellDamageBonus(100, true);
    player->ApplySpellHealingBonus(200, true);
    player->SetFloatValue(static_cast<uint16>(PLAYER_SPELL_CRIT_PERCENTAGE1) + SPELL_SCHOOL_HOLY, 15.0f);
    player->SetUInt32Value(static_cast<uint16>(UNIT_FIELD_RESISTANCES) + SPELL_SCHOOL_FROST, 130);
    auto snapshot = CapturePveReadiness(*player, nullptr, Ticket(player, nullptr));
    ASSERT_EQ(snapshot.Combat.Data, Readiness::Ready);
    EXPECT_EQ(snapshot.Combat.SpellDamageBonus[SPELL_SCHOOL_HOLY], 1000);
    EXPECT_EQ(snapshot.Combat.SpellHealingBonus[SPELL_SCHOOL_HOLY], 1100);
    EXPECT_FLOAT_EQ(snapshot.Combat.SpellCriticalChance[SPELL_SCHOOL_HOLY], 15.0f);
    EXPECT_EQ(snapshot.Combat.Resistances[SPELL_SCHOOL_FROST], 130u);
    player->ApplySpellPowerBonus(400, false);
    auto changed = CapturePveReadiness(*player, nullptr, Ticket(player, nullptr));
    EXPECT_EQ(changed.Combat.SpellDamageBonus[SPELL_SCHOOL_HOLY], 600);
    EXPECT_EQ(changed.Combat.SpellHealingBonus[SPELL_SCHOOL_HOLY], 700);
    EXPECT_EQ(snapshot.Combat.SpellHealingBonus[SPELL_SCHOOL_HOLY], 1100);
}

TEST_F(PveReadinessRuntimeTest, NonfiniteNativeCombatDataCannotBecomeAValidStatisticsObservation)
{
    auto* player = CreateTestPlayer();
    player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_MAGE);
    player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
    player->SetFloatValue(static_cast<uint16>(PLAYER_SPELL_CRIT_PERCENTAGE1) + SPELL_SCHOOL_FROST,
                          std::numeric_limits<float>::quiet_NaN());
    auto snapshot = CapturePveReadiness(*player, nullptr, Ticket(player, nullptr));
    EXPECT_EQ(snapshot.Combat.Data, Readiness::Unknown);
    EXPECT_FLOAT_EQ(snapshot.Combat.SpellCriticalChance[SPELL_SCHOOL_FROST], 0.0f);
    player->SetFloatValue(static_cast<uint16>(PLAYER_SPELL_CRIT_PERCENTAGE1) + SPELL_SCHOOL_FROST, 0.0f);
    player->m_modAttackSpeedPct[BASE_ATTACK] = 0.0f;
    snapshot = CapturePveReadiness(*player, nullptr, Ticket(player, nullptr));
    EXPECT_EQ(snapshot.Combat.Data, Readiness::Unknown);
    player->m_modAttackSpeedPct[BASE_ATTACK] = 1.0f;
    player->SetFloatValue(UNIT_FIELD_BASEATTACKTIME, std::numeric_limits<float>::max());
    snapshot = CapturePveReadiness(*player, nullptr, Ticket(player, nullptr));
    EXPECT_EQ(snapshot.Combat.Data, Readiness::Unknown);
    player->SetAttackTime(BASE_ATTACK, 2000);
}

TEST_F(PveReadinessRuntimeTest, AnItemTargetSpellNeedsItsActualTargetBeforeItemAvailabilityCanBePromised)
{
    constexpr std::uint32_t spellId = 900039;
    ASSERT_FALSE(sSpellMgr->GetSpellInfo(spellId));
    auto* info = SpellInfoBuilder().WithId(spellId).Build();
    info->Targets = TARGET_FLAG_ITEM;
    info->_InitializeExplicitTargetMask();
    ASSERT_NE(info->GetExplicitTargetMask() & TARGET_FLAG_ITEM_MASK, 0u);
    sSpellMgr->SetSpellInfoForTest(spellId, info);
    struct ReleaseSpell
    {
        ~ReleaseSpell() { sSpellMgr->SetSpellInfoForTest(spellId, nullptr); }
    } cleanup;
    auto* player = CreateTestPlayer();
    player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
    ASSERT_TRUE(player->addSpell(spellId, SPEC_MASK_ALL, true));
    auto items = ObserveSupportItems(*player, *info);
    EXPECT_FALSE(items.Equipment);
    EXPECT_TRUE(items.Reagents && items.Totems && items.TotemCategories);
    EXPECT_FALSE(items.IsReady());
    EXPECT_TRUE(ForecastSupportBudget(*player, *info));  // Timing can be known independently of a missing target.
    EXPECT_FALSE(ForecastAvailableSupportBudget(*player, spellId));
    auto ticket = Ticket(player, nullptr);
    ticket.Query.Spells = {spellId};
    auto snapshot = CapturePveReadiness(*player, nullptr, ticket);
    EXPECT_EQ(snapshot.Spells.back().Knowledge, Readiness::Ready);
    EXPECT_EQ(snapshot.Spells.back().Equipment, Readiness::Unknown);
    EXPECT_EQ(snapshot.Spells.back().Tools, Readiness::Ready);
    EXPECT_TRUE(player->GetSpellHistory()->GetSpellCooldowns().empty());
}

TEST_F(PveReadinessRuntimeTest, NativeReagentExemptionDoesNotWaiveDirectTotemOrCategoryTools)
{
    constexpr std::uint32_t spellId = 900040;
    ASSERT_FALSE(sSpellMgr->GetSpellInfo(spellId));
    // Supplied metadata boundary: real spell/material behavior is covered separately with native Tide.
    auto* info = SpellInfoBuilder().WithId(spellId).WithSpellFamilyFlags(1).Build();
    info->Reagent[0] = 17030;
    info->ReagentCount[0] = 1;
    info->Totem[0] = 5177;
    info->TotemCategory[0] = 5;
    sSpellMgr->SetSpellInfoForTest(spellId, info);
    struct ReleaseSpell
    {
        ~ReleaseSpell() { sSpellMgr->SetSpellInfoForTest(spellId, nullptr); }
    } cleanup;
    auto* player = CreateTestPlayer();
    player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
    auto missing = ObserveSupportItems(*player, *info);
    EXPECT_FALSE(missing.Reagents);
    EXPECT_FALSE(missing.Totems);
    EXPECT_FALSE(missing.TotemCategories);
    player->SetUInt32Value(PLAYER_NO_REAGENT_COST_1, 1);
    ASSERT_TRUE(player->CanNoReagentCast(info));
    auto exempt = ObserveSupportItems(*player, *info);
    EXPECT_TRUE(exempt.Reagents);
    EXPECT_FALSE(exempt.Totems);
    EXPECT_FALSE(exempt.TotemCategories);
    EXPECT_FALSE(exempt.IsReady());
    EXPECT_FALSE(ForecastAvailableSupportBudget(*player, spellId));
    EXPECT_EQ(player->GetItemCount(17030, false), 0u);
    EXPECT_EQ(player->GetItemCount(5177, false), 0u);
    EXPECT_TRUE(player->GetSpellHistory()->GetSpellCooldowns().empty());
}

TEST_F(PveReadinessRuntimeTest, NativeRequiredWeaponHandIsNotReplacedByTheAuraPreservationFallback)
{
    constexpr std::uint32_t spellId = 900041;
    ASSERT_FALSE(sSpellMgr->GetSpellInfo(spellId));
    auto* info = SpellInfoBuilder()
                     .WithId(spellId)
                     .WithEffect(0, SPELL_EFFECT_APPLY_AURA, SPELL_AURA_MOD_DAMAGE_PERCENT_DONE)
                     .Build();
    info->EquippedItemClass = ITEM_CLASS_WEAPON;
    info->AttributesEx3 |= SPELL_ATTR3_REQUIRES_MAIN_HAND_WEAPON;
    sSpellMgr->SetSpellInfoForTest(spellId, info);
    struct ReleaseSpell
    {
        ~ReleaseSpell() { sSpellMgr->SetSpellInfoForTest(spellId, nullptr); }
    } cleanup;
    auto* player = CreateTestPlayer();
    player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
    EXPECT_TRUE(player->HasItemFitToSpellRequirements(info));
    Spell native(player, info, TRIGGERED_NONE);
    EXPECT_EQ(native.CheckItems(), SPELL_FAILED_EQUIPPED_ITEM_CLASS_MAINHAND);
    EXPECT_EQ(ObserveSupportItems(*player, *info).Equipment, false);
    EXPECT_FALSE(ForecastAvailableSupportBudget(*player, spellId));
    info->AttributesEx3 &= ~SPELL_ATTR3_REQUIRES_MAIN_HAND_WEAPON;
    info->AttributesEx3 |= SPELL_ATTR3_REQUIRES_OFF_HAND_WEAPON;
    Spell offhand(player, info, TRIGGERED_NONE);
    EXPECT_EQ(offhand.CheckItems(), SPELL_FAILED_EQUIPPED_ITEM_CLASS_OFFHAND);
    EXPECT_EQ(ObserveSupportItems(*player, *info).Equipment, false);
}

TEST_F(PveReadinessRuntimeTest, SupportPowerMatchesNativePermanentAndSchoolModifiersWithoutSpendingMana)
{
    constexpr std::uint32_t spellId = 900042;
    ASSERT_FALSE(sSpellMgr->GetSpellInfo(spellId));
    auto* info = SpellInfoBuilder()
                     .WithId(spellId)
                     .WithSpellFamilyName(SPELLFAMILY_MAGE)
                     .WithSpellFamilyFlags(1)
                     .WithSchoolMask(SPELL_SCHOOL_MASK_FIRE)
                     .Build();
    info->PowerType = POWER_MANA;
    info->ManaCost = 100;
    info->ManaCostPercentage = 10;
    sSpellMgr->SetSpellInfoForTest(spellId, info);
    struct ReleaseSpell
    {
        ~ReleaseSpell() { sSpellMgr->SetSpellInfoForTest(spellId, nullptr); }
    } cleanup;
    auto* player = CreateTestPlayer();
    player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_MAGE);
    player->SetLevel(80);
    player->setPowerType(POWER_MANA);
    player->SetCreateMana(1000);
    player->SetMaxPower(POWER_MANA, 2000);
    player->SetPower(POWER_MANA, 500);
    player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
    player->SetInt32Value(static_cast<uint16>(UNIT_FIELD_POWER_COST_MODIFIER) + SPELL_SCHOOL_FIRE, -20);
    player->SetFloatValue(static_cast<uint16>(UNIT_FIELD_POWER_COST_MULTIPLIER) + SPELL_SCHOOL_FIRE, 0.25f);
    auto flat = std::make_unique<SpellModifier>();
    flat->op = SPELLMOD_COST;
    flat->type = SPELLMOD_FLAT;
    flat->value = -30;
    flat->spellId = spellId;
    flat->mask = flag96(1, 0, 0);
    auto percent = std::make_unique<SpellModifier>();
    percent->op = SPELLMOD_COST;
    percent->type = SPELLMOD_PCT;
    percent->value = -20;
    percent->spellId = spellId;
    percent->mask = flat->mask;
    // Native AddSpellMod(false) deletes aura-less modifiers; ownership must be transferred.
    auto* flatNative = flat.get();
    auto* percentNative = percent.get();
    player->AddSpellMod(flat.release(), true);
    player->AddSpellMod(percent.release(), true);
    struct ReleaseMods
    {
        Player* Owner;
        SpellModifier* Flat;
        SpellModifier* Percent;
        ~ReleaseMods()
        {
            Owner->AddSpellMod(Percent, false);
            Owner->AddSpellMod(Flat, false);
        }
    } modifiers{player, flatNative, percentNative};
    auto forecast = ForecastSupportPower(*player, *info);
    ASSERT_TRUE(forecast);
    EXPECT_EQ(forecast->CostUpperBound, 150u);
    auto withoutDiscounts = ForecastSupportPowerWithoutDiscounts(*player, *info);
    ASSERT_TRUE(withoutDiscounts);
    EXPECT_EQ(withoutDiscounts->CostUpperBound, 250u);
    EXPECT_EQ(withoutDiscounts->Current, forecast->Current);
    // Controlled native comparison: these permanent modifiers have no current taking spell.
    EXPECT_EQ(info->CalcPowerCost(player, info->GetSchoolMask()), 150);
    EXPECT_TRUE(forecast->IsAffordable());
    EXPECT_EQ(player->GetPower(POWER_MANA), 500u);
    player->SetPower(POWER_MANA, 149);
    EXPECT_FALSE(ForecastAvailableSupportBudget(*player, spellId));
    player->SetPower(POWER_MANA, 150);
    EXPECT_TRUE(ForecastAvailableSupportBudget(*player, spellId));
    EXPECT_EQ(forecast->Current, 500u);
    EXPECT_TRUE(player->GetSpellHistory()->GetSpellCooldowns().empty());
}

TEST_F(PveReadinessRuntimeTest, SupportPowerKeepsStrictHealthCostsAndAllManaConsumptionDistinct)
{
    constexpr std::uint32_t spellId = 900044;
    ASSERT_FALSE(sSpellMgr->GetSpellInfo(spellId));
    auto* info = SpellInfoBuilder().WithId(spellId).Build();
    info->PowerType = POWER_HEALTH;
    info->ManaCost = 100;
    sSpellMgr->SetSpellInfoForTest(spellId, info);
    struct ReleaseSpell
    {
        ~ReleaseSpell() { sSpellMgr->SetSpellInfoForTest(spellId, nullptr); }
    } cleanup;
    auto* player = CreateTestPlayer();
    player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_WARLOCK);
    player->SetLevel(80);
    player->setPowerType(POWER_MANA);
    player->SetMaxHealth(500);
    player->SetHealth(100);
    auto health = ForecastSupportPower(*player, *info);
    ASSERT_TRUE(health);
    EXPECT_FALSE(health->IsAffordable());
    ASSERT_TRUE(ForecastSupportPowerWithoutDiscounts(*player, *info));
    EXPECT_FALSE(ForecastSupportPowerWithoutDiscounts(*player, *info)->IsAffordable());
    player->SetHealth(101);
    EXPECT_TRUE(ForecastSupportPowerWithoutDiscounts(*player, *info)->IsAffordable());
    EXPECT_TRUE(ForecastSupportPower(*player, *info)->IsAffordable());
    info->PowerType = POWER_MANA;
    info->AttributesEx |= SPELL_ATTR1_USE_ALL_MANA;
    player->SetMaxPower(POWER_MANA, 500);
    player->SetPower(POWER_MANA, 250);
    auto all = ForecastSupportPower(*player, *info);
    ASSERT_TRUE(all);
    EXPECT_TRUE(all->ConsumesAll);
    auto allWithoutDiscounts = ForecastSupportPowerWithoutDiscounts(*player, *info);
    ASSERT_TRUE(allWithoutDiscounts);
    EXPECT_TRUE(allWithoutDiscounts->ConsumesAll);
    EXPECT_EQ(allWithoutDiscounts->CostUpperBound, 250u);
    EXPECT_EQ(all->CostUpperBound, 250u);
    EXPECT_EQ(info->CalcPowerCost(player, info->GetSchoolMask()), 250);
    EXPECT_TRUE(all->IsAffordable());
    player->SetPower(POWER_MANA, 0);
    EXPECT_TRUE(ForecastSupportPower(*player, *info)->IsAffordable());
    info->PowerType = POWER_HEALTH;
    EXPECT_FALSE(ForecastSupportPower(*player, *info)->IsAffordable());
    EXPECT_EQ(player->GetHealth(), 101u);
}

TEST_F(PveReadinessRuntimeTest, SupportPowerDoesNotPromiseOrTrackAChargedDiscountIntoAnExistingCast)
{
    constexpr std::uint32_t spellId = 900045;
    constexpr std::uint32_t modifierId = 900046;
    ASSERT_FALSE(sSpellMgr->GetSpellInfo(spellId));
    ASSERT_FALSE(sSpellMgr->GetSpellInfo(modifierId));
    auto* info =
        SpellInfoBuilder().WithId(spellId).WithSpellFamilyName(SPELLFAMILY_MAGE).WithSpellFamilyFlags(1).Build();
    info->PowerType = POWER_MANA;
    info->ManaCost = 100;
    auto* modifier = SpellInfoBuilder()
                         .WithId(modifierId)
                         .WithSpellFamilyName(SPELLFAMILY_MAGE)
                         .WithProcCharges(1)
                         .WithEffect(0, SPELL_EFFECT_APPLY_AURA, SPELL_AURA_ADD_PCT_MODIFIER)
                         .WithEffectMiscValue(0, SPELLMOD_COST)
                         .WithEffectBasePoints(0, -100)
                         .Build();
    modifier->Effects[0].SpellClassMask = flag96(1, 0, 0);
    sSpellMgr->SetSpellInfoForTest(spellId, info);
    sSpellMgr->SetSpellInfoForTest(modifierId, modifier);
    auto* player = CreateTestPlayer();
    player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_MAGE);
    player->SetLevel(80);
    player->setPowerType(POWER_MANA);
    struct ReleaseSpells
    {
        Player* Owner;
        ~ReleaseSpells()
        {
            Owner->RemoveAurasDueToSpell(modifierId);
            sSpellMgr->SetSpellInfoForTest(modifierId, nullptr);
            sSpellMgr->SetSpellInfoForTest(spellId, nullptr);
        }
    } cleanup{player};
    player->SetMaxPower(POWER_MANA, 500);
    player->SetPower(POWER_MANA, 500);
    auto* aura = player->AddAura(modifierId, player);
    ASSERT_TRUE(aura);
    ASSERT_EQ(aura->GetCharges(), 1u);
    Spell current(player, info, TRIGGERED_NONE);
    player->SetSpellModTakingSpell(&current, true);
    struct ReleaseTakingSpell
    {
        Player* Owner;
        Spell* Current;
        ~ReleaseTakingSpell() { Owner->SetSpellModTakingSpell(Current, false); }
    } taking{player, &current};
    auto forecast = ForecastSupportPower(*player, *info);
    ASSERT_TRUE(forecast);
    EXPECT_EQ(forecast->CostUpperBound, 100u);
    EXPECT_TRUE(current.m_appliedMods.empty());
    EXPECT_EQ(aura->GetCharges(), 1u);
    EXPECT_EQ(player->GetPower(POWER_MANA), 500u);
    // Positive control proves why forecasts must not call this native mutable calculator.
    EXPECT_EQ(info->CalcPowerCost(player, info->GetSchoolMask()), 0);
    EXPECT_EQ(current.m_appliedMods.size(), 1u);
    EXPECT_EQ(aura->GetCharges(), 1u);
    EXPECT_EQ(player->GetPower(POWER_MANA), 500u);
}

TEST_F(PveReadinessRuntimeTest, SupportPowerUsesNativeBaseWeaponSpeedAndRejectsMalformedPoolOrSchoolData)
{
    constexpr std::uint32_t spellId = 900047;
    ASSERT_FALSE(sSpellMgr->GetSpellInfo(spellId));
    auto* info = SpellInfoBuilder().WithId(spellId).Build();
    info->PowerType = POWER_ENERGY;
    info->ManaCost = 20;
    info->AttributesEx4 |= SPELL_ATTR4_WEAPON_SPEED_COST_SCALING;
    info->AttributesEx3 |= SPELL_ATTR3_REQUIRES_OFF_HAND_WEAPON;
    sSpellMgr->SetSpellInfoForTest(spellId, info);
    struct ReleaseSpell
    {
        ~ReleaseSpell() { sSpellMgr->SetSpellInfoForTest(spellId, nullptr); }
    } cleanup;
    auto* player = CreateTestPlayer();
    player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_ROGUE);
    player->SetLevel(80);
    player->setPowerType(POWER_ENERGY);
    player->SetMaxPower(POWER_ENERGY, 100);
    player->SetPower(POWER_ENERGY, 44);
    player->SetAttackTime(OFF_ATTACK, 2400);
    player->ApplyAttackTimePercentMod(OFF_ATTACK, 100.0f, true);
    auto forecast = ForecastSupportPower(*player, *info);
    ASSERT_TRUE(forecast);
    EXPECT_EQ(forecast->CostUpperBound, 44u);
    EXPECT_TRUE(forecast->IsAffordable());
    EXPECT_EQ(info->CalcPowerCost(player, info->GetSchoolMask()), 44);
    auto nativeSpeed = player->m_modAttackSpeedPct[OFF_ATTACK];
    player->m_modAttackSpeedPct[OFF_ATTACK] = 0;
    EXPECT_FALSE(ForecastSupportPower(*player, *info));
    player->m_modAttackSpeedPct[OFF_ATTACK] = nativeSpeed;
    player->ApplyAttackTimePercentMod(OFF_ATTACK, 100.0f, false);
    player->SetFloatValue(UNIT_FIELD_POWER_COST_MULTIPLIER, std::numeric_limits<float>::quiet_NaN());
    EXPECT_FALSE(ForecastSupportPower(*player, *info));
    player->SetFloatValue(UNIT_FIELD_POWER_COST_MULTIPLIER, 0.0f);
    player->SetUInt32Value(static_cast<uint16>(UNIT_FIELD_POWER1) + POWER_ENERGY, 101);
    EXPECT_FALSE(ForecastSupportPower(*player, *info));
    player->SetPower(POWER_ENERGY, 44);
}

TEST_F(PveReadinessRuntimeTest, SupportFormUsesNativeShapeMetadataAndKeepsMissingOrMalformedFormsUnknown)
{
    constexpr std::uint32_t spellId = 900048;
    ASSERT_FALSE(sSpellMgr->GetSpellInfo(spellId));
    bool const addedBear = !sSpellShapeshiftFormStore.LookupEntry(FORM_BEAR);
    if (addedBear)
        sSpellShapeshiftFormStore.SetEntry(FORM_BEAR, new SpellShapeshiftFormEntry{});
    auto* info = SpellInfoBuilder().WithId(spellId).Build();
    info->Stances = 1u << (FORM_BEAR - 1);
    sSpellMgr->SetSpellInfoForTest(spellId, info);
    struct ReleaseRows
    {
        bool AddedBear;
        ~ReleaseRows()
        {
            sSpellMgr->SetSpellInfoForTest(spellId, nullptr);
            if (AddedBear)
                sSpellShapeshiftFormStore.SetEntry(FORM_BEAR, nullptr);
        }
    } cleanup{addedBear};
    auto* player = CreateTestPlayer();
    player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_DRUID);
    player->SetLevel(80);
    player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
    player->learnSpell(spellId, false);
    EXPECT_EQ(info->CheckShapeshift(FORM_NONE), SPELL_FAILED_ONLY_SHAPESHIFT);
    EXPECT_EQ(ObserveSupportForm(*player, *info), false);
    EXPECT_FALSE(ForecastAvailableSupportBudget(*player, spellId));
    player->SetShapeshiftForm(FORM_BEAR);
    EXPECT_EQ(ObserveSupportForm(*player, *info), true);
    EXPECT_EQ(player->GetShapeshiftForm(), FORM_BEAR);
    auto ticket = Ticket(player, nullptr);
    ticket.Query.Spells = {spellId};
    auto before = CapturePveReadiness(*player, nullptr, ticket);
    ASSERT_EQ(before.Spells.back().Form, Readiness::Ready);
    info->StancesNot = info->Stances;
    EXPECT_EQ(info->CheckShapeshift(FORM_BEAR), SPELL_FAILED_NOT_SHAPESHIFT);
    EXPECT_EQ(ObserveSupportForm(*player, *info), false);
    EXPECT_EQ(before.Spells.back().Form, Readiness::Ready);
    // The complete original DBC contains all32 form rows. The isolated runtime process
    // deliberately supplies only bear metadata and exercises a truly missing row separately.
    if (addedBear)
    {
        ASSERT_FALSE(sSpellShapeshiftFormStore.LookupEntry(FORM_CAT));
        player->SetShapeshiftForm(FORM_CAT);
        EXPECT_FALSE(ObserveSupportForm(*player, *info).has_value());
    }
    player->SetShapeshiftForm(static_cast<ShapeshiftForm>(255));
    EXPECT_FALSE(ObserveSupportForm(*player, *info).has_value());
    player->SetShapeshiftForm(FORM_NONE);
}

TEST_F(PveReadinessRuntimeTest, SupportFormHonorsAffectedNativeIgnoreAurasWithoutChangingThemOrInventingStealth)
{
    constexpr std::uint32_t spellId = 900049;
    constexpr std::uint32_t ignoreId = 900050;
    ASSERT_FALSE(sSpellMgr->GetSpellInfo(spellId));
    ASSERT_FALSE(sSpellMgr->GetSpellInfo(ignoreId));
    auto* info =
        SpellInfoBuilder().WithId(spellId).WithSpellFamilyName(SPELLFAMILY_DRUID).WithSpellFamilyFlags(1).Build();
    info->Stances = 1u << (FORM_BEAR - 1);
    info->Attributes |= SPELL_ATTR0_ONLY_STEALTHED;
    auto* ignore = SpellInfoBuilder()
                       .WithId(ignoreId)
                       .WithSpellFamilyName(SPELLFAMILY_DRUID)
                       .WithEffect(0, SPELL_EFFECT_APPLY_AURA, SPELL_AURA_MOD_IGNORE_SHAPESHIFT)
                       .Build();
    ignore->Effects[0].SpellClassMask = flag96(1, 0, 0);
    sSpellMgr->SetSpellInfoForTest(spellId, info);
    sSpellMgr->SetSpellInfoForTest(ignoreId, ignore);
    auto* player = CreateTestPlayer();
    player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_DRUID);
    player->SetLevel(80);
    struct ReleaseSpells
    {
        Player* Owner;
        ~ReleaseSpells()
        {
            Owner->RemoveAurasDueToSpell(ignoreId);
            sSpellMgr->SetSpellInfoForTest(ignoreId, nullptr);
            sSpellMgr->SetSpellInfoForTest(spellId, nullptr);
        }
    } cleanup{player};
    EXPECT_EQ(ObserveSupportForm(*player, *info), false);
    auto* aura = player->AddAura(ignoreId, player);
    ASSERT_TRUE(aura);
    EXPECT_FALSE(player->HasStealthAura());
    EXPECT_EQ(ObserveSupportForm(*player, *info), true);  // Matches the strict native bypass of both checks.
    EXPECT_EQ(player->GetAura(ignoreId), aura);
    EXPECT_EQ(player->GetShapeshiftForm(), FORM_NONE);
    info->SpellFamilyFlags = flag96(2, 0, 0);
    EXPECT_EQ(ObserveSupportForm(*player, *info), false);
    info->Stances = 0;
    EXPECT_EQ(ObserveSupportForm(*player, *info), false);  // Stealth still required without an affected bypass.
    info->Attributes &= ~SPELL_ATTR0_ONLY_STEALTHED;
    EXPECT_EQ(ObserveSupportForm(*player, *info), true);
}

TEST_F(PveReadinessRuntimeTest, TargetlessCombatHealerKeepsHealingAfterDroppingAnInvalidEnemy)
{
    auto* player = CreateTestPlayer();
    player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_PRIEST);
    player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
    auto ai = CreateAi(player);
    ai->ClearStrategies(BOT_STATE_COMBAT);
    ai->ChangeStrategy("+heal,+dps assist", BOT_STATE_COMBAT);
    auto* enemy = CreateTestCreature(962001, 1, TEST_FACTION_HOSTILE_TO_ALL);
    ASSERT_TRUE(player->GetCombatManager().SetInCombatWith(enemy));
    ai->ChangeEngine(BOT_STATE_COMBAT);
    InvalidTargetTrigger invalid(ai.get());
    DropTargetAction drop(ai.get());
    EXPECT_FALSE(invalid.IsActive());
    // A real invalid selection is still removed; its absence must not keep dropping the healer.
    auto* friendly = CreateTestPlayer(962002);
    friendly->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
    ObjectAccessor::AddObject<Player>(friendly);
    ai->GetAiObjectContext()->GetValue<Unit*>("current target")->Set(friendly);
    ASSERT_EQ(ai->GetAiObjectContext()->GetValue<Unit*>("current target")->Get(), friendly);
    EXPECT_TRUE(invalid.IsActive());
    ASSERT_TRUE(drop.Execute(Event()));
    EXPECT_EQ(ai->GetState(), BOT_STATE_COMBAT);
    EXPECT_FALSE(ai->GetAiObjectContext()->GetValue<Unit*>("current target")->Get());
    EXPECT_FALSE(invalid.IsActive());
    enemy->GetCombatManager().EndAllCombat();
    ASSERT_FALSE(player->IsInCombat());
    EXPECT_TRUE(invalid.IsActive());
    ASSERT_TRUE(drop.Execute(Event()));
    EXPECT_EQ(ai->GetState(), BOT_STATE_NON_COMBAT);
}

TEST_F(PveReadinessRuntimeTest, TargetlessHealingDoesNotKeepDamageOrConflictingTankRolesInCombat)
{
    auto* player = CreateTestPlayer();
    player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_PRIEST);
    player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
    auto ai = CreateAi(player);
    auto* enemy = CreateTestCreature(962003, 1, TEST_FACTION_HOSTILE_TO_ALL);
    ASSERT_TRUE(player->GetCombatManager().SetInCombatWith(enemy));
    for (auto const* strategy : {"+dps assist", "+heal,+tank assist", "+tank assist"})
    {
        SCOPED_TRACE(strategy);
        ai->ClearStrategies(BOT_STATE_COMBAT);
        ai->ChangeStrategy(strategy, BOT_STATE_COMBAT);
        ai->ChangeEngine(BOT_STATE_COMBAT);
        InvalidTargetTrigger invalid(ai.get());
        EXPECT_TRUE(invalid.IsActive());
        DropTargetAction drop(ai.get());
        ASSERT_TRUE(drop.Execute(Event()));
        EXPECT_EQ(ai->GetState(), BOT_STATE_NON_COMBAT);
    }
    enemy->GetCombatManager().EndAllCombat();
}

TEST_F(PveReadinessRuntimeTest, TargetlessHealingRandomTriggersRejectUnsafeScaling)
{
    struct Restore
    {
        float Multiplier = sPlayerbotAIConfig.RandomChangeMultiplier;
        std::uint32_t Repeat = sPlayerbotAIConfig.RepeatDelay;
        ~Restore()
        {
            sPlayerbotAIConfig.RandomChangeMultiplier = Multiplier;
            sPlayerbotAIConfig.RepeatDelay = Repeat;
        }
    } restore;
    auto* player = CreateTestPlayer();
    player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_PRIEST);
    auto ai = CreateAi(player);
    sPlayerbotAIConfig.RepeatDelay = 0;
    RandomTrigger random(ai.get(), "pve random scaling", std::numeric_limits<std::int32_t>::max());
    for (auto multiplier :
         {0.0f, -1.0f, std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
          std::numeric_limits<float>::denorm_min(), std::numeric_limits<float>::min(), 0.5f})
    {
        SCOPED_TRACE(multiplier);
        sPlayerbotAIConfig.RandomChangeMultiplier = multiplier;
        EXPECT_FALSE(random.IsActive());
    }
    // The integer maximum is representable in double, while the old float conversion overflowed.
    sPlayerbotAIConfig.RandomChangeMultiplier = 1.0f;
    (void)random.IsActive();
    RandomTrigger certain(ai.get(), "pve certain random", 1);
    EXPECT_TRUE(certain.IsActive());
    sPlayerbotAIConfig.RandomChangeMultiplier = 2.0f;
    EXPECT_TRUE(certain.IsActive());
    sPlayerbotAIConfig.RandomChangeMultiplier = std::numeric_limits<float>::max();
    EXPECT_TRUE(certain.IsActive());
}

TEST_F(PveReadinessRuntimeTest, FormationAvailabilityObservesCurrentNativeIdleStateWithoutGrantingCapacity)
{
    auto* player = CreateTestPlayer();
    auto ai = CreateAi(player);
    ASSERT_EQ(CapturePveFormationAvailability(*player, ai.get()), Readiness::Ready);
    auto sample = CapturePveReadiness(*player, ai.get(), Ticket(player, ai.get()));
    EXPECT_EQ(sample.FormationAvailability, Readiness::Ready);
    EXPECT_EQ(sample.Ticket.Query.ProfileId, 574u);
    player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    EXPECT_EQ(CapturePveFormationAvailability(*player, ai.get()), Readiness::NotReady);
    player->GetSession()->SetSessionOrigin(SessionOrigin::Unknown);
    EXPECT_EQ(CapturePveFormationAvailability(*player, ai.get()), Readiness::NotReady);
    player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
    EXPECT_EQ(CapturePveFormationAvailability(*player, nullptr), Readiness::NotReady);
    player->RemoveFromWorld();
    EXPECT_EQ(CapturePveFormationAvailability(*player, ai.get()), Readiness::NotReady);
    player->AddToWorld();
    EXPECT_EQ(CapturePveFormationAvailability(*player, ai.get()), Readiness::Ready);
}

TEST_F(PveReadinessRuntimeTest, FormationAvailabilityRejectsActualNativeGroupInviteQueueAndResurrectionOffer)
{
    auto* player = CreateTestPlayer();
    auto ai = CreateAi(player);
    ASSERT_EQ(CapturePveFormationAvailability(*player, ai.get()), Readiness::Ready);
    Group invite;
    player->SetGroupInvite(&invite);
    EXPECT_EQ(CapturePveFormationAvailability(*player, ai.get()), Readiness::NotReady);
    player->SetGroupInvite(nullptr);
    player->AddBattlegroundQueueId(BATTLEGROUND_QUEUE_WS);
    EXPECT_EQ(CapturePveFormationAvailability(*player, ai.get()), Readiness::NotReady);
    player->RemoveBattlegroundQueueId(BATTLEGROUND_QUEUE_WS);
    player->SetBattlegroundId(17, BATTLEGROUND_WS, 0, false, false, TEAM_ALLIANCE);
    ASSERT_TRUE(player->InBattleground());
    EXPECT_EQ(CapturePveFormationAvailability(*player, ai.get()), Readiness::NotReady);
    player->SetBattlegroundId(0, BATTLEGROUND_TYPE_NONE, 0, false, false, TEAM_ALLIANCE);
    EXPECT_FALSE(player->InBattleground());
    player->setResurrectRequestData(ObjectGuid::Create<HighGuid::Player>(17), 0, 0, 0, 0, 10, 10, false);
    EXPECT_EQ(CapturePveFormationAvailability(*player, ai.get()), Readiness::NotReady);
    player->clearResurrectRequestData();
    EXPECT_EQ(CapturePveFormationAvailability(*player, ai.get()), Readiness::Ready);
}

TEST_F(PveReadinessRuntimeTest, FormationAvailabilityRejectsNativeDungeonRaidAndBattlegroundMaps)
{
    auto* player = CreateTestPlayer();
    auto ai = CreateAi(player);
    ASSERT_EQ(CapturePveFormationAvailability(*player, ai.get()), Readiness::Ready);
    auto* map = static_cast<TestMap*>(player->FindMap());
    ASSERT_TRUE(map);
    for (auto type : {MAP_INSTANCE, MAP_RAID, MAP_BATTLEGROUND, MAP_ARENA})
    {
        map->SetMapType(type);
        EXPECT_EQ(CapturePveFormationAvailability(*player, ai.get()), Readiness::NotReady);
    }
    map->SetMapType(MAP_COMMON);
    EXPECT_EQ(CapturePveFormationAvailability(*player, ai.get()), Readiness::Ready);
}

TEST_F(PveReadinessRuntimeTest, ActiveAttackAndHealingSpellsAreObservedWithoutAnExplicitQuery)
{
    struct SpellRows
    {
        std::vector<std::uint32_t> Ids;
        ~SpellRows()
        {
            for (auto id : Ids)
                sSpellMgr->SetSpellInfoForTest(id, nullptr);
        }
    } rows;
    constexpr std::array<std::uint32_t, 2> ids{900095, 900096};
    for (std::size_t index = 0; index < ids.size(); ++index)
    {
        ASSERT_FALSE(sSpellMgr->GetSpellInfo(ids[index]));
        auto* info = SpellInfoBuilder()
                         .WithId(ids[index])
                         .WithEffect(0, index ? SPELL_EFFECT_HEAL : SPELL_EFFECT_SCHOOL_DAMAGE)
                         .Build();
        sSpellMgr->SetSpellInfoForTest(ids[index], info);
        rows.Ids.push_back(ids[index]);
    }
    auto* player = CreateTestPlayer();
    auto ai = CreateAi(player);
    for (auto id : ids)
        ASSERT_TRUE(player->addSpell(id, SPEC_MASK_ALL, true));
    auto ticket = Ticket(player, ai.get());
    ASSERT_TRUE(ticket.Query.Spells.empty());
    auto snapshot = CapturePveReadiness(*player, ai.get(), ticket);
    for (auto id : ids)
    {
        auto fact = std::find_if(snapshot.Spells.begin(), snapshot.Spells.end(), [id](auto const& value)
                                 { return value.Family == AbilityFamily::Unknown && value.RequestedSpell == id; });
        ASSERT_NE(fact, snapshot.Spells.end());
        EXPECT_EQ(fact->LearnedSpell, id);
        EXPECT_EQ(fact->Knowledge, Readiness::Ready);
    }
    EXPECT_LE(snapshot.Spells.size(), SupportAbilityDefinitions.size() + 64);
}

namespace
{
struct CombatSpellRows
{
    std::vector<std::uint32_t> Ids;
    ~CombatSpellRows()
    {
        for (auto id : Ids)
            sSpellMgr->SetSpellInfoForTest(id, nullptr);
    }
    void Add(std::uint32_t id, std::uint32_t effect, std::uint32_t aura = 0, bool passive = false)
    {
        ASSERT_FALSE(sSpellMgr->GetSpellInfo(id));
        SpellInfoBuilder builder;
        builder.WithId(id).WithEffect(0, effect, aura);
        if (passive)
            builder.WithAttributes(SPELL_ATTR0_PASSIVE);
        sSpellMgr->SetSpellInfoForTest(id, builder.Build());
        Ids.push_back(id);
    }
};

struct SuppliedSpellbookRows
{
    Player& Actor;
    std::vector<std::uint32_t> Ids;
    ~SuppliedSpellbookRows()
    {
        for (auto id : Ids)
        {
            auto found = Actor.GetSpellMap().find(id);
            if (found != Actor.GetSpellMap().end())
            {
                delete found->second;
                Actor.GetSpellMap().erase(found);
            }
        }
    }
    void Add(std::uint32_t id, bool active = true)
    {
        auto record = std::make_unique<PlayerSpell>();
        record->State = PLAYERSPELL_UNCHANGED;
        record->Active = active;
        record->specMask = SPEC_MASK_ALL;
        bool inserted = Actor.GetSpellMap().emplace(id, record.get()).second;
        EXPECT_TRUE(inserted);
        if (inserted)
        {
            record.release();
            Ids.push_back(id);
        }
    }
};

std::vector<std::uint32_t> ObservedGenericSpellIds(PveReadinessSnapshot const& snapshot)
{
    std::vector<std::uint32_t> ids;
    for (auto const& fact : snapshot.Spells)
        if (fact.Family == AbilityFamily::Unknown)
            ids.push_back(fact.RequestedSpell);
    return ids;
}
}  // namespace

TEST_F(PveReadinessRuntimeTest, CombatSpellObservationKeepsExplicitRequestsBeforeTheAutomaticBudget)
{
    CombatSpellRows rows;
    rows.Add(900110, SPELL_EFFECT_SCHOOL_DAMAGE);
    auto* player = CreateTestPlayer();
    auto ai = CreateAi(player);
    ASSERT_TRUE(player->addSpell(900110, SPEC_MASK_ALL, true));
    auto ticket = Ticket(player, ai.get());
    for (std::uint32_t id = 900200; id < 900264; ++id)
        ticket.Query.Spells.push_back(id);
    auto mana = player->GetPower(POWER_MANA);
    auto cooldowns = player->GetSpellHistory()->GetSpellCooldowns().size();
    auto snapshot = CapturePveReadiness(*player, ai.get(), ticket);
    EXPECT_EQ(ObservedGenericSpellIds(snapshot), ticket.Query.Spells);
    EXPECT_EQ(snapshot.Spells.size(), SupportAbilityDefinitions.size() + 64);
    EXPECT_EQ(player->GetPower(POWER_MANA), mana);
    EXPECT_EQ(player->GetSpellHistory()->GetSpellCooldowns().size(), cooldowns);
}

TEST_F(PveReadinessRuntimeTest, ExplicitCombatSpellQueriesDoNotDuplicateAnAutomaticRoot)
{
    CombatSpellRows rows;
    rows.Add(900110, SPELL_EFFECT_SCHOOL_DAMAGE);
    rows.Add(900111, SPELL_EFFECT_RESURRECT);
    auto* player = CreateTestPlayer();
    auto ai = CreateAi(player);
    ASSERT_TRUE(player->addSpell(900110, SPEC_MASK_ALL, true));
    ASSERT_TRUE(player->addSpell(900111, SPEC_MASK_ALL, true));
    auto ticket = Ticket(player, ai.get());
    ticket.Query.Spells = {900110, 900111};
    auto snapshot = CapturePveReadiness(*player, ai.get(), ticket);
    EXPECT_EQ(ObservedGenericSpellIds(snapshot), ticket.Query.Spells);
}

TEST_F(PveReadinessRuntimeTest, CombatSpellObservationSeparatesResourceEffectsFromPassiveInactiveAndUtilitySpells)
{
    CombatSpellRows rows;
    rows.Add(900110, SPELL_EFFECT_APPLY_AURA, SPELL_AURA_PERIODIC_DAMAGE);
    rows.Add(900111, SPELL_EFFECT_APPLY_AURA, SPELL_AURA_PERIODIC_HEAL);
    rows.Add(900112, SPELL_EFFECT_APPLY_AURA, SPELL_AURA_SCHOOL_ABSORB);
    rows.Add(900113, SPELL_EFFECT_ENERGIZE);
    rows.Add(900114, SPELL_EFFECT_APPLY_AURA, SPELL_AURA_PERIODIC_MANA_LEECH);
    rows.Add(900115, SPELL_EFFECT_APPLY_AURA, SPELL_AURA_PERIODIC_DAMAGE, true);
    rows.Add(900116, SPELL_EFFECT_SCHOOL_DAMAGE);
    rows.Add(900117, SPELL_EFFECT_RESURRECT);
    rows.Add(900118, SPELL_EFFECT_CREATE_ITEM);
    rows.Add(900119, SPELL_EFFECT_APPLY_AURA, SPELL_AURA_OBS_MOD_POWER);
    rows.Add(900120, SPELL_EFFECT_APPLY_AURA, SPELL_AURA_OBS_MOD_HEALTH);
    auto* player = CreateTestPlayer();
    auto ai = CreateAi(player);
    SuppliedSpellbookRows spells{*player, {}};
    for (std::uint32_t id = 900110; id <= 900120; ++id)
        spells.Add(id, id != 900116);
    auto snapshot = CapturePveReadiness(*player, ai.get(), Ticket(player, ai.get()));
    EXPECT_EQ(ObservedGenericSpellIds(snapshot),
              (std::vector<std::uint32_t>{900110, 900111, 900112, 900113, 900114, 900119, 900120}));
}

TEST_F(PveReadinessRuntimeTest, OversizedSpellbooksDoNotHideExplicitQueriesOrClaimAutomaticCompleteness)
{
    CombatSpellRows rows;
    rows.Add(900110, SPELL_EFFECT_SCHOOL_DAMAGE);
    auto* player = CreateTestPlayer();
    auto ai = CreateAi(player);
    ASSERT_TRUE(player->addSpell(900110, SPEC_MASK_ALL, true));
    SuppliedSpellbookRows spells{*player, {}};
    for (std::uint32_t id = 910000; id < 914097; ++id)
        spells.Add(id, false);
    auto ticket = Ticket(player, ai.get());
    auto snapshot = CapturePveReadiness(*player, ai.get(), ticket);
    EXPECT_TRUE(ObservedGenericSpellIds(snapshot).empty());
    ticket.Query.Spells = {900110};
    snapshot = CapturePveReadiness(*player, ai.get(), ticket);
    EXPECT_EQ(ObservedGenericSpellIds(snapshot), ticket.Query.Spells);
    EXPECT_EQ(snapshot.Spells.back().Knowledge, Readiness::Ready);
}

TEST_F(PveReadinessRuntimeTest, AutomaticCombatSpellSelectionIsBoundedAndIndependentOfSpellbookHashOrder)
{
    CombatSpellRows rows;
    auto* player = CreateTestPlayer();
    auto ai = CreateAi(player);
    SuppliedSpellbookRows spells{*player, {}};
    for (std::uint32_t id = 900300; id < 900370; ++id)
    {
        rows.Add(id, SPELL_EFFECT_SCHOOL_DAMAGE);
        spells.Add(id);
    }
    auto ticket = Ticket(player, ai.get());
    ticket.Query.Spells = {900369};
    auto before = CapturePveReadiness(*player, ai.get(), ticket);
    auto ids = ObservedGenericSpellIds(before);
    ASSERT_EQ(ids.size(), 64u);
    EXPECT_EQ(ids.front(), 900369u);
    EXPECT_EQ(ids[1], 900300u);
    EXPECT_EQ(ids.back(), 900362u);
    player->GetSpellMap().rehash(8192);
    auto after = CapturePveReadiness(*player, ai.get(), ticket);
    EXPECT_EQ(ObservedGenericSpellIds(after), ids);
}

namespace
{
struct ReadinessPowerSpell
{
    static constexpr std::uint32_t Id = 900420;
    SpellInfo* Info = nullptr;
    explicit ReadinessPowerSpell()
    {
        EXPECT_FALSE(sSpellMgr->GetSpellInfo(Id));
        Info = SpellInfoBuilder()
                   .WithId(Id)
                   .WithSpellFamilyName(SPELLFAMILY_MAGE)
                   .WithSpellFamilyFlags(1)
                   .WithSchoolMask(SPELL_SCHOOL_MASK_FIRE)
                   .WithEffect(0, SPELL_EFFECT_SCHOOL_DAMAGE)
                   .Build();
        Info->PowerType = POWER_MANA;
        Info->ManaCost = 100;
        Info->ManaCostPercentage = 10;
        Info->_spellSpecific = Info->LoadSpellSpecific();
        Info->_auraState = Info->LoadAuraState();
        sSpellMgr->SetSpellInfoForTest(Id, Info);
    }
    ~ReadinessPowerSpell() { sSpellMgr->SetSpellInfoForTest(Id, nullptr); }
};

struct ReadinessCostModifiers
{
    Player& Owner;
    std::array<SpellModifier*, 2> Modifiers{};
    ReadinessCostModifiers(Player& owner, std::int32_t flat, std::int32_t percent) : Owner(owner)
    {
        for (std::size_t index = 0; index < Modifiers.size(); ++index)
        {
            auto modifier = std::make_unique<SpellModifier>();
            modifier->op = SPELLMOD_COST;
            modifier->type = index ? SPELLMOD_PCT : SPELLMOD_FLAT;
            modifier->value = index ? percent : flat;
            modifier->spellId = ReadinessPowerSpell::Id;
            modifier->mask = flag96(1, 0, 0);
            Modifiers[index] = modifier.get();
            Owner.AddSpellMod(modifier.release(), true);
        }
    }
    ~ReadinessCostModifiers()
    {
        for (auto* modifier : Modifiers)
            Owner.AddSpellMod(modifier, false);
    }
};

void SupplyReadinessMana(Player& player)
{
    player.SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_MAGE);
    player.SetLevel(80);
    player.setPowerType(POWER_MANA);
    player.SetCreateMana(1000);
    player.SetMaxPower(POWER_MANA, 2000);
    player.SetPower(POWER_MANA, 150);
    player.SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
}
}  // namespace

TEST_F(PveReadinessRuntimeTest, PowerWithoutDiscountsIgnoresNegativeSchoolAndSpellModifiersWithoutConsumingThem)
{
    ReadinessPowerSpell spell;
    auto* player = CreateTestPlayer();
    SupplyReadinessMana(*player);
    player->SetInt32Value(static_cast<uint16>(UNIT_FIELD_POWER_COST_MODIFIER) + SPELL_SCHOOL_FIRE, -20);
    player->SetFloatValue(static_cast<uint16>(UNIT_FIELD_POWER_COST_MULTIPLIER) + SPELL_SCHOOL_FIRE, -0.5f);
    ReadinessCostModifiers modifiers{*player, -30, -20};
    auto current = ForecastSupportPower(*player, *spell.Info);
    auto withoutDiscounts = ForecastSupportPowerWithoutDiscounts(*player, *spell.Info);
    ASSERT_TRUE(current);
    ASSERT_TRUE(withoutDiscounts);
    EXPECT_EQ(current->CostUpperBound, 60u);
    EXPECT_EQ(spell.Info->CalcPowerCost(player, spell.Info->GetSchoolMask()), 60);
    EXPECT_EQ(withoutDiscounts->CostUpperBound, 200u);
    EXPECT_TRUE(current->IsAffordable());
    EXPECT_FALSE(withoutDiscounts->IsAffordable());
    EXPECT_EQ(player->GetPower(POWER_MANA), 150u);
    EXPECT_EQ(player->GetSpellModList(SPELLMOD_COST).size(), 2u);
    EXPECT_EQ(modifiers.Modifiers[0]->value, -30);
    EXPECT_EQ(modifiers.Modifiers[1]->value, -20);
    EXPECT_TRUE(player->GetSpellHistory()->GetSpellCooldowns().empty());
}

TEST_F(PveReadinessRuntimeTest, PowerWithoutDiscountsKeepsPositiveSchoolAndSpellCosts)
{
    ReadinessPowerSpell spell;
    auto* player = CreateTestPlayer();
    SupplyReadinessMana(*player);
    player->SetInt32Value(static_cast<uint16>(UNIT_FIELD_POWER_COST_MODIFIER) + SPELL_SCHOOL_FIRE, 20);
    player->SetFloatValue(static_cast<uint16>(UNIT_FIELD_POWER_COST_MULTIPLIER) + SPELL_SCHOOL_FIRE, 0.25f);
    ReadinessCostModifiers modifiers{*player, 30, 20};
    auto current = ForecastSupportPower(*player, *spell.Info);
    auto withoutDiscounts = ForecastSupportPowerWithoutDiscounts(*player, *spell.Info);
    ASSERT_TRUE(current);
    ASSERT_TRUE(withoutDiscounts);
    EXPECT_EQ(spell.Info->CalcPowerCost(player, spell.Info->GetSchoolMask()), 375);
    EXPECT_EQ(current->CostUpperBound, 375u);
    EXPECT_EQ(withoutDiscounts->CostUpperBound, 375u);
    EXPECT_FALSE(withoutDiscounts->IsAffordable());
    EXPECT_EQ(player->GetPower(POWER_MANA), 150u);
}

TEST_F(PveReadinessRuntimeTest, ReadinessCopiesBothPowerObservationsWithoutGrantingTheMoreExpensiveCast)
{
    ReadinessPowerSpell spell;
    auto* player = CreateTestPlayer();
    SupplyReadinessMana(*player);
    auto ai = CreateAi(player);
    ASSERT_TRUE(player->addSpell(ReadinessPowerSpell::Id, SPEC_MASK_ALL, true));
    player->SetFloatValue(static_cast<uint16>(UNIT_FIELD_POWER_COST_MULTIPLIER) + SPELL_SCHOOL_FIRE, -0.5f);
    auto ticket = Ticket(player, ai.get());
    auto snapshot = CapturePveReadiness(*player, ai.get(), ticket);
    auto fact = std::find_if(snapshot.Spells.begin(), snapshot.Spells.end(),
                             [](auto const& value) { return value.RequestedSpell == ReadinessPowerSpell::Id; });
    ASSERT_NE(fact, snapshot.Spells.end());
    ASSERT_TRUE(fact->Power);
    ASSERT_TRUE(fact->PowerWithoutDiscounts);
    EXPECT_EQ(fact->Power->CostUpperBound, 100u);
    EXPECT_EQ(fact->PowerWithoutDiscounts->CostUpperBound, 200u);
    EXPECT_TRUE(fact->Power->IsAffordable());
    EXPECT_FALSE(fact->PowerWithoutDiscounts->IsAffordable());
    player->SetPower(POWER_MANA, 50);
    EXPECT_EQ(fact->PowerWithoutDiscounts->Current, 150u);
    EXPECT_TRUE(player->GetSpellHistory()->GetSpellCooldowns().empty());
}

TEST_F(PveReadinessRuntimeTest, PowerWithoutDiscountsLeavesNonFiniteOverflowAndMissingMetadataUnknown)
{
    ReadinessPowerSpell spell;
    auto* player = CreateTestPlayer();
    SupplyReadinessMana(*player);
    player->SetFloatValue(static_cast<uint16>(UNIT_FIELD_POWER_COST_MULTIPLIER) + SPELL_SCHOOL_FIRE,
                          std::numeric_limits<float>::quiet_NaN());
    EXPECT_FALSE(ForecastSupportPowerWithoutDiscounts(*player, *spell.Info));
    player->SetFloatValue(static_cast<uint16>(UNIT_FIELD_POWER_COST_MULTIPLIER) + SPELL_SCHOOL_FIRE, 0.0f);
    spell.Info->ManaCost = std::numeric_limits<std::uint32_t>::max();
    EXPECT_FALSE(ForecastSupportPowerWithoutDiscounts(*player, *spell.Info));
    spell.Info->ManaCost = 100;
    spell.Info->PowerType = MAX_POWERS;
    EXPECT_FALSE(ForecastSupportPowerWithoutDiscounts(*player, *spell.Info));
    spell.Info->PowerType = POWER_MANA;
    auto* unknown = SpellInfoBuilder().WithId(ReadinessPowerSpell::Id + 1).Build();
    EXPECT_FALSE(ForecastSupportPowerWithoutDiscounts(*player, *unknown));
    delete unknown;
    EXPECT_EQ(player->GetPower(POWER_MANA), 150u);
}

TEST_F(PveReadinessRuntimeTest, PowerWithoutDiscountsSeparatesSimultaneousNativeSchoolSurchargesAndDiscounts)
{
    ReadinessPowerSpell spell;
    auto* player = CreateTestPlayer();
    SupplyReadinessMana(*player);
    struct AuraRows
    {
        Player& Owner;
        std::vector<std::uint32_t> Ids;
        ~AuraRows()
        {
            for (auto id : Ids)
            {
                Owner.RemoveAurasDueToSpell(id);
                sSpellMgr->SetSpellInfoForTest(id, nullptr);
            }
        }
        void Add(std::uint32_t id, AuraType type, std::int32_t amount)
        {
            ASSERT_FALSE(sSpellMgr->GetSpellInfo(id));
            auto* info = SpellInfoBuilder()
                             .WithId(id)
                             .WithEffect(0, SPELL_EFFECT_APPLY_AURA, type)
                             .WithEffectMiscValue(0, SPELL_SCHOOL_MASK_FIRE)
                             .WithEffectBasePoints(0, amount)
                             .Build();
            info->_spellSpecific = info->LoadSpellSpecific();
            info->_auraState = info->LoadAuraState();
            sSpellMgr->SetSpellInfoForTest(id, info);
            Ids.push_back(id);
            auto* aura = Owner.AddAura(id, &Owner);
            ASSERT_TRUE(aura);
            ASSERT_EQ(aura->GetEffect(0)->GetAmount(), amount);
        }
    } auras{*player, {}};
    ASSERT_NO_FATAL_FAILURE(auras.Add(900421, SPELL_AURA_MOD_POWER_COST_SCHOOL, 40));
    ASSERT_NO_FATAL_FAILURE(auras.Add(900422, SPELL_AURA_MOD_POWER_COST_SCHOOL, -20));
    ASSERT_NO_FATAL_FAILURE(auras.Add(900423, SPELL_AURA_MOD_POWER_COST_SCHOOL_PCT, 50));
    ASSERT_NO_FATAL_FAILURE(auras.Add(900424, SPELL_AURA_MOD_POWER_COST_SCHOOL_PCT, -20));
    EXPECT_EQ(player->GetInt32Value(static_cast<uint16>(UNIT_FIELD_POWER_COST_MODIFIER) + SPELL_SCHOOL_FIRE), 20);
    auto current = ForecastSupportPower(*player, *spell.Info);
    auto withoutDiscounts = ForecastSupportPowerWithoutDiscounts(*player, *spell.Info);
    ASSERT_TRUE(current);
    ASSERT_TRUE(withoutDiscounts);
    EXPECT_EQ(current->CostUpperBound, 286u);
    EXPECT_EQ(withoutDiscounts->CostUpperBound, 360u);
    EXPECT_EQ(player->GetAuraEffectsByType(SPELL_AURA_MOD_POWER_COST_SCHOOL).size(), 2u);
    EXPECT_EQ(player->GetAuraEffectsByType(SPELL_AURA_MOD_POWER_COST_SCHOOL_PCT).size(), 2u);
    EXPECT_EQ(player->GetPower(POWER_MANA), 150u);
}

TEST_F(PveReadinessRuntimeTest, ReadinessCopiesGcdOccupancyAndChannelDurationWithoutStartingACast)
{
    ReadinessPowerSpell spell;
    SpellCastTimesEntry casting{};
    casting.CastTime = 2000;
    SpellDurationEntry duration{};
    duration.Duration[0] = duration.Duration[2] = 8000;
    spell.Info->CastTimeEntry = &casting;
    spell.Info->DurationEntry = &duration;
    spell.Info->DmgClass = SPELL_DAMAGE_CLASS_MAGIC;
    spell.Info->AttributesEx |= SPELL_ATTR1_IS_CHANNELED;
    spell.Info->AttributesEx5 |= SPELL_ATTR5_SPELL_HASTE_AFFECTS_PERIODIC;
    spell.Info->StartRecoveryTime = 1500;
    spell.Info->StartRecoveryCategory = 133;
    auto* player = CreateTestPlayer();
    SupplyReadinessMana(*player);
    player->SetFloatValue(UNIT_MOD_CAST_SPEED, 0.5f);
    auto ai = CreateAi(player);
    ASSERT_TRUE(player->addSpell(ReadinessPowerSpell::Id, SPEC_MASK_ALL, true));
    auto snapshot = CapturePveReadiness(*player, ai.get(), Ticket(player, ai.get()));
    auto fact = std::find_if(snapshot.Spells.begin(), snapshot.Spells.end(),
                             [](auto const& value) { return value.RequestedSpell == ReadinessPowerSpell::Id; });
    ASSERT_NE(fact, snapshot.Spells.end());
    ASSERT_TRUE(fact->Timing);
    EXPECT_EQ(fact->Timing->GlobalCooldown, 1000u);
    EXPECT_EQ(fact->Timing->ChannelDuration, 4000u);
    EXPECT_EQ(fact->Timing->CastOccupancy, 5000u);
    EXPECT_EQ(player->GetPower(POWER_MANA), 150u);
    EXPECT_TRUE(player->GetSpellHistory()->GetSpellCooldowns().empty());
}

TEST_F(PveReadinessRuntimeTest, GenericAuraPowerRateUsesCurrentLevelAndIgnoresStartingCostDiscounts)
{
    ReadinessPowerSpell spell;
    auto* player = CreateTestPlayer();
    SupplyReadinessMana(*player);
    spell.Info->ManaPerSecond = 10;
    spell.Info->ManaPerSecondPerLevel = 2;
    player->SetFloatValue(static_cast<uint16>(UNIT_FIELD_POWER_COST_MULTIPLIER) + SPELL_SCHOOL_FIRE, -0.5f);
    auto rate = ObserveSupportAuraPowerRate(*player, *spell.Info);
    ASSERT_TRUE(rate);
    EXPECT_EQ(rate->Type, POWER_MANA);
    EXPECT_EQ(rate->PerSecond, 170u);
    player->SetLevel(70);
    EXPECT_EQ(ObserveSupportAuraPowerRate(*player, *spell.Info)->PerSecond, 150u);
    spell.Info->PowerType = POWER_HEALTH;
    EXPECT_EQ(ObserveSupportAuraPowerRate(*player, *spell.Info)->Type, POWER_HEALTH);
    EXPECT_EQ(player->GetPower(POWER_MANA), 150u);
}

TEST_F(PveReadinessRuntimeTest, GenericAuraPowerRateDoesNotCallSpecialEffectCostsFreeOrAcceptNativeOverflow)
{
    ReadinessPowerSpell spell;
    auto* player = CreateTestPlayer();
    SupplyReadinessMana(*player);
    spell.Info->ManaPerSecond = 5;
    spell.Info->AttributesEx2 |= SPELL_ATTR2_NO_TARGET_PER_SECOND_COST;
    EXPECT_FALSE(ObserveSupportAuraPowerRate(*player, *spell.Info));
    spell.Info->AttributesEx2 &= ~SPELL_ATTR2_NO_TARGET_PER_SECOND_COST;
    spell.Info->ManaPerSecondPerLevel = std::numeric_limits<std::uint32_t>::max();
    EXPECT_FALSE(ObserveSupportAuraPowerRate(*player, *spell.Info));
    spell.Info->ManaPerSecondPerLevel = 0;
    spell.Info->ManaPerSecond = 0;
    auto zero = ObserveSupportAuraPowerRate(*player, *spell.Info);
    ASSERT_TRUE(zero);
    EXPECT_EQ(zero->PerSecond, 0u);
    spell.Info->PowerType = MAX_POWERS;
    EXPECT_FALSE(ObserveSupportAuraPowerRate(*player, *spell.Info));
}

TEST_F(PveReadinessRuntimeTest, ReadinessKeepsUnknownTimingAndSpecialPeriodicCostsIndependentFromKnownInitialPower)
{
    ReadinessPowerSpell spell;
    auto* player = CreateTestPlayer();
    SupplyReadinessMana(*player);
    auto ai = CreateAi(player);
    ASSERT_TRUE(player->addSpell(ReadinessPowerSpell::Id, SPEC_MASK_ALL, true));
    spell.Info->StartRecoveryTime = std::numeric_limits<std::uint32_t>::max();
    spell.Info->ManaPerSecond = 5;
    spell.Info->AttributesEx2 |= SPELL_ATTR2_NO_TARGET_PER_SECOND_COST;
    auto snapshot = CapturePveReadiness(*player, ai.get(), Ticket(player, ai.get()));
    auto fact = std::find_if(snapshot.Spells.begin(), snapshot.Spells.end(),
                             [](auto const& value) { return value.RequestedSpell == ReadinessPowerSpell::Id; });
    ASSERT_NE(fact, snapshot.Spells.end());
    ASSERT_TRUE(fact->PowerWithoutDiscounts);
    EXPECT_FALSE(fact->Timing);
    EXPECT_FALSE(fact->AuraPowerRate);
    EXPECT_EQ(player->GetPower(POWER_MANA), 150u);
}

TEST_F(PveReadinessRuntimeTest, EffectBaseObservationIsCopiedFromTheActualLearnedSpellWithoutGrantingCapacity)
{
    ReadinessPowerSpell spell;
    auto* player = CreateTestPlayer();
    SupplyReadinessMana(*player);
    auto ai = CreateAi(player);
    spell.Info->Effects[0].BasePoints = 100;
    spell.Info->Effects[0].DieSides = 7;
    ASSERT_TRUE(player->addSpell(ReadinessPowerSpell::Id, SPEC_MASK_ALL, true));
    auto snapshot = CapturePveReadiness(*player, ai.get(), Ticket(player, ai.get()));
    auto fact = std::find_if(snapshot.Spells.begin(), snapshot.Spells.end(),
                             [](auto const& value) { return value.RequestedSpell == ReadinessPowerSpell::Id; });
    ASSERT_NE(fact, snapshot.Spells.end());
    ASSERT_TRUE(fact->Effects[0]);
    EXPECT_EQ(fact->Effects[0]->Minimum, 101);
    EXPECT_EQ(fact->Effects[0]->Maximum, 107);
    EXPECT_FALSE(fact->Effects[1]);
    EXPECT_FALSE(fact->Effects[2]);
    EXPECT_EQ(player->GetPower(POWER_MANA), 150u);
    spell.Info->Effects[0].BasePoints = 200;
    EXPECT_EQ(fact->Effects[0]->Minimum, 101);
    EXPECT_EQ(fact->Effects[0]->Maximum, 107);
}

TEST_F(PveReadinessRuntimeTest, IncomingDamageWorkloadMatchesNativeNpcArmorBaselineWithoutDealingDamage)
{
    auto* player = CreateTestPlayer();
    player->SetLevel(80);
    player->SetMaxHealth(1000);
    player->SetHealth(1000);
    PveReadinessSnapshot snapshot;
    snapshot.Health = snapshot.MaximumHealth = 1000;
    snapshot.Combat.Data = Readiness::Ready;
    snapshot.Combat.CastTimeMultiplier = 1.0f;
    for (std::int32_t armor : {0, 500, 7000, 30000, std::numeric_limits<std::int32_t>::max()})
    {
        player->SetArmor(armor);
        snapshot.Armor = player->GetArmor();
        for (auto level : {1u, 59u, 60u, 80u, 83u, 255u})
            for (std::uint32_t damage :
                 {1u, 3u, 1000u, static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max())})
            {
                SCOPED_TRACE(armor);
                SCOPED_TRACE(level);
                SCOPED_TRACE(damage);
                std::array<PveIncomingHitWork, 1> work{{{damage, 3, level, PveDamageMitigation::Armor}}};
                auto cost = EstimatePveDamageWorkloadCost(snapshot, work);
                ASSERT_TRUE(cost);
                auto native = Unit::CalcArmorReducedDamage(nullptr, player, damage, nullptr,
                                                           static_cast<std::uint8_t>(level), BASE_ATTACK);
                EXPECT_EQ(cost->IncomingDamage, static_cast<std::uint64_t>(native) * 3);
                EXPECT_EQ(player->GetHealth(), 1000u);
                EXPECT_TRUE(player->GetSpellHistory()->GetSpellCooldowns().empty());
            }
    }
    RecordProperty("native_armor_baseline_reference_combinations", 120);
    RecordProperty("native_armor_baseline_dealt_damage", 0);
    RecordProperty("native_armor_baseline_production_capacity_granted", 0);
}

TEST_F(PveReadinessRuntimeTest, ScalingInputCopiesNativeMetadataWithoutSpendingOrModifyingResources)
{
    ReadinessPowerSpell spell;
    auto* player = CreateTestPlayer();
    SupplyReadinessMana(*player);
    ReadinessCostModifiers modifiers{*player, -30, -20};
    spell.Info->DmgClass = SPELL_DAMAGE_CLASS_MAGIC;
    spell.Info->Effects[0].BonusMultiplier = 0.857f;
    spell.Info->Effects[1].BonusMultiplier = 0.25f;
    spell.Info->Effects[2].BonusMultiplier = -1.0f;
    auto input = ObserveSupportSpellScalingInput(*player, *spell.Info);
    ASSERT_TRUE(input);
    EXPECT_EQ(input->Spell, ReadinessPowerSpell::Id);
    EXPECT_EQ(input->CasterLevel, 80u);
    EXPECT_EQ(input->SchoolMask, SPELL_SCHOOL_MASK_FIRE);
    EXPECT_EQ(input->DamageClass, SPELL_DAMAGE_CLASS_MAGIC);
    EXPECT_FLOAT_EQ(input->EffectBonusMultipliers[0], 0.857f);
    EXPECT_FLOAT_EQ(input->EffectBonusMultipliers[1], 0.25f);
    EXPECT_FLOAT_EQ(input->EffectBonusMultipliers[2], -1.0f);
    EXPECT_FALSE(input->DatabaseOverride);
    spell.Info->Effects[0].BonusMultiplier = 3.0f;
    EXPECT_FLOAT_EQ(input->EffectBonusMultipliers[0], 0.857f);
    EXPECT_EQ(player->GetPower(POWER_MANA), 150u);
    EXPECT_EQ(player->GetSpellModList(SPELLMOD_COST).size(), 2u);
    EXPECT_EQ(modifiers.Modifiers[0]->value, -30);
    EXPECT_EQ(modifiers.Modifiers[1]->value, -20);
    EXPECT_TRUE(player->GetSpellHistory()->GetSpellCooldowns().empty());
}

TEST_F(PveReadinessRuntimeTest, ScalingInputRejectsNoncanonicalAndZeroSpellIdentity)
{
    ReadinessPowerSpell spell;
    auto* player = CreateTestPlayer();
    SupplyReadinessMana(*player);
    auto clone = std::unique_ptr<SpellInfo>(SpellInfoBuilder().WithId(ReadinessPowerSpell::Id).Build());
    EXPECT_FALSE(ObserveSupportSpellScalingInput(*player, *clone));
    spell.Info->Id = 0;
    EXPECT_FALSE(ObserveSupportSpellScalingInput(*player, *spell.Info));
    spell.Info->Id = ReadinessPowerSpell::Id;
    EXPECT_TRUE(ObserveSupportSpellScalingInput(*player, *spell.Info));
}

TEST_F(PveReadinessRuntimeTest, ScalingInputRejectsUnknownSchoolBitsAndInvalidDamageClass)
{
    ReadinessPowerSpell spell;
    auto* player = CreateTestPlayer();
    SupplyReadinessMana(*player);
    for (auto mask : {0u, 128u, 129u, std::numeric_limits<std::uint32_t>::max()})
    {
        spell.Info->SchoolMask = mask;
        EXPECT_FALSE(ObserveSupportSpellScalingInput(*player, *spell.Info));
    }
    spell.Info->SchoolMask = SPELL_SCHOOL_MASK_ALL;
    for (auto damageClass : {4u, std::numeric_limits<std::uint32_t>::max()})
    {
        spell.Info->DmgClass = damageClass;
        EXPECT_FALSE(ObserveSupportSpellScalingInput(*player, *spell.Info));
    }
    spell.Info->DmgClass = SPELL_DAMAGE_CLASS_NONE;
    auto input = ObserveSupportSpellScalingInput(*player, *spell.Info);
    ASSERT_TRUE(input);
    EXPECT_EQ(input->SchoolMask, SPELL_SCHOOL_MASK_ALL);
}

TEST_F(PveReadinessRuntimeTest, ScalingInputRejectsEveryNonfiniteClientEffectCoefficient)
{
    ReadinessPowerSpell spell;
    auto* player = CreateTestPlayer();
    SupplyReadinessMana(*player);
    for (std::size_t effect = 0; effect < MAX_SPELL_EFFECTS; ++effect)
        for (auto invalid : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
                             -std::numeric_limits<float>::infinity()})
        {
            spell.Info->Effects[effect].BonusMultiplier = invalid;
            EXPECT_FALSE(ObserveSupportSpellScalingInput(*player, *spell.Info));
            spell.Info->Effects[effect].BonusMultiplier = 0.0f;
        }
    EXPECT_TRUE(ObserveSupportSpellScalingInput(*player, *spell.Info));
}

TEST_F(PveReadinessRuntimeTest, ScalingInputUsesCurrentNativeDownrankPenaltyAndCopiesItsLevel)
{
    ReadinessPowerSpell spell;
    auto* player = CreateTestPlayer();
    SupplyReadinessMana(*player);
    for (auto casterLevel : {1u, 19u, 20u, 65u, 80u, 255u})
        for (auto spellLevel : {0u, 1u, 19u, 20u, 65u, 80u})
            for (auto maximumLevel : {0u, 80u})
            {
                player->SetLevel(casterLevel);
                spell.Info->SpellLevel = spellLevel;
                spell.Info->MaxLevel = maximumLevel;
                auto input = ObserveSupportSpellScalingInput(*player, *spell.Info);
                ASSERT_TRUE(input);
                EXPECT_EQ(input->CasterLevel, casterLevel);
                EXPECT_FLOAT_EQ(input->LevelPenalty, player->CalculateLevelPenalty(spell.Info));
                EXPECT_GE(input->LevelPenalty, 0.0f);
                EXPECT_LE(input->LevelPenalty, 1.0f);
            }
    player->SetLevel(80);
    spell.Info->SpellLevel = 10;
    spell.Info->MaxLevel = 80;
    auto input = ObserveSupportSpellScalingInput(*player, *spell.Info);
    ASSERT_TRUE(input);
    EXPECT_FLOAT_EQ(input->LevelPenalty, 0.125f);
    player->SetLevel(20);
    EXPECT_EQ(input->CasterLevel, 80u);
    EXPECT_FLOAT_EQ(input->LevelPenalty, 0.125f);
    RecordProperty("native_scaling_level_reference_combinations", 72);
}

TEST_F(PveReadinessRuntimeTest, ScalingInputRejectsAnUninitializedCasterLevel)
{
    ReadinessPowerSpell spell;
    auto* player = CreateTestPlayer();
    player->SetLevel(0);
    EXPECT_FALSE(ObserveSupportSpellScalingInput(*player, *spell.Info));
}

TEST_F(PveReadinessRuntimeTest, ScalingInputIsCopiedIntoTheLearnedReadinessFactWithoutGrantingPerformance)
{
    ReadinessPowerSpell spell;
    auto* player = CreateTestPlayer();
    SupplyReadinessMana(*player);
    auto ai = CreateAi(player);
    spell.Info->Effects[0].BonusMultiplier = 0.857f;
    ASSERT_TRUE(player->addSpell(ReadinessPowerSpell::Id, SPEC_MASK_ALL, true));
    auto snapshot = CapturePveReadiness(*player, ai.get(), Ticket(player, ai.get()));
    auto fact = std::find_if(snapshot.Spells.begin(), snapshot.Spells.end(),
                             [](auto const& value) { return value.RequestedSpell == ReadinessPowerSpell::Id; });
    ASSERT_NE(fact, snapshot.Spells.end());
    ASSERT_TRUE(fact->Scaling);
    EXPECT_EQ(fact->Scaling->Spell, fact->LearnedSpell);
    EXPECT_FLOAT_EQ(fact->Scaling->EffectBonusMultipliers[0], 0.857f);
    EXPECT_FALSE(fact->Scaling->DatabaseOverride);
    spell.Info->Effects[0].BonusMultiplier = 2.0f;
    EXPECT_FLOAT_EQ(fact->Scaling->EffectBonusMultipliers[0], 0.857f);
    EXPECT_EQ(player->GetPower(POWER_MANA), 150u);
    EXPECT_TRUE(player->GetSpellHistory()->GetSpellCooldowns().empty());
    RecordProperty("native_scaling_production_capacity_granted", 0);
}

TEST_F(PveReadinessRuntimeTest, OutputSpellModifiersAreCopiedIntoLearnedFactsWithoutGrantingPerformance)
{
    ReadinessPowerSpell spell;
    auto* player = CreateTestPlayer();
    SupplyReadinessMana(*player);
    auto ai = CreateAi(player);
    ASSERT_TRUE(player->addSpell(ReadinessPowerSpell::Id, SPEC_MASK_ALL, true));
    auto snapshot = CapturePveReadiness(*player, ai.get(), Ticket(player, ai.get()));
    auto fact = std::find_if(snapshot.Spells.begin(), snapshot.Spells.end(),
                             [](auto const& value) { return value.RequestedSpell == ReadinessPowerSpell::Id; });
    ASSERT_NE(fact, snapshot.Spells.end());
    ASSERT_TRUE(fact->Scaling && fact->Scaling->OutputSpellModifiers);
    EXPECT_EQ(fact->Scaling->OutputSpellModifiers->Spell, fact->LearnedSpell);
    EXPECT_FLOAT_EQ(fact->Scaling->OutputSpellModifiers->Direct.Multiplier, 1.0f);
    EXPECT_EQ(player->GetPower(POWER_MANA), 150u);
    EXPECT_TRUE(player->GetSpellHistory()->GetSpellCooldowns().empty());
    RecordProperty("native_output_spell_modifiers_production_capacity_granted", 0);
}

TEST_F(PveReadinessRuntimeTest, AttackIntervalMatchesNativeResetWithoutMutatingTheObservedTimer)
{
    auto* player = CreateTestPlayer();
    for (std::uint8_t weapon = 0; weapon < MAX_ATTACK; ++weapon)
        for (float field : {1500.0f, 1500.8f, 2000.4f, 3000.9f})
            for (float speed : {0.33f, 0.5f, 1.0f, 1.2f})
            {
                auto attack = static_cast<WeaponAttackType>(weapon);
                player->SetFloatValue(static_cast<uint16>(UNIT_FIELD_BASEATTACKTIME) + weapon, field);
                player->m_modAttackSpeedPct[weapon] = speed;
                player->setAttackTimer(attack, 777);
                auto observed = ObserveSupportAttackInterval(*player, weapon);
                ASSERT_TRUE(observed);
                EXPECT_EQ(player->getAttackTimer(attack), 777);
                EXPECT_EQ(observed->BaseIntervalMs, player->GetAttackTime(attack));
                EXPECT_FLOAT_EQ(observed->NativeIntervalFieldMs, field);
                EXPECT_FLOAT_EQ(observed->SpeedMultiplier, speed);
                // Explicit native reference only in this test, never in the observation helper.
                player->resetAttackTimer(attack);
                EXPECT_EQ(observed->ResetIntervalMs, static_cast<std::uint32_t>(player->getAttackTimer(attack)));
            }
    RecordProperty("native_attack_interval_reset_reference_combinations", 48);
    RecordProperty("native_attack_interval_actual_attacks", 0);
}

TEST_F(PveReadinessRuntimeTest, AttackIntervalRejectsInvalidNativeConversionsWithoutChangingTimer)
{
    auto* player = CreateTestPlayer();
    player->setAttackTimer(BASE_ATTACK, 777);
    player->m_modAttackSpeedPct[BASE_ATTACK] = 1.0f;
    for (float field : {0.0f, -1.0f, 0.5f, 2147483648.0f, 4294967296.0f, std::numeric_limits<float>::max(),
                        std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()})
    {
        player->SetFloatValue(UNIT_FIELD_BASEATTACKTIME, field);
        EXPECT_FALSE(ObserveSupportAttackInterval(*player, BASE_ATTACK));
        EXPECT_EQ(player->getAttackTimer(BASE_ATTACK), 777);
    }
    player->SetFloatValue(UNIT_FIELD_BASEATTACKTIME, 1000.0f);
    for (float speed : {0.0f, -1.0f, std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
                        std::numeric_limits<float>::denorm_min()})
    {
        player->m_modAttackSpeedPct[BASE_ATTACK] = speed;
        EXPECT_FALSE(ObserveSupportAttackInterval(*player, BASE_ATTACK));
    }
    player->SetFloatValue(UNIT_FIELD_BASEATTACKTIME, 1.0f);
    player->m_modAttackSpeedPct[BASE_ATTACK] = 0.33f;  // Native base3, reset<1, unsafe for a timed workload.
    EXPECT_FALSE(ObserveSupportAttackInterval(*player, BASE_ATTACK));
    EXPECT_FALSE(ObserveSupportAttackInterval(*player, 3));
    EXPECT_FALSE(ObserveSupportAttackInterval(*player, 255));
    EXPECT_EQ(player->getAttackTimer(BASE_ATTACK), 777);
}

TEST_F(PveReadinessRuntimeTest, AttackIntervalIsCopiedSeparatelyFromNativeBaseAndHastedStatistics)
{
    auto* player = CreateTestPlayer();
    SupplyReadinessMana(*player);
    auto ai = CreateAi(player);
    for (std::uint8_t weapon = 0; weapon < MAX_ATTACK; ++weapon)
    {
        player->SetFloatValue(static_cast<uint16>(UNIT_FIELD_BASEATTACKTIME) + weapon, 1500.9f);
        player->m_modAttackSpeedPct[weapon] = 0.75f;
    }
    auto snapshot = CapturePveReadiness(*player, ai.get(), Ticket(player, ai.get()));
    ASSERT_EQ(snapshot.Combat.Data, Readiness::Ready);
    for (auto const& weapon : snapshot.Combat.Weapons)
    {
        EXPECT_FLOAT_EQ(weapon.EffectiveIntervalMs, 1500.9f);
        EXPECT_EQ(weapon.BaseIntervalMs, 2001u);
        ASSERT_TRUE(weapon.NativeResetIntervalMs);
        EXPECT_EQ(*weapon.NativeResetIntervalMs, 1500u);
    }
    player->SetFloatValue(UNIT_FIELD_BASEATTACKTIME, 2000.0f);
    EXPECT_EQ(*snapshot.Combat.Weapons[0].NativeResetIntervalMs, 1500u);
}

TEST_F(PveReadinessRuntimeTest, AttackIntervalUnknownResetDoesNotInventThroughputOrDiscardFiniteRawStatistics)
{
    auto* player = CreateTestPlayer();
    SupplyReadinessMana(*player);
    auto ai = CreateAi(player);
    for (std::uint8_t weapon = 0; weapon < MAX_ATTACK; ++weapon)
    {
        player->SetFloatValue(static_cast<uint16>(UNIT_FIELD_BASEATTACKTIME) + weapon, 1.0f);
        player->m_modAttackSpeedPct[weapon] = 0.33f;
    }
    auto snapshot = CapturePveReadiness(*player, ai.get(), Ticket(player, ai.get()));
    ASSERT_EQ(snapshot.Combat.Data, Readiness::Ready);
    for (auto const& weapon : snapshot.Combat.Weapons)
    {
        EXPECT_EQ(weapon.BaseIntervalMs, 3u);
        EXPECT_FALSE(weapon.NativeResetIntervalMs);
    }
    RecordProperty("native_attack_interval_production_capacity_granted", 0);
}

namespace
{
struct HealingPercentScene
{
    static constexpr std::uint32_t SpellId = 920700;
    Player& Owner;
    SpellInfo* Info = nullptr;
    Spell* Taking = nullptr;
    std::vector<std::pair<std::uint32_t, std::int32_t>> Auras;
    std::uint32_t Next = SpellId + 1;
    explicit HealingPercentScene(Player& owner, bool hybrid = false) : Owner(owner)
    {
        EXPECT_FALSE(sSpellMgr->GetSpellInfo(SpellId));
        Owner.GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        Owner.SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_PRIEST);
        Owner.SetLevel(80);
        Owner.SetMaxHealth(1000);
        Owner.SetHealth(1000);
        Owner.setPowerType(POWER_MANA);
        Owner.SetMaxPower(POWER_MANA, 1000);
        Owner.SetPower(POWER_MANA, 500);
        Owner.SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
        Info = SpellInfoBuilder()
                   .WithId(SpellId)
                   .WithSpellFamilyName(SPELLFAMILY_PRIEST)
                   .WithSpellFamilyFlags(1)
                   .WithSchoolMask(SPELL_SCHOOL_MASK_HOLY)
                   .WithEffect(0, SPELL_EFFECT_HEAL)
                   .Build();
        if (hybrid)
        {
            Info->Effects[1].Effect = SPELL_EFFECT_APPLY_AURA;
            Info->Effects[1].ApplyAuraName = SPELL_AURA_PERIODIC_HEAL;
            Info->Effects[1].Amplitude = 3000;
        }
        Info->DmgClass = SPELL_DAMAGE_CLASS_MAGIC;
        // The native constructor leaves these caches to SpellMgr's startup finalizer.
        // Match that step before registration/auras; the raw test builder only calls the constructor.
        Info->_spellSpecific = Info->LoadSpellSpecific();
        Info->_auraState = Info->LoadAuraState();
        sSpellMgr->SetSpellInfoForTest(SpellId, Info);
        EXPECT_TRUE(Owner.addSpell(SpellId, SPEC_MASK_ALL, true));
    }
    Aura* AddAura(AuraType type, std::int32_t amount, std::int32_t misc = 0, bool passive = false,
                  std::uint8_t charges = 0)
    {
        auto id = Next++;
        EXPECT_FALSE(sSpellMgr->GetSpellInfo(id));
        auto* info = SpellInfoBuilder()
                         .WithId(id)
                         .WithSpellFamilyName(SPELLFAMILY_PRIEST)
                         .WithProcCharges(charges)
                         .WithEffect(0, SPELL_EFFECT_APPLY_AURA, type)
                         .WithEffectBasePoints(0, amount)
                         .WithEffectMiscValue(0, misc)
                         .Build();
        info->Effects[0].SpellClassMask = flag96(1, 0, 0);
        if (passive)
            info->Attributes |= SPELL_ATTR0_PASSIVE;
        info->_spellSpecific = info->LoadSpellSpecific();
        info->_auraState = info->LoadAuraState();
        sSpellMgr->SetSpellInfoForTest(id, info);
        auto* aura = Owner.AddAura(id, &Owner);
        Auras.emplace_back(id, aura && aura->GetEffect(EFFECT_0) ? aura->GetEffect(EFFECT_0)->GetAmount() : 0);
        return aura;
    }
    void StopTaking()
    {
        if (Taking)
            Owner.SetSpellModTakingSpell(Taking, false);
        Taking = nullptr;
    }
    ~HealingPercentScene()
    {
        StopTaking();
        // Malformed-value tests change only stored amounts, after safe registration. Restore all
        // original values before any native removal handler recalculates other aura-dependent data.
        for (auto [id, amount] : Auras)
            if (auto* aura = Owner.GetAura(id))
                if (auto* effect = aura->GetEffect(EFFECT_0))
                    effect->SetAmount(amount);
        for (auto [id, amount] : Auras)
        {
            (void)amount;
            Owner.RemoveAurasDueToSpell(id);
        }
        for (auto [id, amount] : Auras)
        {
            (void)amount;
            sSpellMgr->SetSpellInfoForTest(id, nullptr);
        }
        sSpellMgr->SetSpellInfoForTest(SpellId, nullptr);
    }
};
}  // namespace

TEST_F(PveReadinessRuntimeTest, HealingPercentMatchesTheCurrentNativeDirectAndPeriodicPercentStage)
{
    auto* player = CreateTestPlayer();
    HealingPercentScene scene(*player, true);
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_MOD_HEALING_DONE_PERCENT, 25));
    for (bool periodic : {false, true})
    {
        auto observed = ObserveSupportHealingPercentDone(*player, *player, *scene.Info, periodic);
        ASSERT_TRUE(observed);
        EXPECT_FLOAT_EQ(*observed, 1.25f);
        EXPECT_FLOAT_EQ(*observed, player->SpellPctHealingModsDone(player, scene.Info, periodic ? DOT : HEAL));
    }
    EXPECT_EQ(player->GetHealth(), 1000u);
    EXPECT_EQ(player->GetPower(POWER_MANA), 500u);
    EXPECT_TRUE(player->GetSpellHistory()->GetSpellCooldowns().empty());
}

TEST_F(PveReadinessRuntimeTest, HealingPercentFollowsTheNativeRecipientHealthConditionWithoutHealing)
{
    auto* player = CreateTestPlayer();
    HealingPercentScene scene(*player);
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_OVERRIDE_CLASS_SCRIPTS, 15, 21));
    for (std::uint32_t health : {1000u, 500u, 499u, 100u})
    {
        player->SetHealth(health);
        auto observed = ObserveSupportHealingPercentDone(*player, *player, *scene.Info);
        ASSERT_TRUE(observed);
        EXPECT_FLOAT_EQ(*observed, health < 500 ? 1.15f : 1.0f);
        EXPECT_FLOAT_EQ(*observed, player->SpellPctHealingModsDone(player, scene.Info, HEAL));
        EXPECT_EQ(player->GetHealth(), health);
    }
    RecordProperty("native_healing_percent_hp_condition_samples", 4);
    RecordProperty("native_healing_percent_actual_healing", 0);
}

TEST_F(PveReadinessRuntimeTest, HealingPercentRejectsNoncanonicalUnknownUnsupportedAndWrongEffectInputs)
{
    auto* player = CreateTestPlayer();
    HealingPercentScene scene(*player);
    auto clone = SpellInfoBuilder().WithId(HealingPercentScene::SpellId).BuildUnique();
    EXPECT_FALSE(ObserveSupportHealingPercentDone(*player, *player, *clone));
    EXPECT_FALSE(ObserveSupportHealingPercentDone(*player, *player, *scene.Info, true));
    scene.Info->SchoolMask = 128;
    EXPECT_FALSE(ObserveSupportHealingPercentDone(*player, *player, *scene.Info));
    scene.Info->SchoolMask = SPELL_SCHOOL_MASK_HOLY;
    scene.Info->SpellFamilyName = SPELLFAMILY_GENERIC;
    EXPECT_FALSE(ObserveSupportHealingPercentDone(*player, *player, *scene.Info));
    scene.Info->SpellFamilyName = SPELLFAMILY_PRIEST;
    scene.Info->Attributes |= SPELL_ATTR0_PASSIVE;
    EXPECT_FALSE(ObserveSupportHealingPercentDone(*player, *player, *scene.Info));
    scene.Info->Attributes &= ~SPELL_ATTR0_PASSIVE;
    auto unknown = SpellInfoBuilder()
                       .WithId(920699)
                       .WithSpellFamilyName(SPELLFAMILY_PRIEST)
                       .WithSchoolMask(SPELL_SCHOOL_MASK_HOLY)
                       .WithEffect(0, SPELL_EFFECT_HEAL)
                       .BuildUnique();
    sSpellMgr->SetSpellInfoForTest(920699, unknown.release());
    struct ReleaseUnknown
    {
        ~ReleaseUnknown() { sSpellMgr->SetSpellInfoForTest(920699, nullptr); }
    } cleanup;
    EXPECT_FALSE(ObserveSupportHealingPercentDone(*player, *player, *sSpellMgr->GetSpellInfo(920699)));
}

TEST_F(PveReadinessRuntimeTest, HealingPercentRejectsForeignPhaseAbsentAndControlledCurrentActors)
{
    auto* player = CreateTestPlayer();
    auto* other = CreateTestPlayer(2);
    HealingPercentScene scene(*player);
    other->SetMaxHealth(1000);
    other->SetHealth(1000);
    player->SetPhaseMask(1, false);
    other->SetPhaseMask(2, false);
    EXPECT_FALSE(ObserveSupportHealingPercentDone(*player, *other, *scene.Info));
    player->SetOwnerGUID(other->GetGUID());
    EXPECT_FALSE(ObserveSupportHealingPercentDone(*player, *player, *scene.Info));
    player->SetOwnerGUID(ObjectGuid::Empty);
    player->SetHealth(0);
    EXPECT_FALSE(ObserveSupportHealingPercentDone(*player, *player, *scene.Info));
    player->SetHealth(1000);
    player->RemoveFromWorld();
    EXPECT_FALSE(ObserveSupportHealingPercentDone(*player, *player, *scene.Info));
    player->AddToWorld();
}

TEST_F(PveReadinessRuntimeTest, HealingPercentBoundsRelevantNativeAuraTraversal)
{
    auto* player = CreateTestPlayer();
    HealingPercentScene scene(*player);
    for (unsigned index = 0; index < 256; ++index)
        ASSERT_TRUE(scene.AddAura(SPELL_AURA_MOD_HEALING_DONE_PERCENT, 0, 0, true));
    ASSERT_EQ(player->GetAuraEffectsByType(SPELL_AURA_MOD_HEALING_DONE_PERCENT).size(), 256u);
    EXPECT_TRUE(ObserveSupportHealingPercentDone(*player, *player, *scene.Info));
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_MOD_HEALING_DONE_PERCENT, 0, 0, true));
    ASSERT_EQ(player->GetAuraEffectsByType(SPELL_AURA_MOD_HEALING_DONE_PERCENT).size(), 257u);
    EXPECT_FALSE(ObserveSupportHealingPercentDone(*player, *player, *scene.Info));
}

TEST_F(PveReadinessRuntimeTest, HealingPercentRejectsNonfiniteNativeMultiplierWithoutUnsafeRegistration)
{
    auto* player = CreateTestPlayer();
    HealingPercentScene scene(*player);
    for (unsigned index = 0; index < 16; ++index)
        ASSERT_TRUE(scene.AddAura(SPELL_AURA_MOD_HEALING_DONE_PERCENT, 0, 0, true));
    auto* first = player->GetAuraEffectsByType(SPELL_AURA_MOD_HEALING_DONE_PERCENT).front();
    first->SetAmount(std::numeric_limits<std::int32_t>::min());
    EXPECT_FALSE(ObserveSupportHealingPercentDone(*player, *player, *scene.Info));
    first->SetAmount(0);
    for (auto* effect : player->GetAuraEffectsByType(SPELL_AURA_MOD_HEALING_DONE_PERCENT))
        effect->SetAmount(1000000);
    EXPECT_FALSE(std::isfinite(player->SpellPctHealingModsDone(player, scene.Info, HEAL)));
    EXPECT_FALSE(ObserveSupportHealingPercentDone(*player, *player, *scene.Info));
    EXPECT_EQ(player->GetHealth(), 1000u);
    EXPECT_EQ(player->GetPower(POWER_MANA), 500u);
}

TEST_F(PveReadinessRuntimeTest, HealingPercentPreservesSignedNativeValuesAndDoesNotConsumeChargedState)
{
    auto* player = CreateTestPlayer();
    HealingPercentScene scene(*player);
    auto* aura = scene.AddAura(SPELL_AURA_MOD_HEALING_DONE_PERCENT, -200, 0, false, 1);
    ASSERT_TRUE(aura && aura->IsUsingCharges());
    Spell current(player, scene.Info, TRIGGERED_NONE);
    scene.Taking = &current;
    player->SetSpellModTakingSpell(&current, true);
    auto observed = ObserveSupportHealingPercentDone(*player, *player, *scene.Info);
    ASSERT_TRUE(observed);
    EXPECT_FLOAT_EQ(*observed, -1.0f);
    EXPECT_TRUE(current.m_appliedMods.empty());
    EXPECT_EQ(aura->GetCharges(), 1u);
    EXPECT_EQ(player->GetHealth(), 1000u);
    scene.StopTaking();
}

TEST_F(PveReadinessRuntimeTest, HealingPercentSelfFactsRemainBoundToTheirOwnCopiedSnapshot)
{
    auto* player = CreateTestPlayer();
    HealingPercentScene scene(*player, true);
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_MOD_HEALING_DONE_PERCENT, 25));
    auto ticket = Ticket(player, nullptr);
    ticket.Query.Spells = {HealingPercentScene::SpellId};
    auto snapshot = CapturePveReadiness(*player, nullptr, ticket);
    auto fact = std::find_if(snapshot.Spells.begin(), snapshot.Spells.end(),
                             [](auto const& value) { return value.RequestedSpell == HealingPercentScene::SpellId; });
    ASSERT_NE(fact, snapshot.Spells.end());
    ASSERT_TRUE(fact->SelfDirectHealingPercentDone && fact->SelfPeriodicHealingPercentDone);
    EXPECT_FLOAT_EQ(*fact->SelfDirectHealingPercentDone, 1.25f);
    EXPECT_FLOAT_EQ(*fact->SelfPeriodicHealingPercentDone, 1.25f);
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_OVERRIDE_CLASS_SCRIPTS, 15, 21));
    player->SetHealth(400);
    auto current = ObserveSupportHealingPercentDone(*player, *player, *scene.Info);
    ASSERT_TRUE(current);
    EXPECT_FLOAT_EQ(*current, 1.4375f);
    EXPECT_FLOAT_EQ(*fact->SelfDirectHealingPercentDone, 1.25f);
    EXPECT_EQ(snapshot.Health, 1000u);
    RecordProperty("native_healing_percent_production_capacity_granted", 0);
}

TEST_F(PveReadinessRuntimeTest, DirectHealStageMatchesNativeSamplesWithoutActualHealingOrResourceChanges)
{
    auto* player = CreateTestPlayer();
    HealingPercentScene scene(*player);
    scene.Info->Effects[0].BasePoints = 100;
    scene.Info->Effects[0].DieSides = 7;
    scene.Info->Effects[0].BonusMultiplier = 0.5f;
    player->ApplySpellPowerBonus(1111, true);
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_MOD_HEALING_DONE_PERCENT, 25));
    auto observed = ObserveSupportDirectHealStage(*player, *player, *scene.Info, 0);
    ASSERT_TRUE(observed);
    EXPECT_EQ(observed->Minimum, 820u);
    EXPECT_EQ(observed->Maximum, 827u);
    for (std::uint32_t base = 101; base <= 107; ++base)
    {
        auto native = player->SpellHealingBonusDone(player, scene.Info, base, HEAL, 0);
        EXPECT_GE(native, observed->Minimum);
        EXPECT_LE(native, observed->Maximum);
    }
    EXPECT_EQ(player->GetHealth(), 1000u);
    EXPECT_EQ(player->GetPower(POWER_MANA), 500u);
    EXPECT_TRUE(player->GetSpellHistory()->GetSpellCooldowns().empty());
    RecordProperty("native_direct_heal_stage_base_samples", 7);
    RecordProperty("native_direct_heal_stage_actual_healing", 0);
}

TEST_F(PveReadinessRuntimeTest, DirectHealStageAggregatesAdvertisedPowerBeforeItsSingleNativeTruncation)
{
    auto* player = CreateTestPlayer();
    HealingPercentScene scene(*player);
    scene.Info->Effects[0].BasePoints = 100;
    scene.Info->Effects[0].DieSides = 0;
    scene.Info->Effects[0].BonusMultiplier = 0.5f;
    player->ApplySpellPowerBonus(1, true);
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_OVERRIDE_CLASS_SCRIPTS, 1, 4415));
    auto observed = ObserveSupportDirectHealStage(*player, *player, *scene.Info, 0);
    ASSERT_TRUE(observed);
    EXPECT_EQ(observed->Minimum, 101u);  // trunc((base SP1 + override SP1)*0.5), not two truncations.
    EXPECT_EQ(observed->Maximum, 101u);
    EXPECT_EQ(observed->Minimum, player->SpellHealingBonusDone(player, scene.Info, 100, HEAL, 0));
}

TEST_F(PveReadinessRuntimeTest, DirectHealStageKeepsPercentBeforeTheNativeFlatOutputModifier)
{
    auto* player = CreateTestPlayer();
    HealingPercentScene scene(*player);
    scene.Info->Effects[0].BasePoints = 100;
    scene.Info->Effects[0].DieSides = 0;
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_MOD_HEALING_DONE_PERCENT, 25));
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_ADD_FLAT_MODIFIER, 10, SPELLMOD_DAMAGE));
    auto observed = ObserveSupportDirectHealStage(*player, *player, *scene.Info, 0);
    ASSERT_TRUE(observed);
    EXPECT_EQ(observed->Minimum, 135u);  // (100*1.25)+10, not (100+10)*1.25.
    EXPECT_EQ(observed->Minimum, player->SpellHealingBonusDone(player, scene.Info, 100, HEAL, 0));
}

TEST_F(PveReadinessRuntimeTest, DirectHealStageReordersBoundsAfterANativeNegativeOutputMultiplier)
{
    auto* player = CreateTestPlayer();
    HealingPercentScene scene(*player);
    scene.Info->Effects[0].BasePoints = 100;
    scene.Info->Effects[0].DieSides = 7;
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_ADD_PCT_MODIFIER, -200, SPELLMOD_DAMAGE));
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_ADD_FLAT_MODIFIER, 2000, SPELLMOD_DAMAGE));
    auto observed = ObserveSupportDirectHealStage(*player, *player, *scene.Info, 0);
    ASSERT_TRUE(observed);
    EXPECT_EQ(observed->Minimum, 1893u);
    EXPECT_EQ(observed->Maximum, 1899u);
    for (std::uint32_t base = 101; base <= 107; ++base)
    {
        auto native = player->SpellHealingBonusDone(player, scene.Info, base, HEAL, 0);
        EXPECT_GE(native, observed->Minimum);
        EXPECT_LE(native, observed->Maximum);
    }
}

TEST_F(PveReadinessRuntimeTest, DirectHealStageDoesNotBorrowAChargedBonusReservation)
{
    auto* player = CreateTestPlayer();
    HealingPercentScene scene(*player);
    scene.Info->Effects[0].BasePoints = 100;
    scene.Info->Effects[0].BonusMultiplier = 0.5f;
    player->ApplySpellPowerBonus(1000, true);
    auto* aura = scene.AddAura(SPELL_AURA_ADD_PCT_MODIFIER, 50, SPELLMOD_BONUS_MULTIPLIER, false, 1);
    ASSERT_TRUE(aura && aura->IsUsingCharges());
    Spell current(player, scene.Info, TRIGGERED_NONE);
    scene.Taking = &current;
    player->SetSpellModTakingSpell(&current, true);
    EXPECT_FALSE(ObserveSupportDirectHealStage(*player, *player, *scene.Info, 0));
    EXPECT_TRUE(current.m_appliedMods.empty());
    EXPECT_EQ(aura->GetCharges(), 1u);
    EXPECT_EQ(player->GetHealth(), 1000u);
    EXPECT_EQ(player->GetPower(POWER_MANA), 500u);
    scene.StopTaking();
}

TEST_F(PveReadinessRuntimeTest, DirectHealStageRejectsUnsafeNativePowerSumsBeforeTheGetter)
{
    auto* player = CreateTestPlayer();
    HealingPercentScene scene(*player);
    scene.Info->Effects[0].BasePoints = 100;
    scene.Info->Effects[0].BonusMultiplier = 1.0f;
    player->ApplySpellPowerBonus(std::numeric_limits<std::int32_t>::max(), true);
    player->ApplySpellHealingBonus(std::numeric_limits<std::int32_t>::max(), true);
    EXPECT_FALSE(ObserveSupportNativeHealingPower(*player, *scene.Info));
    EXPECT_FALSE(ObserveSupportDirectHealStage(*player, *player, *scene.Info, 0));
    // No unsafe full native bonus reference is called with these malformed values.
}

TEST_F(PveReadinessRuntimeTest, DirectHealStageRejectsSignedBasePlusBonusOverflowBeforeNativeConversion)
{
    auto* player = CreateTestPlayer();
    HealingPercentScene scene(*player);
    scene.Info->Effects[0].BasePoints = std::numeric_limits<std::int32_t>::max();
    scene.Info->Effects[0].DieSides = 0;
    scene.Info->Effects[0].BonusMultiplier = 1.0f;
    player->ApplySpellPowerBonus(100, true);
    EXPECT_FALSE(ObserveSupportDirectHealStage(*player, *player, *scene.Info, 0));
}

TEST_F(PveReadinessRuntimeTest, DirectHealStageRetainsEffectModeAndCurrentRecipientDomainChecks)
{
    auto* player = CreateTestPlayer();
    auto* other = CreateTestPlayer(2);
    HealingPercentScene scene(*player);
    scene.Info->Effects[0].BasePoints = 100;
    EXPECT_FALSE(ObserveSupportDirectHealStage(*player, *player, *scene.Info, 1));
    EXPECT_FALSE(ObserveSupportDirectHealStage(*player, *player, *scene.Info, 255));
    scene.Info->DmgClass = SPELL_DAMAGE_CLASS_MELEE;
    EXPECT_FALSE(ObserveSupportDirectHealStage(*player, *player, *scene.Info, 0));
    scene.Info->DmgClass = SPELL_DAMAGE_CLASS_MAGIC;
    scene.Info->Effects[0].BasePoints = -10;
    EXPECT_FALSE(ObserveSupportDirectHealStage(*player, *player, *scene.Info, 0));
    scene.Info->Effects[0].BasePoints = 100;
    other->SetMaxHealth(1000);
    other->SetHealth(1000);
    player->SetPhaseMask(1, false);
    other->SetPhaseMask(2, false);
    EXPECT_FALSE(ObserveSupportDirectHealStage(*player, *other, *scene.Info, 0));
}

TEST_F(PveReadinessRuntimeTest, DirectHealStageCopiesOnlyItsOwnSelfSnapshotWithoutGrantingHps)
{
    auto* player = CreateTestPlayer();
    HealingPercentScene scene(*player);
    scene.Info->Effects[0].BasePoints = 100;
    scene.Info->Effects[0].DieSides = 0;
    scene.Info->Effects[0].BonusMultiplier = 1.0f;
    player->ApplySpellPowerBonus(100, true);
    auto ticket = Ticket(player, nullptr);
    ticket.Query.Spells = {HealingPercentScene::SpellId};
    auto snapshot = CapturePveReadiness(*player, nullptr, ticket);
    auto fact = std::find_if(snapshot.Spells.begin(), snapshot.Spells.end(),
                             [](auto const& value) { return value.RequestedSpell == HealingPercentScene::SpellId; });
    ASSERT_NE(fact, snapshot.Spells.end());
    ASSERT_TRUE(fact->SelfDirectHealStage[0]);
    EXPECT_EQ(fact->SelfDirectHealStage[0]->Minimum, 200u);
    EXPECT_EQ(fact->SelfDirectHealStage[0]->Maximum, 200u);
    player->ApplySpellPowerBonus(100, true);
    auto current = ObserveSupportDirectHealStage(*player, *player, *scene.Info, 0);
    ASSERT_TRUE(current);
    EXPECT_EQ(current->Minimum, 300u);
    EXPECT_EQ(fact->SelfDirectHealStage[0]->Minimum, 200u);
    EXPECT_EQ(player->GetHealth(), 1000u);
    EXPECT_EQ(player->GetPower(POWER_MANA), 500u);
    RecordProperty("native_direct_heal_stage_production_capacity_granted", 0);
}

TEST_F(PveReadinessRuntimeTest, DirectHealTakenStageMatchesNativeNegativeThenPositivePercentageWithoutHealing)
{
    auto* player = CreateTestPlayer();
    HealingPercentScene scene(*player);
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_MOD_HEALING_PCT, -50));
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_MOD_HEALING_PCT, -20));
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_MOD_HEALING_PCT, 30));
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_MOD_HEALING_PCT, 10));
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_MOD_HEALING_RECEIVED, 25));
    auto observed = ObserveSupportDirectHealTakenStage(*player, *player, *scene.Info, {301, 307});
    ASSERT_TRUE(observed);
    for (std::uint32_t done = 301; done <= 307; ++done)
    {
        auto native = player->SpellHealingBonusTaken(player, scene.Info, done, HEAL);
        EXPECT_GE(native, observed->Minimum);
        EXPECT_LE(native, observed->Maximum);
    }
    EXPECT_EQ(observed->Minimum, player->SpellHealingBonusTaken(player, scene.Info, 301, HEAL));
    EXPECT_EQ(observed->Maximum, player->SpellHealingBonusTaken(player, scene.Info, 307, HEAL));
    EXPECT_EQ(player->GetHealth(), 1000u);
    EXPECT_EQ(player->GetPower(POWER_MANA), 500u);
    RecordProperty("native_direct_heal_taken_stage_samples", 7);
    RecordProperty("native_direct_heal_taken_stage_actual_healing", 0);
}

TEST_F(PveReadinessRuntimeTest, DirectHealTakenStageUsesRecipientDefaultCoefficientLevelAndReadOnlyBonusModifier)
{
    auto* player = CreateTestPlayer();
    HealingPercentScene scene(*player);
    scene.Info->SpellLevel = 70;
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_MOD_HEALING, 1000, SPELL_SCHOOL_MASK_HOLY));
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_ADD_PCT_MODIFIER, 50, SPELLMOD_BONUS_MULTIPLIER));
    for (auto level : {std::uint8_t(60), std::uint8_t(80)})
    {
        player->SetLevel(level);
        auto observed = ObserveSupportDirectHealTakenStage(*player, *player, *scene.Info, {100, 107});
        ASSERT_TRUE(observed);
        EXPECT_EQ(observed->Minimum, player->SpellHealingBonusTaken(player, scene.Info, 100, HEAL));
        EXPECT_EQ(observed->Maximum, player->SpellHealingBonusTaken(player, scene.Info, 107, HEAL));
    }
    EXPECT_EQ(player->GetHealth(), 1000u);
    EXPECT_EQ(player->GetPower(POWER_MANA), 500u);
}

TEST_F(PveReadinessRuntimeTest, DirectHealTakenStageKeepsNourishHotCasterOwnershipAndReceivedAuraFilter)
{
    auto* player = CreateTestPlayer();
    auto* foreign = CreateTestPlayer(2);
    HealingPercentScene scene(*player);
    scene.Info->SpellFamilyName = SPELLFAMILY_DRUID;
    scene.Info->SpellFamilyFlags = flag96(1, 0x2000000, 0);
    auto* hot = scene.AddAura(SPELL_AURA_PERIODIC_HEAL, 10);
    ASSERT_TRUE(hot);
    auto* hotInfo = const_cast<SpellInfo*>(hot->GetSpellInfo());
    hotInfo->SpellFamilyName = SPELLFAMILY_DRUID;
    hotInfo->SpellFamilyFlags = flag96(0x10, 0, 0);
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_MOD_HEALING_RECEIVED, 25));
    // The received aura's native priest family does not affect this druid heal.
    auto observed = ObserveSupportDirectHealTakenStage(*player, *player, *scene.Info, {100, 107});
    ASSERT_TRUE(observed);
    EXPECT_EQ(observed->Minimum, player->SpellHealingBonusTaken(player, scene.Info, 100, HEAL));
    EXPECT_EQ(observed->Minimum, 120u);
    auto id = hot->GetId();
    player->RemoveAurasDueToSpell(id);
    ASSERT_TRUE(foreign->AddAura(id, player));
    observed = ObserveSupportDirectHealTakenStage(*player, *player, *scene.Info, {100, 107});
    ASSERT_TRUE(observed);
    EXPECT_EQ(observed->Minimum, 100u);
    EXPECT_EQ(observed->Minimum, player->SpellHealingBonusTaken(player, scene.Info, 100, HEAL));
}

TEST_F(PveReadinessRuntimeTest, DirectHealTakenStageKeepsNativePositiveSuppressionIncludingFixedBonus)
{
    auto* player = CreateTestPlayer();
    HealingPercentScene scene(*player);
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_MOD_HEALING, 1000, SPELL_SCHOOL_MASK_HOLY));
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_MOD_HEALING_PCT, 25));
    scene.Info->AttributesEx6 |= SPELL_ATTR6_IGNORE_HEALTH_MODIFIERS;
    auto observed = ObserveSupportDirectHealTakenStage(*player, *player, *scene.Info, {100, 107});
    ASSERT_TRUE(observed);
    EXPECT_EQ(observed->Minimum, 100u);
    EXPECT_EQ(observed->Maximum, 107u);
    EXPECT_EQ(observed->Minimum, player->SpellHealingBonusTaken(player, scene.Info, 100, HEAL));
}

TEST_F(PveReadinessRuntimeTest, DirectHealTakenStageDoesNotBorrowChargedRecipientCoefficientReservation)
{
    auto* player = CreateTestPlayer();
    HealingPercentScene scene(*player);
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_MOD_HEALING, 1000, SPELL_SCHOOL_MASK_HOLY));
    auto* aura = scene.AddAura(SPELL_AURA_ADD_PCT_MODIFIER, 50, SPELLMOD_BONUS_MULTIPLIER, false, 1);
    ASSERT_TRUE(aura && aura->IsUsingCharges());
    Spell current(player, scene.Info, TRIGGERED_NONE);
    scene.Taking = &current;
    player->SetSpellModTakingSpell(&current, true);
    EXPECT_FALSE(ObserveSupportDirectHealTakenStage(*player, *player, *scene.Info, {100, 107}));
    EXPECT_TRUE(current.m_appliedMods.empty());
    EXPECT_EQ(aura->GetCharges(), 1u);
    EXPECT_EQ(player->GetHealth(), 1000u);
    EXPECT_EQ(player->GetPower(POWER_MANA), 500u);
    scene.StopTaking();
}

TEST_F(PveReadinessRuntimeTest, DirectHealTakenStageRejectsUnsafeRecipientSumsAndSignedInputWithoutNativeConversion)
{
    auto* player = CreateTestPlayer();
    HealingPercentScene scene(*player);
    EXPECT_FALSE(ObserveSupportDirectHealTakenStage(*player, *player, *scene.Info, {107, 100}));
    EXPECT_FALSE(ObserveSupportDirectHealTakenStage(*player, *player, *scene.Info, {0, 2147483648u}));
    auto* first = scene.AddAura(SPELL_AURA_MOD_HEALING, 0, SPELL_SCHOOL_MASK_HOLY);
    auto* second = scene.AddAura(SPELL_AURA_MOD_HEALING, 0, SPELL_SCHOOL_MASK_HOLY);
    ASSERT_TRUE(first && second);
    first->GetEffect(EFFECT_0)->SetAmount(std::numeric_limits<std::int32_t>::max());
    second->GetEffect(EFFECT_0)->SetAmount(std::numeric_limits<std::int32_t>::max());
    EXPECT_FALSE(ObserveSupportDirectHealTakenStage(*player, *player, *scene.Info, {100, 107}));
    first->GetEffect(EFFECT_0)->SetAmount(0);
    second->GetEffect(EFFECT_0)->SetAmount(std::numeric_limits<std::int32_t>::min());
    EXPECT_FALSE(ObserveSupportDirectHealTakenStage(*player, *player, *scene.Info, {100, 107}));
    // Scene restores every amount before native cleanup handlers. No unsafe full native reference.
}

TEST_F(PveReadinessRuntimeTest, DirectHealTakenStageRejectsUnknownHookWithoutCallingItAndRestoresRegistry)
{
    auto* player = CreateTestPlayer();
    HealingPercentScene scene(*player);
    auto& hooks = ScriptRegistry<GlobalScript>::EnabledHooks;
    struct Restore
    {
        ScriptRegistry<GlobalScript>::EnabledHooksVector& Target;
        ScriptRegistry<GlobalScript>::EnabledHooksVector Original;
        ~Restore() { Target = std::move(Original); }
    } restore{hooks, hooks};
    hooks.resize(GLOBALHOOK_END);
    // Sentinels would crash on dispatch; the observer must only inspect registry presence.
    for (auto hook :
         {GLOBALHOOK_ON_SPELL_HEALING_BONUS_TAKEN_NEGATIVE_MODIFIERS, GLOBALHOOK_ON_IS_AFFECTED_BY_SPELL_MOD_CHECK})
    {
        hooks[hook].push_back(nullptr);
        EXPECT_FALSE(ObserveSupportDirectHealTakenStage(*player, *player, *scene.Info, {100, 107}));
        hooks[hook].pop_back();
    }
    EXPECT_EQ(player->GetHealth(), 1000u);
    EXPECT_EQ(player->GetPower(POWER_MANA), 500u);
}

TEST_F(PveReadinessRuntimeTest, DirectHealTakenStageRetainsCurrentRecipientDomainAndGuardsOutputConversion)
{
    auto* player = CreateTestPlayer();
    auto* other = CreateTestPlayer(2);
    HealingPercentScene scene(*player);
    other->SetMaxHealth(1000);
    other->SetHealth(1000);
    player->SetPhaseMask(1, false);
    other->SetPhaseMask(2, false);
    EXPECT_FALSE(ObserveSupportDirectHealTakenStage(*player, *other, *scene.Info, {100, 107}));
    auto* aura = scene.AddAura(SPELL_AURA_MOD_HEALING_PCT, 0);
    ASSERT_TRUE(aura);
    aura->GetEffect(EFFECT_0)->SetAmount(std::numeric_limits<std::int32_t>::max());
    EXPECT_FALSE(ObserveSupportDirectHealTakenStage(*player, *player, *scene.Info, {2147483647u, 2147483647u}));
}

TEST_F(PveReadinessRuntimeTest, DirectHealTakenStageCopiesSeparateSelfRangeWithoutGrantingHps)
{
    auto* player = CreateTestPlayer();
    HealingPercentScene scene(*player);
    scene.Info->Effects[0].BasePoints = 100;
    scene.Info->Effects[0].DieSides = 0;
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_MOD_HEALING_PCT, -50));
    auto ticket = Ticket(player, nullptr);
    ticket.Query.Spells = {HealingPercentScene::SpellId};
    auto snapshot = CapturePveReadiness(*player, nullptr, ticket);
    auto fact = std::find_if(snapshot.Spells.begin(), snapshot.Spells.end(),
                             [](auto const& value) { return value.RequestedSpell == HealingPercentScene::SpellId; });
    ASSERT_NE(fact, snapshot.Spells.end());
    ASSERT_TRUE(fact->SelfDirectHealStage[0] && fact->SelfDirectHealTakenStage[0]);
    EXPECT_EQ(fact->SelfDirectHealStage[0]->Minimum, 100u);
    EXPECT_EQ(fact->SelfDirectHealTakenStage[0]->Minimum, 50u);
    EXPECT_EQ(player->GetHealth(), 1000u);
    EXPECT_EQ(player->GetPower(POWER_MANA), 500u);
    RecordProperty("native_direct_heal_taken_stage_production_capacity_granted", 0);
}

namespace
{
PveHealingTargetRequest HealingRequest(Player& caster, Player& recipient)
{
    return {CapturePveActor(&caster, nullptr), CapturePveActor(&recipient, nullptr), HealingPercentScene::SpellId,
            HealingPercentScene::SpellId, 0};
}
void PrepareHealingRecipient(Player& caster, Player& recipient)
{
    caster.SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
    recipient.SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
    recipient.GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    recipient.SetMaxHealth(1000);
    recipient.SetHealth(400);
}
}  // namespace

TEST_F(PveReadinessRuntimeTest, HealingTargetFactsBindActualRecipientAndKeepSelfValuesDistinct)
{
    auto* caster = CreateTestPlayer();
    auto* recipient = CreateTestPlayer(2);
    HealingPercentScene scene(*caster);
    PrepareHealingRecipient(*caster, *recipient);
    std::array<Player*, 2> members{caster, recipient};
    ActivityFixtureGroup group(members);
    scene.Info->Effects[0].BasePoints = 100;
    scene.Info->Effects[0].DieSides = 0;
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_OVERRIDE_CLASS_SCRIPTS, 25, 21));
    auto request = HealingRequest(*caster, *recipient);
    auto fact = ObservePveHealingTarget(*caster, nullptr, *recipient, nullptr, request);
    ASSERT_TRUE(fact);
    EXPECT_EQ(fact->Source, request);
    EXPECT_EQ(fact->CanonicalRoot, scene.Info->Id);
    EXPECT_EQ(fact->RecipientHealth, 400u);
    EXPECT_EQ(fact->RecipientMaximumHealth, 1000u);
    EXPECT_EQ(fact->Done.Minimum, 125u);
    EXPECT_EQ(fact->Taken.Minimum, 125u);
    auto self = ObserveSupportDirectHealStage(*caster, *caster, *scene.Info, 0);
    ASSERT_TRUE(self);
    EXPECT_EQ(self->Minimum, 100u);
    recipient->SetHealth(800);
    auto current = ObservePveHealingTarget(*caster, nullptr, *recipient, nullptr, request);
    ASSERT_TRUE(current);
    EXPECT_EQ(current->Taken.Minimum, 100u);
    EXPECT_EQ(fact->Taken.Minimum, 125u);
    EXPECT_EQ(fact->RecipientHealth, 400u);
    EXPECT_EQ(caster->GetPower(POWER_MANA), 500u);
    RecordProperty("native_healing_target_supplied_target_hp_threshold", 1);
    RecordProperty("native_healing_target_capacity_granted", 0);
}

TEST_F(PveReadinessRuntimeTest, HealingTargetFactsRejectSubstitutedIdentitySessionAndAi)
{
    auto* caster = CreateTestPlayer();
    auto* recipient = CreateTestPlayer(2);
    auto* foreign = CreateTestPlayer(3);
    HealingPercentScene scene(*caster);
    PrepareHealingRecipient(*caster, *recipient);
    std::array<Player*, 2> members{caster, recipient};
    ActivityFixtureGroup group(members);
    auto request = HealingRequest(*caster, *recipient);
    ASSERT_TRUE(ObservePveHealingTarget(*caster, nullptr, *recipient, nullptr, request));
    auto changed = request;
    ++changed.Recipient.SessionEpoch;
    EXPECT_FALSE(ObservePveHealingTarget(*caster, nullptr, *recipient, nullptr, changed));
    changed = request;
    ++changed.Caster.Guid;
    EXPECT_FALSE(ObservePveHealingTarget(*caster, nullptr, *recipient, nullptr, changed));
    changed = request;
    changed.Recipient.AiEpoch = 1;
    EXPECT_FALSE(ObservePveHealingTarget(*caster, nullptr, *recipient, nullptr, changed));
    auto foreignAi = CreateAi(foreign);
    EXPECT_FALSE(ObservePveHealingTarget(*caster, foreignAi.get(), *recipient, nullptr, request));
    EXPECT_FALSE(ObservePveHealingTarget(*caster, nullptr, *recipient, foreignAi.get(), request));
}

TEST_F(PveReadinessRuntimeTest, HealingTargetFactsRejectUnrelatedRootUnlearnedRankAndUnsupportedEffect)
{
    auto* caster = CreateTestPlayer();
    auto* recipient = CreateTestPlayer(2);
    HealingPercentScene scene(*caster);
    PrepareHealingRecipient(*caster, *recipient);
    std::array<Player*, 2> members{caster, recipient};
    ActivityFixtureGroup group(members);
    auto request = HealingRequest(*caster, *recipient);
    ASSERT_FALSE(sSpellMgr->GetSpellInfo(920799));
    sSpellMgr->SetSpellInfoForTest(920799, SpellInfoBuilder().WithId(920799).Build());
    struct Cleanup
    {
        ~Cleanup() { sSpellMgr->SetSpellInfoForTest(920799, nullptr); }
    } cleanup;
    auto changed = request;
    changed.RequestedSpell = 920799;
    EXPECT_FALSE(ObservePveHealingTarget(*caster, nullptr, *recipient, nullptr, changed));
    changed = request;
    changed.LearnedSpell = 920799;
    EXPECT_FALSE(ObservePveHealingTarget(*caster, nullptr, *recipient, nullptr, changed));
    changed = request;
    changed.Effect = 3;
    EXPECT_FALSE(ObservePveHealingTarget(*caster, nullptr, *recipient, nullptr, changed));
    changed = request;
    changed.Effect = 1;
    EXPECT_FALSE(ObservePveHealingTarget(*caster, nullptr, *recipient, nullptr, changed));
}

TEST_F(PveReadinessRuntimeTest, HealingTargetFactsRequireCurrentSharedGroupLiveDomainAndPhase)
{
    auto* caster = CreateTestPlayer();
    auto* recipient = CreateTestPlayer(2);
    HealingPercentScene scene(*caster);
    PrepareHealingRecipient(*caster, *recipient);
    auto request = HealingRequest(*caster, *recipient);
    EXPECT_FALSE(ObservePveHealingTarget(*caster, nullptr, *recipient, nullptr, request));
    std::array<Player*, 2> members{caster, recipient};
    ActivityFixtureGroup group(members);
    ASSERT_TRUE(ObservePveHealingTarget(*caster, nullptr, *recipient, nullptr, request));
    recipient->SetPhaseMask(2, false);
    EXPECT_FALSE(ObservePveHealingTarget(*caster, nullptr, *recipient, nullptr, request));
    recipient->SetPhaseMask(1, false);
    recipient->SetHealth(0);
    EXPECT_FALSE(ObservePveHealingTarget(*caster, nullptr, *recipient, nullptr, request));
    recipient->SetHealth(400);
    recipient->SetGroup(nullptr);
    EXPECT_FALSE(ObservePveHealingTarget(*caster, nullptr, *recipient, nullptr, request));
}

TEST_F(PveReadinessRuntimeTest, HealingTargetFactsRetainExactRequestDomainRangesAndBoundedFreshness)
{
    auto* caster = CreateTestPlayer();
    auto* recipient = CreateTestPlayer(2);
    HealingPercentScene scene(*caster);
    PrepareHealingRecipient(*caster, *recipient);
    std::array<Player*, 2> members{caster, recipient};
    ActivityFixtureGroup group(members);
    auto request = HealingRequest(*caster, *recipient);
    auto fact = ObservePveHealingTarget(*caster, nullptr, *recipient, nullptr, request);
    ASSERT_TRUE(fact);
    auto current = [&](PveHealingTargetFact const& f, PlayerbotPve::Milliseconds now)
    {
        return f.IsCurrent(request, group.GetGUID().GetRawValue(), caster->GetMapId(), caster->GetInstanceId(),
                           caster->GetMap()->GetDifficulty(), 1, now);
    };
    EXPECT_TRUE(current(*fact, fact->SampledAt + 500));
    EXPECT_FALSE(current(*fact, fact->SampledAt + 501));
    EXPECT_FALSE(current(*fact, fact->SampledAt - 1));
    using Mutation = std::function<void(PveHealingTargetFact&)>;
    std::vector<Mutation> changes{[](auto& f) { ++f.Source.Recipient.Guid; },
                                  [](auto& f) { ++f.Group; },
                                  [](auto& f) { ++f.MapId; },
                                  [](auto& f) { ++f.InstanceId; },
                                  [](auto& f) { ++f.Difficulty; },
                                  [](auto& f) { f.CasterPhaseMask = 2; },
                                  [](auto& f) { f.RecipientPhaseMask = 2; },
                                  [](auto& f) { f.RecipientHealth = 0; },
                                  [](auto& f) { f.CasterHealth = f.CasterMaximumHealth + 1; },
                                  [](auto& f) { f.CanonicalRoot = 0; },
                                  [](auto& f) { f.Done.Minimum = f.Done.Maximum + 1; },
                                  [](auto& f) { f.Taken.Maximum = 2147483648u; },
                                  [](auto& f) { f.IfCritical = SupportDirectHealStageRange{200, 100}; },
                                  [](auto& f) { f.IfCritical = SupportDirectHealStageRange{0, 2147483648u}; },
                                  [](auto& f) { f.IfTakenUnchanged->AfterAbsorb.Minimum += 1; },
                                  [](auto& f) { f.IfCriticalUnchanged->RecipientHealth += 1; },
                                  [](auto& f) { f.IfCritical.reset(); }};
    for (auto const& change : changes)
    {
        auto changed = *fact;
        change(changed);
        EXPECT_FALSE(current(changed, fact->SampledAt));
    }
}

TEST_F(PveReadinessRuntimeTest, HealingTargetFactsDoNotBorrowChargedCasterReservations)
{
    auto* caster = CreateTestPlayer();
    auto* recipient = CreateTestPlayer(2);
    HealingPercentScene scene(*caster);
    PrepareHealingRecipient(*caster, *recipient);
    std::array<Player*, 2> members{caster, recipient};
    ActivityFixtureGroup group(members);
    scene.Info->Effects[0].BonusMultiplier = 1.0f;
    caster->ApplySpellPowerBonus(1000, true);
    auto* aura = scene.AddAura(SPELL_AURA_ADD_PCT_MODIFIER, 50, SPELLMOD_BONUS_MULTIPLIER, false, 1);
    ASSERT_TRUE(aura && aura->IsUsingCharges());
    Spell current(caster, scene.Info, TRIGGERED_NONE);
    scene.Taking = &current;
    caster->SetSpellModTakingSpell(&current, true);
    EXPECT_FALSE(ObservePveHealingTarget(*caster, nullptr, *recipient, nullptr, HealingRequest(*caster, *recipient)));
    EXPECT_TRUE(current.m_appliedMods.empty());
    EXPECT_EQ(aura->GetCharges(), 1u);
    EXPECT_EQ(recipient->GetHealth(), 400u);
    EXPECT_EQ(caster->GetPower(POWER_MANA), 500u);
    scene.StopTaking();
}

TEST_F(PveReadinessRuntimeTest, CriticalHealStageMatchesNativeHalfAndFloatTruncationForMagicAndNone)
{
    auto* player = CreateTestPlayer();
    HealingPercentScene scene(*player);
    for (auto damageClass : {SPELL_DAMAGE_CLASS_MAGIC, SPELL_DAMAGE_CLASS_NONE})
    {
        scene.Info->DmgClass = damageClass;
        for (std::uint32_t value : {0u, 1u, 2u, 3u, 101u, 100000u, 33554435u, 1073741800u})
        {
            auto observed = ObserveSupportCriticalHealStage(*player, *scene.Info, {value, value});
            ASSERT_TRUE(observed) << value;
            auto actual = Unit::SpellCriticalHealingBonus(player, scene.Info, value, nullptr);
            EXPECT_EQ(observed->Minimum, actual);
            EXPECT_EQ(observed->Maximum, actual);
        }
    }
    EXPECT_EQ(player->GetHealth(), 1000u);
    EXPECT_EQ(player->GetPower(POWER_MANA), 500u);
    RecordProperty("native_critical_heal_scalar_references", 16);
}

TEST_F(PveReadinessRuntimeTest, CriticalHealStagePreservesAdditivePercentFlatAndFinalAuraOrder)
{
    auto* player = CreateTestPlayer();
    HealingPercentScene scene(*player);
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_ADD_PCT_MODIFIER, 50, SPELLMOD_CRIT_DAMAGE_BONUS));
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_ADD_PCT_MODIFIER, 25, SPELLMOD_CRIT_DAMAGE_BONUS));
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_ADD_FLAT_MODIFIER, 7, SPELLMOD_CRIT_DAMAGE_BONUS));
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_MOD_CRITICAL_HEALING_AMOUNT, 25));
    auto observed = ObserveSupportCriticalHealStage(*player, *scene.Info, {101, 101});
    ASSERT_TRUE(observed);
    EXPECT_EQ(observed->Minimum, 243u);
    EXPECT_EQ(observed->Maximum, Unit::SpellCriticalHealingBonus(player, scene.Info, 101, nullptr));
    EXPECT_EQ(player->GetPower(POWER_MANA), 500u);
}

TEST_F(PveReadinessRuntimeTest, CriticalHealStageEnclosesAnInteriorZeroBonusCrossing)
{
    auto* player = CreateTestPlayer();
    HealingPercentScene scene(*player);
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_ADD_PCT_MODIFIER, -1100, SPELLMOD_CRIT_DAMAGE_BONUS));
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_ADD_FLAT_MODIFIER, 1000, SPELLMOD_CRIT_DAMAGE_BONUS));
    auto observed = ObserveSupportCriticalHealStage(*player, *scene.Info, {100, 400});
    ASSERT_TRUE(observed);
    for (std::uint32_t value = 100; value <= 400; ++value)
    {
        auto actual = Unit::SpellCriticalHealingBonus(player, scene.Info, value, nullptr);
        EXPECT_GE(actual, observed->Minimum) << value;
        EXPECT_LE(actual, observed->Maximum) << value;
    }
    EXPECT_LT(Unit::SpellCriticalHealingBonus(player, scene.Info, 200, nullptr),
              std::min(Unit::SpellCriticalHealingBonus(player, scene.Info, 100, nullptr),
                       Unit::SpellCriticalHealingBonus(player, scene.Info, 400, nullptr)));
    RecordProperty("native_critical_heal_nonmonotone_references", 301);
}

TEST_F(PveReadinessRuntimeTest, CriticalHealStageDoesNotBorrowChargedReservationsOrEraseRawStages)
{
    auto* player = CreateTestPlayer();
    HealingPercentScene scene(*player);
    scene.Info->Effects[0].BasePoints = 100;
    scene.Info->Effects[0].DieSides = 0;
    auto* aura = scene.AddAura(SPELL_AURA_ADD_PCT_MODIFIER, 50, SPELLMOD_CRIT_DAMAGE_BONUS, false, 1);
    ASSERT_TRUE(aura && aura->IsUsingCharges());
    Spell current(player, scene.Info, TRIGGERED_NONE);
    scene.Taking = &current;
    player->SetSpellModTakingSpell(&current, true);
    EXPECT_FALSE(ObserveSupportCriticalHealStage(*player, *scene.Info, {100, 100}));
    EXPECT_TRUE(ObserveSupportDirectHealStage(*player, *player, *scene.Info, 0));
    auto ticket = Ticket(player, nullptr);
    ticket.Query.Spells = {HealingPercentScene::SpellId};
    auto snapshot = CapturePveReadiness(*player, nullptr, ticket);
    auto fact = std::find_if(snapshot.Spells.begin(), snapshot.Spells.end(),
                             [](auto const& f) { return f.RequestedSpell == HealingPercentScene::SpellId; });
    ASSERT_NE(fact, snapshot.Spells.end());
    EXPECT_TRUE(fact->SelfDirectHealStage[0] && fact->SelfDirectHealTakenStage[0]);
    EXPECT_FALSE(fact->SelfIfCriticalHealStage[0]);
    EXPECT_TRUE(current.m_appliedMods.empty());
    EXPECT_EQ(aura->GetCharges(), 1u);
    EXPECT_EQ(player->GetPower(POWER_MANA), 500u);
    scene.StopTaking();
}

TEST_F(PveReadinessRuntimeTest, CriticalHealStageRejectsUnsafeInputTransformsAndNativeAuraAmounts)
{
    auto* player = CreateTestPlayer();
    HealingPercentScene scene(*player);
    EXPECT_FALSE(ObserveSupportCriticalHealStage(*player, *scene.Info, {200, 100}));
    EXPECT_FALSE(ObserveSupportCriticalHealStage(*player, *scene.Info, {0, 2147483648u}));
    EXPECT_FALSE(ObserveSupportCriticalHealStage(*player, *scene.Info, {2147483647u, 2147483647u}));
    auto* aura = scene.AddAura(SPELL_AURA_MOD_CRITICAL_HEALING_AMOUNT, 0);
    ASSERT_TRUE(aura && aura->GetEffect(EFFECT_0));
    auto* effect = aura->GetEffect(EFFECT_0);
    effect->SetAmount(std::numeric_limits<std::int32_t>::min());
    EXPECT_FALSE(ObserveSupportCriticalHealStage(*player, *scene.Info, {100, 100}));
    effect->SetAmount(-200);
    EXPECT_FALSE(ObserveSupportCriticalHealStage(*player, *scene.Info, {100, 100}));
    effect->SetAmount(std::numeric_limits<std::int32_t>::max());
    EXPECT_FALSE(ObserveSupportCriticalHealStage(*player, *scene.Info, {1000, 1000}));
    effect->SetAmount(0);
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_ADD_FLAT_MODIFIER, 0, SPELLMOD_CRIT_DAMAGE_BONUS));
    ASSERT_EQ(player->GetSpellModList(SPELLMOD_CRIT_DAMAGE_BONUS).size(), 1u);
    auto* modifier = *player->GetSpellModList(SPELLMOD_CRIT_DAMAGE_BONUS).begin();
    struct RestoreModifier
    {
        SpellModifier* Modifier;
        ~RestoreModifier() { Modifier->value = 0; }
    } restore{modifier};
    // Supply the exact unsafe stored value after safe native aura registration, then restore it
    // before native removal handlers. Native aura amount calculation is not a raw-value injector.
    modifier->value = std::numeric_limits<std::int32_t>::max();
    ASSERT_EQ(modifier->value, std::numeric_limits<std::int32_t>::max());
    EXPECT_FALSE(ObserveSupportCriticalHealStage(*player, *scene.Info, {100, 100}));
}

TEST_F(PveReadinessRuntimeTest, CriticalHealStageBoundsRelevantNativeAuraTraversal)
{
    auto* player = CreateTestPlayer();
    HealingPercentScene scene(*player);
    for (unsigned index = 0; index < 256; ++index)
        ASSERT_TRUE(scene.AddAura(SPELL_AURA_MOD_CRITICAL_HEALING_AMOUNT, 0, 0, true));
    ASSERT_EQ(player->GetAuraEffectsByType(SPELL_AURA_MOD_CRITICAL_HEALING_AMOUNT).size(), 256u);
    EXPECT_TRUE(ObserveSupportCriticalHealStage(*player, *scene.Info, {100, 100}));
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_MOD_CRITICAL_HEALING_AMOUNT, 0, 0, true));
    ASSERT_EQ(player->GetAuraEffectsByType(SPELL_AURA_MOD_CRITICAL_HEALING_AMOUNT).size(), 257u);
    EXPECT_FALSE(ObserveSupportCriticalHealStage(*player, *scene.Info, {100, 100}));
}

TEST_F(PveReadinessRuntimeTest, CriticalHealStageRequiresAnActiveSupportedCurrentCasterContext)
{
    auto* player = CreateTestPlayer();
    auto* foreign = CreateTestPlayer(2);
    HealingPercentScene scene(*player);
    auto originalClass = scene.Info->DmgClass;
    scene.Info->DmgClass = SPELL_DAMAGE_CLASS_MELEE;
    EXPECT_FALSE(ObserveSupportCriticalHealStage(*player, *scene.Info, {100, 100}));
    scene.Info->DmgClass = originalClass;
    scene.Info->SpellFamilyName = SPELLFAMILY_MAGE;
    EXPECT_FALSE(ObserveSupportCriticalHealStage(*player, *scene.Info, {100, 100}));
    scene.Info->SpellFamilyName = SPELLFAMILY_PRIEST;
    player->SetOwnerGUID(foreign->GetGUID());
    EXPECT_FALSE(ObserveSupportCriticalHealStage(*player, *scene.Info, {100, 100}));
    player->SetOwnerGUID(ObjectGuid::Empty);
    player->SetHealth(0);
    EXPECT_FALSE(ObserveSupportCriticalHealStage(*player, *scene.Info, {100, 100}));
    player->SetHealth(1000);
    EXPECT_TRUE(ObserveSupportCriticalHealStage(*player, *scene.Info, {100, 100}));
}

TEST_F(PveReadinessRuntimeTest, CriticalHealStageKeepsSelfAndActualRecipientFactsDistinctWithoutCapacity)
{
    auto* caster = CreateTestPlayer();
    auto* recipient = CreateTestPlayer(2);
    HealingPercentScene scene(*caster);
    PrepareHealingRecipient(*caster, *recipient);
    std::array<Player*, 2> members{caster, recipient};
    ActivityFixtureGroup group(members);
    scene.Info->Effects[0].BasePoints = 100;
    scene.Info->Effects[0].DieSides = 0;
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_OVERRIDE_CLASS_SCRIPTS, 25, 21));
    auto request = HealingRequest(*caster, *recipient);
    auto target = ObservePveHealingTarget(*caster, nullptr, *recipient, nullptr, request);
    ASSERT_TRUE(target && target->IfCritical);
    EXPECT_EQ(target->IfCritical->Minimum, 187u);
    auto ticket = Ticket(caster, nullptr);
    ticket.Query.Spells = {HealingPercentScene::SpellId};
    auto snapshot = CapturePveReadiness(*caster, nullptr, ticket);
    auto self = std::find_if(snapshot.Spells.begin(), snapshot.Spells.end(),
                             [](auto const& f) { return f.RequestedSpell == HealingPercentScene::SpellId; });
    ASSERT_NE(self, snapshot.Spells.end());
    ASSERT_TRUE(self->SelfIfCriticalHealStage[0]);
    EXPECT_EQ(self->SelfIfCriticalHealStage[0]->Minimum, 150u);
    recipient->SetHealth(800);
    auto current = ObservePveHealingTarget(*caster, nullptr, *recipient, nullptr, request);
    ASSERT_TRUE(current && current->IfCritical);
    EXPECT_EQ(current->IfCritical->Minimum, 150u);
    EXPECT_EQ(target->IfCritical->Minimum, 187u);
    EXPECT_EQ(target->RecipientHealth, 400u);
    EXPECT_EQ(caster->GetPower(POWER_MANA), 500u);
    RecordProperty("native_critical_heal_actual_target_stage_bound", 1);
    RecordProperty("native_critical_heal_capacity_granted", 0);
}

TEST_F(PveReadinessRuntimeTest, HealHealthStageEnclosesEveryInputAcrossAbsorbAndOverhealTransitions)
{
    std::uint32_t references = 0;
    for (std::uint32_t absorb : {0u, 25u, 100u, 125u, 300u})
        for (std::uint32_t health : {1u, 750u, 950u, 1000u})
        {
            auto stage = PreviewSupportHealHealthStage({0, 250}, absorb, health, 1000);
            ASSERT_TRUE(stage);
            for (std::uint32_t value = 0; value <= 250; ++value)
            {
                auto absorbed = std::min(value, absorb);
                auto remaining = value - absorbed;
                auto gain = std::min(remaining, 1000u - health);
                auto contains = [](auto const& range, auto scalar)
                { return scalar >= range.Minimum && scalar <= range.Maximum; };
                EXPECT_TRUE(contains(stage->Absorbed, absorbed));
                EXPECT_TRUE(contains(stage->AfterAbsorb, remaining));
                EXPECT_TRUE(contains(stage->HealthGainIfUnchanged, gain));
                EXPECT_TRUE(contains(stage->OverhealIfUnchanged, remaining - gain));
                ++references;
            }
        }
    EXPECT_EQ(references, 5020u);
    RecordProperty("native_heal_health_arithmetic_interval_samples", references);
}

TEST_F(PveReadinessRuntimeTest, HealHealthStageMatchesNativeAbsorbAndHealthClampWithoutPreviewMutation)
{
    std::uint32_t next = 940000;
    std::uint32_t references = 0;
    for (std::uint32_t health : {1u, 750u, 950u, 1000u})
        for (std::uint32_t value : {0u, 1u, 80u, 81u, 124u, 125u, 126u, 500u})
        {
            auto* player = CreateTestPlayer(next++);
            HealingPercentScene scene(*player);
            auto* first = scene.AddAura(SPELL_AURA_SCHOOL_HEAL_ABSORB, 80, SPELL_SCHOOL_MASK_HOLY, true);
            auto* second = scene.AddAura(SPELL_AURA_SCHOOL_HEAL_ABSORB, 45, SPELL_SCHOOL_MASK_HOLY, true);
            auto* other = scene.AddAura(SPELL_AURA_SCHOOL_HEAL_ABSORB, 999, SPELL_SCHOOL_MASK_FIRE, true);
            ASSERT_TRUE(first && second && other);
            ASSERT_EQ(player->GetAuraEffectsByType(SPELL_AURA_SCHOOL_HEAL_ABSORB).size(), 3u);
            player->SetHealth(health);
            auto stage = ObserveSupportHealHealthStage(*player, *player, *scene.Info, {value, value});
            ASSERT_TRUE(stage);
            EXPECT_EQ(stage->MatchingAbsorb, 125u);
            EXPECT_EQ(first->GetEffect(EFFECT_0)->GetAmount(), 80);
            EXPECT_EQ(second->GetEffect(EFFECT_0)->GetAmount(), 45);
            EXPECT_EQ(other->GetEffect(EFFECT_0)->GetAmount(), 999);
            EXPECT_EQ(player->GetHealth(), health);
            EXPECT_EQ(player->GetPower(POWER_MANA), 500u);
            ASSERT_FALSE(player->IsAIEnabled);
            HealInfo actual(player, player, value, scene.Info, scene.Info->GetSchoolMask());
            player->CalcHealAbsorb(actual);
            auto gain = Unit::DealHeal(player, player, actual.GetHeal());
            EXPECT_EQ(stage->Absorbed.Minimum, actual.GetAbsorb());
            EXPECT_EQ(stage->Absorbed.Maximum, actual.GetAbsorb());
            EXPECT_EQ(stage->AfterAbsorb.Minimum, actual.GetHeal());
            EXPECT_EQ(stage->HealthGainIfUnchanged.Minimum, static_cast<std::uint32_t>(gain));
            EXPECT_EQ(stage->HealthGainIfUnchanged.Maximum, player->GetHealth() - health);
            EXPECT_EQ(stage->OverhealIfUnchanged.Minimum, actual.GetHeal() - static_cast<std::uint32_t>(gain));
            EXPECT_EQ(other->GetEffect(EFFECT_0)->GetAmount(), 999);
            ++references;
        }
    EXPECT_EQ(references, 32u);
    RecordProperty("native_heal_health_mutating_core_reference_samples", references);
    RecordProperty("native_heal_health_full_script_pipeline_qualification", 0);
}

TEST_F(PveReadinessRuntimeTest, HealHealthStageRepeatedObservationDoesNotConsumeAbsorbChargesOrTakingSpell)
{
    auto* player = CreateTestPlayer();
    HealingPercentScene scene(*player);
    auto* absorb = scene.AddAura(SPELL_AURA_SCHOOL_HEAL_ABSORB, 1000, SPELL_SCHOOL_MASK_HOLY, false, 1);
    ASSERT_TRUE(absorb && absorb->IsUsingCharges());
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_ADD_PCT_MODIFIER, 50, SPELLMOD_CRIT_DAMAGE_BONUS, false, 1));
    Spell current(player, scene.Info, TRIGGERED_NONE);
    scene.Taking = &current;
    player->SetSpellModTakingSpell(&current, true);
    for (unsigned index = 0; index < 100; ++index)
    {
        auto stage = ObserveSupportHealHealthStage(*player, *player, *scene.Info, {100, 200});
        ASSERT_TRUE(stage);
        EXPECT_EQ(stage->AfterAbsorb.Maximum, 0u);
    }
    EXPECT_EQ(absorb->GetEffect(EFFECT_0)->GetAmount(), 1000);
    EXPECT_EQ(absorb->GetCharges(), 1u);
    EXPECT_TRUE(current.m_appliedMods.empty());
    EXPECT_EQ(player->GetHealth(), 1000u);
    EXPECT_EQ(player->GetPower(POWER_MANA), 500u);
    EXPECT_TRUE(player->GetSpellHistory()->GetSpellCooldowns().empty());
    scene.StopTaking();
}

TEST_F(PveReadinessRuntimeTest, HealHealthStageBoundsActualAuraTraversalAndRejectsSignedIntermediateOverflow)
{
    auto* player = CreateTestPlayer();
    HealingPercentScene scene(*player);
    for (unsigned index = 0; index < 256; ++index)
        ASSERT_TRUE(scene.AddAura(SPELL_AURA_SCHOOL_HEAL_ABSORB, 0, SPELL_SCHOOL_MASK_HOLY, true));
    ASSERT_EQ(player->GetAuraEffectsByType(SPELL_AURA_SCHOOL_HEAL_ABSORB).size(), 256u);
    EXPECT_TRUE(ObserveSupportHealHealthStage(*player, *player, *scene.Info, {100, 200}));
    auto* aura = scene.AddAura(SPELL_AURA_SCHOOL_HEAL_ABSORB, 0, SPELL_SCHOOL_MASK_HOLY, true);
    ASSERT_TRUE(aura);
    ASSERT_EQ(player->GetAuraEffectsByType(SPELL_AURA_SCHOOL_HEAL_ABSORB).size(), 257u);
    EXPECT_FALSE(ObserveSupportHealHealthStage(*player, *player, *scene.Info, {100, 200}));
    player->RemoveAurasDueToSpell(aura->GetId());
    auto const& effects = player->GetAuraEffectsByType(SPELL_AURA_SCHOOL_HEAL_ABSORB);
    auto it = effects.begin();
    (*it++)->SetAmount(std::numeric_limits<std::int32_t>::max());
    (*it)->SetAmount(1);
    EXPECT_FALSE(ObserveSupportHealHealthStage(*player, *player, *scene.Info, {100, 200}));
}

TEST_F(PveReadinessRuntimeTest, HealHealthStageRejectsUnsafeSignedHealthArithmeticBeforeTheNativeClamp)
{
    constexpr auto maximum = static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max());
    EXPECT_FALSE(PreviewSupportHealHealthStage({200, 100}, 0, 1000, 1000));
    EXPECT_FALSE(PreviewSupportHealHealthStage({0, maximum + 1}, 0, 1000, 1000));
    EXPECT_FALSE(PreviewSupportHealHealthStage({0, 1}, maximum + 1, 1000, 1000));
    EXPECT_FALSE(PreviewSupportHealHealthStage({0, 1}, 0, 0, 1000));
    EXPECT_FALSE(PreviewSupportHealHealthStage({0, 1}, 0, 1001, 1000));
    EXPECT_FALSE(PreviewSupportHealHealthStage({0, 1}, 0, 1000, maximum + 1));
    EXPECT_FALSE(PreviewSupportHealHealthStage({maximum - 999, maximum - 999}, 0, 1000, 1000));
    auto safe = PreviewSupportHealHealthStage({maximum - 1000, maximum - 1000}, 0, 1000, 1000);
    ASSERT_TRUE(safe);
    auto* player = CreateTestPlayer();
    HealingPercentScene scene(*player);
    EXPECT_EQ(Unit::DealHeal(player, player, maximum - 1000), 0);
    EXPECT_EQ(player->GetHealth(), 1000u);
    EXPECT_EQ(safe->HealthGainIfUnchanged.Maximum, 0u);
    EXPECT_TRUE(PreviewSupportHealHealthStage({maximum, maximum}, maximum, 1000, 1000));
    RecordProperty("native_heal_health_signed_boundary_reference_samples", 1);
}

TEST_F(PveReadinessRuntimeTest, HealHealthStageRequiresCurrentActiveOwnerMapPlayersAndMatchingSchool)
{
    auto* player = CreateTestPlayer();
    auto* other = CreateTestPlayer(2);
    HealingPercentScene scene(*player);
    PrepareHealingRecipient(*player, *other);
    auto* zero = scene.AddAura(SPELL_AURA_SCHOOL_HEAL_ABSORB, 0, SPELL_SCHOOL_MASK_HOLY);
    ASSERT_TRUE(zero);
    zero->GetEffect(EFFECT_0)->SetAmount(std::numeric_limits<std::int32_t>::min());
    auto stage = ObserveSupportHealHealthStage(*player, *player, *scene.Info, {100, 100});
    ASSERT_TRUE(stage);
    EXPECT_EQ(stage->MatchingAbsorb, 0u);  // Native ignores nonpositive amounts before expired-aura removal.
    other->SetPhaseMask(2, false);
    EXPECT_FALSE(ObserveSupportHealHealthStage(*player, *other, *scene.Info, {100, 100}));
    other->SetPhaseMask(1, false);
    player->SetHealth(0);
    EXPECT_FALSE(ObserveSupportHealHealthStage(*player, *other, *scene.Info, {100, 100}));
    player->SetHealth(1000);
    scene.Info->SpellFamilyName = SPELLFAMILY_MAGE;
    EXPECT_FALSE(ObserveSupportHealHealthStage(*player, *other, *scene.Info, {100, 100}));
    scene.Info->SpellFamilyName = SPELLFAMILY_PRIEST;
    other->SetOwnerGUID(player->GetGUID());
    EXPECT_FALSE(ObserveSupportHealHealthStage(*player, *other, *scene.Info, {100, 100}));
    other->SetOwnerGUID(ObjectGuid::Empty);
    EXPECT_TRUE(ObserveSupportHealHealthStage(*player, *other, *scene.Info, {100, 100}));
}

TEST_F(PveReadinessRuntimeTest, HealHealthStageFactsRetainActualRecipientAbsorbHealthAndIndependentCriticalAvailability)
{
    auto* caster = CreateTestPlayer();
    auto* recipient = CreateTestPlayer(2);
    HealingPercentScene scene(*caster);
    PrepareHealingRecipient(*caster, *recipient);
    std::array<Player*, 2> members{caster, recipient};
    ActivityFixtureGroup group(members);
    scene.Info->Effects[0].BasePoints = 100;
    scene.Info->Effects[0].DieSides = 0;
    auto* absorb = scene.AddAura(SPELL_AURA_SCHOOL_HEAL_ABSORB, 40, SPELL_SCHOOL_MASK_HOLY);
    ASSERT_TRUE(absorb);
    struct RemoveRecipientAura
    {
        Player& Recipient;
        std::uint32_t SpellId;
        ~RemoveRecipientAura() { Recipient.RemoveAurasDueToSpell(SpellId); }
    } cleanup{*recipient, absorb->GetId()};
    auto* onRecipient = caster->AddAura(absorb->GetId(), recipient);
    ASSERT_TRUE(onRecipient);
    recipient->SetHealth(975);
    auto request = HealingRequest(*caster, *recipient);
    auto before = ObservePveHealingTarget(*caster, nullptr, *recipient, nullptr, request);
    ASSERT_TRUE(before && before->IfTakenUnchanged && before->IfCriticalUnchanged);
    EXPECT_EQ(before->IfTakenUnchanged->MatchingAbsorb, 40u);
    EXPECT_EQ(before->IfTakenUnchanged->AfterAbsorb.Minimum, 60u);
    EXPECT_EQ(before->IfTakenUnchanged->HealthGainIfUnchanged.Minimum, 25u);
    EXPECT_EQ(before->IfTakenUnchanged->OverhealIfUnchanged.Minimum, 35u);
    EXPECT_EQ(before->IfCriticalUnchanged->HealthGainIfUnchanged.Minimum, 25u);
    onRecipient->GetEffect(EFFECT_0)->SetAmount(120);
    recipient->SetHealth(900);
    auto after = ObservePveHealingTarget(*caster, nullptr, *recipient, nullptr, request);
    ASSERT_TRUE(after && after->IfTakenUnchanged && after->IfCriticalUnchanged);
    EXPECT_EQ(after->IfTakenUnchanged->AfterAbsorb.Maximum, 0u);
    EXPECT_EQ(after->IfCriticalUnchanged->HealthGainIfUnchanged.Minimum, 30u);
    EXPECT_EQ(before->IfTakenUnchanged->MatchingAbsorb, 40u);
    EXPECT_EQ(before->RecipientHealth, 975u);
    ASSERT_TRUE(scene.AddAura(SPELL_AURA_ADD_PCT_MODIFIER, 50, SPELLMOD_CRIT_DAMAGE_BONUS, false, 1));
    Spell current(caster, scene.Info, TRIGGERED_NONE);
    scene.Taking = &current;
    caster->SetSpellModTakingSpell(&current, true);
    auto unavailable = ObservePveHealingTarget(*caster, nullptr, *recipient, nullptr, request);
    ASSERT_TRUE(unavailable && unavailable->IfTakenUnchanged);
    EXPECT_FALSE(unavailable->IfCritical);
    EXPECT_FALSE(unavailable->IfCriticalUnchanged);
    EXPECT_TRUE(current.m_appliedMods.empty());
    EXPECT_EQ(onRecipient->GetEffect(EFFECT_0)->GetAmount(), 120);
    EXPECT_EQ(recipient->GetHealth(), 900u);
    EXPECT_EQ(caster->GetPower(POWER_MANA), 500u);
    scene.StopTaking();
    recipient->RemoveAurasDueToSpell(absorb->GetId());
    RecordProperty("native_heal_health_production_capacity_granted", 0);
}

TEST_F(PveReadinessRuntimeTest, HealHealthStageConsistencyRejectsSubstitutedInputHealthAndDerivedRanges)
{
    auto stage = PreviewSupportHealHealthStage({100, 200}, 40, 975, 1000);
    ASSERT_TRUE(stage);
    EXPECT_TRUE(stage->IsConsistent({100, 200}, 975, 1000));
    EXPECT_FALSE(stage->IsConsistent({100, 201}, 975, 1000));
    EXPECT_FALSE(stage->IsConsistent({100, 200}, 974, 1000));
    EXPECT_FALSE(stage->IsConsistent({100, 200}, 975, 1001));
    using Mutation = std::function<void(SupportHealHealthStage&)>;
    std::vector<Mutation> changes{[](auto& value) { ++value.MatchingAbsorb; },
                                  [](auto& value) { ++value.Input.Maximum; },
                                  [](auto& value) { ++value.Absorbed.Minimum; },
                                  [](auto& value) { ++value.AfterAbsorb.Maximum; },
                                  [](auto& value) { ++value.HealthGainIfUnchanged.Minimum; },
                                  [](auto& value) { ++value.OverhealIfUnchanged.Maximum; }};
    for (auto const& change : changes)
    {
        auto invalid = *stage;
        change(invalid);
        EXPECT_FALSE(invalid.IsConsistent({100, 200}, 975, 1000));
    }
}

namespace
{
struct NpcCombatSpellScene
{
    static constexpr std::uint32_t SpellId = 923600;
    Creature& Owner;
    SpellInfo* Info = nullptr;
    explicit NpcCombatSpellScene(Creature& owner) : Owner(owner)
    {
        EXPECT_FALSE(sSpellMgr->GetSpellInfo(SpellId));
        // ForceInitValues supplies the GUID but does not set the native current entry field.
        Owner.SetEntry(1);
        Owner.SetLevel(70);
        Owner.SetMaxHealth(1000);
        Owner.SetHealth(1000);
        Info = SpellInfoBuilder()
                   .WithId(SpellId)
                   .WithSchoolMask(SPELL_SCHOOL_MASK_NORMAL)
                   .WithEffect(0, SPELL_EFFECT_SCHOOL_DAMAGE)
                   .Build();
        Info->DmgClass = SPELL_DAMAGE_CLASS_MELEE;
        Info->SpellLevel = 20;
        Info->Effects[0].BasePoints = 949;
        Info->Effects[0].DieSides = 101;
        Info->_spellSpecific = Info->LoadSpellSpecific();
        Info->_auraState = Info->LoadAuraState();
        sSpellMgr->SetSpellInfoForTest(SpellId, Info);
    }
    ~NpcCombatSpellScene() { sSpellMgr->SetSpellInfoForTest(SpellId, nullptr); }
};

struct NpcMeleeDoneScene
{
    Creature& Caster;
    Player& Recipient;
    NpcCombatSpellScene Spell;
    struct OwnedAura
    {
        Unit* Owner;
        std::uint32_t Id;
        std::int32_t Amount;
        std::int32_t Misc;
        AuraType Type;
    };
    std::vector<OwnedAura> Auras;
    std::uint32_t Next = 923700;
    NpcMeleeDoneScene(Creature& caster, Player& recipient) : Caster(caster), Recipient(recipient), Spell(caster)
    {
        Spell.Info->Effects[0].Effect = SPELL_EFFECT_WEAPON_PERCENT_DAMAGE;
        Spell.Info->Effects[0].BasePoints = 99;
        Spell.Info->Effects[0].DieSides = 1;
        Caster.SetFloatValue(UNIT_FIELD_MINDAMAGE, 10.0f);
        Caster.SetFloatValue(UNIT_FIELD_MAXDAMAGE, 40.0f);
        Caster.SetAttackTime(BASE_ATTACK, 2000);
        Recipient.SetMaxHealth(1000);
        Recipient.SetHealth(1000);
    }
    PveNpcWeaponPercentStage Weapon() const
    {
        auto current = ObservePveNpcSpellInput(Caster, *Spell.Info);
        EXPECT_TRUE(current && current->WeaponPercentStage);
        return current && current->WeaponPercentStage ? *current->WeaponPercentStage : PveNpcWeaponPercentStage{};
    }
    Aura* AddAura(Unit& owner, AuraType type, std::int32_t amount, std::int32_t misc = 0, std::uint8_t charges = 0,
                  Unit* caster = nullptr)
    {
        auto id = Next++;
        EXPECT_FALSE(sSpellMgr->GetSpellInfo(id));
        auto* info = SpellInfoBuilder()
                         .WithId(id)
                         .WithProcCharges(charges)
                         .WithEffect(0, SPELL_EFFECT_APPLY_AURA, type)
                         .WithEffectBasePoints(0, 0)
                         .WithEffectMiscValue(0, misc)
                         .Build();
        info->_spellSpecific = info->LoadSpellSpecific();
        info->_auraState = info->LoadAuraState();
        sSpellMgr->SetSpellInfoForTest(id, info);
        auto* aura = (caster ? caster : &owner)->AddAura(id, &owner);
        auto* effect = aura ? aura->GetEffect(EFFECT_0) : nullptr;
        EXPECT_TRUE(effect);
        Auras.push_back({&owner, id, effect ? effect->GetAmount() : 0, misc, type});
        if (effect)
            effect->SetAmount(amount);
        return aura;
    }
    ~NpcMeleeDoneScene()
    {
        for (auto const& owned : Auras)
        {
            if (auto* info = const_cast<SpellInfo*>(sSpellMgr->GetSpellInfo(owned.Id)))
            {
                info->Effects[0].MiscValue = owned.Misc;
                info->Effects[0].ApplyAuraName = owned.Type;
            }
            if (auto* aura = owned.Owner->GetAura(owned.Id))
                if (auto* effect = aura->GetEffect(EFFECT_0))
                    effect->SetAmount(owned.Amount);
        }
        for (auto const& owned : Auras)
            owned.Owner->RemoveAurasDueToSpell(owned.Id);
        for (auto const& owned : Auras)
            sSpellMgr->SetSpellInfoForTest(owned.Id, nullptr);
    }
};

struct NpcCriticalNativeRecipient
{
    bool AddedDefense = !sSkillLineStore.LookupEntry(SKILL_DEFENSE);
    explicit NpcCriticalNativeRecipient(Player& player)
    {
        if (AddedDefense)
        {
            auto* skill = new SkillLineEntry{};
            skill->id = SKILL_DEFENSE;
            skill->categoryId = SKILL_CATEGORY_WEAPON;
            sSkillLineStore.SetEntry(SKILL_DEFENSE, skill);
        }
        player.SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_WARRIOR);
        player.SetLevel(80);
        player.SetSkill(SKILL_DEFENSE, 0, 400, 400);
    }
    ~NpcCriticalNativeRecipient()
    {
        if (AddedDefense)
            sSkillLineStore.SetEntry(SKILL_DEFENSE, nullptr);
    }
};

struct NpcDirectSpellScene : NpcMeleeDoneScene
{
    NpcDirectSpellScene(Creature& caster, Player& recipient) : NpcMeleeDoneScene(caster, recipient)
    {
        EXPECT_EQ(caster.GetCreatureTemplate()->rank, CREATURE_ELITE_NORMAL);
        Spell.Info->SpellFamilyName = SPELLFAMILY_GENERIC;
        Spell.Info->Effects[0].Effect = SPELL_EFFECT_SCHOOL_DAMAGE;
        Spell.Info->Effects[0].BasePoints = 949;
        Spell.Info->Effects[0].DieSides = 101;
    }
    std::optional<PveNpcDirectSpellDamageStage> Observe()
    {
        return ObservePveNpcDirectSpellDamageStage(Caster, Recipient, *Spell.Info, 0);
    }
};

struct MageDamagePercentScene
{
    Player& Caster;
    Creature& Recipient;
    NpcMeleeDoneScene Auras;
    SpellInfo& Info;
    MageDamagePercentScene(Player& caster, Creature& recipient)
        : Caster(caster), Recipient(recipient), Auras(recipient, caster), Info(*Auras.Spell.Info)
    {
        Caster.GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        Caster.SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_MAGE);
        Caster.SetLevel(80);
        Caster.setPowerType(POWER_MANA);
        Caster.SetMaxPower(POWER_MANA, 1000);
        Caster.SetPower(POWER_MANA, 500);
        Caster.SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
        Info.SpellFamilyName = SPELLFAMILY_MAGE;
        Info.SpellFamilyFlags = flag96(0x20, 0, 0);
        Info.SchoolMask = SPELL_SCHOOL_MASK_FROST;
        Info.DmgClass = SPELL_DAMAGE_CLASS_MAGIC;
        Info.EquippedItemClass = -1;
        Info.Effects[0].Effect = SPELL_EFFECT_SCHOOL_DAMAGE;
        EXPECT_TRUE(Caster.addSpell(Info.Id, SPEC_MASK_ALL, true));
    }
    ~MageDamagePercentScene() { Caster.removeSpell(Info.Id, SPEC_MASK_ALL, false, false); }
    Aura* AddAura(Unit& owner, AuraType type, std::int32_t amount, std::int32_t misc = 0, std::uint8_t charges = 0)
    {
        auto* aura = Auras.AddAura(owner, type, amount, misc, charges);
        if (aura)
            const_cast<SpellInfo*>(aura->GetSpellInfo())->EquippedItemClass = -1;
        return aura;
    }
    Aura* AddOutputAura(AuraType type, SpellModOp operation, std::int32_t amount, std::uint8_t charges = 0)
    {
        auto id = Auras.Next++;
        EXPECT_FALSE(sSpellMgr->GetSpellInfo(id));
        auto* info = SpellInfoBuilder()
                         .WithId(id)
                         .WithSpellFamilyName(SPELLFAMILY_MAGE)
                         .WithProcCharges(charges)
                         .WithEffect(0, SPELL_EFFECT_APPLY_AURA, type)
                         .WithEffectBasePoints(0, amount)
                         .WithEffectMiscValue(0, operation)
                         .Build();
        info->EquippedItemClass = -1;
        info->Effects[0].SpellClassMask = Info.SpellFamilyFlags;
        info->_spellSpecific = info->LoadSpellSpecific();
        info->_auraState = info->LoadAuraState();
        sSpellMgr->SetSpellInfoForTest(id, info);
        auto* aura = Caster.AddAura(id, &Caster);
        auto* effect = aura ? aura->GetEffect(EFFECT_0) : nullptr;
        EXPECT_TRUE(effect);
        Auras.Auras.push_back({&Caster, id, effect ? effect->GetAmount() : 0, operation, type});
        return aura;
    }
    void DirectDamageFixture()
    {
        Info.SpellLevel = Info.BaseLevel = Info.MaxLevel = 80;
        Info.Effects[0].BonusMultiplier = 0.5f;
        Info.Effects[0].BasePoints = 99;
        Info.Effects[0].DieSides = 1;
    }
    std::optional<float> Observe() { return ObserveSupportMageDamagePercentDone(Caster, Recipient, Info); }
    float Native() { return Caster.SpellPctDamageModsDone(&Recipient, &Info, SPELL_DIRECT_DAMAGE); }
};

SmartScriptHolder NpcCombatEvent(Creature const& caster, std::uint32_t id = 0)
{
    SmartScriptHolder event;
    event.event.raw = {};
    event.action.raw = {};
    event.target.raw = {};
    event.entryOrGuid = static_cast<std::int32_t>(caster.GetEntry());
    event.event_id = id;
    event.event.type = SMART_EVENT_UPDATE_IC;
    event.event.event_chance = 100;
    event.event.minMaxRepeat.min = event.event.minMaxRepeat.max = 2000;
    event.event.minMaxRepeat.repeatMin = event.event.minMaxRepeat.repeatMax = 7000;
    event.action.type = SMART_ACTION_CAST;
    event.action.cast.spell = NpcCombatSpellScene::SpellId;
    event.action.cast.castFlags = SMARTCAST_INTERRUPT_PREVIOUS;
    event.target.type = SMART_TARGET_VICTIM;
    event.timer = 2000;
    return event;
}

SmartAI* SupplyNpcCombatEvents(Creature& caster, SmartAIEventList const& events)
{
    // This fixture must initialize its native movement dependency even in an isolated NPC filter.
    if (!sMovementGeneratorRegistry->HasItem(IDLE_MOTION_TYPE))
        std::make_unique<IdleMovementFactory>().release()->RegisterSelf();
    auto* ai = new SmartAI(&caster);
    if (!caster.AIM_Initialize(ai))
        return nullptr;
    ai->GetScript()->FillScript(events, &caster, nullptr);
    return ai;
}
}  // namespace

TEST_F(PveReadinessRuntimeTest, CheckedNativeAttackPowerMatchesNativeBaseModifiersAndEarlyZero)
{
    auto* player = CreateTestPlayer(974000);
    struct Context
    {
        std::int32_t Base;
        std::int16_t Positive;
        std::int16_t Negative;
        float Multiplier;
        float Expected;
    };
    std::array contexts{Context{1600, 50, -150, 0.25f, 1875.0f}, Context{0, 0, 0, 1.0f, 0.0f},
                        Context{-1, 0, 0, std::numeric_limits<float>::quiet_NaN(), 0.0f},
                        Context{-100, 150, 0, -0.5f, 25.0f}};
    unsigned references = 0;
    for (auto attack : {BASE_ATTACK, OFF_ATTACK, RANGED_ATTACK})
    {
        auto base = attack == RANGED_ATTACK ? UNIT_FIELD_RANGED_ATTACK_POWER : UNIT_FIELD_ATTACK_POWER;
        auto mods = attack == RANGED_ATTACK ? UNIT_FIELD_RANGED_ATTACK_POWER_MODS : UNIT_FIELD_ATTACK_POWER_MODS;
        auto multiplier =
            attack == RANGED_ATTACK ? UNIT_FIELD_RANGED_ATTACK_POWER_MULTIPLIER : UNIT_FIELD_ATTACK_POWER_MULTIPLIER;
        std::array saved{player->GetUInt32Value(base), player->GetUInt32Value(mods),
                         player->GetUInt32Value(multiplier)};
        for (auto const& context : contexts)
        {
            player->SetInt32Value(base, context.Base);
            player->SetInt16Value(mods, 0, context.Positive);
            player->SetInt16Value(mods, 1, context.Negative);
            player->SetFloatValue(multiplier, context.Multiplier);
            auto checked = ObserveSupportNativeAttackPower(*player, static_cast<std::uint8_t>(attack));
            auto native = player->GetTotalAttackPowerValue(attack);  // All signed prefixes are safe in these contexts.
            player->SetUInt32Value(base, saved[0]);
            player->SetUInt32Value(mods, saved[1]);
            player->SetUInt32Value(multiplier, saved[2]);
            ASSERT_TRUE(checked);
            EXPECT_FLOAT_EQ(*checked, native);
            EXPECT_FLOAT_EQ(*checked, context.Expected);
            ++references;
        }
        player->SetInt32Value(base, 100);
        player->SetInt16Value(mods, 0, 0);
        player->SetInt16Value(mods, 1, 0);
        player->SetFloatValue(multiplier, std::numeric_limits<float>::quiet_NaN());
        auto unknown = ObserveSupportNativeAttackPower(*player, static_cast<std::uint8_t>(attack));
        player->SetUInt32Value(base, saved[0]);
        player->SetUInt32Value(mods, saved[1]);
        player->SetUInt32Value(multiplier, saved[2]);
        EXPECT_FALSE(unknown);
    }
    EXPECT_FALSE(ObserveSupportNativeAttackPower(*player, MAX_ATTACK));
    EXPECT_FALSE(ObserveSupportNativeAttackPower(*player, 255));
    RecordProperty("native_checked_attack_power_references", references);
}

TEST_F(PveReadinessRuntimeTest, CheckedNativeAttackPowerRejectsSignedPrefixOverflowBeforeCancellation)
{
    auto* player = CreateTestPlayer(974010);
    unsigned rejected = 0;
    for (auto attack : {BASE_ATTACK, OFF_ATTACK, RANGED_ATTACK})
    {
        auto base = attack == RANGED_ATTACK ? UNIT_FIELD_RANGED_ATTACK_POWER : UNIT_FIELD_ATTACK_POWER;
        auto mods = attack == RANGED_ATTACK ? UNIT_FIELD_RANGED_ATTACK_POWER_MODS : UNIT_FIELD_ATTACK_POWER_MODS;
        auto savedBase = player->GetUInt32Value(base);
        auto savedMods = player->GetUInt32Value(mods);
        for (bool positive : {false, true})
        {
            player->SetInt32Value(
                base, positive ? std::numeric_limits<std::int32_t>::max() : std::numeric_limits<std::int32_t>::min());
            player->SetInt16Value(mods, 0, positive ? 1 : -1);
            player->SetInt16Value(mods, 1, positive ? -1 : 1);
            auto unknown = ObserveSupportNativeAttackPower(*player, static_cast<std::uint8_t>(attack));
            player->SetUInt32Value(base, savedBase);
            player->SetUInt32Value(mods, savedMods);
            EXPECT_FALSE(unknown);  // Never evaluate the unsafe native signed sum as a reference.
            ++rejected;
        }
    }
    RecordProperty("native_checked_attack_power_rejected_prefixes", rejected);
}

TEST_F(PveReadinessRuntimeTest, CheckedNativePowerMaskOverloadsPreserveNativeSchoolAndCanonicalContracts)
{
    auto* caster = CreateTestPlayer(974020);
    auto* target = CreateTestCreature(974021, 1, TEST_FACTION_HOSTILE_TO_ALL);
    MageDamagePercentScene scene(*caster, *target);
    caster->ApplySpellPowerBonus(900, true);
    caster->ApplySpellDamageBonus(100, true);
    caster->ApplySpellHealingBonus(200, true);
    caster->SetStat(STAT_INTELLECT, 100);
    ASSERT_TRUE(scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_DONE, 50, SPELL_SCHOOL_MASK_FROST));
    ASSERT_TRUE(scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_DONE, 999, 0));  // Damage0 mask is not universal.
    ASSERT_TRUE(scene.AddAura(*caster, SPELL_AURA_MOD_HEALING_DONE, 80, 0));  // Healing0 mask is universal.
    auto* damageStat = scene.AddAura(*caster, SPELL_AURA_MOD_SPELL_DAMAGE_OF_STAT_PERCENT, 20, SPELL_SCHOOL_MASK_FROST);
    ASSERT_TRUE(damageStat);
    const_cast<SpellInfo*>(damageStat->GetSpellInfo())->Effects[0].MiscValueB = STAT_INTELLECT;
    ASSERT_TRUE(scene.AddAura(*caster, SPELL_AURA_MOD_SPELL_HEALING_OF_STAT_PERCENT, 15, STAT_INTELLECT));
    unsigned references = 0;
    for (unsigned school = 0; school < MAX_SPELL_SCHOOL; ++school)
    {
        auto mask = std::uint32_t{1} << school;
        auto damage = ObserveSupportNativeDamagePower(*caster, mask);
        auto healing = ObserveSupportNativeHealingPower(*caster, mask);
        ASSERT_TRUE(damage && healing);
        EXPECT_EQ(*damage, caster->SpellBaseDamageBonusDone(static_cast<SpellSchoolMask>(mask)));
        EXPECT_EQ(*healing, caster->SpellBaseHealingBonusDone(static_cast<SpellSchoolMask>(mask)));
        references += 2;
    }
    EXPECT_EQ(ObserveSupportNativeDamagePower(*caster, scene.Info),
              ObserveSupportNativeDamagePower(*caster, static_cast<std::uint32_t>(scene.Info.SchoolMask)));
    EXPECT_EQ(ObserveSupportNativeHealingPower(*caster, scene.Info),
              ObserveSupportNativeHealingPower(*caster, static_cast<std::uint32_t>(scene.Info.SchoolMask)));
    for (auto mask : {0u, 128u})
    {
        EXPECT_FALSE(ObserveSupportNativeDamagePower(*caster, mask));
        EXPECT_FALSE(ObserveSupportNativeHealingPower(*caster, mask));
    }
    std::unique_ptr<SpellInfo> foreign(SpellInfoBuilder().WithId(scene.Info.Id).Build());
    foreign->SchoolMask = SPELL_SCHOOL_MASK_FROST;
    EXPECT_FALSE(ObserveSupportNativeDamagePower(*caster, *foreign));
    EXPECT_FALSE(ObserveSupportNativeHealingPower(*caster, *foreign));
    RecordProperty("native_checked_power_school_references", references);
}

TEST_F(PveReadinessRuntimeTest, CheckedNativeHealingPowerGuardsZeroPercentAttackConversionAndUnusedMultiplier)
{
    auto* caster = CreateTestPlayer(974030);
    auto* target = CreateTestCreature(974031, 1, TEST_FACTION_HOSTILE_TO_ALL);
    MageDamagePercentScene scene(*caster, *target);
    caster->ApplySpellPowerBonus(100, true);
    caster->ApplySpellHealingBonus(200, true);
    auto base = caster->GetUInt32Value(UNIT_FIELD_ATTACK_POWER);
    auto mods = caster->GetUInt32Value(UNIT_FIELD_ATTACK_POWER_MODS);
    auto multiplier = caster->GetUInt32Value(UNIT_FIELD_ATTACK_POWER_MULTIPLIER);
    for (bool positive : {false, true})
    {
        caster->SetInt32Value(UNIT_FIELD_ATTACK_POWER, positive ? std::numeric_limits<std::int32_t>::max()
                                                                : std::numeric_limits<std::int32_t>::min());
        caster->SetInt16Value(UNIT_FIELD_ATTACK_POWER_MODS, 0, positive ? 1 : -1);
        caster->SetInt16Value(UNIT_FIELD_ATTACK_POWER_MODS, 1, positive ? -1 : 1);
        auto unknown = ObserveSupportNativeHealingPower(*caster, scene.Info);
        caster->SetUInt32Value(UNIT_FIELD_ATTACK_POWER, base);
        caster->SetUInt32Value(UNIT_FIELD_ATTACK_POWER_MODS, mods);
        EXPECT_FALSE(unknown);
    }
    caster->SetInt32Value(UNIT_FIELD_ATTACK_POWER, -1);
    caster->SetInt16Value(UNIT_FIELD_ATTACK_POWER_MODS, 0, 0);
    caster->SetInt16Value(UNIT_FIELD_ATTACK_POWER_MODS, 1, 0);
    caster->SetFloatValue(UNIT_FIELD_ATTACK_POWER_MULTIPLIER, std::numeric_limits<float>::quiet_NaN());
    auto known = ObserveSupportNativeHealingPower(*caster, scene.Info);
    auto native = caster->SpellBaseHealingBonusDone(scene.Info.GetSchoolMask());  // Native AP returns0 first.
    caster->SetUInt32Value(UNIT_FIELD_ATTACK_POWER, base);
    caster->SetUInt32Value(UNIT_FIELD_ATTACK_POWER_MODS, mods);
    caster->SetUInt32Value(UNIT_FIELD_ATTACK_POWER_MULTIPLIER, multiplier);
    ASSERT_TRUE(known);
    EXPECT_EQ(*known, 300);
    EXPECT_EQ(*known, native);
    RecordProperty("native_checked_healing_rejected_attack_prefixes", 2);
    RecordProperty("native_checked_healing_unused_multiplier_references", 1);
}

TEST_F(PveReadinessRuntimeTest, CombatStatisticsRejectUnsafeNativeAttackAndShieldConversions)
{
    auto* player = CreateTestPlayer(974040);
    auto* target = CreateTestCreature(974041, 1, TEST_FACTION_HOSTILE_TO_ALL);
    MageDamagePercentScene scene(*player, *target);
    auto baseline = CapturePveReadiness(*player, nullptr, Ticket(player, nullptr));
    ASSERT_EQ(baseline.Combat.Data, Readiness::Ready);
    unsigned rejected = 0;
    for (bool ranged : {false, true})
    {
        auto base = ranged ? UNIT_FIELD_RANGED_ATTACK_POWER : UNIT_FIELD_ATTACK_POWER;
        auto mods = ranged ? UNIT_FIELD_RANGED_ATTACK_POWER_MODS : UNIT_FIELD_ATTACK_POWER_MODS;
        auto savedBase = player->GetUInt32Value(base);
        auto savedMods = player->GetUInt32Value(mods);
        for (bool positive : {false, true})
        {
            player->SetInt32Value(
                base, positive ? std::numeric_limits<std::int32_t>::max() : std::numeric_limits<std::int32_t>::min());
            player->SetInt16Value(mods, 0, positive ? 1 : -1);
            player->SetInt16Value(mods, 1, positive ? -1 : 1);
            auto unknown = CapturePveReadiness(*player, nullptr, Ticket(player, nullptr));
            player->SetUInt32Value(base, savedBase);
            player->SetUInt32Value(mods, savedMods);
            EXPECT_EQ(unknown.Combat.Data, Readiness::Unknown);
            ++rejected;
        }
    }
    auto oldFlat = player->GetBaseModValue(SHIELD_BLOCK_VALUE, FLAT_MOD);
    auto oldMultiplier = player->GetBaseModValue(SHIELD_BLOCK_VALUE, PCT_MOD);
    auto oldStrength = player->GetUInt32Value(UNIT_FIELD_STAT0 + AsUnderlyingType(STAT_STRENGTH));
    auto oldDisplay = player->GetUInt32Value(PLAYER_SHIELD_BLOCK);
    auto oldModification = player->CanModifyStats();
    // Public setters normally recompute block and cast immediately. Suppress that update while
    // constructing malformed input, and restore safe values before re-enabling native updates.
    player->SetCanModifyStats(false);
    player->SetStat(STAT_STRENGTH, 100);
    player->SetBaseModFlatValue(SHIELD_BLOCK_VALUE, 1000.0f);
    player->SetBaseModPctValue(SHIELD_BLOCK_VALUE, 1.25f);
    auto native = player->GetShieldBlockValue();
    player->SetUInt32Value(PLAYER_SHIELD_BLOCK, 42);  // Client display cannot substitute for the native value.
    auto known = CapturePveReadiness(*player, nullptr, Ticket(player, nullptr));
    std::vector<Readiness> malformed;
    for (auto input : std::array{std::pair{std::numeric_limits<float>::quiet_NaN(), 1.0f},
                                 std::pair{std::numeric_limits<float>::infinity(), 1.0f},
                                 std::pair{0.0f, std::numeric_limits<float>::infinity()},
                                 std::pair{std::numeric_limits<float>::max(), 1.0f}})
    {
        player->SetBaseModFlatValue(SHIELD_BLOCK_VALUE, input.first);
        player->SetBaseModPctValue(SHIELD_BLOCK_VALUE, input.second);
        malformed.push_back(CapturePveReadiness(*player, nullptr, Ticket(player, nullptr)).Combat.Data);
    }
    player->SetBaseModFlatValue(SHIELD_BLOCK_VALUE, -100.0f);
    player->SetBaseModPctValue(SHIELD_BLOCK_VALUE, 1.0f);
    auto negative = CapturePveReadiness(*player, nullptr, Ticket(player, nullptr));
    auto nativeNegative = player->GetShieldBlockValue();
    player->SetBaseModFlatValue(SHIELD_BLOCK_VALUE, oldFlat);
    player->SetBaseModPctValue(SHIELD_BLOCK_VALUE, oldMultiplier);
    player->SetUInt32Value(UNIT_FIELD_STAT0 + AsUnderlyingType(STAT_STRENGTH), oldStrength);
    player->SetUInt32Value(PLAYER_SHIELD_BLOCK, oldDisplay);
    player->SetCanModifyStats(oldModification);
    EXPECT_EQ(known.Combat.Data, Readiness::Ready);
    EXPECT_EQ(known.Combat.ShieldBlockValue, 1300u);
    EXPECT_EQ(known.Combat.ShieldBlockValue, native);
    EXPECT_EQ(negative.Combat.Data, Readiness::Ready);
    EXPECT_EQ(negative.Combat.ShieldBlockValue, nativeNegative);
    EXPECT_EQ(negative.Combat.ShieldBlockValue, 0u);
    for (std::size_t index = 0; index < malformed.size(); ++index)
        EXPECT_EQ(malformed[index], Readiness::Unknown) << index;
    RecordProperty("native_statistics_rejected_attack_prefixes", rejected);
    RecordProperty("native_statistics_rejected_shield_conversions", malformed.size());
    RecordProperty("native_statistics_shield_references", 2);
}

TEST_F(PveReadinessRuntimeTest, CombatStatisticsRejectMalformedNativePowerStatsAndRecoverAfterAuraRemoval)
{
    auto* caster = CreateTestPlayer(974050);
    auto* target = CreateTestCreature(974051, 1, TEST_FACTION_HOSTILE_TO_ALL);
    MageDamagePercentScene scene(*caster, *target);
    caster->ApplySpellPowerBonus(100, true);
    caster->SetStat(STAT_INTELLECT, 100);
    auto baseline = CapturePveReadiness(*caster, nullptr, Ticket(caster, nullptr));
    ASSERT_EQ(baseline.Combat.Data, Readiness::Ready);
    auto* damage = scene.AddAura(*caster, SPELL_AURA_MOD_SPELL_DAMAGE_OF_STAT_PERCENT, 20, SPELL_SCHOOL_MASK_FROST);
    auto* healing = scene.AddAura(*caster, SPELL_AURA_MOD_SPELL_HEALING_OF_STAT_PERCENT, 15, STAT_INTELLECT);
    ASSERT_TRUE(damage && healing);
    auto* damageInfo = const_cast<SpellInfo*>(damage->GetSpellInfo());
    auto* healingInfo = const_cast<SpellInfo*>(healing->GetSpellInfo());
    damageInfo->Effects[0].MiscValueB = STAT_INTELLECT;
    auto active = CapturePveReadiness(*caster, nullptr, Ticket(caster, nullptr));
    ASSERT_EQ(active.Combat.Data, Readiness::Ready);
    damageInfo->Effects[0].MiscValueB = MAX_STATS;
    auto badDamage = CapturePveReadiness(*caster, nullptr, Ticket(caster, nullptr));
    damageInfo->Effects[0].MiscValueB = STAT_INTELLECT;
    healingInfo->Effects[0].MiscValue = MAX_STATS;
    auto badHealing = CapturePveReadiness(*caster, nullptr, Ticket(caster, nullptr));
    healingInfo->Effects[0].MiscValue = STAT_INTELLECT;
    auto damageId = damageInfo->Id;
    auto healingId = healingInfo->Id;
    caster->RemoveAurasDueToSpell(damageId);
    caster->RemoveAurasDueToSpell(healingId);
    auto restored = CapturePveReadiness(*caster, nullptr, Ticket(caster, nullptr));
    EXPECT_EQ(badDamage.Combat.Data, Readiness::Unknown);
    EXPECT_EQ(badHealing.Combat.Data, Readiness::Unknown);
    ASSERT_EQ(restored.Combat.Data, Readiness::Ready);
    EXPECT_EQ(active.Combat.SpellDamageBonus[SPELL_SCHOOL_FROST], 120);
    EXPECT_EQ(active.Combat.SpellHealingBonus[SPELL_SCHOOL_FROST], 115);
    EXPECT_EQ(restored.Combat.SpellDamageBonus[SPELL_SCHOOL_FROST], 100);
    EXPECT_EQ(restored.Combat.SpellHealingBonus[SPELL_SCHOOL_FROST], 100);
    EXPECT_EQ(baseline.Combat.SpellDamageBonus[SPELL_SCHOOL_FROST], 100);
    RecordProperty("native_statistics_rejected_power_stat_indices", 2);
}

TEST_F(PveReadinessRuntimeTest, MageDamageTakenStageMatchesSchoolAndActualCasterAffectedFilters)
{
    auto* caster = CreateTestPlayer(973000);
    auto* target = CreateTestCreature(973001, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* foreign = CreateTestPlayer(973002);
    MageDamagePercentScene scene(*caster, *target);
    scene.DirectDamageFixture();
    ASSERT_TRUE(scene.AddAura(*target, SPELL_AURA_MOD_DAMAGE_PERCENT_TAKEN, 20, SPELL_SCHOOL_MASK_FROST));
    ASSERT_TRUE(scene.AddAura(*target, SPELL_AURA_MOD_DAMAGE_PERCENT_TAKEN, -50, SPELL_SCHOOL_MASK_FIRE));
    auto* own = scene.Auras.AddAura(*target, SPELL_AURA_MOD_DAMAGE_FROM_CASTER, 30, 0, 0, caster);
    auto* other = scene.Auras.AddAura(*target, SPELL_AURA_MOD_DAMAGE_FROM_CASTER, 90, 0, 0, foreign);
    ASSERT_TRUE(own && other);
    for (auto* aura : {own, other})
    {
        auto* info = const_cast<SpellInfo*>(aura->GetSpellInfo());
        info->SpellFamilyName = SPELLFAMILY_MAGE;
        info->Effects[0].SpellClassMask = scene.Info.SpellFamilyFlags;
    }
    auto stage = ObserveSupportMageDamageTakenStage(*caster, *target, scene.Info, {100, 200});
    ASSERT_TRUE(stage);
    EXPECT_FLOAT_EQ(stage->Multiplier, 1.2f * 1.3f);
    unsigned references = 0;
    for (std::uint32_t amount = 100; amount <= 200; ++amount)
    {
        auto native = target->SpellDamageBonusTaken(caster, &scene.Info, amount, SPELL_DIRECT_DAMAGE);
        EXPECT_GE(native, stage->Minimum);
        EXPECT_LE(native, stage->Maximum);
        ++references;
    }
    const_cast<SpellInfo*>(own->GetSpellInfo())->Effects[0].SpellClassMask = flag96(0, 0, 0);
    stage = ObserveSupportMageDamageTakenStage(*caster, *target, scene.Info, {100, 200});
    ASSERT_TRUE(stage);
    EXPECT_FLOAT_EQ(stage->Multiplier, 1.2f * 1.3f);  // Empty native class mask is a wildcard.
    EXPECT_EQ(stage->Minimum, target->SpellDamageBonusTaken(caster, &scene.Info, 100, SPELL_DIRECT_DAMAGE));
    const_cast<SpellInfo*>(own->GetSpellInfo())->Effects[0].SpellClassMask = flag96(0x40, 0, 0);
    stage = ObserveSupportMageDamageTakenStage(*caster, *target, scene.Info, {100, 200});
    ASSERT_TRUE(stage);
    EXPECT_FLOAT_EQ(stage->Multiplier, 1.2f);
    EXPECT_EQ(stage->Minimum, target->SpellDamageBonusTaken(caster, &scene.Info, 100, SPELL_DIRECT_DAMAGE));
    RecordProperty("native_mage_taken_school_caster_references", references + 2);
}

TEST_F(PveReadinessRuntimeTest, MageDamageTakenStageSelectsStrongestMechanicsAndNativeDeathKnightSourceRules)
{
    auto* caster = CreateTestPlayer(973010);
    auto* target = CreateTestCreature(973011, 1, TEST_FACTION_HOSTILE_TO_ALL);
    MageDamagePercentScene scene(*caster, *target);
    scene.DirectDamageFixture();
    scene.Info.Mechanic = MECHANIC_SNARE;
    for (auto amount : {30, 20, -20, -10})
        ASSERT_TRUE(scene.AddAura(*target, SPELL_AURA_MOD_MECHANIC_DAMAGE_TAKEN_PERCENT, amount, MECHANIC_SNARE));
    auto* foreign = scene.AddAura(*target, SPELL_AURA_MOD_MECHANIC_DAMAGE_TAKEN_PERCENT, 100, MECHANIC_SNARE);
    auto* own =
        scene.Auras.AddAura(*target, SPELL_AURA_MOD_MECHANIC_DAMAGE_TAKEN_PERCENT, 50, MECHANIC_SNARE, 0, caster);
    ASSERT_TRUE(foreign && own);
    const_cast<SpellInfo*>(foreign->GetSpellInfo())->SpellFamilyName = SPELLFAMILY_DEATHKNIGHT;
    const_cast<SpellInfo*>(own->GetSpellInfo())->SpellFamilyName = SPELLFAMILY_DEATHKNIGHT;
    auto check = [&](float expected)
    {
        auto stage = ObserveSupportMageDamageTakenStage(*caster, *target, scene.Info, {100, 130});
        EXPECT_TRUE(stage);
        if (!stage)
            return;
        EXPECT_FLOAT_EQ(stage->Multiplier, expected);
        for (std::uint32_t amount = 100; amount <= 130; ++amount)
        {
            auto native = target->SpellDamageBonusTaken(caster, &scene.Info, amount, SPELL_DIRECT_DAMAGE);
            EXPECT_GE(native, stage->Minimum);
            EXPECT_LE(native, stage->Maximum);
        }
    };
    check(1.5f * 0.8f);  // Foreign DK excluded; own DK50 beats ordinary30, negative20 beats negative10.
    scene.Info.AttributesEx6 |= SPELL_ATTR6_IGNORE_CASTER_DAMAGE_MODIFIERS;
    check(0.8f);  // Foreign positive/own other-family positives rejected; generic negative remains.
    RecordProperty("native_mage_taken_mechanic_source_references", 62);
}

TEST_F(PveReadinessRuntimeTest, MageDamageTakenStageUsesNativeDefaultCoefficientAndRecipientLevelPenalty)
{
    auto* caster = CreateTestPlayer(973020);
    auto* target = CreateTestCreature(973021, 1, TEST_FACTION_HOSTILE_TO_ALL);
    MageDamagePercentScene scene(*caster, *target);
    scene.DirectDamageFixture();
    scene.Info.SpellLevel = 10;
    scene.Info.BaseLevel = 1;
    SpellCastTimesEntry casting{};
    casting.CastTime = 3500;
    auto const* oldCasting = scene.Info.CastTimeEntry;
    scene.Info.CastTimeEntry = &casting;
    ASSERT_TRUE(scene.AddAura(*target, SPELL_AURA_MOD_DAMAGE_TAKEN, 700, SPELL_SCHOOL_MASK_FROST));
    ASSERT_TRUE(scene.AddOutputAura(SPELL_AURA_ADD_FLAT_MODIFIER, SPELLMOD_BONUS_MULTIPLIER, 50));
    EXPECT_LT(caster->CalculateLevelPenalty(&scene.Info), 1.0f);
    EXPECT_FLOAT_EQ(target->CalculateLevelPenalty(&scene.Info), 1.0f);
    unsigned references = 0;
    for (auto time : {3500, 7000})
    {
        casting.CastTime = time;
        auto stage = ObserveSupportMageDamageTakenStage(*caster, *target, scene.Info, {0, 64});
        ASSERT_TRUE(stage);
        EXPECT_EQ(stage->FlatBenefit, time == 3500 ? 700 : 1400);
        for (std::uint32_t amount = 0; amount <= 64; ++amount)
        {
            auto native = target->SpellDamageBonusTaken(caster, &scene.Info, amount, SPELL_DIRECT_DAMAGE);
            EXPECT_GE(native, stage->Minimum);
            EXPECT_LE(native, stage->Maximum);
            ++references;
        }
    }
    scene.Info.CastTimeEntry = oldCasting;
    RecordProperty("native_mage_taken_default_coefficient_references", references);
}

TEST_F(PveReadinessRuntimeTest, MageDamageTakenStageKeepsCustomCapBeforeReductionBypassAndFlatAtZeroInput)
{
    auto* caster = CreateTestPlayer(973030);
    auto* target = CreateTestCreature(973031, 1, TEST_FACTION_HOSTILE_TO_ALL);
    MageDamagePercentScene scene(*caster, *target);
    scene.DirectDamageFixture();
    auto* percent = scene.AddAura(*target, SPELL_AURA_MOD_DAMAGE_PERCENT_TAKEN, -50, SPELL_SCHOOL_MASK_FROST);
    ASSERT_TRUE(percent);
    ASSERT_TRUE(scene.AddAura(*target, SPELL_AURA_MOD_DAMAGE_TAKEN, 700, SPELL_SCHOOL_MASK_FROST));
    ASSERT_TRUE(scene.AddAura(*caster, SPELL_AURA_MOD_IGNORE_TARGET_RESIST_MODIFIERS, 50, SPELL_SCHOOL_MASK_FROST));
    ASSERT_TRUE(scene.AddAura(*caster, SPELL_AURA_MOD_IGNORE_TARGET_RESIST_MODIFIERS, 100, SPELL_SCHOOL_MASK_FIRE));
    auto stage = ObserveSupportMageDamageTakenStage(*caster, *target, scene.Info, {0, 100});
    ASSERT_TRUE(stage);
    EXPECT_FLOAT_EQ(stage->Multiplier, 0.75f);
    EXPECT_GT(stage->Minimum, 0u);  // Magic Taken has no pdamage0 early return.
    EXPECT_EQ(stage->Minimum, target->SpellDamageBonusTaken(caster, &scene.Info, 0, SPELL_DIRECT_DAMAGE));
    auto* dummy = scene.AddAura(*target, SPELL_AURA_DUMMY, -90, SPELL_SCHOOL_MASK_NORMAL);
    ASSERT_TRUE(dummy);
    const_cast<SpellInfo*>(dummy->GetSpellInfo())->SpellIconID = 2109;
    stage = ObserveSupportMageDamageTakenStage(*caster, *target, scene.Info, {0, 100});
    ASSERT_TRUE(stage);
    EXPECT_FLOAT_EQ(stage->Multiplier, 0.75f);  // An unowned non-pet creature has no resilience rating.
    EXPECT_EQ(stage->Minimum, target->SpellDamageBonusTaken(caster, &scene.Info, 0, SPELL_DIRECT_DAMAGE));
    dummy->GetEffect(EFFECT_0)->SetAmount(10);
    stage = ObserveSupportMageDamageTakenStage(*caster, *target, scene.Info, {0, 100});
    ASSERT_TRUE(stage);
    EXPECT_FLOAT_EQ(stage->Multiplier, 0.775f);
    EXPECT_EQ(stage->Minimum, target->SpellDamageBonusTaken(caster, &scene.Info, 0, SPELL_DIRECT_DAMAGE));
    dummy->GetEffect(EFFECT_0)->SetAmount(0);
    scene.Info.AttributesCu |= SPELL_ATTR0_CU_NO_POSITIVE_TAKEN_BONUS;
    percent->GetEffect(EFFECT_0)->SetAmount(50);
    stage = ObserveSupportMageDamageTakenStage(*caster, *target, scene.Info, {0, 100});
    ASSERT_TRUE(stage);
    EXPECT_EQ(stage->FlatBenefit, 0);
    EXPECT_FLOAT_EQ(stage->Multiplier, 1.0f);
    EXPECT_EQ(stage->Maximum, target->SpellDamageBonusTaken(caster, &scene.Info, 100, SPELL_DIRECT_DAMAGE));
    RecordProperty("native_mage_taken_custom_cap_bypass_references", 4);
}

TEST_F(PveReadinessRuntimeTest, MageDamageTakenStageRetainsFloatBeforeUnsignedAndChecksCopiedDerivedValues)
{
    auto* caster = CreateTestPlayer(973040);
    auto* target = CreateTestCreature(973041, 1, TEST_FACTION_HOSTILE_TO_ALL);
    MageDamagePercentScene scene(*caster, *target);
    scene.DirectDamageFixture();
    auto stage = ObserveSupportMageDamageTakenStage(*caster, *target, scene.Info, {3000000000u, 3000000000u});
    ASSERT_TRUE(stage);
    EXPECT_EQ(stage->Minimum, 3000000000u);
    EXPECT_EQ(stage->Maximum, target->SpellDamageBonusTaken(caster, &scene.Info, 3000000000u, SPELL_DIRECT_DAMAGE));
    EXPECT_TRUE(stage->IsConsistent());
    auto copied = *stage;
    ++copied.Maximum;
    EXPECT_FALSE(copied.IsConsistent());
    copied = *stage;
    copied.Input.Maximum += 512;  // A 3-billion float has a wider ULP than one integer.
    EXPECT_FALSE(copied.IsConsistent());
    auto reversed = PreviewSupportMageDamageTakenStage({0, 100}, -100, -1.0f);
    ASSERT_TRUE(reversed);
    EXPECT_EQ(reversed->Minimum, 0u);
    EXPECT_EQ(reversed->Maximum, 100u);
    EXPECT_FALSE(PreviewSupportMageDamageTakenStage({2, 1}, 0, 1.0f));
    EXPECT_FALSE(PreviewSupportMageDamageTakenStage({0, 4294967295u}, 0, 1.0f));
    EXPECT_FALSE(PreviewSupportMageDamageTakenStage({0, 1}, 0, std::numeric_limits<float>::quiet_NaN()));
    RecordProperty("native_mage_taken_large_unsigned_reference", std::to_string(stage->Maximum));
}

TEST_F(PveReadinessRuntimeTest, MageDamageTakenStageRejectsUnsafeMechanicsSumsAndConversions)
{
    auto* caster = CreateTestPlayer(973050);
    auto* target = CreateTestCreature(973051, 1, TEST_FACTION_HOSTILE_TO_ALL);
    MageDamagePercentScene scene(*caster, *target);
    scene.DirectDamageFixture();
    auto* mechanic = scene.AddAura(*target, SPELL_AURA_MOD_MECHANIC_DAMAGE_TAKEN_PERCENT, 10, 0);
    ASSERT_TRUE(mechanic);
    const_cast<SpellInfo*>(mechanic->GetSpellInfo())->Effects[0].MiscValue = 64;
    auto unknown = ObserveSupportMageDamageTakenStage(*caster, *target, scene.Info, {100, 200});
    const_cast<SpellInfo*>(mechanic->GetSpellInfo())->Effects[0].MiscValue = 0;
    EXPECT_FALSE(unknown);
    scene.Info.Effects[0].Mechanic = static_cast<Mechanics>(64);
    unknown = ObserveSupportMageDamageTakenStage(*caster, *target, scene.Info, {100, 200});
    scene.Info.Effects[0].Mechanic = MECHANIC_NONE;
    EXPECT_FALSE(unknown);
    auto* flat = scene.AddAura(*target, SPELL_AURA_MOD_DAMAGE_TAKEN, 0, SPELL_SCHOOL_MASK_FROST);
    auto* second = scene.AddAura(*target, SPELL_AURA_MOD_DAMAGE_TAKEN, 0, SPELL_SCHOOL_MASK_FROST);
    ASSERT_TRUE(flat && second);
    flat->GetEffect(EFFECT_0)->SetAmount(std::numeric_limits<std::int32_t>::max());
    second->GetEffect(EFFECT_0)->SetAmount(1);
    unknown = ObserveSupportMageDamageTakenStage(*caster, *target, scene.Info, {100, 200});
    flat->GetEffect(EFFECT_0)->SetAmount(0);
    second->GetEffect(EFFECT_0)->SetAmount(0);
    EXPECT_FALSE(unknown);
    auto* percent = scene.AddAura(*target, SPELL_AURA_MOD_DAMAGE_PERCENT_TAKEN, 0, SPELL_SCHOOL_MASK_FROST);
    ASSERT_TRUE(percent);
    percent->GetEffect(EFFECT_0)->SetAmount(std::numeric_limits<std::int32_t>::max());
    unknown = ObserveSupportMageDamageTakenStage(*caster, *target, scene.Info, {100, 200});
    percent->GetEffect(EFFECT_0)->SetAmount(0);
    EXPECT_FALSE(unknown);
    target->SetPhaseMask(2, false);
    EXPECT_FALSE(ObserveSupportMageDamageTakenStage(*caster, *target, scene.Info, {100, 200}));
    target->SetPhaseMask(1, false);
    EXPECT_TRUE(ObserveSupportMageDamageTakenStage(*caster, *target, scene.Info, {100, 200}));
}

TEST_F(PveReadinessRuntimeTest, MageDamageTakenStageKeepsUnusedDefaultMetadataIndependentAndBoundsTraversal)
{
    auto* caster = CreateTestPlayer(973060);
    auto* target = CreateTestCreature(973061, 1, TEST_FACTION_HOSTILE_TO_ALL);
    MageDamagePercentScene scene(*caster, *target);
    scene.DirectDamageFixture();
    SpellDurationEntry duration{};
    duration.Duration[0] = std::numeric_limits<std::int32_t>::min();
    auto const* oldDuration = scene.Info.DurationEntry;
    scene.Info.DurationEntry = &duration;
    auto unchanged = ObserveSupportMageDamageTakenStage(*caster, *target, scene.Info, {100, 200});
    auto* flat = scene.AddAura(*target, SPELL_AURA_MOD_DAMAGE_TAKEN, 100, SPELL_SCHOOL_MASK_FROST);
    auto unknown = ObserveSupportMageDamageTakenStage(*caster, *target, scene.Info, {100, 200});
    scene.Info.DurationEntry = oldDuration;
    ASSERT_TRUE(flat && unchanged);
    EXPECT_EQ(unchanged->Maximum, 200u);
    EXPECT_FALSE(unknown);
    flat->GetEffect(EFFECT_0)->SetAmount(0);
    for (unsigned index = 0; index < 255; ++index)
        ASSERT_TRUE(scene.AddAura(*target, SPELL_AURA_DUMMY, 0));
    EXPECT_TRUE(ObserveSupportMageDamageTakenStage(*caster, *target, scene.Info, {100, 200}));
    ASSERT_TRUE(scene.AddAura(*target, SPELL_AURA_DUMMY, 0));
    EXPECT_FALSE(ObserveSupportMageDamageTakenStage(*caster, *target, scene.Info, {100, 200}));
    RecordProperty("native_mage_taken_maximum_applied_auras", 256);
}

TEST_F(PveReadinessRuntimeTest, MageDamageTakenStageReadsChargedInputsWithoutConsumingResources)
{
    auto* caster = CreateTestPlayer(973070);
    auto* target = CreateTestCreature(973071, 1, TEST_FACTION_HOSTILE_TO_ALL);
    MageDamagePercentScene scene(*caster, *target);
    scene.DirectDamageFixture();
    auto* charged = scene.AddAura(*target, SPELL_AURA_MOD_DAMAGE_PERCENT_TAKEN, -20, SPELL_SCHOOL_MASK_FROST, 2);
    ASSERT_TRUE(charged);
    auto health = target->GetHealth();
    auto casterHealth = caster->GetHealth();
    auto mana = caster->GetPower(POWER_MANA);
    for (unsigned index = 0; index < 100; ++index)
    {
        auto stage = ObserveSupportMageDamageTakenStage(*caster, *target, scene.Info, {100, 200});
        ASSERT_TRUE(stage);
        EXPECT_EQ(stage->Minimum, target->SpellDamageBonusTaken(caster, &scene.Info, 100, SPELL_DIRECT_DAMAGE));
        EXPECT_EQ(stage->Maximum, target->SpellDamageBonusTaken(caster, &scene.Info, 200, SPELL_DIRECT_DAMAGE));
        EXPECT_EQ(charged->GetCharges(), 2);
        EXPECT_EQ(target->GetHealth(), health);
        EXPECT_EQ(caster->GetHealth(), casterHealth);
        EXPECT_EQ(caster->GetPower(POWER_MANA), mana);
    }
    RecordProperty("native_mage_taken_read_only_charged_observations", 100);
}

TEST_F(PveReadinessRuntimeTest, MageDamageDoneStageEnclosesNativeRollsAndPreservesFloatBeforeUnsignedConversion)
{
    auto* caster = CreateTestPlayer(973000);
    auto* target = CreateTestCreature(973001, 1, TEST_FACTION_HOSTILE_TO_ALL);
    MageDamagePercentScene scene(*caster, *target);
    scene.DirectDamageFixture();
    caster->ApplySpellPowerBonus(1000, true);
    auto observed = ObserveSupportMageDamageDoneStage(*caster, *target, scene.Info, 0);
    ASSERT_TRUE(observed);
    EXPECT_EQ(observed->Minimum, 600u);
    EXPECT_EQ(observed->Maximum, 600u);
    scene.Info.Effects[0].DieSides = 101;
    observed = ObserveSupportMageDamageDoneStage(*caster, *target, scene.Info, 0);
    ASSERT_TRUE(observed);
    unsigned references = 0;
    for (unsigned index = 0; index < 64; ++index)
    {
        auto base = scene.Info.Effects[0].CalcValue(caster);
        ASSERT_GE(base, 0);
        auto native = caster->SpellDamageBonusDone(target, &scene.Info, base, SPELL_DIRECT_DAMAGE, 0);
        EXPECT_GE(native, observed->Minimum);
        EXPECT_LE(native, observed->Maximum);
        ++references;
    }
    caster->ApplySpellPowerBonus(1000, false);
    caster->ApplySpellPowerBonus(2000000000, true);
    scene.Info.Effects[0].BasePoints = 1999999999;
    scene.Info.Effects[0].DieSides = 1;
    observed = ObserveSupportMageDamageDoneStage(*caster, *target, scene.Info, 0);
    ASSERT_TRUE(observed);
    EXPECT_EQ(observed->Minimum, 3000000000u);
    EXPECT_EQ(observed->Maximum, 3000000000u);
    auto native = caster->SpellDamageBonusDone(target, &scene.Info, 2000000000u, SPELL_DIRECT_DAMAGE, 0);
    EXPECT_EQ(native, 3000000000u);
    RecordProperty("native_mage_done_roll_references", references);
    RecordProperty("native_mage_done_large_unsigned_reference", std::to_string(native));
}

TEST_F(PveReadinessRuntimeTest, MageDamageDoneStageMatchesCoefficientOutputModsAndNativeEarlyGuards)
{
    auto* caster = CreateTestPlayer(973010);
    auto* target = CreateTestCreature(973011, 1, TEST_FACTION_HOSTILE_TO_ALL);
    MageDamagePercentScene scene(*caster, *target);
    scene.DirectDamageFixture();
    caster->ApplySpellPowerBonus(1000, true);
    ASSERT_TRUE(scene.AddOutputAura(SPELL_AURA_ADD_FLAT_MODIFIER, SPELLMOD_BONUS_MULTIPLIER, 25));
    ASSERT_TRUE(scene.AddOutputAura(SPELL_AURA_ADD_PCT_MODIFIER, SPELLMOD_DAMAGE, 20));
    ASSERT_TRUE(scene.AddOutputAura(SPELL_AURA_ADD_FLAT_MODIFIER, SPELLMOD_DAMAGE, 50));
    auto check = [&](std::uint32_t expected)
    {
        auto observed = ObserveSupportMageDamageDoneStage(*caster, *target, scene.Info, 0);
        ASSERT_TRUE(observed);
        EXPECT_EQ(observed->Minimum, expected);
        EXPECT_EQ(observed->Maximum, expected);
        EXPECT_EQ(caster->SpellDamageBonusDone(target, &scene.Info, 100, SPELL_DIRECT_DAMAGE, 0), expected);
    };
    check(1070);
    scene.Info.Effects[0].BonusMultiplier = 0;  // A native zero coefficient bypasses even the flat coefficient mod.
    check(170);
    scene.Info.AttributesEx3 |= SPELL_ATTR3_IGNORE_CASTER_MODIFIERS;
    check(100);  // Native early return precedes direct output transforms.
    scene.Info.AttributesEx3 &= ~SPELL_ATTR3_IGNORE_CASTER_MODIFIERS;
    RecordProperty("native_mage_done_modifier_early_guard_references", 3);
}

TEST_F(PveReadinessRuntimeTest, MageDamageDoneStageKeepsNativeCurrentPercentAndZeroBaseContributionOrder)
{
    auto* caster = CreateTestPlayer(973020);
    auto* target = CreateTestCreature(973021, 1, TEST_FACTION_HOSTILE_TO_ALL);
    MageDamagePercentScene scene(*caster, *target);
    scene.DirectDamageFixture();
    caster->ApplySpellPowerBonus(1000, true);
    scene.Info.SpellIconID = 186;
    target->ModifyAuraState(AURA_STATE_FROZEN, true);
    auto observed = ObserveSupportMageDamageDoneStage(*caster, *target, scene.Info, 0);
    ASSERT_TRUE(observed);
    EXPECT_EQ(observed->Minimum, 1800u);
    EXPECT_EQ(caster->SpellDamageBonusDone(target, &scene.Info, 100, SPELL_DIRECT_DAMAGE, 0), 1800u);
    target->ModifyAuraState(AURA_STATE_FROZEN, false);
    scene.Info.Effects[0].BasePoints = -1;  // Native die1 yields base0; magic Done still adds the SP contribution.
    observed = ObserveSupportMageDamageDoneStage(*caster, *target, scene.Info, 0);
    ASSERT_TRUE(observed);
    EXPECT_EQ(observed->Minimum, 500u);
    EXPECT_EQ(caster->SpellDamageBonusDone(target, &scene.Info, 0, SPELL_DIRECT_DAMAGE, 0), 500u);
    auto* percent = scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_PERCENT_DONE, -200, SPELL_SCHOOL_MASK_FROST);
    ASSERT_TRUE(percent);
    observed = ObserveSupportMageDamageDoneStage(*caster, *target, scene.Info, 0);
    ASSERT_TRUE(observed);
    EXPECT_EQ(observed->Minimum, 0u);
    EXPECT_EQ(observed->Maximum, 0u);
    EXPECT_EQ(caster->SpellDamageBonusDone(target, &scene.Info, 0, SPELL_DIRECT_DAMAGE, 0), 0u);
    RecordProperty("native_mage_done_percent_zero_base_references", 3);
}

TEST_F(PveReadinessRuntimeTest, MageDamageDoneStageIncludesNativeAffectedAdvertisedClassScriptBenefit)
{
    auto* caster = CreateTestPlayer(973030);
    auto* target = CreateTestCreature(973031, 1, TEST_FACTION_HOSTILE_TO_ALL);
    MageDamagePercentScene scene(*caster, *target);
    scene.DirectDamageFixture();
    caster->ApplySpellPowerBonus(1000, true);
    auto* script = scene.AddAura(*caster, SPELL_AURA_OVERRIDE_CLASS_SCRIPTS, 100, 4418);
    ASSERT_TRUE(script);
    auto* info = const_cast<SpellInfo*>(script->GetSpellInfo());
    info->SpellFamilyName = SPELLFAMILY_MAGE;
    info->Effects[0].SpellClassMask = scene.Info.SpellFamilyFlags;
    ASSERT_TRUE(script->GetEffect(EFFECT_0)->IsAffectedOnSpell(&scene.Info));
    auto observed = ObserveSupportMageDamageDoneStage(*caster, *target, scene.Info, 0);
    ASSERT_TRUE(observed);
    EXPECT_EQ(observed->Minimum, 650u);
    EXPECT_EQ(caster->SpellDamageBonusDone(target, &scene.Info, 100, SPELL_DIRECT_DAMAGE, 0), 650u);
    info->Effects[0].SpellClassMask = flag96(0x40, 0, 0);
    observed = ObserveSupportMageDamageDoneStage(*caster, *target, scene.Info, 0);
    ASSERT_TRUE(observed);
    EXPECT_EQ(observed->Minimum, 600u);
    EXPECT_EQ(caster->SpellDamageBonusDone(target, &scene.Info, 100, SPELL_DIRECT_DAMAGE, 0), 600u);
    RecordProperty("native_mage_done_advertised_script_references", 2);
}

TEST_F(PveReadinessRuntimeTest, MageDamageDoneStageRejectsUnsafeConversionsButKeepsIgnoredNativeInputsIndependent)
{
    auto* caster = CreateTestPlayer(973040);
    auto* target = CreateTestCreature(973041, 1, TEST_FACTION_HOSTILE_TO_ALL);
    MageDamagePercentScene scene(*caster, *target);
    scene.DirectDamageFixture();
    caster->ApplySpellPowerBonus(1000, true);
    EXPECT_FALSE(ObserveSupportMageDamageDoneStage(*caster, *target, scene.Info, 3));
    EXPECT_FALSE(ObserveSupportMageDamageDoneStage(*caster, *target, scene.Info, 1));
    scene.Info.Effects[0].BonusMultiplier = std::numeric_limits<float>::quiet_NaN();
    auto unknown = ObserveSupportMageDamageDoneStage(*caster, *target, scene.Info, 0);
    scene.Info.Effects[0].BonusMultiplier = 0.5f;
    EXPECT_FALSE(unknown);
    caster->ApplySpellPowerBonus(1000, false);
    caster->ApplySpellPowerBonus(2000000000, true);
    scene.Info.Effects[0].BonusMultiplier = 2.0f;
    unknown = ObserveSupportMageDamageDoneStage(*caster, *target, scene.Info, 0);
    scene.Info.Effects[0].BonusMultiplier = 0.5f;
    EXPECT_FALSE(unknown);
    caster->ApplySpellPowerBonus(2000000000, false);
    caster->ApplySpellPowerBonus(1000, true);
    auto* percent = scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_PERCENT_DONE, 0, SPELL_SCHOOL_MASK_FROST);
    ASSERT_TRUE(percent);
    percent->GetEffect(EFFECT_0)->SetAmount(std::numeric_limits<std::int32_t>::max());
    unknown = ObserveSupportMageDamageDoneStage(*caster, *target, scene.Info, 0);
    percent->GetEffect(EFFECT_0)->SetAmount(0);
    EXPECT_FALSE(unknown);
    scene.Info.AttributesEx3 |= SPELL_ATTR3_IGNORE_CASTER_MODIFIERS;
    caster->SetInt32Value(UNIT_FIELD_ATTACK_POWER, std::numeric_limits<std::int32_t>::max());
    caster->SetInt16Value(UNIT_FIELD_ATTACK_POWER_MODS, 0, 1);
    auto ignored = ObserveSupportMageDamageDoneStage(*caster, *target, scene.Info, 0);
    caster->SetInt32Value(UNIT_FIELD_ATTACK_POWER, 0);
    caster->SetInt16Value(UNIT_FIELD_ATTACK_POWER_MODS, 0, 0);
    scene.Info.AttributesEx3 &= ~SPELL_ATTR3_IGNORE_CASTER_MODIFIERS;
    ASSERT_TRUE(ignored);
    EXPECT_EQ(ignored->Minimum, 100u);
    target->SetPhaseMask(2, false);
    EXPECT_FALSE(ObserveSupportMageDamageDoneStage(*caster, *target, scene.Info, 0));
    target->SetPhaseMask(1, false);
}

TEST_F(PveReadinessRuntimeTest, MageDamageDoneStageLeavesChargedOutputUnknownWithoutConsumingItOrResources)
{
    auto* caster = CreateTestPlayer(973050);
    auto* target = CreateTestCreature(973051, 1, TEST_FACTION_HOSTILE_TO_ALL);
    MageDamagePercentScene scene(*caster, *target);
    scene.DirectDamageFixture();
    caster->ApplySpellPowerBonus(1000, true);
    auto* charged = scene.AddOutputAura(SPELL_AURA_ADD_PCT_MODIFIER, SPELLMOD_DAMAGE, 10, 2);
    ASSERT_TRUE(charged);
    ASSERT_EQ(charged->GetCharges(), 2);
    auto mana = caster->GetPower(POWER_MANA);
    auto health = target->GetHealth();
    for (unsigned index = 0; index < 100; ++index)
    {
        EXPECT_FALSE(ObserveSupportMageDamageDoneStage(*caster, *target, scene.Info, 0));
        EXPECT_TRUE(scene.Observe());
        EXPECT_EQ(ObserveSupportNativeDamagePower(*caster, scene.Info), 1000);
        EXPECT_EQ(charged->GetCharges(), 2);
        EXPECT_EQ(caster->GetPower(POWER_MANA), mana);
        EXPECT_EQ(target->GetHealth(), health);
    }
    RecordProperty("native_mage_done_unknown_charged_read_only_observations", 100);
}

TEST_F(PveReadinessRuntimeTest, NativeDamagePowerUsesNativeBaseSchoolAndItemFiltersWithoutDoubleCountingSchools)
{
    auto* caster = CreateTestPlayer(972000);
    auto* target = CreateTestCreature(972001, 1, TEST_FACTION_HOSTILE_TO_ALL);
    MageDamagePercentScene scene(*caster, *target);
    caster->ApplySpellPowerBonus(900, true);
    caster->ApplySpellDamageBonus(100, true);
    caster->ApplySpellHealingBonus(700, true);  // Damage excludes the separate base-healing contribution.
    ASSERT_TRUE(scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_DONE, 100, SPELL_SCHOOL_MASK_FROST));
    ASSERT_TRUE(scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_DONE, 50, SPELL_SCHOOL_MASK_FIRE));
    ASSERT_TRUE(scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_DONE, 999, 0));  // No universal zero-mask damage bonus.
    auto* item = scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_DONE, 40, SPELL_SCHOOL_MASK_FROST);
    ASSERT_TRUE(item);
    auto* itemInfo = const_cast<SpellInfo*>(item->GetSpellInfo());
    itemInfo->EquippedItemClass = ITEM_CLASS_WEAPON;
    auto check = [&](std::uint32_t school, std::int32_t expected)
    {
        scene.Info.SchoolMask = school;
        auto observed = ObserveSupportNativeDamagePower(*caster, scene.Info);
        ASSERT_TRUE(observed);
        EXPECT_EQ(*observed, expected);
        EXPECT_EQ(*observed, caster->SpellBaseDamageBonusDone(scene.Info.GetSchoolMask()));
    };
    check(SPELL_SCHOOL_MASK_FROST, 1100);
    check(SPELL_SCHOOL_MASK_FIRE, 1050);
    check(SPELL_SCHOOL_MASK_FROST | SPELL_SCHOOL_MASK_FIRE, 1150);
    itemInfo->EquippedItemClass = -1;
    itemInfo->EquippedItemInventoryTypeMask = 1;
    check(SPELL_SCHOOL_MASK_FROST, 1100);
    itemInfo->EquippedItemInventoryTypeMask = 0;
    ASSERT_TRUE(
        scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_DONE, 30, SPELL_SCHOOL_MASK_FROST | SPELL_SCHOOL_MASK_FIRE));
    check(SPELL_SCHOOL_MASK_FROST, 1170);
    check(SPELL_SCHOOL_MASK_FIRE, 1080);
    check(SPELL_SCHOOL_MASK_FROST | SPELL_SCHOOL_MASK_FIRE, 1220);
    RecordProperty("native_damage_power_school_item_references", 7);
}

TEST_F(PveReadinessRuntimeTest, NativeDamagePowerUsesDamageStatMiscValueBAndPreservesSignedNativeResults)
{
    auto* caster = CreateTestPlayer(972010);
    auto* target = CreateTestCreature(972011, 1, TEST_FACTION_HOSTILE_TO_ALL);
    MageDamagePercentScene scene(*caster, *target);
    caster->ApplySpellPowerBonus(100, true);
    caster->SetStat(STAT_INTELLECT, 1000);
    auto* stat = scene.AddAura(*caster, SPELL_AURA_MOD_SPELL_DAMAGE_OF_STAT_PERCENT, 30, SPELL_SCHOOL_MASK_FROST);
    ASSERT_TRUE(stat);
    auto* info = const_cast<SpellInfo*>(stat->GetSpellInfo());
    info->Effects[0].MiscValueB = STAT_INTELLECT;
    auto observed = ObserveSupportNativeDamagePower(*caster, scene.Info);
    ASSERT_TRUE(observed);
    EXPECT_EQ(*observed, 400);
    EXPECT_EQ(*observed, caster->SpellBaseDamageBonusDone(scene.Info.GetSchoolMask()));
    auto* other = scene.AddAura(*caster, SPELL_AURA_MOD_SPELL_DAMAGE_OF_STAT_PERCENT, 900, SPELL_SCHOOL_MASK_FIRE);
    ASSERT_TRUE(other);
    auto* otherInfo = const_cast<SpellInfo*>(other->GetSpellInfo());
    otherInfo->Effects[0].MiscValueB = MAX_STATS;  // Unmatched school is not indexed by the native getter.
    observed = ObserveSupportNativeDamagePower(*caster, scene.Info);
    ASSERT_TRUE(observed);
    EXPECT_EQ(*observed, caster->SpellBaseDamageBonusDone(scene.Info.GetSchoolMask()));
    otherInfo->Effects[0].MiscValueB = 0;
    info->Effects[0].MiscValueB = MAX_STATS;
    auto unknown = ObserveSupportNativeDamagePower(*caster, scene.Info);
    info->Effects[0].MiscValueB = STAT_INTELLECT;
    EXPECT_FALSE(unknown);
    stat->GetEffect(EFFECT_0)->SetAmount(-30);
    observed = ObserveSupportNativeDamagePower(*caster, scene.Info);
    ASSERT_TRUE(observed);
    EXPECT_EQ(*observed, -200);
    EXPECT_EQ(*observed, caster->SpellBaseDamageBonusDone(scene.Info.GetSchoolMask()));
    RecordProperty("native_damage_power_stat_and_signed_references", 3);
}

TEST_F(PveReadinessRuntimeTest, NativeDamagePowerChecksNativeAttackPowerPrefixesBeforeEvenZeroPercentConversion)
{
    auto* caster = CreateTestPlayer(972020);
    auto* target = CreateTestCreature(972021, 1, TEST_FACTION_HOSTILE_TO_ALL);
    MageDamagePercentScene scene(*caster, *target);
    caster->ApplySpellPowerBonus(100, true);
    caster->SetInt32Value(UNIT_FIELD_ATTACK_POWER, 1400);
    caster->SetInt16Value(UNIT_FIELD_ATTACK_POWER_MODS, 0, 0);
    caster->SetInt16Value(UNIT_FIELD_ATTACK_POWER_MODS, 1, 0);
    ASSERT_TRUE(scene.AddAura(*caster, SPELL_AURA_MOD_SPELL_DAMAGE_OF_ATTACK_POWER, 20, SPELL_SCHOOL_MASK_FROST));
    auto observed = ObserveSupportNativeDamagePower(*caster, scene.Info);
    ASSERT_TRUE(observed);
    EXPECT_EQ(*observed, 380);
    EXPECT_EQ(*observed, caster->SpellBaseDamageBonusDone(scene.Info.GetSchoolMask()));
    for (bool positive : {false, true})
    {
        scene.Info.SchoolMask = SPELL_SCHOOL_MASK_FIRE;  // No matched AP-percent effect; AP getter still runs natively.
        caster->SetInt32Value(UNIT_FIELD_ATTACK_POWER, positive ? std::numeric_limits<std::int32_t>::max()
                                                                : std::numeric_limits<std::int32_t>::min());
        caster->SetInt16Value(UNIT_FIELD_ATTACK_POWER_MODS, 0, positive ? 1 : -1);
        caster->SetInt16Value(UNIT_FIELD_ATTACK_POWER_MODS, 1, positive ? -1 : 1);
        auto unknown = ObserveSupportNativeDamagePower(*caster, scene.Info);
        caster->SetInt32Value(UNIT_FIELD_ATTACK_POWER, 1400);
        caster->SetInt16Value(UNIT_FIELD_ATTACK_POWER_MODS, 0, 0);
        caster->SetInt16Value(UNIT_FIELD_ATTACK_POWER_MODS, 1, 0);
        scene.Info.SchoolMask = SPELL_SCHOOL_MASK_FROST;
        EXPECT_FALSE(unknown);
    }
    caster->SetFloatValue(UNIT_FIELD_ATTACK_POWER_MULTIPLIER, std::numeric_limits<float>::quiet_NaN());
    auto unknown = ObserveSupportNativeDamagePower(*caster, scene.Info);
    caster->SetFloatValue(UNIT_FIELD_ATTACK_POWER_MULTIPLIER, 0);
    EXPECT_FALSE(unknown);
    caster->SetInt16Value(UNIT_FIELD_ATTACK_POWER_MODS, 0, -10);
    caster->SetInt16Value(UNIT_FIELD_ATTACK_POWER_MODS, 1, 30);
    caster->SetFloatValue(UNIT_FIELD_ATTACK_POWER_MULTIPLIER, 0.5f);
    observed = ObserveSupportNativeDamagePower(*caster, scene.Info);
    ASSERT_TRUE(observed);
    EXPECT_EQ(*observed, 526);
    EXPECT_EQ(*observed, caster->SpellBaseDamageBonusDone(scene.Info.GetSchoolMask()));
    RecordProperty("native_damage_power_attack_references", 2);
    RecordProperty("native_damage_power_unsafe_native_attack_contexts", 3);
}

TEST_F(PveReadinessRuntimeTest, NativeDamagePowerRepeatedNativeReadsPreserveChargesHealthAndMana)
{
    auto* caster = CreateTestPlayer(972030);
    auto* target = CreateTestCreature(972031, 1, TEST_FACTION_HOSTILE_TO_ALL);
    MageDamagePercentScene scene(*caster, *target);
    caster->ApplySpellPowerBonus(300, true);
    caster->ApplySpellDamageBonus(50, true);
    caster->ApplySpellHealingBonus(700, true);
    caster->SetStat(STAT_INTELLECT, 100);
    caster->SetInt32Value(UNIT_FIELD_ATTACK_POWER, 1400);
    auto* charged = scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_DONE, 123, SPELL_SCHOOL_MASK_FROST, 2);
    auto* stat = scene.AddAura(*caster, SPELL_AURA_MOD_SPELL_DAMAGE_OF_STAT_PERCENT, 20, SPELL_SCHOOL_MASK_FROST);
    ASSERT_TRUE(charged && stat);
    const_cast<SpellInfo*>(stat->GetSpellInfo())->Effects[0].MiscValueB = STAT_INTELLECT;
    ASSERT_TRUE(scene.AddAura(*caster, SPELL_AURA_MOD_SPELL_DAMAGE_OF_ATTACK_POWER, 10, SPELL_SCHOOL_MASK_FROST));
    auto health = caster->GetHealth();
    auto mana = caster->GetPower(POWER_MANA);
    for (unsigned index = 0; index < 100; ++index)
    {
        auto observed = ObserveSupportNativeDamagePower(*caster, scene.Info);
        ASSERT_TRUE(observed);
        EXPECT_EQ(*observed, 633);
        EXPECT_EQ(*observed, caster->SpellBaseDamageBonusDone(scene.Info.GetSchoolMask()));
        EXPECT_EQ(charged->GetCharges(), 2);
        EXPECT_EQ(caster->GetHealth(), health);
        EXPECT_EQ(caster->GetPower(POWER_MANA), mana);
    }
    RecordProperty("native_damage_power_read_only_observations", 100);
}

TEST_F(PveReadinessRuntimeTest, NativeDamagePowerRejectsUnsafeSignedBudgetsAndBoundsNativeTraversal)
{
    auto* caster = CreateTestPlayer(972040);
    auto* target = CreateTestCreature(972041, 1, TEST_FACTION_HOSTILE_TO_ALL);
    MageDamagePercentScene scene(*caster, *target);
    auto* first = scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_DONE, 0, SPELL_SCHOOL_MASK_FROST);
    auto* second = scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_DONE, 0, SPELL_SCHOOL_MASK_FROST);
    ASSERT_TRUE(first && second);
    first->GetEffect(EFFECT_0)->SetAmount(std::numeric_limits<std::int32_t>::max());
    second->GetEffect(EFFECT_0)->SetAmount(1);
    auto unknown = ObserveSupportNativeDamagePower(*caster, scene.Info);
    first->GetEffect(EFFECT_0)->SetAmount(0);
    second->GetEffect(EFFECT_0)->SetAmount(0);
    EXPECT_FALSE(unknown);
    first->GetEffect(EFFECT_0)->SetAmount(std::numeric_limits<std::int32_t>::min());
    unknown = ObserveSupportNativeDamagePower(*caster, scene.Info);
    first->GetEffect(EFFECT_0)->SetAmount(0);
    EXPECT_FALSE(unknown);
    for (unsigned index = 2; index < 256; ++index)
        ASSERT_TRUE(scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_DONE, 0, SPELL_SCHOOL_MASK_FROST));
    EXPECT_TRUE(ObserveSupportNativeDamagePower(*caster, scene.Info));
    ASSERT_TRUE(scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_DONE, 0, SPELL_SCHOOL_MASK_FROST));
    EXPECT_FALSE(ObserveSupportNativeDamagePower(*caster, scene.Info));
}

TEST_F(PveReadinessRuntimeTest, MageDamagePercentFollowsNativeFrozenGlyphAndTargetLevelConditions)
{
    auto* caster = CreateTestPlayer(971000);
    auto* target = CreateTestCreature(971001, 1, TEST_FACTION_HOSTILE_TO_ALL);
    MageDamagePercentScene scene(*caster, *target);
    scene.Info.SpellIconID = 186;  // Native Ice Lance condition.
    auto check = [&](float expected)
    {
        auto observed = scene.Observe();
        ASSERT_TRUE(observed);
        EXPECT_FLOAT_EQ(*observed, expected);
        EXPECT_FLOAT_EQ(*observed, scene.Native());
    };
    check(1.0f);
    target->ModifyAuraState(AURA_STATE_FROZEN, true);
    check(3.0f);
    ASSERT_FALSE(sSpellMgr->GetSpellInfo(56377));
    scene.Auras.Next = 56377;
    ASSERT_TRUE(scene.AddAura(*caster, SPELL_AURA_DUMMY, 0));
    target->SetLevel(81);
    check(4.0f);
    target->SetLevel(80);
    check(3.0f);
    target->ModifyAuraState(AURA_STATE_FROZEN, false);
    check(1.0f);
    RecordProperty("native_mage_frozen_glyph_level_references", 5);
}

TEST_F(PveReadinessRuntimeTest, MageDamagePercentUsesCurrentSlowMechanicsAndNativeTormentTheWeak)
{
    auto* caster = CreateTestPlayer(971010);
    auto* target = CreateTestCreature(971011, 1, TEST_FACTION_HOSTILE_TO_ALL);
    MageDamagePercentScene scene(*caster, *target);
    auto* torment = scene.AddAura(*caster, SPELL_AURA_DUMMY, 12);
    ASSERT_TRUE(torment);
    auto* tormentInfo = const_cast<SpellInfo*>(torment->GetSpellInfo());
    tormentInfo->SpellFamilyName = SPELLFAMILY_GENERIC;
    tormentInfo->SpellIconID = 3263;
    ASSERT_TRUE(scene.Observe());
    EXPECT_FLOAT_EQ(*scene.Observe(), 1.0f);
    auto* slow = scene.AddAura(*target, SPELL_AURA_DUMMY, 0);
    ASSERT_TRUE(slow);
    auto* slowInfo = const_cast<SpellInfo*>(slow->GetSpellInfo());
    unsigned references = 0;
    for (auto mechanic : {MECHANIC_SNARE, MECHANIC_SLOW_ATTACK})
    {
        slowInfo->Mechanic = mechanic;
        auto observed = scene.Observe();
        auto native = scene.Native();
        slowInfo->Mechanic = 0;
        ASSERT_TRUE(observed);
        EXPECT_FLOAT_EQ(*observed, 1.12f);
        EXPECT_FLOAT_EQ(*observed, native);
        ++references;
        slowInfo->Effects[0].Mechanic = mechanic;
        observed = scene.Observe();
        native = scene.Native();
        slowInfo->Effects[0].Mechanic = MECHANIC_NONE;
        ASSERT_TRUE(observed);
        EXPECT_FLOAT_EQ(*observed, 1.12f);
        EXPECT_FLOAT_EQ(*observed, native);
        ++references;
    }
    RecordProperty("native_mage_slow_mechanic_references", references);
}

TEST_F(PveReadinessRuntimeTest, MageDamagePercentKeepsMoltenFuryBeforeTheNativeAffectedSpellCheck)
{
    auto* caster = CreateTestPlayer(971020);
    auto* target = CreateTestCreature(971021, 1, TEST_FACTION_HOSTILE_TO_ALL);
    MageDamagePercentScene scene(*caster, *target);
    auto* molten = scene.AddAura(*caster, SPELL_AURA_OVERRIDE_CLASS_SCRIPTS, 20, 4919);
    ASSERT_TRUE(molten);
    auto* info = const_cast<SpellInfo*>(molten->GetSpellInfo());
    info->SpellFamilyName = SPELLFAMILY_MAGE;
    info->Effects[0].SpellClassMask = flag96(0x40, 0, 0);  // Deliberately does not match the damage spell.
    ASSERT_FALSE(molten->GetEffect(EFFECT_0)->IsAffectedOnSpell(&scene.Info));
    target->ModifyAuraState(AURA_STATE_HEALTHLESS_35_PERCENT, true);
    auto observed = scene.Observe();
    ASSERT_TRUE(observed);
    EXPECT_FLOAT_EQ(*observed, 1.2f);
    EXPECT_FLOAT_EQ(*observed, scene.Native());
    target->ModifyAuraState(AURA_STATE_HEALTHLESS_35_PERCENT, false);
    observed = scene.Observe();
    ASSERT_TRUE(observed);
    EXPECT_FLOAT_EQ(*observed, 1.0f);
    scene.Info.AttributesEx3 |= SPELL_ATTR3_IGNORE_CASTER_MODIFIERS;
    target->ModifyAuraState(AURA_STATE_HEALTHLESS_35_PERCENT, true);
    observed = scene.Observe();
    scene.Info.AttributesEx3 &= ~SPELL_ATTR3_IGNORE_CASTER_MODIFIERS;
    ASSERT_TRUE(observed);
    EXPECT_FLOAT_EQ(*observed, 1.0f);
    RecordProperty("native_mage_molten_fury_attribute_references", 3);
}

TEST_F(PveReadinessRuntimeTest, MageDamagePercentRepeatedCurrentReadsPreserveChargesHealthAndMana)
{
    auto* caster = CreateTestPlayer(971030);
    auto* target = CreateTestCreature(971031, 1, TEST_FACTION_HOSTILE_TO_ALL);
    MageDamagePercentScene scene(*caster, *target);
    scene.Info.SpellIconID = 186;
    auto* frozen = scene.AddAura(*caster, SPELL_AURA_ABILITY_IGNORE_AURASTATE, 0, 0, 2);
    ASSERT_TRUE(frozen);
    auto* info = const_cast<SpellInfo*>(frozen->GetSpellInfo());
    info->SpellFamilyName = SPELLFAMILY_MAGE;
    info->Effects[0].SpellClassMask = scene.Info.SpellFamilyFlags;
    ASSERT_EQ(frozen->GetCharges(), 2);
    ASSERT_FALSE(target->HasAuraState(AURA_STATE_FROZEN));
    auto health = target->GetHealth();
    auto mana = caster->GetPower(POWER_MANA);
    for (unsigned index = 0; index < 100; ++index)
    {
        auto observed = scene.Observe();
        ASSERT_TRUE(observed);
        EXPECT_FLOAT_EQ(*observed, 3.0f);
        EXPECT_EQ(frozen->GetCharges(), 2);
        EXPECT_EQ(target->GetHealth(), health);
        EXPECT_EQ(caster->GetPower(POWER_MANA), mana);
    }
    RecordProperty("native_mage_read_only_charged_observations", 100);
}

TEST_F(PveReadinessRuntimeTest, MageDamagePercentKeepsMalformedAndUnsafeForeignClassScriptInputsUnknown)
{
    auto* caster = CreateTestPlayer(971040);
    auto* target = CreateTestCreature(971041, 1, TEST_FACTION_HOSTILE_TO_ALL);
    MageDamagePercentScene scene(*caster, *target);
    auto* override = scene.AddAura(*caster, SPELL_AURA_OVERRIDE_CLASS_SCRIPTS, 0, 4992);
    ASSERT_TRUE(override);
    auto* info = const_cast<SpellInfo*>(override->GetSpellInfo());
    info->SpellFamilyName = SPELLFAMILY_MAGE;
    info->Effects[0].SpellClassMask = scene.Info.SpellFamilyFlags;
    ASSERT_TRUE(override->GetEffect(EFFECT_0)->IsAffectedOnSpell(&scene.Info));
    EXPECT_FALSE(scene.Observe());
    info->Effects[0].MiscValue = 6427;
    EXPECT_FALSE(scene.Observe());
    info->Effects[0].MiscValue = 4919;
    auto* amount = override->GetEffect(EFFECT_0);
    auto original = amount->GetAmount();
    amount->SetAmount(std::numeric_limits<std::int32_t>::min());
    auto unknown = scene.Observe();
    amount->SetAmount(original);
    EXPECT_FALSE(unknown);
    auto* malformed = scene.AddAura(*target, SPELL_AURA_DUMMY, 0);
    ASSERT_TRUE(malformed);
    auto* metadata = const_cast<SpellInfo*>(malformed->GetSpellInfo());
    metadata->Mechanic = 64;
    unknown = scene.Observe();
    metadata->Mechanic = 0;
    EXPECT_FALSE(unknown);
    metadata->Effects[0].Mechanic = static_cast<Mechanics>(64);
    unknown = scene.Observe();
    metadata->Effects[0].Mechanic = MECHANIC_NONE;
    EXPECT_FALSE(unknown);
    EXPECT_TRUE(scene.Observe());
}

TEST_F(PveReadinessRuntimeTest, MageDamagePercentRejectsWrongKnowledgeFamilyEffectAndCurrentActorContext)
{
    auto* caster = CreateTestPlayer(971050);
    auto* target = CreateTestCreature(971051, 1, TEST_FACTION_HOSTILE_TO_ALL);
    MageDamagePercentScene scene(*caster, *target);
    ASSERT_TRUE(scene.Observe());
    caster->SetPhaseMask(2, false);
    EXPECT_FALSE(scene.Observe());
    caster->SetPhaseMask(1, false);
    caster->SetCharmerGUID(ObjectGuid::Create<HighGuid::Player>(971052));
    EXPECT_FALSE(scene.Observe());
    caster->SetCharmerGUID(ObjectGuid::Empty);
    scene.Info.SpellFamilyName = SPELLFAMILY_WARLOCK;
    EXPECT_FALSE(scene.Observe());
    scene.Info.SpellFamilyName = SPELLFAMILY_MAGE;
    scene.Info.Effects[0].Effect = SPELL_EFFECT_HEAL;
    EXPECT_FALSE(scene.Observe());
    scene.Info.Effects[0].Effect = SPELL_EFFECT_SCHOOL_DAMAGE;
    scene.Info.SchoolMask = 128;
    EXPECT_FALSE(scene.Observe());
    scene.Info.SchoolMask = SPELL_SCHOOL_MASK_FROST;
    caster->removeSpell(scene.Info.Id, SPEC_MASK_ALL, false, false);
    EXPECT_FALSE(scene.Observe());
    EXPECT_TRUE(caster->addSpell(scene.Info.Id, SPEC_MASK_ALL, true));
    EXPECT_TRUE(scene.Observe());
}

TEST_F(PveReadinessRuntimeTest, MageDamagePercentBoundsAppliedAuraTraversal)
{
    auto* caster = CreateTestPlayer(971060);
    auto* target = CreateTestCreature(971061, 1, TEST_FACTION_HOSTILE_TO_ALL);
    MageDamagePercentScene scene(*caster, *target);
    for (unsigned index = 0; index < 256; ++index)
        ASSERT_TRUE(scene.AddAura(*target, SPELL_AURA_DUMMY, 0));
    EXPECT_TRUE(scene.Observe());
    ASSERT_TRUE(scene.AddAura(*target, SPELL_AURA_DUMMY, 0));
    EXPECT_FALSE(scene.Observe());
}

TEST_F(PveReadinessRuntimeTest, NpcCombatMeleeTakenEnclosesNativeZeroAndNegativeModifierIntervals)
{
    auto* caster = CreateTestCreature(965000, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(965001);
    NpcMeleeDoneScene scene(*caster, *recipient);
    auto* flat = scene.AddAura(*recipient, SPELL_AURA_MOD_MELEE_DAMAGE_TAKEN, 0);
    auto* percent = scene.AddAura(*recipient, SPELL_AURA_MOD_MELEE_DAMAGE_TAKEN_PCT, 0);
    ASSERT_TRUE(flat && percent);
    auto input = PreviewPveNpcMeleeDoneStage({0, 10}, 0, 1.0f);
    ASSERT_TRUE(input);
    unsigned references = 0;
    for (int fixed : {-20, 0, 20})
        for (int pct : {-300, -200, -100, -50, 25, 100})
        {
            flat->GetEffect(EFFECT_0)->SetAmount(fixed);
            percent->GetEffect(EFFECT_0)->SetAmount(pct);
            auto stage = PreviewPveNpcMeleeTakenStage(
                *input, fixed, recipient->GetTotalAuraMultiplier(SPELL_AURA_MOD_MELEE_DAMAGE_TAKEN_PCT));
            ASSERT_TRUE(stage);
            EXPECT_TRUE(stage->IsConsistent());
            for (std::uint32_t amount = 0; amount <= 10; ++amount)
            {
                auto native = recipient->MeleeDamageBonusTaken(caster, amount, BASE_ATTACK, scene.Spell.Info);
                EXPECT_GE(native, stage->Minimum);
                EXPECT_LE(native, stage->Maximum);
                ++references;
            }
            if (fixed == -20 && pct == -300)
            {
                EXPECT_EQ(stage->Minimum, 0u);
                EXPECT_EQ(stage->Maximum, 38u);
            }
        }
    EXPECT_EQ(references, 198u);
    RecordProperty("native_npc_melee_taken_zero_negative_reference_samples", references);
}

TEST_F(PveReadinessRuntimeTest, NpcCombatMeleeTakenUsesNativeFlatSchoolMechanicAndMeleeOrder)
{
    auto* caster = CreateTestCreature(965002, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(965003);
    NpcMeleeDoneScene scene(*caster, *recipient);
    scene.Spell.Info->Mechanic = MECHANIC_STUN;
    ASSERT_TRUE(scene.AddAura(*recipient, SPELL_AURA_MOD_DAMAGE_TAKEN, 10, SPELL_SCHOOL_MASK_NORMAL));
    ASSERT_TRUE(scene.AddAura(*recipient, SPELL_AURA_MOD_MELEE_DAMAGE_TAKEN, 5));
    ASSERT_TRUE(scene.AddAura(*recipient, SPELL_AURA_MOD_DAMAGE_PERCENT_TAKEN, -20, SPELL_SCHOOL_MASK_NORMAL));
    ASSERT_TRUE(scene.AddAura(*recipient, SPELL_AURA_MOD_MECHANIC_DAMAGE_TAKEN_PERCENT, 25, MECHANIC_STUN));
    ASSERT_TRUE(scene.AddAura(*recipient, SPELL_AURA_MOD_MELEE_DAMAGE_TAKEN_PCT, -50));
    auto input = ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, scene.Weapon());
    ASSERT_TRUE(input);
    auto stage = ObservePveNpcMeleeTakenStage(*caster, *recipient, *scene.Spell.Info, *input);
    ASSERT_TRUE(stage);
    EXPECT_EQ(stage->FlatBenefit, 15);
    EXPECT_FLOAT_EQ(stage->Multiplier, 0.5f);
    EXPECT_EQ(stage->Minimum, 12u);
    EXPECT_EQ(stage->Maximum, 27u);
    unsigned references = 0;
    for (auto amount = input->Minimum; amount <= input->Maximum; ++amount)
    {
        auto native = recipient->MeleeDamageBonusTaken(caster, amount, BASE_ATTACK, scene.Spell.Info);
        EXPECT_GE(native, stage->Minimum);
        EXPECT_LE(native, stage->Maximum);
        ++references;
    }
    EXPECT_EQ(references, 31u);
    RecordProperty("native_npc_melee_taken_modifier_reference_samples", references);
}

TEST_F(PveReadinessRuntimeTest, NpcCombatMeleeTakenPreservesFloatBeforeAdditionAndRejectsUnsafeConversions)
{
    auto input = PreviewPveNpcMeleeDoneStage({16777216, 16777216}, 0, 1.0f);
    ASSERT_TRUE(input);
    auto stage = PreviewPveNpcMeleeTakenStage(*input, 1, 1.0f);
    ASSERT_TRUE(stage);
    EXPECT_EQ(stage->Minimum, 16777216u);
    auto invalid = *input;
    ++invalid.Maximum;
    EXPECT_FALSE(PreviewPveNpcMeleeTakenStage(invalid, 0, 1.0f));
    for (float value : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
                        std::numeric_limits<float>::max()})
        EXPECT_FALSE(PreviewPveNpcMeleeTakenStage(*input, 0, value));
    EXPECT_FALSE(PreviewPveNpcMeleeTakenStage(*input, std::numeric_limits<std::int32_t>::max(), 1.0f));
    auto zero = PreviewPveNpcMeleeDoneStage({0, 0}, 0, 1.0f);
    ASSERT_TRUE(zero);
    auto unchanged = PreviewPveNpcMeleeTakenStage(*zero, 100, -2.0f);
    ASSERT_TRUE(unchanged);
    EXPECT_EQ(unchanged->Maximum, 0u);
}

TEST_F(PveReadinessRuntimeTest, NpcCombatMeleeTakenFiltersCasterSpellAndSchoolBeforeApplyingBonuses)
{
    auto* caster = CreateTestCreature(965004, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(965005);
    NpcMeleeDoneScene scene(*caster, *recipient);
    auto* aura = scene.AddAura(*recipient, SPELL_AURA_MOD_DAMAGE_FROM_CASTER, -50, 0, 0, caster);
    ASSERT_TRUE(aura);
    auto* auraInfo = const_cast<SpellInfo*>(aura->GetSpellInfo());
    scene.Spell.Info->SpellFamilyName = SPELLFAMILY_WARRIOR;
    scene.Spell.Info->SpellFamilyFlags[0] = 1;
    auraInfo->SpellFamilyName = SPELLFAMILY_WARRIOR;
    auraInfo->Effects[0].SpellClassMask[0] = 1;
    auto input = ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, scene.Weapon());
    ASSERT_TRUE(input);
    auto stage = ObservePveNpcMeleeTakenStage(*caster, *recipient, *scene.Spell.Info, *input);
    ASSERT_TRUE(stage);
    EXPECT_FLOAT_EQ(stage->Multiplier, 0.5f);
    EXPECT_EQ(recipient->MeleeDamageBonusTaken(caster, 20, BASE_ATTACK, scene.Spell.Info), 10u);
    auraInfo->Effects[0].SpellClassMask[0] = 2;
    stage = ObservePveNpcMeleeTakenStage(*caster, *recipient, *scene.Spell.Info, *input);
    ASSERT_TRUE(stage);
    EXPECT_FLOAT_EQ(stage->Multiplier, 1.0f);
    auraInfo->Effects[0].SpellClassMask[0] = 1;
    auraInfo->SpellFamilyName = SPELLFAMILY_MAGE;
    ASSERT_TRUE(scene.AddAura(*recipient, SPELL_AURA_MOD_DAMAGE_FROM_CASTER, -50));
    ASSERT_TRUE(scene.AddAura(*recipient, SPELL_AURA_MOD_DAMAGE_PERCENT_TAKEN, -90, SPELL_SCHOOL_MASK_FIRE));
    stage = ObservePveNpcMeleeTakenStage(*caster, *recipient, *scene.Spell.Info, *input);
    ASSERT_TRUE(stage);
    EXPECT_FLOAT_EQ(stage->Multiplier, 1.0f);
}

TEST_F(PveReadinessRuntimeTest, NpcCombatMeleeTakenRespectsNativePositiveBonusFlagAndReductionBypass)
{
    auto* caster = CreateTestCreature(965006, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(965007);
    NpcMeleeDoneScene scene(*caster, *recipient);
    ASSERT_TRUE(scene.AddAura(*recipient, SPELL_AURA_MOD_MELEE_DAMAGE_TAKEN, 10));
    auto* percent = scene.AddAura(*recipient, SPELL_AURA_MOD_MELEE_DAMAGE_TAKEN_PCT, 50);
    ASSERT_TRUE(percent);
    scene.Spell.Info->AttributesCu |= SPELL_ATTR0_CU_NO_POSITIVE_TAKEN_BONUS;
    auto input = ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, scene.Weapon());
    ASSERT_TRUE(input);
    auto stage = ObservePveNpcMeleeTakenStage(*caster, *recipient, *scene.Spell.Info, *input);
    ASSERT_TRUE(stage);
    EXPECT_EQ(stage->FlatBenefit, 0);
    EXPECT_FLOAT_EQ(stage->Multiplier, 1.0f);
    EXPECT_EQ(recipient->MeleeDamageBonusTaken(caster, 20, BASE_ATTACK, scene.Spell.Info), 20u);
    percent->GetEffect(EFFECT_0)->SetAmount(-50);
    auto* bypass = scene.AddAura(*caster, SPELL_AURA_MOD_IGNORE_TARGET_RESIST_MODIFIERS, 50, SPELL_SCHOOL_MASK_NORMAL);
    ASSERT_TRUE(bypass);
    stage = ObservePveNpcMeleeTakenStage(*caster, *recipient, *scene.Spell.Info, *input);
    ASSERT_TRUE(stage);
    EXPECT_EQ(stage->FlatBenefit, 10);
    EXPECT_FLOAT_EQ(stage->Multiplier, 0.75f);
    EXPECT_EQ(recipient->MeleeDamageBonusTaken(caster, 20, BASE_ATTACK, scene.Spell.Info), 22u);
    bypass->GetEffect(EFFECT_0)->SetAmount(std::numeric_limits<std::int32_t>::min());
    EXPECT_FALSE(ObservePveNpcMeleeTakenStage(*caster, *recipient, *scene.Spell.Info, *input));
}

TEST_F(PveReadinessRuntimeTest, NpcCombatMeleeTakenQualifiesCheatDeathRatingDataBeforeNativeConversion)
{
    auto* caster = CreateTestCreature(965008, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(965009);
    NpcMeleeDoneScene scene(*caster, *recipient);
    recipient->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_WARRIOR);
    recipient->SetLevel(80);
    recipient->SetUInt32Value(static_cast<uint16>(PLAYER_FIELD_COMBAT_RATING_1) + CR_CRIT_TAKEN_MELEE, 10);
    constexpr uint32 ratingIndex = CR_CRIT_TAKEN_MELEE * GT_MAX_LEVEL + 80 - 1;
    constexpr uint32 classIndex = (CLASS_WARRIOR - 1) * GT_MAX_RATING + CR_CRIT_TAKEN_MELEE + 1;
    ASSERT_FALSE(sGtCombatRatingsStore.LookupEntry(ratingIndex));
    ASSERT_FALSE(sGtOCTClassCombatRatingScalarStore.LookupEntry(classIndex));
    struct RatingRows
    {
        ~RatingRows()
        {
            sGtCombatRatingsStore.SetEntry(ratingIndex, nullptr);
            sGtOCTClassCombatRatingScalarStore.SetEntry(classIndex, nullptr);
        }
    } cleanup;
    auto* aura = scene.AddAura(*recipient, SPELL_AURA_DUMMY, -90, SPELL_SCHOOL_MASK_NORMAL);
    ASSERT_TRUE(aura);
    const_cast<SpellInfo*>(aura->GetSpellInfo())->SpellIconID = 2109;
    auto input = ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, scene.Weapon());
    ASSERT_TRUE(input);
    EXPECT_FALSE(ObservePveNpcMeleeTakenStage(*caster, *recipient, *scene.Spell.Info, *input));
    auto* rating = new GtCombatRatingsEntry{};
    rating->ratio = 2.0f;
    sGtCombatRatingsStore.SetEntry(ratingIndex, rating);
    auto* scalar = new GtOCTClassCombatRatingScalarEntry{};
    scalar->ratio = 1.0f;
    sGtOCTClassCombatRatingScalarStore.SetEntry(classIndex, scalar);
    auto stage = ObservePveNpcMeleeTakenStage(*caster, *recipient, *scene.Spell.Info, *input);
    ASSERT_TRUE(stage);
    EXPECT_FLOAT_EQ(stage->Multiplier, 0.56f);
    EXPECT_EQ(recipient->GetMeleeCritDamageReduction(400), 44u);
    for (auto amount = input->Minimum; amount <= input->Maximum; ++amount)
    {
        auto native = recipient->MeleeDamageBonusTaken(caster, amount, BASE_ATTACK, scene.Spell.Info);
        EXPECT_GE(native, stage->Minimum);
        EXPECT_LE(native, stage->Maximum);
    }
    rating->ratio = 0.0f;
    EXPECT_FALSE(ObservePveNpcMeleeTakenStage(*caster, *recipient, *scene.Spell.Info, *input));
    rating->ratio = std::numeric_limits<float>::quiet_NaN();
    EXPECT_FALSE(ObservePveNpcMeleeTakenStage(*caster, *recipient, *scene.Spell.Info, *input));
    rating->ratio = 2.0f;
    scalar->ratio = -1.0f;
    EXPECT_FALSE(ObservePveNpcMeleeTakenStage(*caster, *recipient, *scene.Spell.Info, *input));
    scalar->ratio = 1.0f;
    RecordProperty("native_npc_melee_taken_cheat_death_reference_samples", 31);
}

TEST_F(PveReadinessRuntimeTest, NpcCombatMeleeTakenDoesNotConsumeChargesOrChangeNativeActors)
{
    auto* caster = CreateTestCreature(965010, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(965011);
    NpcMeleeDoneScene scene(*caster, *recipient);
    auto* aura = scene.AddAura(*recipient, SPELL_AURA_MOD_DAMAGE_PERCENT_TAKEN, -40, SPELL_SCHOOL_MASK_NORMAL, 1);
    ASSERT_TRUE(aura);
    auto input = ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, scene.Weapon());
    ASSERT_TRUE(input);
    auto expected = ObservePveNpcMeleeTakenStage(*caster, *recipient, *scene.Spell.Info, *input);
    ASSERT_TRUE(expected);
    for (unsigned repeat = 0; repeat < 100; ++repeat)
    {
        EXPECT_EQ(ObservePveNpcMeleeTakenStage(*caster, *recipient, *scene.Spell.Info, *input), expected);
        EXPECT_EQ(aura->GetCharges(), 1u);
        EXPECT_EQ(caster->GetHealth(), 1000u);
        EXPECT_EQ(recipient->GetHealth(), 1000u);
        EXPECT_FALSE(caster->GetCurrentSpell(CURRENT_GENERIC_SPELL));
        EXPECT_FALSE(caster->IsInCombat());
    }
    RecordProperty("native_npc_melee_taken_read_only_observations", 100);
    RecordProperty("native_npc_melee_taken_production_capacity_granted", 0);
}

TEST_F(PveReadinessRuntimeTest, NpcCombatMeleeTakenBoundsAuraTraversalAndRetainsIndependentDoneStage)
{
    auto* caster = CreateTestCreature(965012, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(965013);
    NpcMeleeDoneScene scene(*caster, *recipient);
    for (unsigned index = 0; index < 256; ++index)
        ASSERT_TRUE(scene.AddAura(*recipient, SPELL_AURA_MOD_MELEE_DAMAGE_TAKEN_PCT, 0));
    auto input = ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, scene.Weapon());
    ASSERT_TRUE(input);
    EXPECT_TRUE(ObservePveNpcMeleeTakenStage(*caster, *recipient, *scene.Spell.Info, *input));
    ASSERT_TRUE(scene.AddAura(*recipient, SPELL_AURA_MOD_MELEE_DAMAGE_TAKEN_PCT, 0));
    EXPECT_FALSE(ObservePveNpcMeleeTakenStage(*caster, *recipient, *scene.Spell.Info, *input));
    EXPECT_EQ(ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, scene.Weapon()), input);
}

TEST_F(PveReadinessRuntimeTest, NpcCombatMeleeTakenRejectsStaleDonePhaseHealthAndWeaponSources)
{
    auto* caster = CreateTestCreature(965014, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(965015);
    NpcMeleeDoneScene scene(*caster, *recipient);
    auto input = ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, scene.Weapon());
    ASSERT_TRUE(input);
    ASSERT_TRUE(ObservePveNpcMeleeTakenStage(*caster, *recipient, *scene.Spell.Info, *input));
    ASSERT_TRUE(scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_DONE_CREATURE, 1, 1u << (CREATURE_TYPE_HUMANOID - 1)));
    EXPECT_FALSE(ObservePveNpcMeleeTakenStage(*caster, *recipient, *scene.Spell.Info, *input));
    input = ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, scene.Weapon());
    ASSERT_TRUE(input);
    recipient->SetPhaseMask(2, false);
    EXPECT_FALSE(ObservePveNpcMeleeTakenStage(*caster, *recipient, *scene.Spell.Info, *input));
    recipient->SetPhaseMask(1, false);
    recipient->SetHealth(0);
    EXPECT_FALSE(ObservePveNpcMeleeTakenStage(*caster, *recipient, *scene.Spell.Info, *input));
    recipient->SetHealth(1000);
    caster->SetFloatValue(UNIT_FIELD_MAXDAMAGE, 41.0f);
    EXPECT_FALSE(ObservePveNpcMeleeTakenStage(*caster, *recipient, *scene.Spell.Info, *input));
}

TEST_F(PveReadinessRuntimeTest, NpcCombatMeleeTakenRejectsMalformedShiftTypeAndCombinedFlatBudgets)
{
    auto* caster = CreateTestCreature(965016, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(965017);
    NpcMeleeDoneScene scene(*caster, *recipient);
    auto input = ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, scene.Weapon());
    ASSERT_TRUE(input);
    auto* aura = scene.AddAura(*recipient, SPELL_AURA_MOD_MECHANIC_DAMAGE_TAKEN_PERCENT, 0, 0);
    ASSERT_TRUE(aura);
    auto* info = const_cast<SpellInfo*>(aura->GetSpellInfo());
    for (int misc : {-1, 64, std::numeric_limits<std::int32_t>::max()})
    {
        info->Effects[0].MiscValue = misc;
        EXPECT_FALSE(ObservePveNpcMeleeTakenStage(*caster, *recipient, *scene.Spell.Info, *input));
    }
    info->Effects[0].MiscValue = 63;
    EXPECT_TRUE(ObservePveNpcMeleeTakenStage(*caster, *recipient, *scene.Spell.Info, *input));
    info->Effects[0].MiscValue = 0;
    info->Effects[0].ApplyAuraName = SPELL_AURA_DUMMY;
    EXPECT_FALSE(ObservePveNpcMeleeTakenStage(*caster, *recipient, *scene.Spell.Info, *input));
    info->Effects[0].ApplyAuraName = SPELL_AURA_MOD_MECHANIC_DAMAGE_TAKEN_PERCENT;
    scene.Spell.Info->Mechanic = 64;
    EXPECT_FALSE(ObservePveNpcMeleeTakenStage(*caster, *recipient, *scene.Spell.Info, *input));
    scene.Spell.Info->Mechanic = 0;
    auto* school = scene.AddAura(*recipient, SPELL_AURA_MOD_DAMAGE_TAKEN, 0, SPELL_SCHOOL_MASK_NORMAL);
    auto* melee = scene.AddAura(*recipient, SPELL_AURA_MOD_MELEE_DAMAGE_TAKEN, 1);
    ASSERT_TRUE(school && melee);
    school->GetEffect(EFFECT_0)->SetAmount(std::numeric_limits<std::int32_t>::max());
    EXPECT_FALSE(ObservePveNpcMeleeTakenStage(*caster, *recipient, *scene.Spell.Info, *input));
    school->GetEffect(EFFECT_0)->SetAmount(0);
    auto stage = ObservePveNpcMeleeTakenStage(*caster, *recipient, *scene.Spell.Info, *input);
    ASSERT_TRUE(stage);
    ++stage->Maximum;
    EXPECT_FALSE(stage->IsConsistent());
}

TEST_F(PveReadinessRuntimeTest, NpcCombatMeleeDoneArithmeticEnclosesNativeZerosAndNegativeMultipliers)
{
    auto* caster = CreateTestCreature(964000, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(964001);
    NpcMeleeDoneScene scene(*caster, *recipient);
    auto* flat = scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_DONE_CREATURE, 0, 1u << (CREATURE_TYPE_HUMANOID - 1));
    auto* percent = scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_DONE_VERSUS, 0, 1u << (CREATURE_TYPE_HUMANOID - 1));
    ASSERT_TRUE(flat && percent);
    std::uint32_t references = 0;
    for (int fixed : {-20, 0, 20})
        for (int pct : {-300, -200, -100, -50, 25, 100})
        {
            flat->GetEffect(EFFECT_0)->SetAmount(fixed);
            percent->GetEffect(EFFECT_0)->SetAmount(pct);
            float multiplier = caster->GetTotalAuraMultiplier(SPELL_AURA_MOD_DAMAGE_DONE_VERSUS);
            auto stage = PreviewPveNpcMeleeDoneStage({0, 10}, fixed, multiplier);
            ASSERT_TRUE(stage);
            EXPECT_TRUE(stage->IsConsistent());
            for (std::uint32_t amount = 0; amount <= 10; ++amount)
            {
                auto native = caster->MeleeDamageBonusDone(recipient, amount, BASE_ATTACK, scene.Spell.Info);
                EXPECT_GE(native, stage->Minimum);
                EXPECT_LE(native, stage->Maximum);
                ++references;
            }
            if (fixed == -20 && pct == -300)
            {
                EXPECT_EQ(stage->Minimum, 0u);
                EXPECT_EQ(stage->Maximum, 38u);
            }
        }
    EXPECT_EQ(references, 198u);
    RecordProperty("native_npc_melee_done_zero_negative_reference_samples", references);
}

TEST_F(PveReadinessRuntimeTest, NpcCombatMeleeDoneUsesCurrentRecipientFlatAttackPowerAndAuraStateBonuses)
{
    auto* caster = CreateTestCreature(964002, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(964003);
    NpcMeleeDoneScene scene(*caster, *recipient);
    ASSERT_TRUE(scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_DONE_CREATURE, 100, 1u << (CREATURE_TYPE_HUMANOID - 1)));
    ASSERT_TRUE(
        scene.AddAura(*caster, SPELL_AURA_MOD_MELEE_ATTACK_POWER_VERSUS, 140, 1u << (CREATURE_TYPE_HUMANOID - 1)));
    ASSERT_TRUE(scene.AddAura(*recipient, SPELL_AURA_MELEE_ATTACK_POWER_ATTACKER_BONUS, 70));
    ASSERT_TRUE(scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_DONE_VERSUS, 25, 1u << (CREATURE_TYPE_HUMANOID - 1)));
    ASSERT_TRUE(
        scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_DONE_VERSUS_AURASTATE, 10, AURA_STATE_HEALTHLESS_35_PERCENT));
    recipient->SetHealth(300);
    recipient->ModifyAuraState(AURA_STATE_HEALTHLESS_35_PERCENT, true);
    auto stage = ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, scene.Weapon());
    ASSERT_TRUE(stage);
    EXPECT_EQ(stage->FlatBenefit, 130);
    EXPECT_FLOAT_EQ(stage->Multiplier, 1.375f);
    EXPECT_EQ(stage->Minimum, 192u);
    EXPECT_EQ(stage->Maximum, 233u);
    std::uint32_t references = 0;
    for (std::uint32_t amount = stage->Input.Minimum; amount <= stage->Input.Maximum; ++amount)
    {
        auto native = caster->MeleeDamageBonusDone(recipient, amount, BASE_ATTACK, scene.Spell.Info);
        EXPECT_GE(native, stage->Minimum);
        EXPECT_LE(native, stage->Maximum);
        ++references;
    }
    EXPECT_EQ(references, 31u);
    EXPECT_EQ(recipient->GetHealth(), 300u);
    EXPECT_EQ(caster->GetHealth(), 1000u);
    EXPECT_FALSE(caster->IsInCombat());
    RecordProperty("native_npc_melee_done_modifier_reference_samples", references);
}

TEST_F(PveReadinessRuntimeTest, NpcCombatMeleeDoneKeepsNativeIgnoreCasterFlagsAndUnknownClassScriptsDistinct)
{
    auto* caster = CreateTestCreature(964004, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(964005);
    NpcMeleeDoneScene scene(*caster, *recipient);
    ASSERT_TRUE(scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_DONE_CREATURE, 100, 1u << (CREATURE_TYPE_HUMANOID - 1)));
    ASSERT_TRUE(scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_DONE_VERSUS, 25, 1u << (CREATURE_TYPE_HUMANOID - 1)));
    auto before = ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, scene.Weapon());
    ASSERT_TRUE(before);
    EXPECT_EQ(before->FlatBenefit, 100);
    scene.Spell.Info->AttributesEx3 |= SPELL_ATTR3_IGNORE_CASTER_MODIFIERS;
    auto ignored = ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, scene.Weapon());
    ASSERT_TRUE(ignored);
    EXPECT_EQ(ignored->FlatBenefit, 0);
    EXPECT_FLOAT_EQ(ignored->Multiplier, 1.0f);
    for (auto amount : {ignored->Input.Minimum, ignored->Input.Maximum})
        EXPECT_EQ(caster->MeleeDamageBonusDone(recipient, amount, BASE_ATTACK, scene.Spell.Info), amount);
    scene.Spell.Info->AttributesEx3 &= ~SPELL_ATTR3_IGNORE_CASTER_MODIFIERS;
    auto* scripts = scene.AddAura(*caster, SPELL_AURA_OVERRIDE_CLASS_SCRIPTS, 10, 7277);
    ASSERT_TRUE(scripts);
    EXPECT_FALSE(ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, scene.Weapon()));
    EXPECT_TRUE(ObservePveNpcSpellInput(*caster, *scene.Spell.Info));
}

TEST_F(PveReadinessRuntimeTest, NpcCombatMeleeDoneRejectsStaleWeaponPhaseDeathAndRemovedContexts)
{
    auto* caster = CreateTestCreature(964006, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(964007);
    NpcMeleeDoneScene scene(*caster, *recipient);
    auto input = scene.Weapon();
    ASSERT_TRUE(ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, input));
    caster->SetFloatValue(UNIT_FIELD_MAXDAMAGE, 50.0f);
    EXPECT_FALSE(ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, input));
    caster->SetFloatValue(UNIT_FIELD_MAXDAMAGE, 40.0f);
    recipient->SetPhaseMask(2, false);
    EXPECT_FALSE(ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, input));
    recipient->SetPhaseMask(1, false);
    recipient->SetHealth(0);
    EXPECT_FALSE(ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, input));
    recipient->SetHealth(1000);
    recipient->RemoveFromWorld();
    EXPECT_FALSE(ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, input));
    recipient->AddToWorld();
    EXPECT_TRUE(ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, input));
}

TEST_F(PveReadinessRuntimeTest, NpcCombatMeleeDoneChecksSignedFlatAndAttackPowerConversionBoundaries)
{
    auto* caster = CreateTestCreature(964008, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(964009);
    NpcMeleeDoneScene scene(*caster, *recipient);
    auto* flat = scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_DONE_CREATURE, 0, 1u << (CREATURE_TYPE_HUMANOID - 1));
    auto* sourceAp =
        scene.AddAura(*caster, SPELL_AURA_MOD_MELEE_ATTACK_POWER_VERSUS, 0, 1u << (CREATURE_TYPE_HUMANOID - 1));
    auto* targetAp = scene.AddAura(*recipient, SPELL_AURA_MELEE_ATTACK_POWER_ATTACKER_BONUS, 0);
    ASSERT_TRUE(flat && sourceAp && targetAp);
    flat->GetEffect(EFFECT_0)->SetAmount(std::numeric_limits<std::int32_t>::max());
    EXPECT_FALSE(ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, scene.Weapon()));
    flat->GetEffect(EFFECT_0)->SetAmount(0);
    sourceAp->GetEffect(EFFECT_0)->SetAmount(std::numeric_limits<std::int32_t>::max());
    targetAp->GetEffect(EFFECT_0)->SetAmount(1);
    EXPECT_FALSE(ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, scene.Weapon()));
    targetAp->GetEffect(EFFECT_0)->SetAmount(0);
    caster->SetAttackTime(BASE_ATTACK, std::numeric_limits<std::uint32_t>::max());
    EXPECT_FALSE(ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, scene.Weapon()));
    caster->SetAttackTime(BASE_ATTACK, 2000);
    sourceAp->GetEffect(EFFECT_0)->SetAmount(std::numeric_limits<std::int32_t>::min());
    EXPECT_FALSE(ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, scene.Weapon()));
    sourceAp->GetEffect(EFFECT_0)->SetAmount(0);
    EXPECT_TRUE(ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, scene.Weapon()));
    EXPECT_FALSE(PreviewPveNpcMeleeDoneStage({40, 10}, 0, 1.0f));
    EXPECT_FALSE(PreviewPveNpcMeleeDoneStage({1, 2}, 0, std::numeric_limits<float>::infinity()));
    EXPECT_FALSE(PreviewPveNpcMeleeDoneStage({1, 2}, 0, std::numeric_limits<float>::quiet_NaN()));
    EXPECT_FALSE(PreviewPveNpcMeleeDoneStage({1, 2}, 0, std::numeric_limits<float>::max()));
}

TEST_F(PveReadinessRuntimeTest, NpcCombatMeleeDonePreviewDoesNotConsumeChargesOrChangeNativeActors)
{
    auto* caster = CreateTestCreature(964010, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(964011);
    NpcMeleeDoneScene scene(*caster, *recipient);
    auto* aura = scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_DONE_VERSUS, 25, 1u << (CREATURE_TYPE_HUMANOID - 1), 1);
    ASSERT_TRUE(aura);
    ASSERT_EQ(aura->GetCharges(), 1u);
    auto input = scene.Weapon();
    auto expected = ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, input);
    ASSERT_TRUE(expected);
    for (unsigned repeat = 0; repeat < 100; ++repeat)
    {
        auto stage = ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, input);
        EXPECT_EQ(stage, expected);
        EXPECT_EQ(aura->GetCharges(), 1u);
        EXPECT_EQ(caster->GetHealth(), 1000u);
        EXPECT_EQ(recipient->GetHealth(), 1000u);
        EXPECT_EQ(caster->GetFloatValue(UNIT_FIELD_MINDAMAGE), 10.0f);
        EXPECT_EQ(caster->GetFloatValue(UNIT_FIELD_MAXDAMAGE), 40.0f);
        EXPECT_FALSE(caster->GetCurrentSpell(CURRENT_GENERIC_SPELL));
        EXPECT_FALSE(caster->IsInCombat());
    }
    RecordProperty("native_npc_melee_done_read_only_observations", 100);
    RecordProperty("native_npc_melee_done_production_capacity_granted", 0);
}

TEST_F(PveReadinessRuntimeTest, NpcCombatMeleeDoneBoundsNativeAuraTraversalBeforeGrouping)
{
    auto* caster = CreateTestCreature(964012, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(964013);
    NpcMeleeDoneScene scene(*caster, *recipient);
    for (unsigned index = 0; index < 256; ++index)
        ASSERT_TRUE(scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_DONE_VERSUS, 0, 1u << (CREATURE_TYPE_HUMANOID - 1)));
    ASSERT_EQ(caster->GetAuraEffectsByType(SPELL_AURA_MOD_DAMAGE_DONE_VERSUS).size(), 256u);
    ASSERT_TRUE(ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, scene.Weapon()));
    ASSERT_TRUE(scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_DONE_VERSUS, 0, 1u << (CREATURE_TYPE_HUMANOID - 1)));
    ASSERT_EQ(caster->GetAuraEffectsByType(SPELL_AURA_MOD_DAMAGE_DONE_VERSUS).size(), 257u);
    EXPECT_FALSE(ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, scene.Weapon()));
    EXPECT_TRUE(ObservePveNpcSpellInput(*caster, *scene.Spell.Info));
}

TEST_F(PveReadinessRuntimeTest, NpcCombatMeleeDoneRejectsMalformedAuraStateTypeAndDerivedRangeData)
{
    auto* caster = CreateTestCreature(964014, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(964015);
    NpcMeleeDoneScene scene(*caster, *recipient);
    auto* aura =
        scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_DONE_VERSUS_AURASTATE, 10, AURA_STATE_HEALTHLESS_35_PERCENT);
    ASSERT_TRUE(aura);
    auto* info = const_cast<SpellInfo*>(aura->GetSpellInfo());
    for (int misc : {-1, 0, 24, 32, std::numeric_limits<std::int32_t>::max()})
    {
        info->Effects[0].MiscValue = misc;
        EXPECT_FALSE(ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, scene.Weapon()));
    }
    info->Effects[0].MiscValue = AURA_STATE_HEALTHLESS_35_PERCENT;
    info->Effects[0].ApplyAuraName = SPELL_AURA_DUMMY;
    EXPECT_FALSE(ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, scene.Weapon()));
    info->Effects[0].ApplyAuraName = SPELL_AURA_MOD_DAMAGE_DONE_VERSUS_AURASTATE;
    auto stage = ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, scene.Weapon());
    ASSERT_TRUE(stage);
    EXPECT_TRUE(stage->IsConsistent());
    auto changed = *stage;
    ++changed.Minimum;
    EXPECT_FALSE(changed.IsConsistent());
    changed = *stage;
    changed.Multiplier = std::numeric_limits<float>::quiet_NaN();
    EXPECT_FALSE(changed.IsConsistent());
}

TEST_F(PveReadinessRuntimeTest, NpcReplacementSlotsMatchExhaustiveTwoTypeAllocation)
{
    std::uint32_t references = 0;
    for (std::uint32_t slots = 0; slots <= 5; ++slots)
        for (std::uint32_t first = 0; first <= 4; ++first)
            for (std::uint32_t second = 0; second <= 4; ++second)
                for (std::uint32_t white = 0; white <= 3; ++white)
                    for (std::uint32_t a = 0; a <= 4; ++a)
                        for (std::uint32_t b = 0; b <= 4; ++b)
                        {
                            std::uint64_t expected = 0;
                            for (std::uint32_t x = 0; x <= std::min(first, slots); ++x)
                                for (std::uint32_t y = 0; y <= std::min(second, slots - x); ++y)
                                    expected = std::max(expected, std::uint64_t{slots - x - y} * white +
                                                                      std::uint64_t{x} * a + std::uint64_t{y} * b);
                            EXPECT_EQ(PreviewPveWeaponReplacementWork(slots, white, {first, second}, {a, b}), expected);
                            ++references;
                        }
    EXPECT_EQ(references, 15000u);
    auto maximum = std::numeric_limits<std::uint32_t>::max();
    EXPECT_EQ(PreviewPveWeaponReplacementWork(maximum, 0, {maximum, maximum}, {maximum, maximum}),
              std::uint64_t{maximum} * maximum);
    RecordProperty("native_two_replacement_slot_allocation_references", references);
}

TEST_F(PveReadinessRuntimeTest, NpcMeleeChainStagePreservesOrderedNativeAoeAndChainTruncations)
{
    std::uint32_t references = 0;
    for (auto input : {PveNpcWeaponStageRange{0, 29}, PveNpcWeaponStageRange{16777210, 16777228}})
        for (float all : {0.0f, 0.7f, 1.0f, 1.3f})
            for (float npc : {0.1f, 1.0f, 1.9f})
            {
                auto stage = PreviewPveNpcMeleeChainStage(input, all, npc);
                ASSERT_TRUE(stage && stage->IsConsistent());
                for (auto roll = input.Minimum; roll <= input.Maximum; ++roll)
                {
                    auto native = static_cast<std::int32_t>(static_cast<float>(roll) * all);
                    native = static_cast<std::int32_t>(static_cast<float>(native) * npc);
                    native = static_cast<std::int32_t>(static_cast<float>(native) * 1.0f);
                    EXPECT_GE(native, stage->Minimum);
                    EXPECT_LE(native, stage->Maximum);
                    ++references;
                }
            }
    EXPECT_EQ(references, 588u);
    EXPECT_FALSE(PreviewPveNpcMeleeChainStage({2, 1}, 1.0f, 1.0f));
    EXPECT_FALSE(PreviewPveNpcMeleeChainStage({0, 1}, -0.1f, 1.0f));
    EXPECT_FALSE(PreviewPveNpcMeleeChainStage({0, 1}, 1.0f, std::numeric_limits<float>::quiet_NaN()));
    EXPECT_FALSE(PreviewPveNpcMeleeChainStage({0, 2147483648u}, 1.0f, 1.0f));
    EXPECT_FALSE(PreviewPveNpcMeleeChainStage({0, 1000000000u}, 3.0f, 1.0f));
    RecordProperty("native_npc_melee_chain_ordered_arithmetic_references", references);
}

TEST_F(PveReadinessRuntimeTest, NpcZeroBonusWeaponStagePreservesNativeRollAndFinalFloatOrder)
{
    std::uint32_t references = 0;
    for (auto [minimum, maximum] : {std::pair{0.25f, 4.75f}, std::pair{12.25f, 1.75f}, std::pair{-9.0f, 6.99f},
                                    std::pair{-2.0f, -1.0f}, std::pair{16777210.0f, 16777228.0f}})
    {
        auto stage = PreviewPveNpcZeroBonusWeaponStage(minimum, maximum);
        ASSERT_TRUE(stage);
        auto first = static_cast<std::uint32_t>(std::max(0.0f, std::min(minimum, maximum)));
        auto last = static_cast<std::uint32_t>(std::max(0.0f, std::max(minimum, maximum)));
        for (auto roll = first; roll <= last; ++roll)
        {
            auto native = static_cast<std::int32_t>(static_cast<float>(roll) * 1.0f);
            ApplyPct(native, 100.0f);
            EXPECT_GE(native, stage->Minimum);
            EXPECT_LE(native, stage->Maximum);
            ++references;
        }
    }
    EXPECT_GT(references, 40u);
    EXPECT_FALSE(PreviewPveNpcZeroBonusWeaponStage(std::numeric_limits<float>::quiet_NaN(), 10.0f));
    EXPECT_FALSE(PreviewPveNpcZeroBonusWeaponStage(1.0f, std::numeric_limits<float>::infinity()));
    EXPECT_FALSE(PreviewPveNpcZeroBonusWeaponStage(1.0f, 2147483648.0f));
    RecordProperty("native_npc_zero_bonus_weapon_roll_references", references);
}

TEST_F(PveReadinessRuntimeTest, NpcCombatWeaponPercentStageEnclosesEverySmallNativeRollAndPercent)
{
    SupportEffectBaseRange percent;
    percent.Effect = SPELL_EFFECT_WEAPON_PERCENT_DAMAGE;
    std::uint32_t references = 0;
    for (auto [minimum, maximum] :
         {std::pair{0.25f, 4.75f}, std::pair{12.25f, 1.75f}, std::pair{-9.0f, 6.99f}, std::pair{-2.0f, -1.0f}})
        for (auto [low, high] : {std::pair{0, 5}, std::pair{99, 101}, std::pair{110, 175}})
        {
            percent.Minimum = low;
            percent.Maximum = high;
            auto stage = PreviewPveNpcWeaponPercentStage(minimum, maximum, percent);
            ASSERT_TRUE(stage);
            auto first = static_cast<std::uint32_t>(std::max(0.0f, std::min(minimum, maximum)));
            auto last = static_cast<std::uint32_t>(std::max(0.0f, std::max(minimum, maximum)));
            for (auto roll = first; roll <= last; ++roll)
                for (int amount = low; amount <= high; ++amount)
                {
                    float modifier = 100.0f;
                    ApplyPct(modifier, amount);
                    auto native = static_cast<std::int32_t>(static_cast<float>(roll) * 1.0f);
                    ApplyPct(native, modifier);
                    ApplyPct(native, 100.0f);
                    EXPECT_GE(native, stage->Minimum);
                    EXPECT_LE(native, stage->Maximum);
                    ++references;
                }
        }
    EXPECT_EQ(references, 1875u);
    RecordProperty("native_npc_weapon_percent_exhaustive_references", references);
}

TEST_F(PveReadinessRuntimeTest, NpcCombatWeaponPercentStagePreservesFloatBoundariesAndRejectsUnsafeConversions)
{
    SupportEffectBaseRange percent;
    percent.Effect = SPELL_EFFECT_WEAPON_PERCENT_DAMAGE;
    percent.Minimum = 99;
    percent.Maximum = 101;
    auto stage = PreviewPveNpcWeaponPercentStage(16777210.0f, 16777228.0f, percent);
    ASSERT_TRUE(stage);
    std::uint32_t references = 0;
    for (std::uint32_t roll = 16777210; roll <= 16777228; ++roll)
        for (int amount = 99; amount <= 101; ++amount)
        {
            float modifier = 100.0f;
            ApplyPct(modifier, amount);
            auto native = static_cast<std::int32_t>(static_cast<float>(roll) * 1.0f);
            ApplyPct(native, modifier);
            ApplyPct(native, 100.0f);
            EXPECT_GE(native, stage->Minimum);
            EXPECT_LE(native, stage->Maximum);
            ++references;
        }
    EXPECT_EQ(references, 57u);
    EXPECT_FALSE(PreviewPveNpcWeaponPercentStage(std::numeric_limits<float>::quiet_NaN(), 1.0f, percent));
    EXPECT_FALSE(PreviewPveNpcWeaponPercentStage(1.0f, std::numeric_limits<float>::infinity(), percent));
    EXPECT_FALSE(PreviewPveNpcWeaponPercentStage(1.0f, 2147483648.0f, percent));
    percent.Minimum = percent.Maximum = std::numeric_limits<std::int32_t>::max();
    EXPECT_FALSE(PreviewPveNpcWeaponPercentStage(1000.0f, 1000.0f, percent));
    auto zero = PreviewPveNpcWeaponPercentStage(-2.0f, -1.0f, percent);
    ASSERT_TRUE(zero);
    EXPECT_EQ(zero->Minimum, 0u);
    EXPECT_EQ(zero->Maximum, 0u);
    percent.Minimum = -1;
    EXPECT_FALSE(PreviewPveNpcWeaponPercentStage(1.0f, 2.0f, percent));
    percent.Minimum = 2;
    percent.Maximum = 1;
    EXPECT_FALSE(PreviewPveNpcWeaponPercentStage(1.0f, 2.0f, percent));
    percent.Minimum = percent.Maximum = 110;
    percent.Effect = SPELL_EFFECT_SCHOOL_DAMAGE;
    EXPECT_FALSE(PreviewPveNpcWeaponPercentStage(1.0f, 2.0f, percent));
    RecordProperty("native_npc_weapon_percent_float_boundary_references", references);
}

TEST_F(PveReadinessRuntimeTest, NpcCombatWeaponPercentStageUsesCurrentStoredWeaponRollsWithoutCasting)
{
    auto* caster = CreateTestCreature(963010, 1, TEST_FACTION_HOSTILE_TO_ALL);
    NpcCombatSpellScene scene(*caster);
    scene.Info->Effects[0].Effect = SPELL_EFFECT_WEAPON_PERCENT_DAMAGE;
    scene.Info->Effects[0].DieSides = 1;
    caster->SetFloatValue(UNIT_FIELD_MINDAMAGE, 13.25f);
    caster->SetFloatValue(UNIT_FIELD_MAXDAMAGE, 27.99f);
    std::uint32_t references = 0;
    for (int amount : {110, 175})
    {
        scene.Info->Effects[0].BasePoints = amount - 1;
        auto input = ObservePveNpcSpellInput(*caster, *scene.Info);
        ASSERT_TRUE(input && input->Effects[0] && input->WeaponPercentStage);
        auto copied = *input->WeaponPercentStage;
        for (unsigned sample = 0; sample < 128; ++sample)
        {
            auto native = static_cast<std::int32_t>(caster->CalculateDamage(BASE_ATTACK, false, true));
            native = static_cast<std::int32_t>(static_cast<float>(native) * 1.0f);
            float modifier = 100.0f;
            ApplyPct(modifier, scene.Info->Effects[0].CalcValue(caster));
            ApplyPct(native, modifier);
            ApplyPct(native, 100.0f);
            EXPECT_GE(native, copied.Minimum);
            EXPECT_LE(native, copied.Maximum);
            ++references;
        }
        EXPECT_EQ(copied.Minimum, amount == 110 ? 14u : 22u);
        EXPECT_EQ(copied.Maximum, amount == 110 ? 29u : 47u);
        EXPECT_EQ(caster->GetFloatValue(UNIT_FIELD_MINDAMAGE), 13.25f);
        EXPECT_EQ(caster->GetFloatValue(UNIT_FIELD_MAXDAMAGE), 27.99f);
        EXPECT_EQ(caster->GetHealth(), 1000u);
        EXPECT_FALSE(caster->IsInCombat());
    }
    RecordProperty("native_npc_weapon_percent_random_roll_references", references);
    RecordProperty("native_npc_weapon_percent_actual_casts", 0);
    RecordProperty("native_npc_weapon_percent_complete_capacity_granted", 0);
}

TEST_F(PveReadinessRuntimeTest, NpcCombatWeaponPercentUnknownStagesDoNotEraseValidRawSpellInputs)
{
    auto* caster = CreateTestCreature(963011, 1, TEST_FACTION_HOSTILE_TO_ALL);
    NpcCombatSpellScene scene(*caster);
    caster->SetFloatValue(UNIT_FIELD_MINDAMAGE, 100.0f);
    caster->SetFloatValue(UNIT_FIELD_MAXDAMAGE, 200.0f);
    auto school = ObservePveNpcSpellInput(*caster, *scene.Info);
    ASSERT_TRUE(school && school->Effects[0]);
    EXPECT_FALSE(school->WeaponPercentStage);
    scene.Info->Effects[0].Effect = SPELL_EFFECT_WEAPON_PERCENT_DAMAGE;
    scene.Info->Effects[0].BasePoints = 109;
    scene.Info->Effects[0].DieSides = 1;
    auto first = ObservePveNpcSpellInput(*caster, *scene.Info);
    ASSERT_TRUE(first && first->WeaponPercentStage);
    auto unsupported = [&]
    {
        auto input = ObservePveNpcSpellInput(*caster, *scene.Info);
        EXPECT_TRUE(input && input->Effects[0]);
        if (input)
            EXPECT_FALSE(input->WeaponPercentStage);
    };
    scene.Info->Effects[1].Effect = SPELL_EFFECT_INTERRUPT_CAST;
    unsupported();
    scene.Info->Effects[1].Effect = 0;
    scene.Info->SchoolMask = SPELL_SCHOOL_MASK_FIRE;
    unsupported();
    scene.Info->SchoolMask = SPELL_SCHOOL_MASK_NORMAL;
    scene.Info->DmgClass = SPELL_DAMAGE_CLASS_RANGED;
    unsupported();
    scene.Info->DmgClass = SPELL_DAMAGE_CLASS_MELEE;
    scene.Info->AttributesEx3 |= SPELL_ATTR3_REQUIRES_OFF_HAND_WEAPON;
    unsupported();
    scene.Info->AttributesEx3 &= ~SPELL_ATTR3_REQUIRES_OFF_HAND_WEAPON;
    scene.Info->SpellFamilyName = SPELLFAMILY_WARRIOR;
    scene.Info->SpellFamilyFlags[1] = 0x40;
    unsupported();
    scene.Info->SpellFamilyFlags[1] = 0;
    auto warrior = ObservePveNpcSpellInput(*caster, *scene.Info);
    ASSERT_TRUE(warrior && warrior->WeaponPercentStage);
    EXPECT_EQ(warrior->WeaponPercentStage, first->WeaponPercentStage);
    scene.Info->SpellFamilyName = SPELLFAMILY_GENERIC;
    caster->SetFloatValue(UNIT_FIELD_MAXDAMAGE, std::numeric_limits<float>::quiet_NaN());
    unsupported();
    caster->SetFloatValue(UNIT_FIELD_MAXDAMAGE, 400.0f);
    auto changed = ObservePveNpcSpellInput(*caster, *scene.Info);
    ASSERT_TRUE(changed && changed->WeaponPercentStage);
    EXPECT_EQ(changed->WeaponPercentStage->Maximum, 440u);
    EXPECT_EQ(first->WeaponPercentStage->Maximum, 220u);
    for (auto id : {67725u, 67883u})
    {
        ASSERT_FALSE(sSpellMgr->GetSpellInfo(id));
        auto* special = SpellInfoBuilder()
                            .WithId(id)
                            .WithSchoolMask(SPELL_SCHOOL_MASK_NORMAL)
                            .WithEffect(0, SPELL_EFFECT_WEAPON_PERCENT_DAMAGE)
                            .Build();
        special->DmgClass = SPELL_DAMAGE_CLASS_MELEE;
        special->Effects[0].BasePoints = 109;
        special->Effects[0].DieSides = 1;
        sSpellMgr->SetSpellInfoForTest(id, special);
        struct ReleaseSpecial
        {
            std::uint32_t Id;
            ~ReleaseSpecial() { sSpellMgr->SetSpellInfoForTest(Id, nullptr); }
        } cleanup{id};
        auto input = ObservePveNpcSpellInput(*caster, *special);
        ASSERT_TRUE(input && input->Effects[0]);
        EXPECT_FALSE(input->WeaponPercentStage);
    }
}

TEST_F(PveReadinessRuntimeTest, NpcCombatInputMatchesNativeLevelDiceAndFloatBaseRangesWithoutCasting)
{
    auto* caster = CreateTestCreature(963001, 1, TEST_FACTION_HOSTILE_TO_ALL);
    NpcCombatSpellScene scene(*caster);
    std::uint32_t references = 0;
    for (auto dice : {0, 1, 101, -5})
        for (auto level : {20u, 70u, 80u})
        {
            scene.Info->Effects[0].DieSides = dice;
            scene.Info->Effects[0].RealPointsPerLevel = 2.25f;
            caster->SetLevel(level);
            auto input = ObservePveNpcSpellInput(*caster, *scene.Info);
            ASSERT_TRUE(input && input->Effects[0]);
            EXPECT_EQ(input->Spell, NpcCombatSpellScene::SpellId);
            EXPECT_EQ(input->SchoolMask, SPELL_SCHOOL_MASK_NORMAL);
            EXPECT_EQ(input->DamageClass, SPELL_DAMAGE_CLASS_MELEE);
            for (unsigned sample = 0; sample < 16; ++sample)
            {
                auto native = scene.Info->Effects[0].CalcValue(caster);
                EXPECT_GE(native, input->Effects[0]->Minimum);
                EXPECT_LE(native, input->Effects[0]->Maximum);
                ++references;
            }
        }
    EXPECT_EQ(caster->GetHealth(), 1000u);
    EXPECT_FALSE(caster->IsInCombat());
    EXPECT_EQ(references, 192u);
    RecordProperty("native_npc_spell_base_reference_samples", references);
    RecordProperty("native_npc_spell_actual_casts", 0);
}

TEST_F(PveReadinessRuntimeTest, NpcCombatInputRetainsNonDamageEffectsWithoutCallingThemDamage)
{
    auto* caster = CreateTestCreature(963002, 1, TEST_FACTION_HOSTILE_TO_ALL);
    NpcCombatSpellScene scene(*caster);
    scene.Info->Effects[1].Effect = SPELL_EFFECT_INTERRUPT_CAST;
    scene.Info->Effects[1].BasePoints = 0;
    scene.Info->Effects[1].DieSides = 0;
    auto ring = ObservePveNpcSpellInput(*caster, *scene.Info);
    ASSERT_TRUE(ring && ring->Effects[0] && ring->Effects[1]);
    EXPECT_EQ(ring->Effects[0]->Minimum, 950);
    EXPECT_EQ(ring->Effects[0]->Maximum, 1050);
    EXPECT_EQ(ring->Effects[1]->Effect, SPELL_EFFECT_INTERRUPT_CAST);
    EXPECT_FALSE(ring->Effects[2]);
    scene.Info->Effects[1].Effect = 0;
    scene.Info->Attributes |= SPELL_ATTR0_SCALES_WITH_CREATURE_LEVEL;
    scene.Info->Effects[0].Effect = SPELL_EFFECT_WEAPON_PERCENT_DAMAGE;
    scene.Info->Effects[0].BasePoints = 109;
    scene.Info->Effects[0].DieSides = 1;
    auto strike = ObservePveNpcSpellInput(*caster, *scene.Info);
    ASSERT_TRUE(strike && strike->Effects[0]);
    EXPECT_EQ(strike->Effects[0]->Minimum, 110);
    EXPECT_EQ(strike->Effects[0]->Effect, SPELL_EFFECT_WEAPON_PERCENT_DAMAGE);
    EXPECT_EQ(ring->Effects[0]->Minimum, 950);  // Copied previous input survives current metadata changes.
}

TEST_F(PveReadinessRuntimeTest, NpcCombatInputRejectsUnsafeScalingNumericAndUnsupportedCasterContexts)
{
    auto* caster = CreateTestCreature(963003, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* owner = CreateTestPlayer(963004);
    NpcCombatSpellScene scene(*caster);
    ASSERT_TRUE(ObservePveNpcSpellInput(*caster, *scene.Info));
    caster->SetEntry(0);
    EXPECT_FALSE(ObservePveNpcSpellInput(*caster, *scene.Info));
    caster->SetEntry(1);
    scene.Info->Attributes |= SPELL_ATTR0_SCALES_WITH_CREATURE_LEVEL;
    EXPECT_FALSE(ObservePveNpcSpellInput(*caster, *scene.Info));
    caster->SetLevel(20);
    EXPECT_TRUE(ObservePveNpcSpellInput(*caster, *scene.Info));
    scene.Info->Attributes &= ~SPELL_ATTR0_SCALES_WITH_CREATURE_LEVEL;
    scene.Info->Effects[0].RealPointsPerLevel = std::numeric_limits<float>::infinity();
    EXPECT_FALSE(ObservePveNpcSpellInput(*caster, *scene.Info));
    scene.Info->Effects[0].RealPointsPerLevel = 0.0f;
    scene.Info->Effects[0].BasePoints = std::numeric_limits<std::int32_t>::max();
    scene.Info->Effects[0].DieSides = 0;
    EXPECT_FALSE(ObservePveNpcSpellInput(*caster, *scene.Info));  // Float rounds beyond the signed domain.
    scene.Info->Effects[0].BasePoints = 949;
    scene.Info->Effects[0].DieSides = 101;
    caster->SetOwnerGUID(owner->GetGUID());
    EXPECT_FALSE(ObservePveNpcSpellInput(*caster, *scene.Info));
    caster->SetOwnerGUID(ObjectGuid::Empty);
    caster->SetCharmerGUID(owner->GetGUID());
    EXPECT_FALSE(ObservePveNpcSpellInput(*caster, *scene.Info));
    caster->SetCharmerGUID(ObjectGuid::Empty);
    caster->SetHealth(0);
    EXPECT_FALSE(ObservePveNpcSpellInput(*caster, *scene.Info));
    caster->SetHealth(1000);
    scene.Info->SchoolMask = 128;
    EXPECT_FALSE(ObservePveNpcSpellInput(*caster, *scene.Info));
    scene.Info->SchoolMask = SPELL_SCHOOL_MASK_NORMAL;
    EXPECT_TRUE(ObservePveNpcSpellInput(*caster, *scene.Info));
}

TEST_F(PveReadinessRuntimeTest, NpcCombatEventsCopyActualNativeEventsWithoutChangingTimersRunOnceOrHealth)
{
    auto* caster = CreateTestCreature(963005, 1, TEST_FACTION_HOSTILE_TO_ALL);
    NpcCombatSpellScene scene(*caster);
    auto first = NpcCombatEvent(*caster);
    auto second = NpcCombatEvent(*caster, 2);
    second.event.minMaxRepeat.min = 4500;
    second.event.minMaxRepeat.max = 5000;
    second.event.minMaxRepeat.repeatMin = 8500;
    second.event.minMaxRepeat.repeatMax = 10000;
    second.timer = 4731;
    auto* ai = SupplyNpcCombatEvents(*caster, {first, second});
    ASSERT_TRUE(ai);
    auto const& events = ai->GetScript()->GetEvents();
    ASSERT_EQ(events.size(), 2u);
    ASSERT_TRUE(ObservePveNpcSpellInput(*caster, *scene.Info));
    auto const& diagnostic = events.front();
    SCOPED_TRACE(
        ::testing::Message() << "caster-entry=" << caster->GetEntry() << " event-entry=" << diagnostic.entryOrGuid
                             << " source=" << diagnostic.source_type << " phase=" << caster->GetPhaseMask()
                             << " ai=" << caster->IsAIEnabled << " type=" << diagnostic.event.type
                             << " chance=" << diagnostic.event.event_chance << " flags=" << diagnostic.event.event_flags
                             << " phase-mask=" << diagnostic.event.event_phase_mask << " link=" << diagnostic.link
                             << " action=" << diagnostic.action.type << " spell=" << diagnostic.action.cast.spell
                             << " castflags=" << diagnostic.action.cast.castFlags << " trigger="
                             << diagnostic.action.cast.triggerFlags << " limit=" << diagnostic.action.cast.targetsLimit
                             << " tail=" << diagnostic.action.raw.param5 << ',' << diagnostic.action.raw.param6
                             << " target=" << diagnostic.target.type << " params=" << diagnostic.target.raw.param1
                             << ',' << diagnostic.target.raw.param2 << ',' << diagnostic.target.raw.param3 << ','
                             << diagnostic.target.raw.param4 << " coords=" << diagnostic.target.x << ','
                             << diagnostic.target.y << ',' << diagnostic.target.z << ',' << diagnostic.target.o
                             << " timers=" << diagnostic.event.minMaxRepeat.min << ','
                             << diagnostic.event.minMaxRepeat.max << ',' << diagnostic.event.minMaxRepeat.repeatMin
                             << ',' << diagnostic.event.minMaxRepeat.repeatMax << ',' << diagnostic.timer);
    for (unsigned sample = 0; sample < 100; ++sample)
    {
        auto observed = ObservePveNpcScheduledCasts(*caster, 1);
        ASSERT_TRUE(observed);
        ASSERT_EQ(observed->size(), 2u);
        EXPECT_EQ((*observed)[0].RemainingMs, 2000u);
        EXPECT_EQ((*observed)[0].RepeatMinimumMs, 7000u);
        EXPECT_EQ((*observed)[1].RemainingMs, 4731u);
        EXPECT_EQ((*observed)[1].RepeatMinimumMs, 8500u);
        EXPECT_EQ((*observed)[1].RepeatMaximumMs, 10000u);
        EXPECT_FALSE((*observed)[0].OneShot);
    }
    EXPECT_EQ(events[0].timer, 2000u);
    EXPECT_EQ(events[1].timer, 4731u);
    EXPECT_FALSE(events[0].runOnce);
    EXPECT_FALSE(events[1].runOnce);
    EXPECT_EQ(caster->GetHealth(), 1000u);
    EXPECT_FALSE(caster->IsInCombat());
}

TEST_F(PveReadinessRuntimeTest, NpcCombatEventsRejectUnsupportedSourcesActionsPhasesLinksAndUnknownSpells)
{
    auto* caster = CreateTestCreature(963006, 1, TEST_FACTION_HOSTILE_TO_ALL);
    NpcCombatSpellScene scene(*caster);
    auto* ai = SupplyNpcCombatEvents(*caster, {NpcCombatEvent(*caster)});
    ASSERT_TRUE(ai);
    auto& events = const_cast<SmartAIEventList&>(ai->GetScript()->GetEvents());
    ASSERT_EQ(events.size(), 1u);
    auto original = events.front();
    using Mutation = std::function<void(SmartScriptHolder&)>;
    std::vector<Mutation> changes{[](auto& value) { value.entryOrGuid = 99; },
                                  [](auto& value) { value.source_type = SMART_SCRIPT_TYPE_GAMEOBJECT; },
                                  [](auto& value) { value.event.type = SMART_EVENT_UPDATE_OOC; },
                                  [](auto& value) { value.event.event_phase_mask = 1; },
                                  [](auto& value) { value.event.event_chance = 0; },
                                  [](auto& value) { value.event.event_chance = 101; },
                                  [](auto& value) { value.event.event_flags = SMART_EVENT_FLAG_DONT_RESET; },
                                  [](auto& value) { value.link = 1; },
                                  [](auto& value) { value.action.type = SMART_ACTION_CUSTOM_CAST; },
                                  [](auto& value) { value.action.cast.spell = 999999; },
                                  [](auto& value) { value.action.cast.castFlags = SMARTCAST_TRIGGERED; },
                                  [](auto& value) { value.action.cast.triggerFlags = TRIGGERED_FULL_MASK; },
                                  [](auto& value) { value.action.cast.targetsLimit = 1; },
                                  [](auto& value) { value.target.type = SMART_TARGET_SELF; },
                                  [](auto& value) { value.target.raw.param1 = 1; }};
    for (auto const& change : changes)
    {
        events.front() = original;
        change(events.front());
        EXPECT_FALSE(ObservePveNpcScheduledCasts(*caster, 1));
    }
    events.front() = original;
    EXPECT_TRUE(ObservePveNpcScheduledCasts(*caster, 1));
    EXPECT_FALSE(ObservePveNpcScheduledCasts(*caster, 0));
    EXPECT_FALSE(ObservePveNpcScheduledCasts(*caster, 2));
}

TEST_F(PveReadinessRuntimeTest, NpcCombatEventsBoundTraversalRejectDuplicatesAndDistinguishEmptyFromMissing)
{
    auto* caster = CreateTestCreature(963007, 1, TEST_FACTION_HOSTILE_TO_ALL);
    NpcCombatSpellScene scene(*caster);
    EXPECT_FALSE(ObservePveNpcScheduledCasts(*caster, 1));
    auto* ai = SupplyNpcCombatEvents(*caster, {});
    ASSERT_TRUE(ai);
    auto empty = ObservePveNpcScheduledCasts(*caster, 1);
    ASSERT_TRUE(empty);
    EXPECT_TRUE(empty->empty());
    auto& events = const_cast<SmartAIEventList&>(ai->GetScript()->GetEvents());
    for (std::uint32_t index = 0; index < 128; ++index)
        events.push_back(NpcCombatEvent(*caster, index));
    auto full = ObservePveNpcScheduledCasts(*caster, 1);
    ASSERT_TRUE(full);
    EXPECT_EQ(full->size(), 128u);
    events.push_back(NpcCombatEvent(*caster, 128));
    EXPECT_FALSE(ObservePveNpcScheduledCasts(*caster, 1));
    events.pop_back();
    events.back().event_id = events.front().event_id;
    EXPECT_FALSE(ObservePveNpcScheduledCasts(*caster, 1));
}

TEST_F(PveReadinessRuntimeTest, NpcCombatOpportunitiesUseActualRemainingDelayAndEarliestRepeatedSchedule)
{
    PveNpcScheduledCast cast;
    cast.Input.Spell = 57846;
    cast.InitialMinimumMs = cast.InitialMaximumMs = cast.RemainingMs = 2000;
    cast.RepeatMinimumMs = cast.RepeatMaximumMs = 7000;
    cast.ChancePercent = 100;
    std::vector<std::uint32_t> earliest;
    for (std::uint32_t at = 2000; at <= 120000; at += 7000)
        earliest.push_back(at);
    for (std::uint32_t horizon : {0u, 1999u, 2000u, 8999u, 9000u, 120000u})
    {
        auto observed = CountPveNpcScheduledCastOpportunities(cast, horizon);
        ASSERT_TRUE(observed);
        EXPECT_EQ(*observed, std::count_if(earliest.begin(), earliest.end(), [&](auto at) { return at <= horizon; }));
    }
    EXPECT_EQ(CountPveNpcScheduledCastOpportunities(cast, 120000), 17u);
    cast.RemainingMs = 0;
    EXPECT_EQ(CountPveNpcScheduledCastOpportunities(cast, 0), 1u);
    cast.ChancePercent = 1;
    EXPECT_EQ(CountPveNpcScheduledCastOpportunities(cast, 7000), 2u);  // Upper bound, not expected successes.
    RecordProperty("native_npc_cast_complete_damage_budget", 0);
}

TEST_F(PveReadinessRuntimeTest, NpcCombatOpportunitiesDistinguishOneShotFromPriorProcessedRepeatingEvents)
{
    PveNpcScheduledCast cast;
    cast.Input.Spell = 57846;
    cast.InitialMinimumMs = cast.InitialMaximumMs = cast.RemainingMs = 2000;
    cast.RepeatMinimumMs = cast.RepeatMaximumMs = 7000;
    cast.ChancePercent = 100;
    cast.AlreadyProcessed = true;
    EXPECT_EQ(CountPveNpcScheduledCastOpportunities(cast, 120000), 17u);
    cast.OneShot = true;
    EXPECT_EQ(CountPveNpcScheduledCastOpportunities(cast, 120000), 0u);
    cast.AlreadyProcessed = false;
    cast.RepeatMinimumMs = cast.RepeatMaximumMs = 0;
    EXPECT_EQ(CountPveNpcScheduledCastOpportunities(cast, 120000), 1u);
    cast.OneShot = false;
    EXPECT_FALSE(CountPveNpcScheduledCastOpportunities(cast, 120000));
    cast.RepeatMinimumMs = cast.RepeatMaximumMs = 7000;
    EXPECT_FALSE(CountPveNpcScheduledCastOpportunities(cast, 120001));
    cast.RemainingMs = 2147483648u;
    EXPECT_FALSE(CountPveNpcScheduledCastOpportunities(cast, 120000));
    cast.RemainingMs = 2000;
    cast.InitialMinimumMs = 2001;
    EXPECT_FALSE(CountPveNpcScheduledCastOpportunities(cast, 120000));
}

namespace
{
struct MasterSitActivityConfig
{
    ReadinessRuntimeConfig Enabled;
    decltype(sPlayerbotAIConfig.BotActiveAlone) Alone = sPlayerbotAIConfig.BotActiveAlone;
    decltype(sPlayerbotAIConfig.BotActiveAloneSmartScale) Smart = sPlayerbotAIConfig.BotActiveAloneSmartScale;
    MasterSitActivityConfig()
    {
        sPlayerbotAIConfig.BotActiveAlone = 100;
        sPlayerbotAIConfig.BotActiveAloneSmartScale = false;
    }
    ~MasterSitActivityConfig()
    {
        sPlayerbotAIConfig.BotActiveAlone = Alone;
        sPlayerbotAIConfig.BotActiveAloneSmartScale = Smart;
    }
};
}  // namespace

TEST_F(PveReadinessRuntimeTest, MasterSitCombatDoesNotSeatAStandingBot)
{
    MasterSitActivityConfig config;
    auto* player = CreateTestPlayer(966100);
    auto* master = CreateTestPlayer(966101);
    auto* enemy = CreateTestCreature(966102, 1, TEST_FACTION_HOSTILE_TO_ALL);
    enemy->SetEntry(1);
    enemy->SetLevel(80);
    enemy->SetMaxHealth(1000);
    enemy->SetFullHealth();
    master->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
    for (auto* actor : {player, master})
    {
        actor->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_WARRIOR);
        actor->SetLevel(80);
        actor->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
        actor->SetMaxHealth(1000);
        actor->SetFullHealth();
        actor->GetMotionMaster()->Initialize();
    }
    ASSERT_TRUE(PlayerbotAccess::CanUse(master));
    player->SetMaxHealth(1000);
    player->SetFullHealth();
    player->SetStandState(UNIT_STAND_STATE_STAND);
    master->SetStandState(UNIT_STAND_STATE_SIT);
    auto ai = CreateAi(player);
    ai->SetMaster(master);
    ASSERT_EQ(ai->GetMaster(), master);
    ai->ClearStrategies(BOT_STATE_NON_COMBAT);
    ai->ClearStrategies(BOT_STATE_COMBAT);
    ai->ChangeEngine(BOT_STATE_COMBAT);
    player->SetInCombatWith(enemy);
    enemy->SetInCombatWith(player);
    ASSERT_TRUE(player->IsInCombat());
    ASSERT_TRUE(ai->AllowActivity(ALL_ACTIVITY, true));
    ai->SetNextCheckDelay(0);
    ai->DoNextAction();
    EXPECT_TRUE(player->IsStandState());
    EXPECT_TRUE(master->IsSitState());
    // Establish the internal combat state before supplying an already-running action delay.
    player->SetStandState(UNIT_STAND_STATE_STAND);
    ai->UpdateAI(1, false);
    ai->SetNextCheckDelay(30000);
    player->SetStandState(UNIT_STAND_STATE_SIT);
    ASSERT_FALSE(ai->CanUpdateAI());
    ai->UpdateAI(1, false);
    EXPECT_TRUE(player->IsStandState());
    EXPECT_FALSE(ai->CanUpdateAI());
    EXPECT_TRUE(master->IsSitState());
    RecordProperty("native_master_sit_combat_supplied_action_delay_ms", 30000);
    RecordProperty("native_master_sit_combat_automatic_master_changes", 0);
}

TEST_F(PveReadinessRuntimeTest, MasterSitPeacefulPoseMirroringRemainsAvailable)
{
    MasterSitActivityConfig config;
    auto* player = CreateTestPlayer(966103);
    auto* master = CreateTestPlayer(966104);
    master->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
    for (auto* actor : {player, master})
    {
        actor->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_WARRIOR);
        actor->SetLevel(80);
        actor->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
        actor->SetMaxHealth(1000);
        actor->SetFullHealth();
        actor->GetMotionMaster()->Initialize();
    }
    ASSERT_TRUE(PlayerbotAccess::CanUse(master));
    player->SetMaxHealth(1000);
    player->SetFullHealth();
    player->SetStandState(UNIT_STAND_STATE_STAND);
    master->SetStandState(UNIT_STAND_STATE_SIT);
    auto ai = CreateAi(player);
    ai->SetMaster(master);
    ASSERT_EQ(ai->GetMaster(), master);
    ai->ClearStrategies(BOT_STATE_NON_COMBAT);
    ai->ClearStrategies(BOT_STATE_COMBAT);
    ai->ChangeEngine(BOT_STATE_NON_COMBAT);
    ASSERT_FALSE(player->IsInCombat());
    ASSERT_FALSE(master->IsInCombat());
    ASSERT_TRUE(ai->AllowActivity(ALL_ACTIVITY, true));
    ai->SetNextCheckDelay(0);
    ai->DoNextAction();
    EXPECT_TRUE(player->IsSitState());
    master->SetStandState(UNIT_STAND_STATE_STAND);
    ai->SetNextCheckDelay(0);
    ai->DoNextAction();
    EXPECT_TRUE(player->IsStandState());
    RecordProperty("native_master_sit_peaceful_pose_controls", 2);
}

TEST_F(PveReadinessRuntimeTest, MasterSitCombatWakePreservesHumanLostControlAndQuietRestPoses)
{
    MasterSitActivityConfig config;
    for (unsigned mode = 0; mode < 4; ++mode)
    {
        auto* player = CreateTestPlayer(966200 + mode * 3);
        auto* master = CreateTestPlayer(966201 + mode * 3);
        auto* enemy = CreateTestCreature(966202 + mode * 3, 1, TEST_FACTION_HOSTILE_TO_ALL);
        enemy->SetEntry(1);
        enemy->SetLevel(80);
        enemy->SetMaxHealth(1000);
        enemy->SetFullHealth();
        master->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
        for (auto* actor : {player, master})
        {
            actor->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_WARRIOR);
            actor->SetLevel(80);
            actor->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
            actor->SetMaxHealth(1000);
            actor->SetFullHealth();
            actor->GetMotionMaster()->Initialize();
        }
        auto ai = CreateAi(player);
        ai->SetMaster(master);
        ASSERT_EQ(ai->GetMaster(), master);
        master->SetStandState(UNIT_STAND_STATE_SIT);
        ai->ClearStrategies(BOT_STATE_NON_COMBAT);
        ai->ClearStrategies(BOT_STATE_COMBAT);
        ai->ChangeEngine(mode == 3 ? BOT_STATE_NON_COMBAT : BOT_STATE_COMBAT);
        if (mode != 3)
        {
            player->SetInCombatWith(enemy);
            enemy->SetInCombatWith(player);
        }
        ASSERT_TRUE(ai->AllowActivity(ALL_ACTIVITY, true));
        ai->UpdateAI(1, false);
        if (mode == 0)
            player->AddUnitState(UNIT_STATE_STUNNED);
        if (mode == 2)
            player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        auto pose = mode == 1 ? UNIT_STAND_STATE_SLEEP : UNIT_STAND_STATE_SIT;
        player->SetStandState(pose);
        ai->SetNextCheckDelay(30000);
        ASSERT_FALSE(ai->CanUpdateAI());
        ai->UpdateAI(1, false);
        EXPECT_EQ(static_cast<unsigned>(player->getStandState()), static_cast<unsigned>(pose)) << mode;
        EXPECT_FALSE(ai->CanUpdateAI()) << mode;
        EXPECT_TRUE(master->IsSitState()) << mode;
        player->ClearUnitState(UNIT_STATE_STUNNED);
    }
    RecordProperty("native_master_sit_preserved_pose_controls", 4);
}

TEST_F(PveReadinessRuntimeTest, NpcDirectSpellUsesNativeRankPercentAndSpellTakenInsteadOfMeleeTaken)
{
    auto* caster = CreateTestCreature(981200, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(981201);
    NpcDirectSpellScene scene(*caster, *recipient);
    ON_CALL(*GetWorldMock(), getRate(RATE_CREATURE_NORMAL_SPELLDAMAGE)).WillByDefault(::testing::Return(1.25f));
    ASSERT_FLOAT_EQ(caster->GetSpellDamageMod(CREATURE_ELITE_NORMAL), 1.25f);
    ASSERT_TRUE(scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_PERCENT_DONE, 20, SPELL_SCHOOL_MASK_NORMAL));
    ASSERT_TRUE(scene.AddAura(*recipient, SPELL_AURA_MOD_DAMAGE_PERCENT_TAKEN, -20, SPELL_SCHOOL_MASK_NORMAL));
    ASSERT_TRUE(scene.AddAura(*recipient, SPELL_AURA_MOD_MELEE_DAMAGE_TAKEN_PCT, -50));
    auto result = scene.Observe();
    ASSERT_TRUE(result);
    EXPECT_EQ(result->Base.Minimum, 950);
    EXPECT_EQ(result->Base.Maximum, 1050);
    EXPECT_EQ(result->Done, (std::array<std::uint32_t, 2>{1425, 1575}));
    EXPECT_EQ(result->Taken, (std::array<std::uint32_t, 2>{1140, 1260}));
    unsigned references = 0;
    for (std::uint32_t amount = 950; amount <= 1050; ++amount)
    {
        auto done = caster->SpellDamageBonusDone(recipient, scene.Spell.Info, amount, SPELL_DIRECT_DAMAGE, 0);
        auto taken = recipient->SpellDamageBonusTaken(caster, scene.Spell.Info, done, SPELL_DIRECT_DAMAGE);
        EXPECT_GE(done, result->Done[0]);
        EXPECT_LE(done, result->Done[1]);
        EXPECT_GE(taken, result->Taken[0]);
        EXPECT_LE(taken, result->Taken[1]);
        ++references;
    }
    EXPECT_EQ(references, 101u);
}

TEST_F(PveReadinessRuntimeTest, NpcDirectSpellUsesStrongestNativeMechanicPairAndDoesNotConsumeChargedAuras)
{
    auto* caster = CreateTestCreature(981202, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(981203);
    NpcDirectSpellScene scene(*caster, *recipient);
    scene.Spell.Info->Mechanic = MECHANIC_STUN;
    auto* charged = scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_PERCENT_DONE, 20, SPELL_SCHOOL_MASK_NORMAL, 2);
    ASSERT_TRUE(charged);
    ASSERT_TRUE(scene.AddAura(*recipient, SPELL_AURA_MOD_MECHANIC_DAMAGE_TAKEN_PERCENT, 25, MECHANIC_STUN));
    ASSERT_TRUE(scene.AddAura(*recipient, SPELL_AURA_MOD_MECHANIC_DAMAGE_TAKEN_PERCENT, 40, MECHANIC_STUN));
    ASSERT_TRUE(scene.AddAura(*recipient, SPELL_AURA_MOD_MECHANIC_DAMAGE_TAKEN_PERCENT, -10, MECHANIC_STUN));
    ASSERT_TRUE(scene.AddAura(*recipient, SPELL_AURA_MOD_MECHANIC_DAMAGE_TAKEN_PERCENT, -20, MECHANIC_STUN));
    auto result = scene.Observe();
    ASSERT_TRUE(result);
    auto health = recipient->GetHealth();
    auto mana = recipient->GetPower(POWER_MANA);
    auto charges = charged->GetCharges();
    for (std::uint32_t amount = 950; amount <= 1050; ++amount)
    {
        auto copy = scene.Observe();
        ASSERT_TRUE(copy);
        EXPECT_EQ(*copy, *result);
        auto done = caster->SpellDamageBonusDone(recipient, scene.Spell.Info, amount, SPELL_DIRECT_DAMAGE, 0);
        auto taken = recipient->SpellDamageBonusTaken(caster, scene.Spell.Info, done, SPELL_DIRECT_DAMAGE);
        EXPECT_GE(taken, result->Taken[0]);
        EXPECT_LE(taken, result->Taken[1]);
        EXPECT_EQ(recipient->GetHealth(), health);
        EXPECT_EQ(recipient->GetPower(POWER_MANA), mana);
        EXPECT_EQ(charged->GetCharges(), charges);
    }
    EXPECT_EQ(charges, 2);
}

TEST_F(PveReadinessRuntimeTest, NpcDirectSpellKeepsUnsupportedFlatBonusesUnknownButHonorsOriginalIgnoreCaster)
{
    auto* caster = CreateTestCreature(981204, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(981205);
    NpcDirectSpellScene scene(*caster, *recipient);
    ASSERT_TRUE(scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_DONE, 10, SPELL_SCHOOL_MASK_NORMAL));
    EXPECT_FALSE(scene.Observe());
    scene.Spell.Info->AttributesEx3 |= SPELL_ATTR3_IGNORE_CASTER_MODIFIERS;
    auto ignored = scene.Observe();
    ASSERT_TRUE(ignored);
    EXPECT_EQ(ignored->Done, (std::array<std::uint32_t, 2>{950, 1050}));
    EXPECT_EQ(ignored->Taken, ignored->Done);
    ASSERT_TRUE(scene.AddAura(*recipient, SPELL_AURA_MOD_DAMAGE_TAKEN, -10, SPELL_SCHOOL_MASK_NORMAL));
    EXPECT_FALSE(scene.Observe());
}

TEST_F(PveReadinessRuntimeTest, NpcDirectSpellRejectsInvalidSourceFamilyMechanicsAndNumericBudgetBeforeNativeMath)
{
    auto* caster = CreateTestCreature(981206, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(981207);
    NpcDirectSpellScene scene(*caster, *recipient);
    ASSERT_TRUE(scene.Observe());
    scene.Spell.Info->SpellFamilyName = SPELLFAMILY_MAGE;
    EXPECT_FALSE(scene.Observe());
    scene.Spell.Info->SpellFamilyName = SPELLFAMILY_GENERIC;
    scene.Spell.Info->Mechanic = static_cast<Mechanics>(64);
    EXPECT_FALSE(scene.Observe());
    scene.Spell.Info->Mechanic = MECHANIC_NONE;
    recipient->SetPhaseMask(2, false);
    EXPECT_FALSE(scene.Observe());
    recipient->SetPhaseMask(1, false);
    auto* excessive = scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_PERCENT_DONE,
                                    std::numeric_limits<std::int32_t>::max(), SPELL_SCHOOL_MASK_NORMAL);
    ASSERT_TRUE(excessive);
    EXPECT_FALSE(scene.Observe());
    excessive->GetEffect(EFFECT_0)->SetAmount(20);
    ASSERT_TRUE(scene.Observe());
    scene.Spell.Info->Effects[0].BasePoints = std::numeric_limits<std::int32_t>::max();
    EXPECT_FALSE(scene.Observe());
    scene.Spell.Info->Effects[0].BasePoints = 949;
}

TEST_F(PveReadinessRuntimeTest, NpcDirectSpellRejectsMalformedMechanicAuraAndCheatDeathWithoutReadingItsRating)
{
    auto* caster = CreateTestCreature(981208, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(981209);
    NpcDirectSpellScene scene(*caster, *recipient);
    auto* mechanics = scene.AddAura(*recipient, SPELL_AURA_MOD_MECHANIC_DAMAGE_TAKEN_PERCENT, 10, MECHANIC_STUN);
    ASSERT_TRUE(mechanics);
    auto* info = const_cast<SpellInfo*>(mechanics->GetSpellInfo());
    ASSERT_TRUE(info);
    info->Effects[0].MiscValue = 64;
    EXPECT_FALSE(scene.Observe());
    info->Effects[0].MiscValue = MECHANIC_STUN;
    auto* dummy = scene.AddAura(*recipient, SPELL_AURA_DUMMY, -90, SPELL_SCHOOL_MASK_NORMAL);
    ASSERT_TRUE(dummy);
    auto* dummyInfo = const_cast<SpellInfo*>(dummy->GetSpellInfo());
    ASSERT_TRUE(dummyInfo);
    auto icon = dummyInfo->SpellIconID;
    dummyInfo->SpellIconID = 2109;
    EXPECT_FALSE(scene.Observe());
    dummyInfo->SpellIconID = icon;
    EXPECT_TRUE(scene.Observe());
}

namespace
{
void CheckNpcBasicMeleeReferences(Creature& caster, Player& recipient, PveNpcMeleeTakenStage const& stage)
{
    ASSERT_TRUE(stage.IsConsistent());
    ASSERT_TRUE(stage.Input.IsConsistent());
    auto const& raw = stage.Input.Input;
    for (std::uint64_t sample = 0; sample < 16; ++sample)
    {
        auto amount = raw.Minimum + static_cast<std::uint32_t>((raw.Maximum - raw.Minimum) * sample / 15);
        auto done = caster.MeleeDamageBonusDone(&recipient, amount, BASE_ATTACK, nullptr);
        auto taken = recipient.MeleeDamageBonusTaken(&caster, done, BASE_ATTACK, nullptr);
        EXPECT_GE(done, stage.Input.Minimum);
        EXPECT_LE(done, stage.Input.Maximum);
        EXPECT_GE(taken, stage.Minimum);
        EXPECT_LE(taken, stage.Maximum);
    }
}
}  // namespace

TEST_F(PveReadinessRuntimeTest, NpcBasicMeleeUsesDirectNativeRollAndCurrentFlatAttackPowerAndTakenBonuses)
{
    auto* caster = CreateTestCreature(964400, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(964401);
    NpcMeleeDoneScene scene(*caster, *recipient);
    caster->SetFloatValue(UNIT_FIELD_MINDAMAGE, 10.25f);
    caster->SetFloatValue(UNIT_FIELD_MAXDAMAGE, 40.75f);
    ASSERT_TRUE(scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_DONE_CREATURE, 100, 1u << (CREATURE_TYPE_HUMANOID - 1)));
    ASSERT_TRUE(
        scene.AddAura(*caster, SPELL_AURA_MOD_MELEE_ATTACK_POWER_VERSUS, 140, 1u << (CREATURE_TYPE_HUMANOID - 1)));
    ASSERT_TRUE(scene.AddAura(*recipient, SPELL_AURA_MELEE_ATTACK_POWER_ATTACKER_BONUS, 70));
    ASSERT_TRUE(scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_DONE_VERSUS, 25, 1u << (CREATURE_TYPE_HUMANOID - 1)));
    ASSERT_TRUE(scene.AddAura(*recipient, SPELL_AURA_MOD_DAMAGE_TAKEN, 4, SPELL_SCHOOL_MASK_NORMAL));
    ASSERT_TRUE(scene.AddAura(*recipient, SPELL_AURA_MOD_MELEE_DAMAGE_TAKEN, 3));
    ASSERT_TRUE(scene.AddAura(*recipient, SPELL_AURA_MOD_DAMAGE_PERCENT_TAKEN, -20, SPELL_SCHOOL_MASK_NORMAL));
    ASSERT_TRUE(scene.AddAura(*recipient, SPELL_AURA_MOD_MELEE_DAMAGE_TAKEN_PCT, -25));
    auto observed = ObservePveNpcBasicMeleeDamageStage(*caster, *recipient);
    ASSERT_TRUE(observed);
    EXPECT_EQ(observed->Input.Input, (PveNpcWeaponPercentStage{10, 40}));
    EXPECT_EQ(observed->Input.FlatBenefit, 130);
    EXPECT_FLOAT_EQ(observed->Input.Multiplier, 1.25f);
    EXPECT_EQ(observed->Input.Minimum, 175u);
    EXPECT_EQ(observed->Input.Maximum, 212u);
    EXPECT_EQ(observed->FlatBenefit, 7);
    EXPECT_FLOAT_EQ(observed->Multiplier, 0.6f);
    EXPECT_EQ(observed->Minimum, 109u);
    EXPECT_EQ(observed->Maximum, 131u);
    CheckNpcBasicMeleeReferences(*caster, *recipient, *observed);
    RecordProperty("native_npc_basic_melee_bonus_reference_samples", 16);
}

TEST_F(PveReadinessRuntimeTest, NpcBasicMeleeKeepsSpellSpecificModifiersSeparateFromWhiteSwings)
{
    auto* caster = CreateTestCreature(964402, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(964403);
    NpcMeleeDoneScene scene(*caster, *recipient);
    ASSERT_TRUE(scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_DONE_VERSUS, 25, 1u << (CREATURE_TYPE_HUMANOID - 1)));
    auto white = ObservePveNpcBasicMeleeDamageStage(*caster, *recipient);
    ASSERT_TRUE(white);
    ASSERT_TRUE(scene.AddAura(*recipient, SPELL_AURA_MOD_DAMAGE_FROM_CASTER, 50, 0, 0, caster));
    ASSERT_TRUE(scene.AddAura(*recipient, SPELL_AURA_MOD_MECHANIC_DAMAGE_TAKEN_PERCENT, 100, MECHANIC_INTERRUPT));
    scene.Spell.Info->Mechanic = MECHANIC_INTERRUPT;
    scene.Spell.Info->AttributesEx3 |= SPELL_ATTR3_IGNORE_CASTER_MODIFIERS;
    EXPECT_EQ(ObservePveNpcBasicMeleeDamageStage(*caster, *recipient), white);
    auto spellDone = ObservePveNpcMeleeDoneStage(*caster, *recipient, *scene.Spell.Info, scene.Weapon());
    ASSERT_TRUE(spellDone);
    EXPECT_FLOAT_EQ(spellDone->Multiplier, 1.0f);
    EXPECT_FLOAT_EQ(white->Input.Multiplier, 1.25f);
    auto spellTaken = ObservePveNpcMeleeTakenStage(*caster, *recipient, *scene.Spell.Info, *spellDone);
    ASSERT_TRUE(spellTaken);
    EXPECT_FLOAT_EQ(spellTaken->Multiplier, 3.0f);
    EXPECT_FLOAT_EQ(white->Multiplier, 1.0f);
    CheckNpcBasicMeleeReferences(*caster, *recipient, *white);
    RecordProperty("native_npc_basic_melee_bonus_reference_samples", 16);
}

TEST_F(PveReadinessRuntimeTest, NpcBasicMeleePreservesZeroEarlyReturnsAndDirectLargeWeaponRounding)
{
    auto* caster = CreateTestCreature(964404, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(964405);
    NpcMeleeDoneScene scene(*caster, *recipient);
    caster->SetFloatValue(UNIT_FIELD_MINDAMAGE, -1.0f);
    caster->SetFloatValue(UNIT_FIELD_MAXDAMAGE, 10.75f);
    ASSERT_TRUE(scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_DONE_CREATURE, -5, 1u << (CREATURE_TYPE_HUMANOID - 1)));
    ASSERT_TRUE(scene.AddAura(*recipient, SPELL_AURA_MOD_MELEE_DAMAGE_TAKEN, 7));
    auto zero = ObservePveNpcBasicMeleeDamageStage(*caster, *recipient);
    ASSERT_TRUE(zero);
    EXPECT_EQ(zero->Input.Input, (PveNpcWeaponPercentStage{0, 10}));
    EXPECT_EQ(zero->Minimum, 0u);
    EXPECT_EQ(zero->Maximum, 12u);
    CheckNpcBasicMeleeReferences(*caster, *recipient, *zero);
    caster->SetFloatValue(UNIT_FIELD_MINDAMAGE, 16777218.0f);
    caster->SetFloatValue(UNIT_FIELD_MAXDAMAGE, 16777218.0f);
    auto large = ObservePveNpcBasicMeleeDamageStage(*caster, *recipient);
    ASSERT_TRUE(large);
    EXPECT_EQ(large->Input.Input.Minimum, 16777218u);
    EXPECT_EQ(large->Input.Input.Maximum, 16777218u);
    CheckNpcBasicMeleeReferences(*caster, *recipient, *large);
    caster->SetFloatValue(UNIT_FIELD_MINDAMAGE, 40.75f);
    caster->SetFloatValue(UNIT_FIELD_MAXDAMAGE, 10.25f);
    auto swapped = ObservePveNpcBasicMeleeDamageStage(*caster, *recipient);
    ASSERT_TRUE(swapped);
    EXPECT_EQ(swapped->Input.Input, (PveNpcWeaponPercentStage{10, 40}));
    CheckNpcBasicMeleeReferences(*caster, *recipient, *swapped);
    RecordProperty("native_npc_basic_melee_bonus_reference_samples", 48);
}

TEST_F(PveReadinessRuntimeTest, NpcBasicMeleeRejectsUnsafeRawRangesCurrentSourcesAndNativeNumericInputs)
{
    auto* caster = CreateTestCreature(964406, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(964407);
    NpcMeleeDoneScene scene(*caster, *recipient);
    ASSERT_TRUE(ObservePveNpcBasicMeleeDamageStage(*caster, *recipient));
    for (float value : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
                        std::numeric_limits<float>::max(), 2147483648.0f})
    {
        caster->SetFloatValue(UNIT_FIELD_MAXDAMAGE, value);
        EXPECT_FALSE(ObservePveNpcBasicMeleeDamageStage(*caster, *recipient));
    }
    caster->SetFloatValue(UNIT_FIELD_MAXDAMAGE, 40.0f);
    recipient->SetPhaseMask(2, false);
    EXPECT_FALSE(ObservePveNpcBasicMeleeDamageStage(*caster, *recipient));
    recipient->SetPhaseMask(1, false);
    recipient->SetHealth(0);
    EXPECT_FALSE(ObservePveNpcBasicMeleeDamageStage(*caster, *recipient));
    recipient->SetHealth(1000);
    auto* ap = scene.AddAura(*recipient, SPELL_AURA_MELEE_ATTACK_POWER_ATTACKER_BONUS, 140);
    ASSERT_TRUE(ap);
    caster->m_modAttackSpeedPct[BASE_ATTACK] = 0.0f;
    EXPECT_FALSE(ObservePveNpcBasicMeleeDamageStage(*caster, *recipient));
    caster->m_modAttackSpeedPct[BASE_ATTACK] = 1.0f;
    auto* flat = scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_DONE_CREATURE, 0, 1u << (CREATURE_TYPE_HUMANOID - 1));
    ASSERT_TRUE(flat);
    flat->GetEffect(EFFECT_0)->SetAmount(std::numeric_limits<std::int32_t>::min());
    EXPECT_FALSE(ObservePveNpcBasicMeleeDamageStage(*caster, *recipient));
    flat->GetEffect(EFFECT_0)->SetAmount(0);
    ASSERT_TRUE(ObservePveNpcBasicMeleeDamageStage(*caster, *recipient));
    ASSERT_TRUE(scene.AddAura(*caster, SPELL_AURA_OVERRIDE_CLASS_SCRIPTS, 10, 7277));
    EXPECT_FALSE(ObservePveNpcBasicMeleeDamageStage(*caster, *recipient));
}

TEST_F(PveReadinessRuntimeTest, NpcBasicMeleeObservationRetainsChargesAttackTimersHealthAndPower)
{
    auto* caster = CreateTestCreature(964408, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(964409);
    NpcMeleeDoneScene scene(*caster, *recipient);
    auto* aura = scene.AddAura(*caster, SPELL_AURA_MOD_DAMAGE_DONE_VERSUS, 25, 1u << (CREATURE_TYPE_HUMANOID - 1), 1);
    ASSERT_TRUE(aura);
    caster->resetAttackTimer(BASE_ATTACK);
    auto timer = caster->getAttackTimer(BASE_ATTACK);
    auto health = recipient->GetHealth();
    auto mana = recipient->GetPower(POWER_MANA);
    auto expected = ObservePveNpcBasicMeleeDamageStage(*caster, *recipient);
    ASSERT_TRUE(expected);
    for (unsigned repeat = 0; repeat < 100; ++repeat)
    {
        EXPECT_EQ(ObservePveNpcBasicMeleeDamageStage(*caster, *recipient), expected);
        EXPECT_EQ(aura->GetCharges(), 1u);
        EXPECT_EQ(caster->getAttackTimer(BASE_ATTACK), timer);
        EXPECT_EQ(caster->GetHealth(), 1000u);
        EXPECT_EQ(recipient->GetHealth(), health);
        EXPECT_EQ(recipient->GetPower(POWER_MANA), mana);
        EXPECT_FALSE(caster->GetCurrentSpell(CURRENT_GENERIC_SPELL));
        EXPECT_FALSE(caster->IsInCombat());
    }
    RecordProperty("native_npc_basic_melee_read_only_observations", 100);
    RecordProperty("native_npc_basic_melee_production_capacity_granted", 0);
}

TEST_F(PveReadinessRuntimeTest, NpcPhysicalCriticalStagesKeepNativeIntegerPercentAdditionAndNegativeCancellation)
{
    unsigned references = 0;
    for (auto path : {PveNpcPhysicalCriticalPath::BasicMelee, PveNpcPhysicalCriticalPath::MeleeSpell})
        for (float percent : {0.0f, 10.0f, 33.3f, 100.0f})
        {
            auto stage = PreviewPveNpcPhysicalCriticalStage(path, {0, 100}, percent);
            ASSERT_TRUE(stage && stage->IsConsistent());
            for (std::uint32_t value = 0; value <= 100; ++value)
            {
                auto native = value * 2u;
                AddPct(native, percent);
                EXPECT_GE(native, stage->Minimum);
                EXPECT_LE(native, stage->Maximum);
                ++references;
            }
        }
    for (auto range : {PveNpcWeaponPercentStage{0, 100}, PveNpcWeaponPercentStage{16777210, 16777250}})
        for (float percent : {-25.0f, -99.5f})
        {
            auto stage = PreviewPveNpcPhysicalCriticalStage(PveNpcPhysicalCriticalPath::MeleeSpell, range, percent);
            ASSERT_TRUE(stage && stage->IsConsistent());
            for (auto value = range.Minimum; value <= range.Maximum; ++value)
            {
                auto native = static_cast<std::int32_t>(value) * 2;
                AddPct(native, percent);
                ASSERT_GE(native, 0);
                EXPECT_GE(static_cast<std::uint32_t>(native), stage->Minimum);
                EXPECT_LE(static_cast<std::uint32_t>(native), stage->Maximum);
                ++references;
            }
        }
    EXPECT_EQ(references, 1092u);
    EXPECT_FALSE(PreviewPveNpcPhysicalCriticalStage(PveNpcPhysicalCriticalPath::MeleeSpell, {0, 256}, -25.0f));
    RecordProperty("native_npc_physical_critical_integer_reference_samples", references);
}

TEST_F(PveReadinessRuntimeTest, NpcPhysicalCriticalObserverSeparatesWhiteSchoolMultiplierAndSpellSchoolSum)
{
    auto* caster = CreateTestCreature(964500, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(964501);
    NpcMeleeDoneScene scene(*caster, *recipient);
    NpcCriticalNativeRecipient nativeRecipient(*recipient);
    ASSERT_EQ(recipient->getClass(), CLASS_WARRIOR);
    ASSERT_EQ(recipient->GetSkillValue(SKILL_DEFENSE), 400u);
    ASSERT_TRUE(scene.AddAura(*caster, SPELL_AURA_MOD_CRIT_DAMAGE_BONUS, 50, SPELL_SCHOOL_MASK_NORMAL));
    ASSERT_TRUE(scene.AddAura(*caster, SPELL_AURA_MOD_CRIT_DAMAGE_BONUS, 25, SPELL_SCHOOL_MASK_NORMAL));
    ASSERT_TRUE(scene.AddAura(*recipient, SPELL_AURA_MOD_ATTACKER_MELEE_CRIT_DAMAGE, 10));
    ASSERT_TRUE(scene.AddAura(*caster, SPELL_AURA_MOD_CRIT_PERCENT_VERSUS, 5, 1u << (CREATURE_TYPE_HUMANOID - 1)));
    auto white = ObservePveNpcPhysicalCriticalStage(*caster, *recipient, {101, 101});
    auto spell = ObservePveNpcPhysicalCriticalStage(*caster, *recipient, {101, 101}, scene.Spell.Info);
    ASSERT_TRUE(white && spell);
    EXPECT_FLOAT_EQ(white->ModifierPercent, 102.5f);
    EXPECT_FLOAT_EQ(spell->ModifierPercent, 90.0f);
    EXPECT_EQ(white->Minimum, 409u);
    EXPECT_EQ(spell->Minimum, 383u);
    scene.Spell.Info->SpellFamilyName = SPELLFAMILY_WARRIOR;
    EXPECT_EQ(ObservePveNpcPhysicalCriticalStage(*caster, *recipient, {101, 101}, scene.Spell.Info), spell);
    caster->SetFloatValue(UNIT_FIELD_MINDAMAGE, 101.0f);
    caster->SetFloatValue(UNIT_FIELD_MAXDAMAGE, 101.0f);
    recipient->SetArmor(0);
    ASSERT_EQ(recipient->GetShieldBlockValue(), 0u);
    ASSERT_FALSE(caster->CanApplyResilience());
    unsigned criticalReferences = 0;
    for (unsigned sample = 0; sample < 32; ++sample)
    {
        CalcDamageInfo native{};
        caster->CalculateMeleeDamage(recipient, &native, BASE_ATTACK, true);
        if (native.hitOutCome == MELEE_HIT_CRIT)
        {
            EXPECT_EQ(native.damages[0].damage, white->Minimum);
            ++criticalReferences;
        }
    }
    EXPECT_GT(criticalReferences, 0u);
    SpellNonMeleeDamage native(caster, recipient, scene.Spell.Info, SPELL_SCHOOL_MASK_NORMAL);
    caster->CalculateSpellDamageTaken(&native, 101, scene.Spell.Info, BASE_ATTACK, true);
    EXPECT_EQ(native.damage, spell->Minimum);
    EXPECT_EQ(native.blocked, 0u);
    EXPECT_EQ(recipient->GetHealth(), 1000u);
    RecordProperty("native_npc_white_critical_calculation_references", criticalReferences);
    RecordProperty("native_npc_melee_spell_critical_calculation_references", 1);
}

TEST_F(PveReadinessRuntimeTest, NpcPhysicalCriticalNegativeUnsignedConversionStaysUnknownWhileSignedSpellMatches)
{
    auto* caster = CreateTestCreature(964502, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(964503);
    NpcMeleeDoneScene scene(*caster, *recipient);
    NpcCriticalNativeRecipient nativeRecipient(*recipient);
    ASSERT_EQ(recipient->getClass(), CLASS_WARRIOR);
    ASSERT_EQ(recipient->GetSkillValue(SKILL_DEFENSE), 400u);
    ASSERT_TRUE(scene.AddAura(*recipient, SPELL_AURA_MOD_ATTACKER_MELEE_CRIT_DAMAGE, -25));
    EXPECT_FALSE(ObservePveNpcPhysicalCriticalStage(*caster, *recipient, {101, 101}));
    auto spell = ObservePveNpcPhysicalCriticalStage(*caster, *recipient, {101, 101}, scene.Spell.Info);
    ASSERT_TRUE(spell);
    EXPECT_EQ(spell->Minimum, 152u);  // 202 + trunc(-50.5), not trunc(202 * .75).
    recipient->SetArmor(0);
    ASSERT_EQ(recipient->GetShieldBlockValue(), 0u);
    SpellNonMeleeDamage native(caster, recipient, scene.Spell.Info, SPELL_SCHOOL_MASK_NORMAL);
    caster->CalculateSpellDamageTaken(&native, 101, scene.Spell.Info, BASE_ATTACK, true);
    EXPECT_EQ(native.damage, spell->Minimum);
    EXPECT_EQ(native.damage, 152u);
    RecordProperty("native_npc_signed_negative_critical_calculation_references", 1);
}

TEST_F(PveReadinessRuntimeTest, NpcPhysicalCriticalStageRejectsUnsafeConversionsForeignSourcesAndNumericAuras)
{
    auto path = PveNpcPhysicalCriticalPath::BasicMelee;
    EXPECT_FALSE(PreviewPveNpcPhysicalCriticalStage(path, {40, 10}, 0));
    EXPECT_FALSE(PreviewPveNpcPhysicalCriticalStage(path, {0, 1073741824u}, 0));
    EXPECT_FALSE(PreviewPveNpcPhysicalCriticalStage(path, {1, 2}, std::numeric_limits<float>::quiet_NaN()));
    EXPECT_FALSE(PreviewPveNpcPhysicalCriticalStage(path, {1, 2}, std::numeric_limits<float>::infinity()));
    EXPECT_FALSE(PreviewPveNpcPhysicalCriticalStage(path, {1, 2}, std::numeric_limits<float>::max()));
    EXPECT_FALSE(PreviewPveNpcPhysicalCriticalStage(static_cast<PveNpcPhysicalCriticalPath>(2), {1, 2}, 0));
    EXPECT_FALSE(PreviewPveNpcPhysicalCriticalStage(PveNpcPhysicalCriticalPath::MeleeSpell, {10, 20}, -200));
    auto* caster = CreateTestCreature(964504, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(964505);
    NpcMeleeDoneScene scene(*caster, *recipient);
    ASSERT_TRUE(ObservePveNpcPhysicalCriticalStage(*caster, *recipient, {101, 101}, scene.Spell.Info));
    recipient->SetPhaseMask(2, false);
    EXPECT_FALSE(ObservePveNpcPhysicalCriticalStage(*caster, *recipient, {101, 101}, scene.Spell.Info));
    recipient->SetPhaseMask(1, false);
    ++scene.Spell.Info->Id;
    EXPECT_FALSE(ObservePveNpcPhysicalCriticalStage(*caster, *recipient, {101, 101}, scene.Spell.Info));
    --scene.Spell.Info->Id;
    scene.Spell.Info->DmgClass = SPELL_DAMAGE_CLASS_MAGIC;
    EXPECT_FALSE(ObservePveNpcPhysicalCriticalStage(*caster, *recipient, {101, 101}, scene.Spell.Info));
    scene.Spell.Info->DmgClass = SPELL_DAMAGE_CLASS_MELEE;
    scene.Spell.Info->SpellFamilyName = SPELLFAMILY_HUNTER;
    scene.Spell.Info->SpellFamilyFlags[2] |= 0x00004000;
    EXPECT_FALSE(ObservePveNpcPhysicalCriticalStage(*caster, *recipient, {101, 101}, scene.Spell.Info));
    scene.Spell.Info->SpellFamilyFlags[2] &= ~0x00004000u;
    scene.Spell.Info->SpellFamilyName = SPELLFAMILY_GENERIC;
    auto* aura = scene.AddAura(*caster, SPELL_AURA_MOD_CRIT_PERCENT_VERSUS, 0, 1u << (CREATURE_TYPE_HUMANOID - 1));
    ASSERT_TRUE(aura);
    aura->GetEffect(EFFECT_0)->SetAmount(std::numeric_limits<std::int32_t>::min());
    EXPECT_FALSE(ObservePveNpcPhysicalCriticalStage(*caster, *recipient, {101, 101}, scene.Spell.Info));
    aura->GetEffect(EFFECT_0)->SetAmount(0);
    EXPECT_TRUE(ObservePveNpcPhysicalCriticalStage(*caster, *recipient, {101, 101}, scene.Spell.Info));
}

TEST_F(PveReadinessRuntimeTest, NpcPhysicalCriticalObservationRetainsChargesTimersHealthPowerAndConsistentValueData)
{
    auto* caster = CreateTestCreature(964506, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(964507);
    NpcMeleeDoneScene scene(*caster, *recipient);
    auto* aura = scene.AddAura(*caster, SPELL_AURA_MOD_CRIT_DAMAGE_BONUS, 25, SPELL_SCHOOL_MASK_NORMAL, 1);
    ASSERT_TRUE(aura);
    caster->resetAttackTimer(BASE_ATTACK);
    auto timer = caster->getAttackTimer(BASE_ATTACK);
    auto mana = recipient->GetPower(POWER_MANA);
    auto expected = ObservePveNpcPhysicalCriticalStage(*caster, *recipient, {100, 200});
    ASSERT_TRUE(expected && expected->IsConsistent());
    for (unsigned repeat = 0; repeat < 100; ++repeat)
    {
        EXPECT_EQ(ObservePveNpcPhysicalCriticalStage(*caster, *recipient, {100, 200}), expected);
        EXPECT_EQ(aura->GetCharges(), 1u);
        EXPECT_EQ(caster->getAttackTimer(BASE_ATTACK), timer);
        EXPECT_EQ(caster->GetHealth(), 1000u);
        EXPECT_EQ(recipient->GetHealth(), 1000u);
        EXPECT_EQ(recipient->GetPower(POWER_MANA), mana);
        EXPECT_FALSE(caster->IsInCombat());
    }
    auto changed = *expected;
    ++changed.Minimum;
    EXPECT_FALSE(changed.IsConsistent());
    RecordProperty("native_npc_physical_critical_read_only_observations", 100);
    RecordProperty("native_npc_physical_critical_production_capacity_granted", 0);
}

TEST_F(PveReadinessRuntimeTest, NpcArmorStageMatchesEveryCurrentNativeIntegerInputAndComposesCriticalAfterCeil)
{
    auto* caster = CreateTestCreature(964600, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(964601);
    NpcMeleeDoneScene scene(*caster, *recipient);
    unsigned references = 0;
    for (unsigned level : {1u, 59u, 60u, 70u, 80u, 83u, 255u})
        for (unsigned armor : {0u, 1u, 1000u, 10000u, 50000u, 2147483647u})
        {
            caster->SetLevel(level);
            recipient->SetArmor(armor);
            auto stage = ObservePveNpcArmorDamageStage(*caster, *recipient, {0, 100});
            ASSERT_TRUE(stage && stage->IsConsistent() && stage->ArmorApplied);
            EXPECT_EQ(stage->AttackerLevel, level);
            EXPECT_EQ(stage->Armor, armor);
            auto critical = ObservePveNpcPhysicalCriticalStage(*caster, *recipient, {stage->Minimum, stage->Maximum});
            ASSERT_TRUE(critical && critical->IsConsistent());
            for (std::uint32_t amount = 0; amount <= 100; ++amount)
            {
                auto native = Unit::CalcArmorReducedDamage(caster, recipient, amount, nullptr, 0, BASE_ATTACK);
                EXPECT_EQ(PreviewPveArmorReducedDamage(amount, level, armor), native);
                EXPECT_GE(native, stage->Minimum);
                EXPECT_LE(native, stage->Maximum);
                EXPECT_GE(native * 2u, critical->Minimum);
                EXPECT_LE(native * 2u, critical->Maximum);
                ++references;
            }
        }
    EXPECT_EQ(references, 4242u);
    EXPECT_EQ(recipient->GetHealth(), 1000u);
    EXPECT_EQ(caster->GetHealth(), 1000u);
    RecordProperty("native_npc_armor_integer_reference_samples", references);
}

TEST_F(PveReadinessRuntimeTest, NpcArmorStageKeepsKnownNativeBypassSeparateFromUnsupportedIgnoreModifiers)
{
    auto* caster = CreateTestCreature(964602, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(964603);
    NpcMeleeDoneScene scene(*caster, *recipient);
    scene.Spell.Info->SpellFamilyName = SPELLFAMILY_WARRIOR;
    recipient->SetArmor(20000);
    auto applied = ObservePveNpcArmorDamageStage(*caster, *recipient, {100, 200}, scene.Spell.Info);
    ASSERT_TRUE(applied && applied->ArmorApplied);
    auto* unsupported = scene.AddAura(*caster, SPELL_AURA_MOD_TARGET_RESISTANCE, -1000, SPELL_SCHOOL_MASK_NORMAL);
    ASSERT_TRUE(unsupported);
    EXPECT_FALSE(ObservePveNpcArmorDamageStage(*caster, *recipient, {100, 200}, scene.Spell.Info));
    scene.Spell.Info->AttributesCu |= SPELL_ATTR0_CU_IGNORE_ARMOR;
    auto bypass = ObservePveNpcArmorDamageStage(*caster, *recipient, {100, 200}, scene.Spell.Info);
    ASSERT_TRUE(bypass && bypass->IsConsistent());
    EXPECT_FALSE(bypass->ArmorApplied);
    EXPECT_EQ(bypass->Minimum, 100u);
    EXPECT_EQ(bypass->Maximum, 200u);
    scene.Spell.Info->AttributesCu &= ~SPELL_ATTR0_CU_IGNORE_ARMOR;
    scene.Spell.Info->AttributesEx4 |= SPELL_ATTR4_IGNORE_DAMAGE_TAKEN_MODIFIERS;
    bypass = ObservePveNpcArmorDamageStage(*caster, *recipient, {100, 200}, scene.Spell.Info);
    ASSERT_TRUE(bypass);
    EXPECT_FALSE(bypass->ArmorApplied);
    scene.Spell.Info->AttributesEx4 &= ~SPELL_ATTR4_IGNORE_DAMAGE_TAKEN_MODIFIERS;
    caster->RemoveAurasDueToSpell(unsupported->GetId());
    ASSERT_TRUE(scene.AddAura(*caster, SPELL_AURA_MOD_ABILITY_IGNORE_TARGET_RESIST, 50, SPELL_SCHOOL_MASK_NORMAL));
    EXPECT_FALSE(ObservePveNpcArmorDamageStage(*caster, *recipient, {100, 200}, scene.Spell.Info));
    RecordProperty("native_npc_armor_unknown_not_zero_or_bypass", 1);
}

TEST_F(PveReadinessRuntimeTest, NpcArmorStageRejectsWrongActorContextAndUnsafeDerivedData)
{
    EXPECT_FALSE(PreviewPveArmorReducedDamage(100, 0, 1000));
    EXPECT_FALSE(PreviewPveArmorReducedDamage(100, 256, 1000));
    EXPECT_FALSE(PreviewPveArmorReducedDamage(UINT32_MAX, 80, 1000));
    EXPECT_FALSE(PreviewPveArmorReducedDamage(100, 80, UINT32_MAX));
    EXPECT_EQ(PreviewPveArmorReducedDamage(0, 80, 20000), 0u);
    EXPECT_EQ(PreviewPveArmorReducedDamage(INT32_MAX, 80, 0), 2147483648u);
    EXPECT_FALSE(PreviewPveNpcArmorDamageStage({INT32_MAX, INT32_MAX}, 80, 0, true));
    EXPECT_FALSE(PreviewPveNpcArmorDamageStage({200, 100}, 80, 0, false));
    auto* caster = CreateTestCreature(964604, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(964605);
    NpcMeleeDoneScene scene(*caster, *recipient);
    recipient->SetArmor(20000);
    auto stage = ObservePveNpcArmorDamageStage(*caster, *recipient, {100, 200}, scene.Spell.Info);
    ASSERT_TRUE(stage && stage->IsConsistent());
    auto changed = *stage;
    ++changed.Minimum;
    EXPECT_FALSE(changed.IsConsistent());
    changed = *stage;
    changed.ArmorApplied = false;
    EXPECT_FALSE(changed.IsConsistent());
    recipient->SetPhaseMask(2, false);
    EXPECT_FALSE(ObservePveNpcArmorDamageStage(*caster, *recipient, {100, 200}, scene.Spell.Info));
    recipient->SetPhaseMask(1, false);
    ++scene.Spell.Info->Id;
    EXPECT_FALSE(ObservePveNpcArmorDamageStage(*caster, *recipient, {100, 200}, scene.Spell.Info));
    --scene.Spell.Info->Id;
    scene.Spell.Info->SchoolMask = SPELL_SCHOOL_MASK_FIRE;
    EXPECT_FALSE(ObservePveNpcArmorDamageStage(*caster, *recipient, {100, 200}, scene.Spell.Info));
    scene.Spell.Info->SchoolMask = SPELL_SCHOOL_MASK_NORMAL;
    recipient->SetHealth(0);
    EXPECT_FALSE(ObservePveNpcArmorDamageStage(*caster, *recipient, {100, 200}, scene.Spell.Info));
}

TEST_F(PveReadinessRuntimeTest, NpcArmorStageRetainsChargesTimersHealthAndPowerDuringReadOnlyObservation)
{
    auto* caster = CreateTestCreature(964606, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(964607);
    NpcMeleeDoneScene scene(*caster, *recipient);
    recipient->SetArmor(20000);
    auto* aura = scene.AddAura(*recipient, SPELL_AURA_MOD_DAMAGE_PERCENT_TAKEN, -10, SPELL_SCHOOL_MASK_NORMAL, 1);
    ASSERT_TRUE(aura);
    caster->resetAttackTimer(BASE_ATTACK);
    auto timer = caster->getAttackTimer(BASE_ATTACK);
    auto mana = recipient->GetPower(POWER_MANA);
    auto expected = ObservePveNpcArmorDamageStage(*caster, *recipient, {100, 200});
    ASSERT_TRUE(expected && expected->IsConsistent());
    for (unsigned repeat = 0; repeat < 100; ++repeat)
    {
        EXPECT_EQ(ObservePveNpcArmorDamageStage(*caster, *recipient, {100, 200}), expected);
        EXPECT_EQ(aura->GetCharges(), 1u);
        EXPECT_EQ(caster->getAttackTimer(BASE_ATTACK), timer);
        EXPECT_EQ(caster->GetHealth(), 1000u);
        EXPECT_EQ(recipient->GetHealth(), 1000u);
        EXPECT_EQ(recipient->GetPower(POWER_MANA), mana);
        EXPECT_FALSE(caster->IsInCombat());
    }
    RecordProperty("native_npc_armor_read_only_observations", 100);
    RecordProperty("native_npc_armor_production_capacity_granted", 0);
}

TEST_F(PveReadinessRuntimeTest, NpcArmorStageRoundsEachHitBeforeConditionalCriticalExpansion)
{
    auto* caster = CreateTestCreature(964608, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(964609);
    NpcMeleeDoneScene scene(*caster, *recipient);
    caster->SetLevel(83);
    recipient->SetArmor(20000);
    auto armor = ObservePveNpcArmorDamageStage(*caster, *recipient, {1, 1});
    ASSERT_TRUE(armor && armor->IsConsistent());
    EXPECT_EQ(armor->Minimum, 1u);
    auto critical = ObservePveNpcPhysicalCriticalStage(*caster, *recipient, {armor->Minimum, armor->Maximum});
    ASSERT_TRUE(critical && critical->IsConsistent());
    EXPECT_EQ(critical->Minimum, 2u);
    auto reversed = Unit::CalcArmorReducedDamage(caster, recipient, 2u, nullptr, 0, BASE_ATTACK);
    EXPECT_EQ(reversed, 1u);
    EXPECT_NE(critical->Minimum, reversed);
    EXPECT_EQ(PreviewPveArmorReducedDamage(1, 83, INT32_MAX), 1u);
    RecordProperty("native_npc_armor_then_critical_rounding_order_preserved", 1);
}

TEST_F(PveReadinessRuntimeTest, NpcPhysicalCriticalChanceMatchesNativeWhiteAcrossCurrentLevelsAndDefense)
{
    auto* caster = CreateTestCreature(964620, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(964621);
    NpcMeleeDoneScene scene(*caster, *recipient);
    NpcCriticalNativeRecipient nativeRecipient(*recipient);
    unsigned references = 0;
    for (unsigned level : {70u, 80u, 83u, 84u})
        for (unsigned skill : {0u, 350u, 400u, 540u, 600u})
        {
            caster->SetLevel(level);
            recipient->SetSkill(SKILL_DEFENSE, 0, skill, 600);
            auto chance = ObservePveNpcPhysicalCriticalChance(*caster, *recipient);
            ASSERT_TRUE(chance && chance->IsConsistent());
            auto native = caster->GetUnitCriticalChance(BASE_ATTACK, recipient);
            EXPECT_FLOAT_EQ(chance->NativeRawPercent, native);
            EXPECT_FLOAT_EQ(chance->UpperPercent, std::clamp(native, 0.0f, 100.0f));
            EXPECT_EQ(chance->CrushingPossible, level >= 84);
            ++references;
        }
    EXPECT_EQ(references, 20u);
    EXPECT_EQ(caster->GetHealth(), 1000u);
    EXPECT_EQ(recipient->GetHealth(), 1000u);
    RecordProperty("native_npc_critical_chance_defense_level_references", references);
}

TEST_F(PveReadinessRuntimeTest, NpcPhysicalCriticalChanceKeepsPostureAndNoCritSeparateFromSpellNativeRawChance)
{
    using Path = PveNpcPhysicalCriticalPath;
    auto noCrit = PreviewPveNpcPhysicalCriticalChance(Path::BasicMelee, 5.0f, false, true, false);
    ASSERT_TRUE(noCrit && noCrit->IsConsistent());
    EXPECT_FLOAT_EQ(noCrit->UpperPercent, 0.0f);
    auto seated = PreviewPveNpcPhysicalCriticalChance(Path::BasicMelee, 0.0f, true, true, false);
    ASSERT_TRUE(seated);
    EXPECT_FLOAT_EQ(seated->UpperPercent, 100.0f);
    auto* caster = CreateTestCreature(964622, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(964623);
    NpcMeleeDoneScene scene(*caster, *recipient);
    NpcCriticalNativeRecipient nativeRecipient(*recipient);
    for (auto pose : {UNIT_STAND_STATE_STAND, UNIT_STAND_STATE_SIT, UNIT_STAND_STATE_SLEEP})
    {
        recipient->SetStandState(pose);
        auto chance = ObservePveNpcPhysicalCriticalChance(*caster, *recipient);
        ASSERT_TRUE(chance && chance->IsConsistent());
        EXPECT_EQ(chance->RecipientSittingOrSleeping, pose != UNIT_STAND_STATE_STAND);
        if (pose != UNIT_STAND_STATE_STAND)
            EXPECT_FLOAT_EQ(chance->UpperPercent, 100.0f);
    }
    scene.Spell.Info->AttributesEx2 |= SPELL_ATTR2_CANT_CRIT;
    auto spell = ObservePveNpcPhysicalCriticalChance(*caster, *recipient, scene.Spell.Info);
    ASSERT_TRUE(spell && spell->IsConsistent());
    EXPECT_FLOAT_EQ(spell->NativeRawPercent, 0.0f);
    EXPECT_FLOAT_EQ(spell->UpperPercent, 0.0f);
    EXPECT_TRUE(spell->RecipientSittingOrSleeping);
    EXPECT_FALSE(spell->CrushingPossible);
}

TEST_F(PveReadinessRuntimeTest, NpcPhysicalCriticalChanceMatchesNativePhysicalSpellAndRejectsUnsupportedContext)
{
    auto* caster = CreateTestCreature(964624, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(964625);
    NpcMeleeDoneScene scene(*caster, *recipient);
    NpcCriticalNativeRecipient nativeRecipient(*recipient);
    scene.Spell.Info->SpellFamilyName = SPELLFAMILY_WARRIOR;
    for (auto pose : {UNIT_STAND_STATE_STAND, UNIT_STAND_STATE_SIT})
    {
        recipient->SetStandState(pose);
        auto chance = ObservePveNpcPhysicalCriticalChance(*caster, *recipient, scene.Spell.Info);
        ASSERT_TRUE(chance && chance->IsConsistent());
        auto done =
            caster->SpellDoneCritChance(recipient, scene.Spell.Info, SPELL_SCHOOL_MASK_NORMAL, BASE_ATTACK, false);
        auto taken = recipient->SpellTakenCritChance(caster, scene.Spell.Info, SPELL_SCHOOL_MASK_NORMAL, done,
                                                     BASE_ATTACK, false);
        EXPECT_FLOAT_EQ(done, -100.0f);
        EXPECT_FLOAT_EQ(chance->NativeRawPercent, taken);
        EXPECT_FLOAT_EQ(chance->UpperPercent, std::clamp(taken, 0.0f, 100.0f));
    }
    recipient->SetStandState(UNIT_STAND_STATE_STAND);
    ++scene.Spell.Info->Id;
    EXPECT_FALSE(ObservePveNpcPhysicalCriticalChance(*caster, *recipient, scene.Spell.Info));
    --scene.Spell.Info->Id;
    scene.Spell.Info->SpellFamilyFlags[1] |= 0x100;
    EXPECT_FALSE(ObservePveNpcPhysicalCriticalChance(*caster, *recipient, scene.Spell.Info));
    scene.Spell.Info->SpellFamilyFlags[1] &= ~0x100;
    recipient->SetPhaseMask(2, false);
    EXPECT_FALSE(ObservePveNpcPhysicalCriticalChance(*caster, *recipient));
    recipient->SetPhaseMask(1, false);
    recipient->SetByteValue(UNIT_FIELD_BYTES_0, 1, 0);
    EXPECT_FALSE(ObservePveNpcPhysicalCriticalChance(*caster, *recipient));
    recipient->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_WARRIOR);
    recipient->SetUInt32Value(static_cast<uint16>(PLAYER_FIELD_COMBAT_RATING_1) + static_cast<uint16>(CR_DEFENSE_SKILL),
                              UINT32_MAX);
    EXPECT_FALSE(ObservePveNpcPhysicalCriticalChance(*caster, *recipient));
    recipient->SetUInt32Value(static_cast<uint16>(PLAYER_FIELD_COMBAT_RATING_1) + static_cast<uint16>(CR_DEFENSE_SKILL),
                              0);
}

TEST_F(PveReadinessRuntimeTest, NpcPhysicalCriticalChanceRejectsUnsafeRawAndAuraNumbersWithoutCallingDamage)
{
    using Path = PveNpcPhysicalCriticalPath;
    EXPECT_FALSE(PreviewPveNpcPhysicalCriticalChance(Path::BasicMelee, -1.0f, false, false, false));
    EXPECT_FALSE(PreviewPveNpcPhysicalCriticalChance(Path::MeleeSpell, 0.0f, false, true, false));
    EXPECT_FALSE(PreviewPveNpcPhysicalCriticalChance(Path::MeleeSpell, 0.0f, false, false, true));
    EXPECT_FALSE(PreviewPveNpcPhysicalCriticalChance(Path::BasicMelee, 21474836.0f, false, false, false));
    EXPECT_FALSE(PreviewPveNpcPhysicalCriticalChance(Path::BasicMelee, std::numeric_limits<float>::quiet_NaN(), false,
                                                     false, false));
    auto zero = PreviewPveNpcPhysicalCriticalChance(Path::MeleeSpell, -100.0f, false, false, false);
    ASSERT_TRUE(zero && zero->IsConsistent());
    EXPECT_FLOAT_EQ(zero->UpperPercent, 0.0f);
    ++zero->UpperPercent;
    EXPECT_FALSE(zero->IsConsistent());
    auto* caster = CreateTestCreature(964626, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(964627);
    NpcMeleeDoneScene scene(*caster, *recipient);
    NpcCriticalNativeRecipient nativeRecipient(*recipient);
    auto* aura = scene.AddAura(*recipient, SPELL_AURA_MOD_ATTACKER_MELEE_CRIT_CHANCE, 0);
    ASSERT_TRUE(aura && aura->GetEffect(0));
    aura->GetEffect(0)->SetAmount(INT32_MIN);
    EXPECT_FALSE(ObservePveNpcPhysicalCriticalChance(*caster, *recipient));
    aura->GetEffect(0)->SetAmount(0);
    EXPECT_TRUE(ObservePveNpcPhysicalCriticalChance(*caster, *recipient));
}

TEST_F(PveReadinessRuntimeTest, NpcPhysicalCriticalChanceObservationRetainsChargesTimersHealthAndPower)
{
    auto* caster = CreateTestCreature(964628, 1, TEST_FACTION_HOSTILE_TO_ALL);
    auto* recipient = CreateTestPlayer(964629);
    NpcMeleeDoneScene scene(*caster, *recipient);
    NpcCriticalNativeRecipient nativeRecipient(*recipient);
    auto* aura = scene.AddAura(*recipient, SPELL_AURA_MOD_ATTACKER_MELEE_CRIT_CHANCE, 10, 0, 1);
    ASSERT_TRUE(aura);
    caster->resetAttackTimer(BASE_ATTACK);
    auto timer = caster->getAttackTimer(BASE_ATTACK);
    auto power = recipient->GetPower(POWER_MANA);
    auto duration = aura->GetDuration();
    auto expected = ObservePveNpcPhysicalCriticalChance(*caster, *recipient);
    ASSERT_TRUE(expected && expected->IsConsistent());
    for (unsigned repeat = 0; repeat < 100; ++repeat)
    {
        EXPECT_EQ(ObservePveNpcPhysicalCriticalChance(*caster, *recipient), expected);
        EXPECT_EQ(aura->GetCharges(), 1u);
        EXPECT_EQ(aura->GetDuration(), duration);
        EXPECT_EQ(caster->getAttackTimer(BASE_ATTACK), timer);
        EXPECT_EQ(caster->GetHealth(), 1000u);
        EXPECT_EQ(recipient->GetHealth(), 1000u);
        EXPECT_EQ(recipient->GetPower(POWER_MANA), power);
        EXPECT_FALSE(caster->IsInCombat());
    }
    RecordProperty("native_npc_critical_chance_read_only_observations", 100);
    RecordProperty("native_npc_critical_chance_full_capacity_granted", 0);
}

namespace
{
PveReadinessSnapshot HealingBudgetSample()
{
    PveReadinessSnapshot snapshot;
    snapshot.Ticket.Actor = {123, 1, 1, false};
    snapshot.Ticket.Generation = 7;
    snapshot.Ticket.SampledAt = 1000;
    snapshot.Mana = 5000;
    snapshot.MaximumMana = 10000;
    snapshot.PendingCastMana = 0;
    PveSpellFact spell;
    spell.RequestedSpell = 2060;
    spell.LearnedSpell = 48063;
    spell.Knowledge = spell.Reagents = spell.Equipment = spell.Tools = spell.Form = spell.SchoolAvailability =
        Readiness::Ready;
    spell.CooldownRemaining = 0;
    spell.PowerWithoutDiscounts = SupportPowerBudget{0, 500, snapshot.Mana, snapshot.MaximumMana};
    spell.AuraPowerRate = SupportAuraPowerRate{0, 0};
    spell.Timing = SupportSpellBudget{2500, 1500};
    spell.CastStartDelay = 0;
    spell.Scaling.emplace();
    spell.Scaling->Spell = spell.LearnedSpell;
    spell.Scaling->EffectTypes = {10, 0, 0};
    snapshot.Spells.push_back(spell);
    return snapshot;
}
}  // namespace

TEST_F(PveReadinessRuntimeTest, HealingCastInputsCopyOneCurrentSampleWithoutBorrowingOtherSpellFacts)
{
    auto snapshot = HealingBudgetSample();
    auto input = BuildPveCastWorkInput(snapshot, snapshot.Spells.front());
    ASSERT_TRUE(input);
    EXPECT_EQ(input->Generation, 7u);
    EXPECT_EQ(input->SampledAt, 1000u);
    EXPECT_EQ(input->Availability, Readiness::Ready);
    EXPECT_EQ(input->SingleCastMana, 500u);
    EXPECT_EQ(input->CastOccupancyMs, 2500u);
    EXPECT_EQ(input->GlobalCooldownMs, 1500u);
    auto copiedSpell = snapshot.Spells.front();
    EXPECT_FALSE(BuildPveCastWorkInput(snapshot, copiedSpell));
    snapshot.Spells.front().PowerWithoutDiscounts->Current -= 1;
    input = BuildPveCastWorkInput(snapshot, snapshot.Spells.front());
    ASSERT_TRUE(input);
    EXPECT_FALSE(input->SingleCastMana);
    snapshot.MaximumMana = 2147483648u;
    EXPECT_FALSE(BuildPveCastWorkInput(snapshot, snapshot.Spells.front()));
}

TEST_F(PveReadinessRuntimeTest, HealingCastInputsKeepActualSchoolLocksAndAllSpellRequirements)
{
    using Field = Readiness PveSpellFact::*;
    for (auto field :
         {Field(&PveSpellFact::Knowledge), Field(&PveSpellFact::Reagents), Field(&PveSpellFact::Equipment),
          Field(&PveSpellFact::Tools), Field(&PveSpellFact::Form), Field(&PveSpellFact::SchoolAvailability)})
        for (auto state : {Readiness::Unknown, Readiness::NotReady})
        {
            auto snapshot = HealingBudgetSample();
            snapshot.Spells.front().*field = state;
            auto input = BuildPveCastWorkInput(snapshot, snapshot.Spells.front());
            ASSERT_TRUE(input);
            EXPECT_EQ(input->Availability, state);
        }
    auto snapshot = HealingBudgetSample();
    snapshot.Spells.front().CooldownRemaining.reset();
    EXPECT_EQ(BuildPveCastWorkInput(snapshot, snapshot.Spells.front())->Availability, Readiness::Unknown);
    snapshot.Spells.front().CooldownRemaining = 5000;
    snapshot.Spells.front().SchoolAvailability = Readiness::Unknown;
    EXPECT_EQ(BuildPveCastWorkInput(snapshot, snapshot.Spells.front())->Availability, Readiness::NotReady);
    snapshot.Spells.front().Form = static_cast<Readiness>(99);
    EXPECT_FALSE(BuildPveCastWorkInput(snapshot, snapshot.Spells.front()));
}

TEST_F(PveReadinessRuntimeTest, HealingCastInputsDoNotInventChannelPetPeriodicOrMalformedBudgets)
{
    for (unsigned kind = 0; kind < 5; ++kind)
    {
        auto snapshot = HealingBudgetSample();
        auto& spell = snapshot.Spells.front();
        if (kind == 0)
            spell.Timing->ChannelDuration = 8000;
        if (kind == 1)
        {
            spell.Timing->SummonDuration = 10000;
            spell.Scaling->EffectTypes[1] = 28;
        }
        if (kind == 2)
            spell.Timing->TotemSlotCount = 1;
        if (kind == 3)
            spell.Timing->ExclusivePet = true;
        if (kind == 4)
            spell.Timing.reset();
        auto input = BuildPveCastWorkInput(snapshot, spell);
        ASSERT_TRUE(input);
        EXPECT_FALSE(input->CastOccupancyMs);
        EXPECT_FALSE(input->GlobalCooldownMs);
        EXPECT_EQ(input->SingleCastMana, 500u);
    }
    auto snapshot = HealingBudgetSample();
    snapshot.Spells.front().AuraPowerRate->PerSecond = 10;
    auto input = BuildPveCastWorkInput(snapshot, snapshot.Spells.front());
    ASSERT_TRUE(input);
    EXPECT_FALSE(input->SingleCastMana);
    snapshot.Spells.front().Timing->CastOccupancy = 120001;
    EXPECT_FALSE(BuildPveCastWorkInput(snapshot, snapshot.Spells.front()));
}

TEST_F(PveReadinessRuntimeTest, HealingCastInputsKeepOrdinaryAuraDurationAndRequireKnownDirectEffects)
{
    for (auto effects : {std::array<std::uint32_t, 3>{6, 2, 6}, std::array<std::uint32_t, 3>{10, 6, 0}})
    {
        auto snapshot = HealingBudgetSample();
        auto& spell = snapshot.Spells.front();
        spell.Scaling->EffectTypes = effects;
        spell.Timing->SummonDuration = 12000;
        auto input = BuildPveCastWorkInput(snapshot, spell);
        ASSERT_TRUE(input);
        EXPECT_EQ(input->CastOccupancyMs, 2500u);
        EXPECT_EQ(input->GlobalCooldownMs, 1500u);
    }
    for (unsigned kind = 0; kind < 4; ++kind)
    {
        auto snapshot = HealingBudgetSample();
        auto& spell = snapshot.Spells.front();
        if (kind == 0)
            spell.Scaling.reset();
        if (kind == 1)
            spell.Scaling->Spell += 1;
        if (kind == 2)
            spell.Scaling->EffectTypes = {6, 0, 0};
        if (kind == 3)
            spell.Scaling->EffectTypes = {10, 28, 0};
        auto input = BuildPveCastWorkInput(snapshot, spell);
        ASSERT_TRUE(input);
        EXPECT_FALSE(input->CastOccupancyMs);
        EXPECT_FALSE(input->GlobalCooldownMs);
    }
}

TEST_F(PveReadinessRuntimeTest, CastStartDelayReadsNativeRemainingGlobalCooldownWithoutResettingIt)
{
    GameTime::UpdateGameTimers();
    auto* player = CreateTestPlayer();
    std::unique_ptr<SpellInfo> info(SpellInfoBuilder().WithId(900188).Build());
    info->StartRecoveryTime = 1500;
    info->StartRecoveryCategory = 133;
    auto* history = player->GetSpellHistory();
    EXPECT_EQ(ObserveSupportCastStartDelay(*player, *info), 0u);
    history->AddGlobalCooldown(info.get(), 1500);
    auto before = history->GetRemainingGlobalCooldown(info.get());
    ASSERT_GT(before, 0u);
    for (unsigned sample = 0; sample < 100; ++sample)
    {
        auto observed = ObserveSupportCastStartDelay(*player, *info);
        ASSERT_TRUE(observed);
        EXPECT_LE(*observed, before);
        EXPECT_GE(*observed, history->GetRemainingGlobalCooldown(info.get()));
        EXPECT_TRUE(history->HasGlobalCooldown(info.get()));
    }
    history->CancelGlobalCooldown(info.get());
    EXPECT_EQ(ObserveSupportCastStartDelay(*player, *info), 0u);
    history->AddGlobalCooldown(info.get(), 200000);
    EXPECT_FALSE(ObserveSupportCastStartDelay(*player, *info));
    history->CancelGlobalCooldown(info.get());
    player->AddUnitState(UNIT_STATE_CASTING);
    EXPECT_FALSE(ObserveSupportCastStartDelay(*player, *info));
    player->ClearUnitState(UNIT_STATE_CASTING);
    info->AttributesEx4 |= SPELL_ATTR4_ALLOW_CAST_WHILE_CASTING;
    EXPECT_FALSE(ObserveSupportCastStartDelay(*player, *info));
}

TEST_F(PveReadinessRuntimeTest, HealingCastInputsRetainUnknownStartDelayAndRejectInvalidStartTimes)
{
    auto snapshot = HealingBudgetSample();
    auto& spell = snapshot.Spells.front();
    auto input = BuildPveCastWorkInput(snapshot, spell);
    ASSERT_TRUE(input && input->StartDelayMs);
    EXPECT_EQ(*input->StartDelayMs, 0u);
    spell.CastStartDelay = 1700;
    input = BuildPveCastWorkInput(snapshot, spell);
    ASSERT_TRUE(input);
    EXPECT_EQ(input->StartDelayMs, 1700u);
    spell.CastStartDelay.reset();
    input = BuildPveCastWorkInput(snapshot, spell);
    ASSERT_TRUE(input);
    EXPECT_FALSE(input->StartDelayMs);
    spell.CastStartDelay = 120001;
    EXPECT_FALSE(BuildPveCastWorkInput(snapshot, spell));
    spell.CastStartDelay = 0;
    snapshot.PendingCastMana.reset();
    input = BuildPveCastWorkInput(snapshot, spell);
    ASSERT_TRUE(input);
    EXPECT_FALSE(input->PendingMana);
    snapshot.PendingCastMana = 2147483648u;
    EXPECT_FALSE(BuildPveCastWorkInput(snapshot, spell));
}

namespace
{
struct ForgeHealingScene
{
    PveStagedRunFrame Frame;
    PveRunMapReadiness Report;

    ForgeHealingScene()
    {
        Frame.Control = {42, PveId{{1}}, PveId{{2}}, 1, 1};
        Frame.DatabaseRevision = Frame.Publication = 1;
        Frame.Group = 123;
        Frame.Instance = 7;
        Frame.ProfileId = 574;
        Frame.ProfileVersion = 1;
        Frame.PublishedAt = 1000;
        Frame.LeaseDeadline = 9000;
        Frame.RunAuthority = Frame.GroupAuthority = Frame.Policy = std::make_shared<std::atomic<bool>>(true);
        for (std::uint64_t guid = 1; guid <= 5; ++guid)
        {
            PveReadinessSnapshot actor;
            actor.Ticket = {{guid, 1, 1, false}, {574, 1, {}, {}}, 7, 1, 1000};
            actor.AiControlEpoch = actor.AiSpatialEpoch = 1;
            actor.Authority = actor.ControlAuthority = Frame.RunAuthority;
            actor.PhaseMask = 1;
            actor.GroupGuid = Frame.Group;
            actor.MapId = Frame.ProfileId;
            actor.InstanceId = Frame.Instance;
            actor.Class = guid == 1 ? CLASS_WARRIOR : guid == 2 ? CLASS_PRIEST : CLASS_MAGE;
            Frame.Members.push_back({guid == 1 ? Role::Tank : guid == 2 ? Role::Healer : Role::Damage, actor});
        }
        Report.Control = Frame.Control;
        Report.Publication = Frame.Publication;
        Report.SampledAt = 1000;
        Report.OpeningPack.State = PveObjectiveState::Satisfied;
        PveHealingTargetFact fact;
        fact.Source = {Frame.Members[1].Actor.Ticket.Actor, Frame.Members[0].Actor.Ticket.Actor, 2061, 48071, 0};
        fact.CanonicalRoot = 2061;
        fact.Group = Frame.Group;
        fact.MapId = Frame.ProfileId;
        fact.InstanceId = Frame.Instance;
        fact.CasterPhaseMask = fact.RecipientPhaseMask = 1;
        fact.CasterHealth = fact.CasterMaximumHealth = 10000;
        fact.RecipientHealth = fact.RecipientMaximumHealth = 25000;
        fact.SampledAt = 1000;
        fact.Done = fact.Taken = {3000, 4000};
        fact.IfTakenUnchanged =
            PreviewSupportHealHealthStage(fact.Taken, 250, fact.RecipientHealth, fact.RecipientMaximumHealth);
        fact.CastInput = PveCastWorkInput{7, 1000, 5000, 10000, Readiness::Ready, 500, 1200, 1500, 200, 500};
        Report.HealingTargets = std::vector{fact};
    }
};
}  // namespace

TEST_F(PveReadinessRuntimeTest, UkForgeHealingUsesCurrentCastDelayGcdAbsorbAndPendingManaAfterGuards)
{
    ForgeHealingScene scene;
    auto forecast = [&](std::uint32_t ms) { return ForecastPveUkForgeHealing(scene.Report, scene.Frame, 1000, ms); };
    auto first = forecast(1399);
    ASSERT_TRUE(first);
    EXPECT_EQ(first->Casts, 0u);
    EXPECT_EQ(first->ManaRemaining, 4500u);
    for (auto ms : {1400u, 2899u, 2900u, 7400u, 120000u})
    {
        auto row = forecast(ms);
        ASSERT_TRUE(row);
        EXPECT_EQ(row->Spell, 48071u);
        EXPECT_EQ(row->Caster.Guid, 2u);
        EXPECT_EQ(row->Recipient.Guid, 1u);
        EXPECT_EQ(row->FirstHealAtMs, 1400u);
        EXPECT_EQ(row->CadenceMs, 1500u);
        EXPECT_EQ(row->Casts, ms < 2900 ? 1u : ms == 2900 ? 2u : 5u);
        EXPECT_EQ(row->ManaRemaining, 4500u - 500u * row->Casts);
        EXPECT_EQ(row->PotentialHealingMinimum, 2750u * row->Casts);
    }
    EXPECT_FALSE(forecast(120001));
}

TEST_F(PveReadinessRuntimeTest, UkForgeHealingRejectsMissingInputsStaleFactsAndMismatchedActors)
{
    ForgeHealingScene scene;
    ASSERT_TRUE(ForecastPveUkForgeHealing(scene.Report, scene.Frame, 1000, 10000));
    EXPECT_FALSE(ForecastPveUkForgeHealing(scene.Report, scene.Frame, 1501, 10000));
    using Change = std::function<void(PveHealingTargetFact&)>;
    for (auto const& change :
         std::vector<Change>{
             [](auto& fact) { fact.CastInput->Availability = Readiness::NotReady; }, [](auto& fact)
             { fact.CastInput->PendingMana.reset(); }, [](auto& fact) { fact.CastInput->StartDelayMs.reset(); },
             [](auto& fact) { fact.CastInput->SingleCastMana.reset(); }, [](auto& fact)
             { fact.CastInput->CastOccupancyMs = 0; }, [](auto& fact) { fact.CastInput->GlobalCooldownMs.reset(); },
             [](auto& fact) { fact.IfTakenUnchanged.reset(); },
             [](auto& fact) { ++fact.Source.Recipient.SessionEpoch; }, [](auto& fact) { ++fact.CastInput->Generation; },
             [](auto& fact) { fact.CanonicalRoot = 2060; }})
    {
        auto changed = scene.Report;
        change(changed.HealingTargets->front());
        EXPECT_FALSE(ForecastPveUkForgeHealing(changed, scene.Frame, 1000, 10000));
    }
    scene.Frame.Members[1].Actor.Class = CLASS_SHAMAN;
    EXPECT_FALSE(ForecastPveUkForgeHealing(scene.Report, scene.Frame, 1000, 10000));
}

TEST_F(PveReadinessRuntimeTest, UkForgeHealingReservesRoundedManaAndCapsCompletionsByCastTime)
{
    ForgeHealingScene scene;
    auto& input = *scene.Report.HealingTargets->front().CastInput;
    input.CastOccupancyMs = 2000;
    input.MaximumMana = 10001;
    auto row = ForecastPveUkForgeHealing(scene.Report, scene.Frame, 1000, 120000);
    ASSERT_TRUE(row);
    EXPECT_EQ(row->Casts, 4u);
    EXPECT_EQ(row->ManaRemaining, 2500u);
    input.SingleCastMana = 0;
    row = ForecastPveUkForgeHealing(scene.Report, scene.Frame, 1000, 6199);
    ASSERT_TRUE(row);
    EXPECT_EQ(row->Casts, 2u);
    input.PendingMana = 6000;
    row = ForecastPveUkForgeHealing(scene.Report, scene.Frame, 1000, 120000);
    ASSERT_TRUE(row);
    EXPECT_EQ(row->Casts, 0u);
    EXPECT_EQ(row->ManaRemaining, 0u);
}
