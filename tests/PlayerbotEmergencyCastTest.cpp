/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <chrono>
#include <memory>
#include <thread>

#include "AiObjectContext.h"
#include "Group.h"
#include "GroupRosterStore.h"
#include "ObjectAccessor.h"
#include "PlayerbotAI.h"
#include "PlayerbotMgr.h"
#include "Spell.h"
#include "SpellAuras.h"
#include "SpellInfoTestHelper.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "SupportEffectObserver.h"
#include "SupportExecutionPolicy.h"

// The core fixture imports testing::Action and testing::Optional. Keep it after the module declarations.
#include "PlayerbotOwnedFixture.h"

using namespace PlayerbotPve;

namespace
{
class EmergencyCastGroup : public Group
{
public:
    explicit EmergencyCastGroup(Player* leader)
    {
        m_guid = ObjectGuid::Create<HighGuid::Group>(920017);
        m_leaderGuid = leader->GetGUID();
    }
};

class PlayerbotEmergencyCastTest : public PlayerbotOwnedFixture
{
protected:
    void SetUp() override
    {
        PlayerbotOwnedFixture::SetUp();
        _enabled = sPlayerbotAIConfig.Enabled;
        _criticalHealth = sPlayerbotAIConfig.CriticalHealth;
        sPlayerbotAIConfig.Enabled = true;
        sPlayerbotAIConfig.CriticalHealth = 20;
        AiObjectContext::BuildAllSharedContexts();
        _bot = CreateTestPlayer(920016, "EmergencyCaster");
        _bot->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
        ObjectAccessor::AddObject(_bot);
        sPlayerbotsMgr.AddPlayerbotData(_bot, true);
        _ai = sPlayerbotsMgr.GetLifecycleAI(_bot);
        ASSERT_TRUE(_ai);
        _bot->SetLevel(80);
        _bot->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
        _bot->SetMaxHealth(100);
        _bot->SetHealth(1);
        auto* enemy = CreateTestCreature(920018, 1, TEST_FACTION_HOSTILE_TO_ALL);
        _bot->SetInCombatWith(enemy);
        ASSERT_TRUE(_bot->IsInCombat());
        ASSERT_FALSE(sSpellMgr->GetSpellInfo(HealSpell));
        auto* info = SpellInfoBuilder()
                         .WithId(HealSpell)
                         .WithEffect(0, SPELL_EFFECT_HEAL)
                         .WithEffectImplicitTargets(0, TARGET_UNIT_TARGET_ALLY)
                         .Build();
        _castTime = {HealSpell, 6000};
        info->CastTimeEntry = &_castTime;
        sSpellMgr->SetSpellInfoForTest(HealSpell, info);
        _registeredSpell = true;
        ASSERT_TRUE(_bot->addSpell(HealSpell, SPEC_MASK_ALL, true));
        _group = std::make_unique<EmergencyCastGroup>(_bot);
        _bot->SetGroup(_group.get(), 0);
        SupportExecutionPolicy::Refresh(*_ai);
        auto now = MonotonicNow();
        auto& store = GroupRosterStore::Instance();
        GroupRosterSnapshot roster;
        roster.GroupGuid = _group->GetGUID().GetRawValue();
        roster.LeaderGuid = _bot->GetGUID().GetRawValue();
        roster.LeaderSessionEpoch = _bot->GetSession()->GetSessionEpoch();
        roster.Members = {{roster.LeaderGuid, roster.LeaderSessionEpoch, 0, 0, RosterMemberKind::Bot}};
        auto revision = store.Ensure(roster.GroupGuid);
        ASSERT_TRUE(store.Publish(roster, revision, now));
        auto snapshot = store.Snapshot(roster.GroupGuid, now);
        ASSERT_TRUE(snapshot);
        auto& state = _ai->GetSupportState();
        auto ledger = std::make_shared<SupportReservations>();
        ledger->SetContext(
            {roster.GroupGuid, _bot->GetMapId(), _bot->GetInstanceId(), 1, 1, 1, 1, 1, snapshot->Revision});
        SupportTask task;
        task.Token = {ledger->Context(), state.Identity(), 1, 1, state.ControlEpoch(), state.SpatialEpoch()};
        task.CastWindow = {now, now + 1000};
        task.EffectWindow = {now, now + 10000};
        task.Claims = {{{state.Identity().Guid, ResourceKind::Channel, 1, 0}, {now, now + 10000}}};
        ASSERT_TRUE(ledger->Reserve(task, now).Allowed);
        ASSERT_TRUE(state.Bind(ledger));
    }

    void TearDown() override
    {
        if (_bot)
        {
            _bot->InterruptNonMeleeSpells(true);
            _bot->m_Events.KillAllEvents(true);
            _bot->RemoveAurasDueToSpell(ModifierSpell);
        }
        _observer.Clear();
        if (_ai)
        {
            sPlayerbotsMgr.RemovePlayerBotData(_bot->GetGUID(), true);
            delete _ai;
            _ai = nullptr;
        }
        if (_group)
        {
            _bot->SetGroup(nullptr);
            _group.reset();
        }
        GroupRosterStore::Instance().Clear();
        if (_registeredSpell)
            sSpellMgr->SetSpellInfoForTest(HealSpell, nullptr);
        if (_registeredModifier)
            sSpellMgr->SetSpellInfoForTest(ModifierSpell, nullptr);
        if (_bot)
            ObjectAccessor::RemoveObject(_bot);
        sPlayerbotAIConfig.Enabled = _enabled;
        sPlayerbotAIConfig.CriticalHealth = _criticalHealth;
        PlayerbotOwnedFixture::TearDown();
    }

    Spell* BeginHeal()
    {
        auto* spell = new Spell(_bot, sSpellMgr->GetSpellInfo(HealSpell), TRIGGERED_NONE);
        SpellCastTargets targets;
        targets.SetUnitTarget(_bot);
        spell->m_targets = targets;
        EXPECT_TRUE(_observer.CheckCast(_bot, spell, true));
        EXPECT_EQ(spell->prepare(&targets), SPELL_CAST_OK);
        EXPECT_EQ(spell->GetCastTime(), 6000);
        EXPECT_EQ(_bot->GetCurrentSpell(CURRENT_GENERIC_SPELL), spell);
        _observer.Prepared(_bot, spell);
        return spell;
    }

    static constexpr uint32 HealSpell = 900018;
    static constexpr uint32 ModifierSpell = 900019;
    bool _enabled = false;
    std::uint32_t _criticalHealth = 0;
    bool _registeredSpell = false;
    bool _registeredModifier = false;
    SpellCastTimesEntry _castTime{};
    Player* _bot = nullptr;
    PlayerbotAI* _ai = nullptr;
    std::unique_ptr<EmergencyCastGroup> _group;
    SupportEffectObserver _observer;
};
}  // namespace

TEST_F(PlayerbotEmergencyCastTest, AdmittedHealMayFinishAfterTheEmergencyStartWindow)
{
    auto* spell = BeginHeal();
    ASSERT_TRUE(_observer.CheckCast(_bot, spell, false));
    std::this_thread::sleep_for(std::chrono::milliseconds(2100));
    _bot->SetFullHealth();
    EXPECT_TRUE(_observer.CheckCast(_bot, spell, false));
    _ai->GetSupportState().Revoke(SupportReason::Cancelled);
    EXPECT_FALSE(_observer.CheckCast(_bot, spell, false));
}

TEST_F(PlayerbotEmergencyCastTest, PhaseChangeRevokesAnAdmittedEmergencyCast)
{
    auto* spell = BeginHeal();
    ASSERT_TRUE(_observer.CheckCast(_bot, spell, false));
    _bot->SetPhaseMask(2, false);
    EXPECT_FALSE(_observer.CheckCast(_bot, spell, false));
}

TEST_F(PlayerbotEmergencyCastTest, NewOrdinaryCastDoesNotUseAnOldAdmission)
{
    auto* first = BeginHeal();
    ASSERT_TRUE(_observer.CheckCast(_bot, first, false));
    first->cancel();
    _ai->GetSupportState().Revoke(SupportReason::Cancelled);
    _bot->SetFullHealth();
    auto* second = BeginHeal();
    ASSERT_NE(first, second);
    _observer.Cancelled(_bot, first);
    EXPECT_TRUE(_observer.CheckCast(_bot, second, false));
}

TEST_F(PlayerbotEmergencyCastTest, ObservedCastUsageReadsTheNativeTimerInsteadOfAFreshForecast)
{
    auto* spell = BeginHeal();
    ASSERT_TRUE(_observer.CheckCast(_bot, spell, false));
    _castTime.CastTime = 0;
    auto forecast = ForecastSupportBudget(*_bot, HealSpell);
    ASSERT_TRUE(forecast);
    EXPECT_EQ(forecast->CastOccupancy, 1u);
    auto usage = ObserveSupportUsage(*_bot, *spell);
    EXPECT_EQ(usage.CastOccupancy, 6000u);
    EXPECT_EQ(usage.GlobalCooldown, 0u);
}

TEST_F(PlayerbotEmergencyCastTest, ACurrentInstantProcFitsBeforeAFutureReservationWithoutEmergencyAuthority)
{
    auto* info = const_cast<SpellInfo*>(sSpellMgr->GetSpellInfo(HealSpell));
    info->SpellFamilyName = SPELLFAMILY_MAGE;
    info->SpellFamilyFlags = flag96(1, 0, 0);
    info->StartRecoveryTime = 1500;
    info->StartRecoveryCategory = 133;
    auto& state = _ai->GetSupportState();
    auto ledger = state.Reservations();
    ASSERT_TRUE(ledger);
    auto context = ledger->Context();
    ++context.PlanRevision;
    ledger->SetContext(context);
    auto const now = MonotonicNow();
    SupportTask task;
    task.Token = {context, state.Identity(), 2, 1, state.ControlEpoch(), state.SpatialEpoch()};
    task.CastWindow = {now + 3000, now + 4000};
    task.EffectWindow = {now + 3000, now + 10000};
    task.Claims = {{{state.Identity().Guid, ResourceKind::Channel, 1, 0}, {now + 3000, now + 7000}},
                   {{state.Identity().Guid, ResourceKind::Channel, 2, 0}, {now + 3000, now + 4500}}};
    ASSERT_TRUE(ledger->Reserve(task, now).Allowed);
    _bot->SetFullHealth();
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(*_ai, HealSpell, _bot));
    ASSERT_FALSE(sSpellMgr->GetSpellInfo(ModifierSpell));
    auto* modifier = SpellInfoBuilder()
                         .WithId(ModifierSpell)
                         .WithSpellFamilyName(SPELLFAMILY_MAGE)
                         .WithProcCharges(1)
                         .WithEffect(0, SPELL_EFFECT_APPLY_AURA, SPELL_AURA_ADD_PCT_MODIFIER)
                         .WithEffectMiscValue(0, SPELLMOD_CASTING_TIME)
                         .WithEffectBasePoints(0, -100)
                         .Build();
    modifier->Effects[0].SpellClassMask = flag96(1, 0, 0);
    sSpellMgr->SetSpellInfoForTest(ModifierSpell, modifier);
    _registeredModifier = true;
    auto* aura = _bot->AddAura(ModifierSpell, _bot);
    ASSERT_TRUE(aura);
    ASSERT_EQ(aura->GetCharges(), 1u);
    auto forecast = ForecastSupportBudget(*_bot, *info);
    ASSERT_TRUE(forecast);
    EXPECT_EQ(forecast->CastOccupancy, 6000u);
    EXPECT_TRUE(SupportExecutionPolicy::AllowSpell(*_ai, HealSpell, _bot));
    EXPECT_FALSE(state.Intent());
    _bot->SetUnitMovementFlags(MOVEMENTFLAG_FORWARD);
    Spell current(_bot, info, TRIGGERED_NONE);
    _bot->SetSpellModTakingSpell(&current, true);
    bool possible = _ai->CanCastSpell(HealSpell, _bot);
    _bot->SetSpellModTakingSpell(&current, false);
    EXPECT_TRUE(possible);
    EXPECT_TRUE(current.m_appliedMods.empty());
    EXPECT_EQ(aura->GetCharges(), 1u);
    EXPECT_EQ(ledger->Find(task.Token)->State, TaskState::Reserved);
}

TEST_F(PlayerbotEmergencyCastTest, CurrentCastStartDelayUsesTheActualOccupiedTimerWithoutInterruptingTheHeal)
{
    auto* spell = BeginHeal();
    auto const* info = sSpellMgr->GetSpellInfo(HealSpell);
    ASSERT_TRUE(info);
    _castTime.CastTime = 0;  // A new forecast must not erase the existing native six-second cast.
    auto mana = _bot->GetPower(POWER_MANA);
    auto health = _bot->GetHealth();
    auto timer = spell->GetCastTimeRemaining();
    ASSERT_EQ(timer, 6000);
    for (unsigned sample = 0; sample < 100; ++sample)
    {
        EXPECT_EQ(ObserveSupportCastStartDelay(*_bot, *info), 6000u);
        EXPECT_EQ(_bot->GetCurrentSpell(CURRENT_GENERIC_SPELL), spell);
        EXPECT_EQ(spell->GetCastTimeRemaining(), timer);
        EXPECT_EQ(_bot->GetPower(POWER_MANA), mana);
        EXPECT_EQ(_bot->GetHealth(), health);
    }
    spell->setState(SPELL_STATE_DELAYED);  // Explicit native-slot state control, not a projectile flight proof.
    _bot->ClearUnitState(UNIT_STATE_CASTING);
    EXPECT_EQ(ObserveSupportCastStartDelay(*_bot, *info), 0u);
    spell->setState(SPELL_STATE_PREPARING);
    _bot->AddUnitState(UNIT_STATE_CASTING);
}

TEST_F(PlayerbotEmergencyCastTest, PendingCastManaReadsThePreparedNativeCostWithoutSpendingItTwice)
{
    auto* info = const_cast<SpellInfo*>(sSpellMgr->GetSpellInfo(HealSpell));
    ASSERT_TRUE(info);
    info->ManaCost = 500;
    info->PowerType = POWER_MANA;
    _bot->setPowerType(POWER_MANA);
    _bot->SetCreateMana(1000);
    _bot->SetMaxPower(POWER_MANA, 1000);
    _bot->SetPower(POWER_MANA, 1000);
    EXPECT_EQ(ObserveSupportPendingCastMana(*_bot), 0u);
    auto* spell = BeginHeal();
    ASSERT_EQ(spell->GetPowerCost(), 500);
    for (unsigned sample = 0; sample < 100; ++sample)
    {
        EXPECT_EQ(ObserveSupportPendingCastMana(*_bot), 500u);
        EXPECT_EQ(_bot->GetPower(POWER_MANA), 1000u);
        EXPECT_EQ(_bot->GetCurrentSpell(CURRENT_GENERIC_SPELL), spell);
        EXPECT_EQ(spell->GetCastTimeRemaining(), 6000);
    }
}
