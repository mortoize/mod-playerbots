/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <memory>

#include "AiObjectContext.h"
#include "ChatCommandTrigger.h"
#include "ConserveManaStrategy.h"
#include "Engine.h"
#include "FoodActions.h"
#include "GenericSpellActions.h"
#include "Group.h"
#include "GroupRosterStore.h"
#include "MovementActions.h"
#include "ObjectAccessor.h"
#include "PetsAction.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PveActorClaims.h"
#include "PveRunActionGuard.h"
#include "ReactionEngine.h"
#include "SpellInfoTestHelper.h"
#include "SpellMgr.h"
#include "SupportExecutionPolicy.h"
#include "UseFoodStrategy.h"

// The core fixture imports testing::Action; include it after module type declarations.
#include "PlayerbotOwnedFixture.h"

using namespace PlayerbotPve;

namespace
{
struct ExecutionReceipt
{
    std::uint32_t UsefulChecks = 0;
    std::uint32_t Executions = 0;
    std::uint64_t Owner = 0;
    ExecutionOrigin Origin = ExecutionOrigin::Automatic;
    std::uint32_t SpellId = 0;
    bool HealDuringUsefulCheck = false;
    bool RevokeDuringExecute = false;
    SharedExecutionIntent SeenIntent;
};

Player* PrepareSupportPlayer(Player* player)
{
    AiObjectContext::BuildAllSharedContexts();
    return player;
}

class SupportProbeAction : public ::Action
{
public:
    SupportProbeAction(PlayerbotAI* ai, ExecutionReceipt& receipt)
        : ::Action(ai, "native support probe"), _receipt(receipt)
    {
    }

    bool isUseful() override
    {
        ++_receipt.UsefulChecks;
        if (_receipt.HealDuringUsefulCheck)
            botAI->GetBot()->SetFullHealth();
        return true;
    }

    uint32 GetSupportSpellId() override { return _receipt.SpellId; }
    Unit* GetTarget() override { return botAI->GetBot(); }

    bool Execute(Event event) override
    {
        ++_receipt.Executions;
        Player* owner = event.getOwner();
        _receipt.Owner = owner ? owner->GetGUID().GetRawValue() : 0;
        auto const& intent = botAI->GetSupportState().Intent();
        _receipt.Origin = intent ? intent->Origin : ExecutionOrigin::Automatic;
        _receipt.SeenIntent = intent;
        if (_receipt.RevokeDuringExecute)
            botAI->GetSupportState().Revoke(SupportReason::Cancelled);
        return true;
    }

private:
    ExecutionReceipt& _receipt;
};

class SupportProbeContext : public AiObjectContext
{
public:
    SupportProbeContext(PlayerbotAI* ai, ExecutionReceipt& receipt)
        : AiObjectContext(ai),
          _probe(std::make_unique<SupportProbeAction>(ai, receipt)),
          _command(std::make_unique<ChatCommandTrigger>(ai, "probe"))
    {
    }

    ::Action* GetAction(std::string const name) override
    {
        return name == "native support probe" ? _probe.get() : AiObjectContext::GetAction(name);
    }

    Trigger* GetTrigger(std::string const name) override
    {
        return name == "probe" ? _command.get() : AiObjectContext::GetTrigger(name);
    }

private:
    std::unique_ptr<SupportProbeAction> _probe;
    std::unique_ptr<ChatCommandTrigger> _command;
};

class SupportProbeEngine : public Engine
{
public:
    SupportProbeEngine(PlayerbotAI* ai, AiObjectContext* context) : Engine(ai, context) {}
    void Enqueue(std::string const& action, float relevance, Event event = Event())
    {
        MultiplyAndPush({NextAction(action, relevance)}, 0.0f, false, event, "test");
    }
    ActionBasket* Head() { return queue.Peek(); }
    bool Invoke(::Action* action, Event event = Event()) { return ListenAndExecute(action, event); }
};

class SupportProbeAI : public PlayerbotAI
{
public:
    SupportProbeAI(Player* player, Player* controller, ExecutionReceipt& receipt)
        : PlayerbotAI(PrepareSupportPlayer(player))
    {
        for (auto*& engine : engines)
        {
            delete engine;
            engine = nullptr;
        }
        delete aiObjectContext;
        master = controller;
        aiObjectContext = new SupportProbeContext(this, receipt);
        for (std::uint8_t state = 0; state < BOT_STATE_REACTION; ++state)
            engines[state] = new SupportProbeEngine(this, aiObjectContext);
        engines[BOT_STATE_REACTION] = reactionEngine = new ReactionEngine(this, aiObjectContext);
        currentState = BOT_STATE_NON_COMBAT;
        currentEngine = engines[BOT_STATE_NON_COMBAT];
    }

    void ChangeController(Player* controller) { master = controller; }
    void PumpCommands()
    {
        bool found = false;
        reactionEngine->Update(1000, false, true, found);
    }
    SupportProbeEngine& DirectEngine() { return *static_cast<SupportProbeEngine*>(currentEngine); }
};

class SupportTestGroup : public Group
{
public:
    explicit SupportTestGroup(Player* leader)
    {
        m_guid = ObjectGuid::Create<HighGuid::Group>(920005);
        m_leaderGuid = leader->GetGUID();
    }
};

class CriticalHealingProbeAction : public CastHealingSpellAction
{
public:
    CriticalHealingProbeAction(PlayerbotAI* ai, Unit* target, HealingManaEfficiency efficiency)
        : CastHealingSpellAction(ai, "native critical healing probe", 30, efficiency), _target(target)
    {
    }
    Unit* GetTarget() override { return _target; }

private:
    Unit* _target;
};

class PlayerbotSupportEngineTest : public PlayerbotOwnedFixture
{
protected:
    void SetUp() override
    {
        PlayerbotOwnedFixture::SetUp();
        _enabled = sPlayerbotAIConfig.Enabled;
        _criticalHealth = sPlayerbotAIConfig.CriticalHealth;
        _saveManaThreshold = sPlayerbotAIConfig.SaveManaThreshold;
        _lowHealth = sPlayerbotAIConfig.LowHealth;
        _mediumHealth = sPlayerbotAIConfig.MediumHealth;
        _groupSupportEnabled = sPlayerbotAIConfig.GroupSupportEnabled;
        sPlayerbotAIConfig.Enabled = true;
        _controller = CreateTestPlayer(920001, "SupportOwner");
        _bot = CreateTestPlayer(920002, "SupportBot");
        for (Player* player : {_controller, _bot})
        {
            player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
            ObjectAccessor::AddObject(player);
        }
        _ai = std::make_unique<SupportProbeAI>(_bot, _controller, _receipt);
    }

    void TearDown() override
    {
        if (_waitingOwner.IsValid())
            SharedPveActorClaims()->Release(_waitingOwner);
        _ai.reset();
        if (_group)
        {
            _bot->SetGroup(nullptr);
            _group.reset();
            GroupRosterStore::Instance().Clear();
        }
        if (_registeredSpell)
            sSpellMgr->SetSpellInfoForTest(ProbeHealSpell, nullptr);
        if (_extraSpell)
            sSpellMgr->SetSpellInfoForTest(_extraSpell, nullptr);
        if (_waitingTotem)
            sSpellMgr->SetSpellInfoForTest(_waitingTotem, nullptr);
        ObjectAccessor::RemoveObject(_bot);
        ObjectAccessor::RemoveObject(_controller);
        sPlayerbotAIConfig.Enabled = _enabled;
        sPlayerbotAIConfig.CriticalHealth = _criticalHealth;
        sPlayerbotAIConfig.SaveManaThreshold = _saveManaThreshold;
        sPlayerbotAIConfig.LowHealth = _lowHealth;
        sPlayerbotAIConfig.MediumHealth = _mediumHealth;
        sPlayerbotAIConfig.GroupSupportEnabled = _groupSupportEnabled;
        PlayerbotOwnedFixture::TearDown();
    }

    void HoldForOwnedRun()
    {
        _ai->ChangeController(nullptr);
        SupportExecutionPolicy::Refresh(*_ai);
        _waitingOwner = {42, {}, {}, 1, 1};
        _waitingOwner.Run.Bytes.back() = 71;
        _waitingOwner.Boot.Bytes.back() = 99;
        PveClaimedControl control{_bot->GetGUID().GetRawValue(), _bot->GetSession()->GetSessionEpoch(),
                                  _ai->GetInstanceEpoch(), _ai->GetSupportState().ControlEpoch(),
                                  _ai->GetSupportState().CaptureControlAuthority()};
        ASSERT_TRUE(
            SharedPveActorClaims()->Acquire(_waitingOwner, {control.Guid}, std::vector<PveClaimedControl>{control}));
        ASSERT_TRUE(IsPveRunWaiting(*_ai));
    }

    SharedExecutionIntent SelfAuthorization()
    {
        return SupportExecutionPolicy::AuthorizeManual(*_ai, _bot, "do native support probe",
                                                       PLAYERBOT_SECURITY_ALLOW_ALL);
    }

    void PrepareReservedHeal(bool critical)
    {
        ASSERT_FALSE(sSpellMgr->GetSpellInfo(ProbeHealSpell));
        auto* info = SpellInfoBuilder()
                         .WithId(ProbeHealSpell)
                         .WithEffect(0, SPELL_EFFECT_HEAL)
                         .WithEffectImplicitTargets(0, TARGET_UNIT_TARGET_ALLY)
                         .Build();
        sSpellMgr->SetSpellInfoForTest(ProbeHealSpell, info);
        _registeredSpell = true;
        ASSERT_TRUE(_bot->addSpell(ProbeHealSpell, SPEC_MASK_ALL, true));
        _bot->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
        _bot->SetMaxHealth(100);
        _bot->SetHealth(critical ? 1 : 100);
        auto* enemy = CreateTestCreature(920003, 1, TEST_FACTION_HOSTILE_TO_ALL);
        _bot->SetInCombatWith(enemy);
        ASSERT_TRUE(_bot->IsInCombat());
        sPlayerbotAIConfig.CriticalHealth = 20;
        _receipt.SpellId = ProbeHealSpell;
        _group = std::make_unique<SupportTestGroup>(_bot);
        _bot->SetGroup(_group.get(), 0);
        SupportExecutionPolicy::Refresh(*_ai);
        auto const now = MonotonicNow();
        auto& store = GroupRosterStore::Instance();
        GroupRosterSnapshot roster;
        roster.GroupGuid = _group->GetGUID().GetRawValue();
        roster.LeaderGuid = _bot->GetGUID().GetRawValue();
        roster.LeaderSessionEpoch = _bot->GetSession()->GetSessionEpoch();
        roster.Members = {{roster.LeaderGuid, roster.LeaderSessionEpoch, 0, 0, RosterMemberKind::Bot}};
        auto const revision = store.Ensure(roster.GroupGuid);
        ASSERT_TRUE(store.Publish(roster, revision, now));
        auto snapshot = store.Snapshot(roster.GroupGuid, now);
        ASSERT_TRUE(snapshot);
        auto& support = _ai->GetSupportState();
        _ledger = std::make_shared<SupportReservations>();
        _ledger->SetContext(
            {roster.GroupGuid, _bot->GetMapId(), _bot->GetInstanceId(), 1, 1, 1, 1, 1, snapshot->Revision});
        SupportTask task;
        task.Token = {_ledger->Context(), support.Identity(), 1, 1, support.ControlEpoch(), support.SpatialEpoch()};
        task.CastWindow = {now, now + 1000};
        task.EffectWindow = {now, now + 10000};
        task.Claims = {{{support.Identity().Guid, ResourceKind::Channel, 1, 0}, {now, now + 10000}}};
        ASSERT_TRUE(_ledger->Reserve(task, now).Allowed);
        ASSERT_TRUE(support.Bind(_ledger));
        _reservation = task.Token;
    }

    PveControlFence _waitingOwner;
    std::uint32_t _waitingTotem = 0;
    bool _enabled = false;
    bool _groupSupportEnabled = false;
    std::uint32_t _criticalHealth = 0;
    std::uint32_t _saveManaThreshold = 0;
    std::uint32_t _lowHealth = 0;
    std::uint32_t _mediumHealth = 0;
    static constexpr std::uint32_t ProbeHealSpell = 900006;
    bool _registeredSpell = false;
    uint32 _extraSpell = 0;
    std::unique_ptr<SupportTestGroup> _group;
    std::shared_ptr<SupportReservations> _ledger;
    TaskToken _reservation;
    Player* _controller = nullptr;
    Player* _bot = nullptr;
    ExecutionReceipt _receipt;
    std::unique_ptr<SupportProbeAI> _ai;
};

TEST_F(PlayerbotSupportEngineTest, OrdinaryDirectActionsKeepTheUnreservedFastPath)
{
    EXPECT_EQ(_ai->DirectEngine().ExecuteAction("native support probe", Event()), ACTION_RESULT_OK);
    EXPECT_EQ(_receipt.Executions, 1u);
    EXPECT_EQ(_receipt.Origin, ExecutionOrigin::Automatic);
}

TEST_F(PlayerbotSupportEngineTest, ManaConservationKeepsCriticalNonTankHealingEligibleAtEveryEfficiency)
{
    sPlayerbotAIConfig.CriticalHealth = 25;
    sPlayerbotAIConfig.LowHealth = 45;
    sPlayerbotAIConfig.MediumHealth = 70;
    sPlayerbotAIConfig.SaveManaThreshold = 60;
    _bot->SetMaxPower(POWER_MANA, 100);
    _bot->SetPower(POWER_MANA, 30);
    _controller->SetMaxHealth(100);
    _controller->SetHealth(25);
    ASSERT_TRUE(_controller->IsAlive());
    ASSERT_FALSE(PlayerbotAI::IsTank(_controller));
    HealerAutoSaveManaMultiplier multiplier(_ai.get());
    for (auto efficiency : {HealingManaEfficiency::VERY_LOW, HealingManaEfficiency::LOW, HealingManaEfficiency::MEDIUM,
                            HealingManaEfficiency::HIGH})
    {
        CriticalHealingProbeAction action(_ai.get(), _controller, efficiency);
        EXPECT_FLOAT_EQ(multiplier.GetValue(&action), 1.0f);
    }
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 30u);
    EXPECT_EQ(_controller->GetHealth(), 25u);
}

TEST_F(PlayerbotSupportEngineTest, CriticalHealingEligibilityCannotCreateManaOrHealTheTarget)
{
    sPlayerbotAIConfig.CriticalHealth = 25;
    sPlayerbotAIConfig.SaveManaThreshold = 60;
    _bot->SetMaxPower(POWER_MANA, 100);
    _bot->SetPower(POWER_MANA, 0);
    _bot->SetMaxHealth(100);
    _bot->SetHealth(1);
    CriticalHealingProbeAction action(_ai.get(), _bot, HealingManaEfficiency::LOW);
    HealerAutoSaveManaMultiplier multiplier(_ai.get());
    EXPECT_FLOAT_EQ(multiplier.GetValue(&action), 1.0f);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 0u);
    EXPECT_EQ(_bot->GetHealth(), 1u);
}

TEST_F(PlayerbotSupportEngineTest, NoncriticalHealingRetainsTheExistingManaConservationBoundary)
{
    sPlayerbotAIConfig.CriticalHealth = 25;
    sPlayerbotAIConfig.LowHealth = 45;
    sPlayerbotAIConfig.MediumHealth = 70;
    sPlayerbotAIConfig.SaveManaThreshold = 60;
    _bot->SetMaxPower(POWER_MANA, 100);
    _bot->SetPower(POWER_MANA, 60);
    _controller->SetMaxHealth(100);
    _controller->SetHealth(26);
    CriticalHealingProbeAction action(_ai.get(), _controller, HealingManaEfficiency::LOW);
    HealerAutoSaveManaMultiplier multiplier(_ai.get());
    EXPECT_FLOAT_EQ(multiplier.GetValue(&action), 0.0f);
    _bot->SetPower(POWER_MANA, 61);
    EXPECT_FLOAT_EQ(multiplier.GetValue(&action), 1.0f);
    EXPECT_EQ(_controller->GetHealth(), 26u);
}

TEST_F(PlayerbotSupportEngineTest, ATextualManualOriginDoesNotAuthorizeAnActionOrItsPreconditions)
{
    SupportExecutionPolicy::Refresh(*_ai);
    auto forged = std::make_shared<ExecutionIntent>();
    forged->Origin = ExecutionOrigin::AuthorizedManual;
    forged->Actor = _ai->GetSupportState().Identity();
    forged->ActorControlEpoch = _ai->GetSupportState().ControlEpoch();
    forged->IssuerGuid = _controller->GetGUID().GetRawValue();
    forged->IssuerSessionEpoch = _controller->GetSession()->GetSessionEpoch();
    Event event("AuthorizedManual", "authorized=true", _controller);
    event.SetExecutionIntent(forged);
    EXPECT_EQ(_ai->DirectEngine().ExecuteAction("native support probe", event), ACTION_RESULT_IMPOSSIBLE);
    EXPECT_EQ(_receipt.UsefulChecks, 0u);
    EXPECT_EQ(_receipt.Executions, 0u);
}

TEST_F(PlayerbotSupportEngineTest, ATextualSurvivalReasonCannotForgeNativeEmergencyAuthority)
{
    SupportExecutionPolicy::Refresh(*_ai);
    auto forged = std::make_shared<ExecutionIntent>();
    forged->Origin = ExecutionOrigin::Emergency;
    forged->Actor = _ai->GetSupportState().Identity();
    forged->ActorControlEpoch = _ai->GetSupportState().ControlEpoch();
    forged->Reason = SupportReason::ImmediateSelfSurvival;
    Event event("Emergency", "health=1", _bot);
    event.SetExecutionIntent(forged);
    EXPECT_EQ(_ai->DirectEngine().ExecuteAction("native support probe", event), ACTION_RESULT_IMPOSSIBLE);
    EXPECT_EQ(_receipt.UsefulChecks, 0u);
    EXPECT_EQ(_receipt.Executions, 0u);
}

TEST_F(PlayerbotSupportEngineTest, AHealthyRoutineHealCannotSpendReservedCastCapacity)
{
    ASSERT_NO_FATAL_FAILURE(PrepareReservedHeal(false));
    EXPECT_EQ(_ai->DirectEngine().ExecuteAction("native support probe", Event()), ACTION_RESULT_IMPOSSIBLE);
    EXPECT_EQ(_receipt.UsefulChecks, 0u);
    EXPECT_EQ(_receipt.Executions, 0u);
}

TEST_F(PlayerbotSupportEngineTest, ARealCriticalLearnedHealCanOverrideWithoutInventingEffectSuccess)
{
    ASSERT_NO_FATAL_FAILURE(PrepareReservedHeal(true));
    EXPECT_EQ(_ai->DirectEngine().ExecuteAction("native support probe", Event()), ACTION_RESULT_OK);
    EXPECT_EQ(_receipt.Executions, 1u);
    EXPECT_EQ(_receipt.Origin, ExecutionOrigin::Emergency);
    ASSERT_TRUE(_receipt.SeenIntent);
    EXPECT_TRUE(_receipt.SeenIntent->Emergency);
    ASSERT_TRUE(_ledger->Find(_reservation));
    EXPECT_EQ(_ledger->Find(_reservation)->Outcome, TaskOutcome::Pending);
    EXPECT_FALSE(_ai->GetSupportState().Intent());
}

TEST_F(PlayerbotSupportEngineTest, EmergencyAuthorityExpiresWhenTheTargetIsHealedBeforeExecution)
{
    ASSERT_NO_FATAL_FAILURE(PrepareReservedHeal(true));
    _receipt.HealDuringUsefulCheck = true;
    EXPECT_EQ(_ai->DirectEngine().ExecuteAction("native support probe", Event()), ACTION_RESULT_FAILED);
    EXPECT_EQ(_receipt.UsefulChecks, 1u);
    EXPECT_EQ(_receipt.Executions, 0u);
    EXPECT_FALSE(_ai->GetSupportState().Intent());
}

TEST_F(PlayerbotSupportEngineTest, CriticalQueuedHealRanksAboveAssignedSupport)
{
    ASSERT_NO_FATAL_FAILURE(PrepareReservedHeal(true));
    auto& engine = _ai->DirectEngine();
    engine.Enqueue("unimplemented support placeholder", ACTION_RAID);
    engine.Enqueue("native support probe", ACTION_CRITICAL_HEAL);
    ASSERT_TRUE(engine.Head());
    EXPECT_EQ(engine.Head()->getAction()->getName(), "native support probe");
    EXPECT_EQ(engine.Head()->getRelevance(), ACTION_EMERGENCY);
    ASSERT_TRUE(engine.Head()->GetExecutionIntent());
    EXPECT_EQ(engine.Head()->GetExecutionIntent()->Origin, ExecutionOrigin::Emergency);
    EXPECT_EQ(engine.ExecuteAction("native support probe", engine.Head()->getEvent()), ACTION_RESULT_OK);
    EXPECT_EQ(_receipt.Origin, ExecutionOrigin::Emergency);
}

TEST_F(PlayerbotSupportEngineTest, HealthyQueuedHealDoesNotAcquireEmergencyPriority)
{
    ASSERT_NO_FATAL_FAILURE(PrepareReservedHeal(false));
    auto& engine = _ai->DirectEngine();
    engine.Enqueue("native support probe", ACTION_CRITICAL_HEAL);
    ASSERT_TRUE(engine.Head());
    EXPECT_EQ(engine.Head()->getRelevance(), ACTION_CRITICAL_HEAL);
    EXPECT_FALSE(engine.Head()->GetExecutionIntent());
}

TEST_F(PlayerbotSupportEngineTest, ClientControlledCasterCannotAcquireEmergencyPriority)
{
    ASSERT_NO_FATAL_FAILURE(PrepareReservedHeal(true));
    _bot->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    auto& engine = _ai->DirectEngine();
    engine.Enqueue("native support probe", ACTION_CRITICAL_HEAL);
    ASSERT_TRUE(engine.Head());
    EXPECT_EQ(engine.Head()->getRelevance(), ACTION_CRITICAL_HEAL);
    EXPECT_FALSE(engine.Head()->GetExecutionIntent());
}

TEST_F(PlayerbotSupportEngineTest, QueuedEmergencyExpiresWhenClientAttachesWithinTheSession)
{
    ASSERT_NO_FATAL_FAILURE(PrepareReservedHeal(true));
    auto& engine = _ai->DirectEngine();
    engine.Enqueue("native support probe", ACTION_CRITICAL_HEAL);
    ASSERT_TRUE(engine.Head());
    auto event = engine.Head()->getEvent();
    ASSERT_TRUE(event.GetExecutionIntent());
    ASSERT_EQ(event.GetExecutionIntent()->Origin, ExecutionOrigin::Emergency);
    auto* session = _bot->GetSession();
    auto const epoch = session->GetSessionEpoch();
    session->SetSessionOrigin(SessionOrigin::HumanClient);
    ASSERT_EQ(session->GetSessionEpoch(), epoch);
    EXPECT_EQ(engine.ExecuteAction("native support probe", event), ACTION_RESULT_IMPOSSIBLE);
    EXPECT_EQ(_receipt.Executions, 0u);
    ASSERT_TRUE(_ledger->Find(_reservation));
    EXPECT_EQ(_ledger->Find(_reservation)->Outcome, TaskOutcome::Pending);
}

TEST_F(PlayerbotSupportEngineTest, QueuedEmergencyDoesNotSurviveAHealedTarget)
{
    ASSERT_NO_FATAL_FAILURE(PrepareReservedHeal(true));
    auto& engine = _ai->DirectEngine();
    engine.Enqueue("native support probe", ACTION_CRITICAL_HEAL);
    ASSERT_TRUE(engine.Head());
    auto event = engine.Head()->getEvent();
    ASSERT_TRUE(event.GetExecutionIntent());
    _bot->SetFullHealth();
    EXPECT_EQ(engine.ExecuteAction("native support probe", event), ACTION_RESULT_IMPOSSIBLE);
    EXPECT_EQ(_receipt.Executions, 0u);
}

TEST_F(PlayerbotSupportEngineTest, AnAssignedTaskCannotSpendAnUnrelatedHealOrAcquireEmergencyAuthority)
{
    _ai->ChangeController(nullptr);
    sPlayerbotAIConfig.GroupSupportEnabled = true;
    ASSERT_NO_FATAL_FAILURE(PrepareReservedHeal(true));
    auto assigned = std::make_shared<ExecutionIntent>();
    assigned->Origin = ExecutionOrigin::AssignedTask;
    assigned->Actor = _ai->GetSupportState().Identity();
    assigned->ActorControlEpoch = _ai->GetSupportState().ControlEpoch();
    assigned->Token = _reservation;
    Event event("assigned support due");
    event.SetExecutionIntent(assigned);
    {
        SupportExecutionScope scope(_ai->GetSupportState(), assigned);
        ASSERT_TRUE(SupportExecutionPolicy::CheckScope(*_ai).Allowed);
    }
    EXPECT_EQ(_ai->DirectEngine().ExecuteAction("native support probe", event), ACTION_RESULT_IMPOSSIBLE);
    EXPECT_EQ(_receipt.UsefulChecks, 0u);
    EXPECT_EQ(_receipt.Executions, 0u);
    EXPECT_EQ(event.GetExecutionIntent()->Origin, ExecutionOrigin::AssignedTask);
}

TEST_F(PlayerbotSupportEngineTest, AnUrgentAssignedDefenseKeepsItsOwnTaskAuthorityAtEmergencyPriority)
{
    _ai->ChangeController(nullptr);
    sPlayerbotAIConfig.GroupSupportEnabled = true;
    ASSERT_NO_FATAL_FAILURE(PrepareReservedHeal(true));
    constexpr uint32 spellId = 33206;
    ASSERT_FALSE(sSpellMgr->GetSpellInfo(spellId));
    sSpellMgr->SetSpellInfoForTest(spellId, SpellInfoBuilder().WithId(spellId).Build());
    _extraSpell = spellId;
    ASSERT_TRUE(_bot->addSpell(spellId, SPEC_MASK_ALL, true));
    _receipt.SpellId = spellId;
    auto context = _ledger->Context();
    ++context.PlanRevision;
    _ledger->SetContext(context);
    auto const now = MonotonicNow();
    auto const& state = _ai->GetSupportState();
    SupportTask task;
    task.Family = AbilityFamily::PainSuppression;
    task.Token = {context, state.Identity(), 2, 1, state.ControlEpoch(), state.SpatialEpoch()};
    task.TargetGuid = _bot->GetGUID().GetRawValue();
    task.CastWindow = {now, now + 1000};
    task.EffectWindow = {now, now + 10000};
    task.Claims = {{{state.Identity().Guid, ResourceKind::SpellCooldown, spellId, 0}, {now, now + 1000}},
                   {{state.Identity().Guid, ResourceKind::Channel, 1, 0}, {now, now + 1000}}};
    ASSERT_TRUE(_ledger->Reserve(task, now).Allowed);
    auto assigned = std::make_shared<ExecutionIntent>();
    assigned->Origin = ExecutionOrigin::AssignedTask;
    assigned->Actor = state.Identity();
    assigned->ActorControlEpoch = state.ControlEpoch();
    assigned->Token = task.Token;
    Event event("assigned support due");
    event.SetExecutionIntent(assigned);
    auto& engine = _ai->DirectEngine();
    engine.Enqueue("native support probe", ACTION_RAID, event);
    ASSERT_TRUE(engine.Head());
    EXPECT_EQ(engine.Head()->getRelevance(), ACTION_EMERGENCY);
    EXPECT_EQ(engine.Head()->GetExecutionIntent(), assigned);
    EXPECT_FALSE(engine.Head()->GetExecutionIntent()->Emergency);
    EXPECT_EQ(engine.ExecuteAction("native support probe", engine.Head()->getEvent()), ACTION_RESULT_OK);
    EXPECT_EQ(_receipt.Origin, ExecutionOrigin::AssignedTask);
    EXPECT_EQ(_ledger->Find(task.Token)->Outcome, TaskOutcome::Pending);
}

TEST_F(PlayerbotSupportEngineTest, NativeAuthorizationDeterminesTheOwnerRatherThanAnEventOwnerOrSource)
{
    auto authorization = SelfAuthorization();
    ASSERT_TRUE(authorization);
    Event event("untrusted source", "", _controller);
    event.SetExecutionIntent(authorization);
    EXPECT_EQ(_ai->DirectEngine().ExecuteAction("native support probe", event), ACTION_RESULT_OK);
    EXPECT_EQ(_receipt.Executions, 1u);
    EXPECT_EQ(_receipt.Owner, _bot->GetGUID().GetRawValue());
    EXPECT_EQ(_receipt.Origin, ExecutionOrigin::AuthorizedManual);
}

TEST_F(PlayerbotSupportEngineTest, AChangedControllerRevokesAnAlreadyCapturedManualEvent)
{
    auto authorization = SelfAuthorization();
    ASSERT_TRUE(authorization);
    Event event("do", "", _bot);
    event.SetExecutionIntent(authorization);
    _ai->ChangeController(_bot);
    EXPECT_EQ(_ai->DirectEngine().ExecuteAction("native support probe", event), ACTION_RESULT_IMPOSSIBLE);
    EXPECT_EQ(_receipt.UsefulChecks, 0u);
    EXPECT_EQ(_receipt.Executions, 0u);
}

TEST_F(PlayerbotSupportEngineTest, AnEventCannotAdoptAReplacementSessionWithTheSamePlayerGuid)
{
    Event event("test", "", _controller);
    ASSERT_EQ(event.getOwner(), _controller);
    Player* replacement = CreateTestPlayer(_controller->GetGUID().GetCounter(), "NewSupportOwner");
    replacement->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
    ASSERT_NE(replacement->GetSession()->GetSessionEpoch(), _controller->GetSession()->GetSessionEpoch());
    ObjectAccessor::RemoveObject(_controller);
    ObjectAccessor::AddObject(replacement);
    EXPECT_EQ(event.getOwner(), nullptr);
    ObjectAccessor::RemoveObject(replacement);
    ObjectAccessor::AddObject(_controller);
}

TEST_F(PlayerbotSupportEngineTest, RepeatedChatCommandsPreserveTheirOwnImmutableMetadata)
{
    ChatCommandTrigger trigger(_ai.get(), "pve");
    auto first = std::make_shared<ExecutionIntent>();
    first->Token.Id = 11;
    auto second = std::make_shared<ExecutionIntent>();
    second->Token.Id = 12;
    trigger.EnqueueExternalEvent("first", _controller, first);
    trigger.EnqueueExternalEvent("second", _bot, second);
    trigger.Reset();  // A different engine must not discard an event it never checked.
    Event one = trigger.Check();
    EXPECT_EQ(one.getParam(), "first");
    ASSERT_TRUE(one.GetExecutionIntent());
    EXPECT_EQ(one.GetExecutionIntent()->Token.Id, 11u);
    trigger.Reset();
    Event two = trigger.Check();
    EXPECT_EQ(two.getParam(), "second");
    ASSERT_TRUE(two.GetExecutionIntent());
    EXPECT_EQ(two.GetExecutionIntent()->Token.Id, 12u);
    EXPECT_EQ(one.GetExecutionIntent()->Token.Id, 11u);
    trigger.Reset();
    EXPECT_TRUE(!trigger.Check());
}

TEST_F(PlayerbotSupportEngineTest, DirectChatInputWaitsForTheBotMapPumpAndKeepsManualAuthority)
{
    _ai->HandleCommand(CHAT_MSG_WHISPER, "do native support probe", _bot);
    EXPECT_EQ(_receipt.Executions, 0u);
    _ai->PumpCommands();
    EXPECT_EQ(_receipt.Executions, 1u);
    EXPECT_EQ(_receipt.Owner, _bot->GetGUID().GetRawValue());
    EXPECT_EQ(_receipt.Origin, ExecutionOrigin::AuthorizedManual);
}

TEST_F(PlayerbotSupportEngineTest, ASeparatedCommandBatchCannotBypassThePerUpdateExecutionBudget)
{
    auto const separator = sPlayerbotAIConfig.CommandSeparator;
    sPlayerbotAIConfig.CommandSeparator = ";";
    std::string batch = "do native support probe";
    for (std::size_t count = 1; count < 5; ++count)
        batch += ";do native support probe";
    _ai->HandleCommand(CHAT_MSG_WHISPER, batch, _bot);
    _ai->PumpCommands();
    EXPECT_EQ(_receipt.Executions, 3u);
    _ai->PumpCommands();
    EXPECT_EQ(_receipt.Executions, 5u);
    EXPECT_EQ(_receipt.Origin, ExecutionOrigin::AuthorizedManual);
    sPlayerbotAIConfig.CommandSeparator = separator;
}

TEST_F(PlayerbotSupportEngineTest, DeferredChatCarriesTheAuthorityCapturedWhenTheBotAcceptedIt)
{
    _ai->HandleCommand(CHAT_MSG_WHISPER, "probe", _bot);
    _ai->PumpCommands();
    auto* trigger = _ai->GetAiObjectContext()->GetTrigger("probe");
    ASSERT_TRUE(trigger);
    Event event = trigger->Check();
    ASSERT_FALSE(!event);
    ASSERT_TRUE(event.GetExecutionIntent());
    EXPECT_EQ(event.GetExecutionIntent()->Origin, ExecutionOrigin::AuthorizedManual);
    EXPECT_EQ(event.getOwner(), _bot);
    EXPECT_EQ(_ai->DirectEngine().ExecuteAction("native support probe", event), ACTION_RESULT_OK);
    EXPECT_EQ(_receipt.Executions, 1u);
    EXPECT_FALSE(_ai->GetSupportState().Intent());
}

TEST_F(PlayerbotSupportEngineTest, DeferredCommandsDoNotAcquireFreshAuthorityAfterAnInterveningRevocation)
{
    _receipt.RevokeDuringExecute = true;
    _ai->HandleCommand(CHAT_MSG_WHISPER, "probe", _bot);
    _ai->HandleCommand(CHAT_MSG_WHISPER, "do native support probe", _bot);
    _ai->PumpCommands();
    EXPECT_EQ(_receipt.Executions, 1u);
    auto* trigger = _ai->GetAiObjectContext()->GetTrigger("probe");
    ASSERT_TRUE(trigger);
    EXPECT_TRUE(!trigger->Check());
}
}  // namespace

TEST_F(PlayerbotSupportEngineTest, OwnedWaitingRejectsAutomaticEngineActionsBeforeUsefulAndAllExecutionEntrypoints)
{
    ASSERT_NO_FATAL_FAILURE(HoldForOwnedRun());
    auto& engine = _ai->DirectEngine();
    engine.Enqueue("native support probe", 100.0f);
    EXPECT_FALSE(engine.DoNextAction(nullptr));
    EXPECT_EQ(engine.ExecuteAction("native support probe"), ACTION_RESULT_IMPOSSIBLE);
    auto* action = _ai->GetAiObjectContext()->GetAction("native support probe");
    ASSERT_TRUE(action);
    EXPECT_FALSE(engine.Invoke(action));
    EXPECT_EQ(_receipt.UsefulChecks, 0u);
    EXPECT_EQ(_receipt.Executions, 0u);
    EatAction eat(_ai.get());
    DrinkAction drink(_ai.get());
    AvoidAoeAction avoid(_ai.get());
    FleeAction flee(_ai.get());
    EXPECT_TRUE(SupportExecutionPolicy::AllowAction(*_ai, eat));
    EXPECT_TRUE(SupportExecutionPolicy::AllowAction(*_ai, drink));
    EXPECT_TRUE(SupportExecutionPolicy::AllowAction(*_ai, avoid));
    EXPECT_TRUE(SupportExecutionPolicy::AllowAction(*_ai, flee));
}

TEST_F(PlayerbotSupportEngineTest, WaitingDoesNotTurnAForgedManualOriginIntoControlButAllowsRealAuthorization)
{
    ASSERT_NO_FATAL_FAILURE(HoldForOwnedRun());
    auto forged = std::make_shared<ExecutionIntent>();
    forged->Origin = ExecutionOrigin::AuthorizedManual;
    forged->Actor = _ai->GetSupportState().Identity();
    forged->ActorControlEpoch = _ai->GetSupportState().ControlEpoch();
    Event event("native support probe", "", _bot);
    event.SetExecutionIntent(forged);
    EXPECT_EQ(_ai->DirectEngine().ExecuteAction("native support probe", event), ACTION_RESULT_IMPOSSIBLE);
    EXPECT_EQ(_receipt.UsefulChecks, 0u);
    auto manual = SelfAuthorization();
    ASSERT_TRUE(manual);
    event.SetExecutionIntent(manual);
    EXPECT_EQ(_ai->DirectEngine().ExecuteAction("native support probe", event), ACTION_RESULT_OK);
    EXPECT_EQ(_receipt.Executions, 1u);
    EXPECT_EQ(_receipt.Origin, ExecutionOrigin::AuthorizedManual);
}

TEST_F(PlayerbotSupportEngineTest, WaitingAllowsFriendlyPreparationButPositiveTeleportCannotUseTheRawSpellFastPath)
{
    ASSERT_NO_FATAL_FAILURE(HoldForOwnedRun());
    auto* heal = SpellInfoBuilder()
                     .WithId(ProbeHealSpell)
                     .WithEffect(0, SPELL_EFFECT_HEAL)
                     .WithEffectImplicitTargets(0, TARGET_UNIT_TARGET_ALLY)
                     .Build();
    sSpellMgr->SetSpellInfoForTest(ProbeHealSpell, heal);
    _registeredSpell = true;
    _extraSpell = 900007;
    auto* teleport = SpellInfoBuilder().WithId(_extraSpell).WithEffect(0, SPELL_EFFECT_TELEPORT_UNITS).Build();
    sSpellMgr->SetSpellInfoForTest(_extraSpell, teleport);
    ASSERT_TRUE(heal->IsPositive());
    ASSERT_TRUE(teleport->IsPositive());
    _receipt.SpellId = ProbeHealSpell;
    EXPECT_EQ(_ai->DirectEngine().ExecuteAction("native support probe"), ACTION_RESULT_OK);
    EXPECT_TRUE(SupportExecutionPolicy::AllowSpell(*_ai, ProbeHealSpell, _bot));
    EXPECT_FALSE(SupportExecutionPolicy::AllowLocationSpell(*_ai, _extraSpell));
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(*_ai, _extraSpell, _bot));
    _receipt.SpellId = _extraSpell;
    EXPECT_EQ(_ai->DirectEngine().ExecuteAction("native support probe"), ACTION_RESULT_IMPOSSIBLE);
    EXPECT_EQ(_receipt.Executions, 1u);
    ASSERT_FALSE(sSpellMgr->GetSpellInfo(16190));
    auto* tide = SpellInfoBuilder()
                     .WithId(16190)
                     .WithEffect(0, SPELL_EFFECT_SUMMON)
                     .WithEffectImplicitTargets(0, TARGET_UNIT_CASTER)
                     .Build();
    sSpellMgr->SetSpellInfoForTest(16190, tide);
    _waitingTotem = 16190;
    EXPECT_TRUE(SupportExecutionPolicy::AllowSpell(*_ai, 16190, _bot));
    EXPECT_TRUE(SupportExecutionPolicy::AllowLocationSpell(*_ai, 16190));
    auto manual = SelfAuthorization();
    ASSERT_TRUE(manual);
    {
        SupportExecutionScope scope(_ai->GetSupportState(), manual);
        EXPECT_TRUE(SupportExecutionPolicy::AllowLocationSpell(*_ai, _extraSpell));
    }
    EXPECT_FALSE(SupportExecutionPolicy::AllowLocationSpell(*_ai, _extraSpell));
    teleport->Effects[0].Effect = SPELL_EFFECT_SUMMON;
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(*_ai, _extraSpell, _bot));
    // Supplied SpellInfo inputs test policy classification; no native cast/teleport success is claimed.
}

TEST_F(PlayerbotSupportEngineTest, SpatialContextChangesKeepWaitingWhileNewHumanControlCannotInheritTheOldRestriction)
{
    ASSERT_NO_FATAL_FAILURE(HoldForOwnedRun());
    _ai->GetSupportState().InvalidateContext(SupportReason::StaleContext);
    EXPECT_TRUE(IsPveRunWaiting(*_ai));
    EXPECT_EQ(_ai->DirectEngine().ExecuteAction("native support probe"), ACTION_RESULT_IMPOSSIBLE);
    _ai->ChangeController(_controller);
    SupportExecutionPolicy::Refresh(*_ai);
    EXPECT_FALSE(IsPveRunWaiting(*_ai));
    EXPECT_TRUE(SharedPveActorClaims()->Owns(_waitingOwner, _bot->GetGUID().GetRawValue()));
    EXPECT_EQ(_ai->DirectEngine().ExecuteAction("native support probe"), ACTION_RESULT_OK);
}

TEST_F(PlayerbotSupportEngineTest, RevokedControlDoesNotReleaseAnAutomaticActorsExistingRunClaim)
{
    ASSERT_NO_FATAL_FAILURE(HoldForOwnedRun());
    ASSERT_FALSE(_bot->IsInCombat());
    auto& state = _ai->GetSupportState();
    state.SetPaused(true);
    EXPECT_FALSE(IsPveRunWaiting(*_ai));
    EXPECT_TRUE(SharedPveActorClaims()->Owns(_waitingOwner, _bot->GetGUID().GetRawValue()));
    EXPECT_EQ(_ai->DirectEngine().ExecuteAction("native support probe"), ACTION_RESULT_IMPOSSIBLE);
    state.SetPaused(false);
    EXPECT_FALSE(IsPveRunWaiting(*_ai));
    EXPECT_EQ(_ai->DirectEngine().ExecuteAction("native support probe"), ACTION_RESULT_IMPOSSIBLE);
    EXPECT_EQ(SharedPveActorClaims()->Release(_waitingOwner), 1u);
    EXPECT_EQ(_ai->DirectEngine().ExecuteAction("native support probe"), ACTION_RESULT_OK);
    EXPECT_EQ(_receipt.Executions, 1u);
}

TEST_F(PlayerbotSupportEngineTest, AnOwnedAutomaticRunCannotSubstituteTheFoodCheatForMissingRealConsumables)
{
    ASSERT_NO_FATAL_FAILURE(HoldForOwnedRun());
    _ai->GetSupportState().SetPaused(true);
    _ai->GetSupportState().SetPaused(false);
    ASSERT_FALSE(IsPveRunWaiting(*_ai));
    ASSERT_TRUE(SharedPveActorClaims()->Owns(_waitingOwner, _bot->GetGUID().GetRawValue()));
    _ai->SetCheat(BotCheatMask::food);
    ASSERT_TRUE(_ai->HasCheat(BotCheatMask::food));
    _bot->SetMaxHealth(100);
    _bot->SetHealth(85);
    _bot->SetMaxPower(POWER_MANA, 100);
    _bot->SetPower(POWER_MANA, 50);
    EatAction eat(_ai.get());
    DrinkAction drink(_ai.get());
    EXPECT_FALSE(eat.isPossible());
    EXPECT_FALSE(drink.isPossible());
    EXPECT_EQ(_ai->DirectEngine().ExecuteAction("eat"), ACTION_RESULT_IMPOSSIBLE);
    EXPECT_EQ(_ai->DirectEngine().ExecuteAction("drink"), ACTION_RESULT_IMPOSSIBLE);
    EXPECT_EQ(_bot->GetHealth(), 85u);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 50u);
    EXPECT_FALSE(_bot->HasAura(25990));
    auto manual = SelfAuthorization();
    ASSERT_TRUE(manual);
    {
        SupportExecutionScope scope(_ai->GetSupportState(), manual);
        EXPECT_TRUE(SupportExecutionPolicy::AllowAction(*_ai, eat));
        EXPECT_TRUE(eat.isPossible());  // Explicit authorized manual behavior keeps the configured cheat policy.
    }
    EXPECT_FALSE(eat.isPossible());
    SharedPveActorClaims()->Release(_waitingOwner);
    EXPECT_TRUE(eat.isPossible());  // Ordinary activity retains its preexisting server configuration.
}

TEST_F(PlayerbotSupportEngineTest, StagedRestTriggersHaveStableOwnedLifetimeAcrossEngineStrategyReinitialization)
{
    ASSERT_NO_FATAL_FAILURE(HoldForOwnedRun());
    UseFoodStrategy strategy(_ai.get());
    std::vector<TriggerNode*> first, second;
    strategy.InitTriggers(first);
    strategy.InitTriggers(second);
    for (auto const* name : {"pve run food", "pve run drink"})
    {
        auto find = [&](auto const& nodes)
        {
            auto result = std::find_if(nodes.begin(), nodes.end(), [&](auto* node) { return node->getName() == name; });
            return result == nodes.end() ? nullptr : (*result)->getTrigger();
        };
        auto* trigger = find(first);
        EXPECT_NE(trigger, nullptr);
        EXPECT_EQ(trigger, find(second));
        if (trigger)
            EXPECT_FALSE(trigger->IsActive());  // A control claim without a real staged frame is not rest demand.
    }
    for (auto* node : first)
        delete node;
    for (auto* node : second)
        delete node;
}

TEST_F(PlayerbotSupportEngineTest, OwnedPostcombatTargetCleanupReturnsToNoncombatWithoutReleasingTheRun)
{
    ASSERT_NO_FATAL_FAILURE(HoldForOwnedRun());
    ASSERT_TRUE(_bot->IsAlive());
    ASSERT_FALSE(_bot->IsInCombat());
    _ai->ChangeEngine(BOT_STATE_COMBAT);
    ASSERT_EQ(_ai->GetState(), BOT_STATE_COMBAT);
    auto authority = _ai->GetSupportState().CaptureControlAuthority();
    auto controlEpoch = _ai->GetSupportState().ControlEpoch();
    auto* cleanup = _ai->GetAiObjectContext()->GetAction("drop target");
    ASSERT_TRUE(cleanup);
    EXPECT_TRUE(SupportExecutionPolicy::AllowAction(*_ai, *cleanup));
    ::Action impostor(_ai.get(), "drop target");
    EXPECT_FALSE(SupportExecutionPolicy::AllowAction(*_ai, impostor));
    EXPECT_EQ(_ai->DirectEngine().ExecuteAction("drop target"), ACTION_RESULT_OK);
    EXPECT_EQ(_ai->GetState(), BOT_STATE_NON_COMBAT);
    EXPECT_FALSE(_bot->IsInCombat());
    EXPECT_FALSE(_bot->GetVictim());
    EXPECT_TRUE(IsPveRunWaiting(*_ai));
    EXPECT_TRUE(SharedPveActorClaims()->Owns(_waitingOwner, _bot->GetGUID().GetRawValue()));
    EXPECT_EQ(_ai->GetSupportState().ControlEpoch(), controlEpoch);
    EXPECT_EQ(_ai->GetSupportState().CaptureControlAuthority(), authority);
    EXPECT_EQ(_ai->DirectEngine().ExecuteAction("native support probe"), ACTION_RESULT_IMPOSSIBLE);
    EXPECT_EQ(_receipt.Executions, 0u);
    _bot->setDeathState(DeathState::Corpse);
    EXPECT_FALSE(SupportExecutionPolicy::AllowAction(*_ai, *cleanup));
    _bot->setDeathState(DeathState::Alive);
}

TEST_F(PlayerbotSupportEngineTest, OwnedWaitingAllowsSafePetStanceWithoutGrantingAnAttack)
{
    ASSERT_NO_FATAL_FAILURE(HoldForOwnedRun());
    auto original = sPlayerbotAIConfig.DefaultPetStance;
    struct Restore
    {
        int32 Stance;
        ~Restore() { sPlayerbotAIConfig.DefaultPetStance = Stance; }
    } restore{original};
    SetPetStanceAction stance(_ai.get());
    PetAttackAction attack(_ai.get());
    ::Action impostor(_ai.get(), "set pet stance");
    auto authority = _ai->GetSupportState().CaptureControlAuthority();
    auto epoch = _ai->GetSupportState().ControlEpoch();
    for (auto configured : {0, 1})
    {
        sPlayerbotAIConfig.DefaultPetStance = configured;
        EXPECT_TRUE(SupportExecutionPolicy::AllowAction(*_ai, stance));
        EXPECT_FALSE(SupportExecutionPolicy::AllowAction(*_ai, impostor));
        EXPECT_FALSE(SupportExecutionPolicy::AllowAction(*_ai, attack));
    }
    for (auto configured : {-1, 2, 3})
    {
        sPlayerbotAIConfig.DefaultPetStance = configured;
        EXPECT_FALSE(SupportExecutionPolicy::AllowAction(*_ai, stance));
    }
    sPlayerbotAIConfig.DefaultPetStance = 1;
    _bot->setDeathState(DeathState::Corpse);
    EXPECT_FALSE(SupportExecutionPolicy::AllowAction(*_ai, stance));
    _bot->setDeathState(DeathState::Alive);
    EXPECT_TRUE(IsPveRunWaiting(*_ai));
    EXPECT_EQ(_ai->GetSupportState().CaptureControlAuthority(), authority);
    EXPECT_EQ(_ai->GetSupportState().ControlEpoch(), epoch);
    EXPECT_FALSE(_bot->GetVictim());
    EXPECT_FALSE(_bot->IsInCombat());
}

TEST_F(PlayerbotSupportEngineTest, WaitingResolvesOnlyNativeCasterOnlyPreparationWithoutAnExplicitTarget)
{
    ASSERT_NO_FATAL_FAILURE(HoldForOwnedRun());
    _extraSpell = 900008;
    auto* info = SpellInfoBuilder()
                     .WithId(_extraSpell)
                     .WithEffect(0, SPELL_EFFECT_APPLY_AURA)
                     .WithEffectImplicitTargets(0, TARGET_UNIT_CASTER)
                     .Build();
    info->Effects[0].ApplyAuraName = SPELL_AURA_MOD_REGEN;
    sSpellMgr->SetSpellInfoForTest(_extraSpell, info);
    ASSERT_TRUE(info->IsPositive());
    EXPECT_TRUE(SupportExecutionPolicy::AllowSpell(*_ai, _extraSpell, nullptr));
    info->Effects[0].TargetA = SpellImplicitTargetInfo(TARGET_UNIT_TARGET_ALLY);
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(*_ai, _extraSpell, nullptr));
    info->Effects[0].TargetA = SpellImplicitTargetInfo(TARGET_UNIT_CASTER);
    info->Effects[0].TargetB = SpellImplicitTargetInfo(TARGET_UNIT_TARGET_ALLY);
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(*_ai, _extraSpell, nullptr));
    info->Effects[0].TargetB = SpellImplicitTargetInfo(0);
    info->Effects[0].Effect = SPELL_EFFECT_TELEPORT_UNITS;
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(*_ai, _extraSpell, nullptr));
    info->Effects[0].Effect = SPELL_EFFECT_APPLY_AURA;
    info->Effects[0].ApplyAuraName = SPELL_AURA_MOD_CHARM;
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(*_ai, _extraSpell, nullptr));
}
