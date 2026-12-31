/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <algorithm>
#include <array>
#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "Action.h"
#include "AiObjectContext.h"
#include "AutomaticDefensiveSupport.h"
#include "BotActivityRuntime.h"
#include "ChannelCoveragePolicy.h"
#include "Group.h"
#include "GroupRosterStore.h"
#include "GroupSupportMgr.h"
#include "MovementGenerator.h"
#include "ObjectAccessor.h"
#include "PlayerbotAI.h"
#include "PlayerbotMgr.h"
#include "PlayerbotNativeSpellObserver.h"
#include "ScriptMgr.h"
#include "Spell.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SpellHistory.h"
#include "SpellInfoTestHelper.h"
#include "SpellMgr.h"
#include "SpellScript.h"
#include "SpellScriptLoader.h"
#include "SupportCapability.h"
#include "SupportEffectObserver.h"
#include "SupportExecutionPolicy.h"

// The core fixture imports testing::Action and testing::Optional. Keep it after the module declarations.
#include "PlayerbotOwnedFixture.h"

void AddPlayerbotsPveHealObserverScript();

using namespace PlayerbotPve;

namespace
{
class HealEffectSpellAccess : public Spell
{
public:
    static void Attach(Spell& spell, SpellScript* script)
    {
        auto scripts = &HealEffectSpellAccess::m_loadedScripts;
        (spell.*scripts).push_back(script);
    }
};

class HealEffectGroup : public Group
{
public:
    explicit HealEffectGroup(Player* leader)
    {
        m_guid = ObjectGuid::Create<HighGuid::Group>(920035);
        m_leaderGuid = leader->GetGUID();
    }

    void MarkRaid() { m_groupType = GROUPTYPE_RAID; }
};

class ChannelEffectUnitAccess : public Unit
{
public:
    static void UpdateSpells(Unit& unit, uint32 diff)
    {
        auto update = &ChannelEffectUnitAccess::_UpdateSpells;
        (unit.*update)(diff);
    }
};

class ScopedPlayerbotBeginDeferral
{
public:
    ScopedPlayerbotBeginDeferral()
    {
        auto& hooks = ScriptRegistry<PlayerScript>::EnabledHooks[PLAYERHOOK_ON_SPELL_CAST];
        auto found = std::find_if(hooks.begin(), hooks.end(), [](PlayerScript* script)
                                  { return script->GetName() == "PlayerbotPvePlayerObserver"; });
        if (found != hooks.end())
        {
            _script = *found;
            _position = static_cast<std::size_t>(found - hooks.begin());
            hooks.erase(found);
        }
    }

    ~ScopedPlayerbotBeginDeferral()
    {
        if (_script)
        {
            auto& hooks = ScriptRegistry<PlayerScript>::EnabledHooks[PLAYERHOOK_ON_SPELL_CAST];
            hooks.insert(hooks.begin() + std::min(_position, hooks.size()), _script);
        }
    }

    bool IsDeferred() const { return _script != nullptr; }
    ScopedPlayerbotBeginDeferral(ScopedPlayerbotBeginDeferral const&) = delete;
    ScopedPlayerbotBeginDeferral& operator=(ScopedPlayerbotBeginDeferral const&) = delete;

private:
    PlayerScript* _script = nullptr;
    std::size_t _position = 0;
};

class ChannelEffectHook : public AllSpellScript
{
public:
    ChannelEffectHook()
        : AllSpellScript("playerbots_channel_effect_fixture",
                         {ALLSPELLHOOK_CAN_PREPARE, ALLSPELLHOOK_ON_CAST, ALLSPELLHOOK_ON_CAST_CANCEL})
    {
    }
    static inline uint64 Actor = 0;
    static inline bool DuplicatePreparation = false;
    static inline bool NativeObservation = false;

    bool CanPrepare(Spell* spell, SpellCastTargets const*, AuraEffect const* source) override
    {
        if (!Actor || !spell || !spell->GetCaster() || spell->GetCaster()->GetGUID().GetRawValue() != Actor ||
            spell->GetSpellInfo()->Id != 64844)
            return true;
        auto* caster = spell->GetCaster()->ToUnit();
        auto observer = GroupSupportMgr::Instance().Observer(caster->GetMap());
        if (!observer)
            return false;
        if (!NativeObservation)
            observer->PulsePreparing(caster, spell, source);
        if (DuplicatePreparation)
        {
            observer->PulsePreparing(caster, spell, source);
            observer->TakeHealPulse(spell);
            observer->PulsePreparing(caster, spell, source);
        }
        SpellScriptLoader const* loader = nullptr;
        for (auto const& entry : ScriptRegistry<SpellScriptLoader>::ALScripts)
            if (entry.first->GetName() == "playerbots_support_heal_pulse_observer")
                loader = entry.first;
        if (!loader)
            return false;
        spell->LoadScripts();
        std::unique_ptr<SpellScript> script(loader->GetSpellScript());
        if (!script)
            return false;
        script->_Init(&loader->GetName(), spell->GetSpellInfo()->Id);
        if (!script->_Validate(spell->GetSpellInfo()) || !script->_Load(spell))
            return false;
        script->_Register();
        HealEffectSpellAccess::Attach(*spell, script.release());
        return true;
    }

    void OnSpellCast(Spell* spell, Unit* caster, SpellInfo const* info, bool) override
    {
        if (NativeObservation)
            return;
        if (Actor && caster && caster->GetGUID().GetRawValue() == Actor && caster->IsPlayer() && info &&
            info->Id == 64843)
            if (auto observer = GroupSupportMgr::Instance().Observer(caster->GetMap()))
                observer->Executed(caster, spell);
    }

    void OnSpellCastCancel(Spell* spell, Unit* caster, SpellInfo const*, bool) override
    {
        if (NativeObservation)
            return;
        if (Actor && caster && caster->GetGUID().GetRawValue() == Actor && caster->IsPlayer())
            if (auto observer = GroupSupportMgr::Instance().Observer(caster->GetMap()))
                observer->Cancelled(caster->ToPlayer(), spell);
    }
};

class PlayerbotSupportHealEffectTest : public PlayerbotOwnedFixture
{
protected:
    void SetUp() override
    {
        PlayerbotOwnedFixture::SetUp();
        ASSERT_FALSE(sCreatureModelDataStore.LookupEntry(Display));
        ASSERT_FALSE(sCreatureDisplayInfoStore.LookupEntry(Display));
        auto* model = new CreatureModelDataEntry{};
        model->Id = Display;
        model->Scale = model->CollisionWidth = 1.0f;
        model->CollisionHeight = 2.0f;
        sCreatureModelDataStore.SetEntry(Display, model);
        auto* display = new CreatureDisplayInfoEntry{};
        display->Displayid = display->ModelId = Display;
        display->scale = 1.0f;
        sCreatureDisplayInfoStore.SetEntry(Display, display);
        _displayRegistered = true;
        _enabled = sPlayerbotAIConfig.Enabled;
        _support = sPlayerbotAIConfig.GroupSupportEnabled;
        sPlayerbotAIConfig.Enabled = sPlayerbotAIConfig.GroupSupportEnabled = true;
        AiObjectContext::BuildAllSharedContexts();
        _bot = CreateTestPlayer(920035, "HealEffect");
        _bot->SetUInt32Value(UNIT_FIELD_DISPLAYID, Display);
        _bot->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, Display);
        _bot->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
        ObjectAccessor::AddObject(_bot);
        _bot->GetMapRef().link(GetTestMap(), _bot);
        sPlayerbotsMgr.AddPlayerbotData(_bot, true);
        _ai = sPlayerbotsMgr.GetLifecycleAI(_bot);
        ASSERT_TRUE(_ai);
        _bot->SetLevel(80);
        _bot->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
        _bot->SetMaxHealth(1000);
        _bot->SetHealth(100);
        _bot->SetMaxPower(POWER_MANA, 100);
        _bot->SetPower(POWER_MANA, 100);
        ASSERT_FALSE(sSpellMgr->GetSpellInfo(HealSpell));
        auto* info = SpellInfoBuilder()
                         .WithId(HealSpell)
                         .WithEffect(0, SPELL_EFFECT_HEAL_MAX_HEALTH)
                         .WithEffectImplicitTargets(0, TARGET_UNIT_TARGET_ALLY)
                         .Build();
        info->ExplicitTargetMask = TARGET_FLAG_UNIT_ALLY;
        _range.RangeMax[0] = _range.RangeMax[1] = 40.0f;
        info->RangeEntry = &_range;
        info->ManaCost = 10;
        info->RecoveryTime = 30000;
        sSpellMgr->SetSpellInfoForTest(HealSpell, info);
        _registered = true;
        ASSERT_TRUE(_bot->addSpell(HealSpell, SPEC_MASK_ALL, true));
        _group = std::make_unique<HealEffectGroup>(_bot);
        _bot->SetGroup(_group.get(), 0);
        auto& store = GroupRosterStore::Instance();
        GroupRosterSnapshot roster;
        roster.GroupGuid = _group->GetGUID().GetRawValue();
        roster.LeaderGuid = _bot->GetGUID().GetRawValue();
        roster.LeaderSessionEpoch = _bot->GetSession()->GetSessionEpoch();
        roster.Members = {{roster.LeaderGuid, roster.LeaderSessionEpoch, 0, 0, RosterMemberKind::Bot}};
        auto revision = store.Ensure(roster.GroupGuid);
        ASSERT_TRUE(store.Publish(roster, revision, MonotonicNow()));
        GroupSupportMgr::Instance().UpdateMap(GetTestMap());
        _ledger = GroupSupportMgr::Instance().Bind(*_ai);
        _observer = GroupSupportMgr::Instance().Observer(GetTestMap());
        ASSERT_TRUE(_ledger);
        ASSERT_TRUE(_observer);
    }

    void TearDown() override
    {
        if (_recipient)
        {
            _recipient->SetGroup(nullptr);
            _recipient->GetMapRef().unlink();
            ObjectAccessor::RemoveObject(_recipient);
        }
        if (_bot)
        {
            _bot->InterruptNonMeleeSpells(true);
            _bot->m_Events.KillAllEvents(true);
        }
        GroupSupportMgr::Instance().DestroyMap(GetTestMap());
        if (_ai)
        {
            delete _ai;
            _ai = nullptr;
        }
        if (_bot)
        {
            _bot->SetGroup(nullptr);
            _bot->GetMapRef().unlink();
            ObjectAccessor::RemoveObject(_bot);
        }
        _group.reset();
        GroupRosterStore::Instance().Clear();
        if (_registered)
            sSpellMgr->SetSpellInfoForTest(HealSpell, nullptr);
        sPlayerbotAIConfig.Enabled = _enabled;
        sPlayerbotAIConfig.GroupSupportEnabled = _support;
        PlayerbotOwnedFixture::TearDown();
        if (_displayRegistered)
        {
            sCreatureDisplayInfoStore.SetEntry(Display, nullptr);
            sCreatureModelDataStore.SetEntry(Display, nullptr);
        }
    }

    SpellScriptLoader const* Loader(char const* name = "playerbots_support_heal_observer")
    {
        auto find = [name]() -> SpellScriptLoader const*
        {
            for (auto const& entry : ScriptRegistry<SpellScriptLoader>::ALScripts)
                if (entry.first->GetName() == name)
                    return entry.first;
            return nullptr;
        };
        auto* loader = find();
        if (!loader)
        {
            AddPlayerbotsPveHealObserverScript();
            loader = find();
        }
        return loader;
    }

    void CastAssignedHeal(bool revokeBeforeHeal = false, bool nativeObservation = false)
    {
        CastAssignedSupport(AbilityFamily::SelfLayOnHands, HealSpell, EVIDENCE_NATIVE_EFFECT, revokeBeforeHeal, nullptr,
                            0, 0, 0, nativeObservation);
    }

    void CastAssignedSupport(AbilityFamily family, uint32 spellId, uint32 effectEvidence,
                             bool revokeBeforeEffect = false, Player* recipient = nullptr, int32 otherManaChange = 0,
                             uint32 extraRequired = 0, std::uint8_t minimumPulses = 0, bool nativeObservation = false)
    {
        if (!recipient)
            recipient = _bot;
        auto now = MonotonicNow();
        SupportTask task;
        task.Token = {_ledger->Context(),
                      _ai->GetSupportState().Identity(),
                      1,
                      1,
                      _ai->GetSupportState().ControlEpoch(),
                      _ai->GetSupportState().SpatialEpoch()};
        task.Family = family;
        task.TargetGuid = recipient->GetGUID().GetRawValue();
        task.TargetSessionEpoch = recipient->GetSession()->GetSessionEpoch();
        task.CastWindow = {now, now + 1000};
        task.EffectWindow = {now, now + 5000};
        task.RequiredEvidence = EVIDENCE_CAST_EXECUTED | effectEvidence | extraRequired;
        task.RecipientEvidence = effectEvidence;
        if (extraRequired & EVIDENCE_CHANNEL)
            task.MinimumPulses = 1;
        if (minimumPulses)
            task.MinimumPulses = minimumPulses;
        task.Claims = {{{task.Token.Actor.Guid, ResourceKind::SpellCooldown, spellId, 0}, {now, now + 30000}}};
        if (nativeObservation)
        {
            auto cooldown = ForecastSupportCooldown(*_bot, spellId);
            auto budget = ForecastSupportBudget(*_bot, spellId);
            ASSERT_TRUE(cooldown);
            ASSERT_TRUE(budget);
            task.Claims = {{{task.Token.Actor.Guid, ResourceKind::SpellCooldown, SupportResourceForSpell(spellId), 0},
                            {task.CastWindow.Begin, task.CastWindow.End + *cooldown}}};
            if (budget->CastOccupancy)
                task.Claims.push_back({{task.Token.Actor.Guid, ResourceKind::Channel, 1, 0},
                                       {task.CastWindow.Begin, task.CastWindow.End + budget->CastOccupancy}});
            if (budget->GlobalCooldown)
                task.Claims.push_back({{task.Token.Actor.Guid, ResourceKind::Channel, 2, 0},
                                       {task.CastWindow.Begin, task.CastWindow.End + budget->GlobalCooldown}});
        }
        if (IsSharedChannel(family))
        {
            auto budget = ForecastSupportBudget(*_bot, spellId);
            ASSERT_TRUE(budget);
            auto order = ChannelOrder(task.Token.Context.GroupGuid, family, _bot->GetSubGroup(), task.CastWindow,
                                      budget->CastOccupancy);
            ASSERT_TRUE(order);
            task.Claims.push_back(*order);
        }
        if (family == AbilityFamily::Innervate)
            task.Claims.push_back(
                {{0, ResourceKind::TargetAura, spellId, task.TargetGuid},
                 {now, task.CastWindow.End + static_cast<PlayerbotPve::Milliseconds>(
                                                 sSpellMgr->GetSpellInfo(spellId)->GetMaxDuration())}});
        ASSERT_TRUE(_ledger->Reserve(task, now).Allowed);
        _token = task.Token;
        auto intent = std::make_shared<ExecutionIntent>();
        intent->Origin = ExecutionOrigin::AssignedTask;
        intent->Actor = task.Token.Actor;
        intent->ActorControlEpoch = task.Token.ActorControlEpoch;
        intent->Token = task.Token;
        SupportExecutionScope scope(_ai->GetSupportState(), intent);
        auto* spell = new Spell(_bot, sSpellMgr->GetSpellInfo(spellId), TRIGGERED_NONE);
        // Load native DB bindings first, then attach this fixture's module binding without SQL.
        spell->LoadScripts();
        if (spellId == HealSpell || spellId == 29166 || spellId == 22812)
        {
            auto* loader =
                Loader(spellId == HealSpell ? "playerbots_support_heal_observer" : "playerbots_support_aura_observer");
            ASSERT_TRUE(loader);
            std::unique_ptr<SpellScript> script(loader->GetSpellScript());
            ASSERT_TRUE(script);
            script->_Init(&loader->GetName(), spellId);
            ASSERT_TRUE(script->_Validate(spell->GetSpellInfo()));
            ASSERT_TRUE(script->_Load(spell));
            script->_Register();
            HealEffectSpellAccess::Attach(*spell, script.release());
        }
        SpellCastTargets targets;
        targets.SetUnitTarget(recipient);
        spell->m_targets = targets;
        if (!nativeObservation)
            _observer->Beginning(_bot, spell);
        if (revokeBeforeEffect)
            _ai->GetSupportState().Revoke(SupportReason::Cancelled);
        auto const preparation = spell->prepare(&targets);
        if (nativeObservation && revokeBeforeEffect)
        {
            EXPECT_EQ(preparation, SPELL_FAILED_NOT_READY);
            return;
        }
        ASSERT_EQ(preparation, SPELL_CAST_OK);
        if (otherManaChange)
            recipient->ModifyPower(POWER_MANA, otherManaChange);
        // The channel fixture observes its actual native OnCast callback after the prepare event.
        if (!nativeObservation && spell->GetCurrentContainer() != CURRENT_CHANNELED_SPELL)
            _observer->Executed(_bot, spell);
    }

    void AddRecipient(bool staleSession, uint8 subgroup = 0)
    {
        _recipient = CreateTestPlayer(920036, "SupportRecipient");
        _recipient->SetUInt32Value(UNIT_FIELD_DISPLAYID, Display);
        _recipient->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, Display);
        _recipient->setPowerType(POWER_MANA);
        _recipient->SetMaxHealth(1000);
        _recipient->SetHealth(100);
        _recipient->SetMaxPower(POWER_MANA, 100);
        _recipient->SetPower(POWER_MANA, 10);
        if (subgroup)
            _group->MarkRaid();
        _recipient->SetGroup(_group.get(), subgroup);
        ObjectAccessor::AddObject(_recipient);
        _recipient->GetMapRef().link(GetTestMap(), _recipient);
        auto& store = GroupRosterStore::Instance();
        auto now = MonotonicNow();
        auto roster = store.Snapshot(_group->GetGUID().GetRawValue(), now);
        ASSERT_TRUE(roster);
        auto expected = roster->Revision;
        roster->Raid = _group->isRaidGroup();
        auto const epoch = _recipient->GetSession()->GetSessionEpoch() + (staleSession ? 1 : 0);
        roster->Members.push_back({_recipient->GetGUID().GetRawValue(), epoch, subgroup, 0, RosterMemberKind::Human});
        ASSERT_TRUE(store.Publish(*roster, expected, now));
        GroupSupportMgr::Instance().DestroyMap(GetTestMap());
        GroupSupportMgr::Instance().UpdateMap(GetTestMap());
        _ledger = GroupSupportMgr::Instance().Bind(*_ai);
        _observer = GroupSupportMgr::Instance().Observer(GetTestMap());
        ASSERT_TRUE(_ledger);
        ASSERT_TRUE(_observer);
        ASSERT_EQ(_ledger->Context().WorldRosterRevision, store.Snapshot(roster->GroupGuid, now)->Revision);
    }

    static constexpr uint32 HealSpell = 48788;
    static constexpr uint32 Display = 920037;
    Player* _bot = nullptr;
    Player* _recipient = nullptr;
    PlayerbotAI* _ai = nullptr;
    bool _enabled = false;
    bool _support = false;
    bool _registered = false;
    bool _displayRegistered = false;
    SpellRangeEntry _range{};
    std::unique_ptr<HealEffectGroup> _group;
    std::shared_ptr<SupportReservations> _ledger;
    std::shared_ptr<SupportEffectObserver> _observer;
    TaskToken _token;
};

class PlayerbotNativeSupportGuardTest : public PlayerbotSupportHealEffectTest
{
protected:
    void SetUp() override
    {
        PlayerbotSupportHealEffectTest::SetUp();
        _nativeObserver = std::make_unique<ScopedPlayerbotSpellObserver>();
        ASSERT_TRUE(_nativeObserver->IsRegistered());
    }

    void TearDown() override
    {
        for (auto const& ai : _capacityActors)
        {
            Player* actor = ai->GetBot();
            actor->InterruptNonMeleeSpells(true);
            actor->m_Events.KillAllEvents(true);
            actor->GetMapRef().unlink();
            ObjectAccessor::RemoveObject(actor);
        }
        _capacityActors.clear();
        PlayerbotSupportHealEffectTest::TearDown();
        _nativeObserver.reset();
    }

    void FillNativePreparations()
    {
        // Delay begin observations to isolate the native preparation registry.
        ScopedPlayerbotBeginDeferral deferred;
        ASSERT_TRUE(deferred.IsDeferred());
        _preparedTiming.CastTime = 1000;
        auto* info = const_cast<SpellInfo*>(sSpellMgr->GetSpellInfo(HealSpell));
        info->CastTimeEntry = &_preparedTiming;
        for (uint32 index = 0; index < PreparationCapacity; ++index)
        {
            Player* actor = CreateTestPlayer(930000 + index, "Cap" + std::to_string(index));
            actor->SetUInt32Value(UNIT_FIELD_DISPLAYID, Display);
            actor->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, Display);
            actor->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
            actor->SetLevel(80);
            actor->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
            actor->SetMaxHealth(1000);
            actor->SetHealth(100);
            actor->SetMaxPower(POWER_MANA, 100);
            actor->SetPower(POWER_MANA, 100);
            ObjectAccessor::AddObject(actor);
            actor->GetMapRef().link(GetTestMap(), actor);
            sPlayerbotsMgr.AddPlayerbotData(actor, true);
            PlayerbotAI* ai = sPlayerbotsMgr.GetLifecycleAI(actor);
            ASSERT_TRUE(ai);
            _capacityActors.emplace_back(ai);
            SupportExecutionPolicy::Refresh(*ai);
            auto intent = std::make_shared<ExecutionIntent>();
            intent->Origin = ExecutionOrigin::Automatic;
            intent->Actor = ai->GetSupportState().Identity();
            intent->ActorControlEpoch = ai->GetSupportState().ControlEpoch();
            SupportExecutionScope scope(ai->GetSupportState(), intent);
            ASSERT_EQ(actor->CastSpell(actor, HealSpell, false), SPELL_CAST_OK) << index;
            ASSERT_NE(actor->GetCurrentSpell(CURRENT_GENERIC_SPELL), nullptr) << index;
            ASSERT_GT(actor->GetCurrentSpell(CURRENT_GENERIC_SPELL)->GetCastTime(), 0) << index;
        }
        GroupRosterSnapshot roster;
        roster.GroupGuid = _group->GetGUID().GetRawValue();
        roster.LeaderGuid = _bot->GetGUID().GetRawValue();
        roster.LeaderSessionEpoch = _bot->GetSession()->GetSessionEpoch();
        roster.Members = {{roster.LeaderGuid, roster.LeaderSessionEpoch, 0, 0, RosterMemberKind::Bot}};
        ASSERT_TRUE(
            GroupRosterStore::Instance().Publish(roster, _ledger->Context().WorldRosterRevision, MonotonicNow()));
    }

    void ReserveNativeHeal()
    {
        auto now = MonotonicNow();
        auto& state = _ai->GetSupportState();
        auto budget = ForecastSupportBudget(*_bot, HealSpell);
        auto cooldown = ForecastSupportCooldown(*_bot, HealSpell);
        ASSERT_TRUE(budget);
        ASSERT_TRUE(cooldown);
        SupportTask task;
        task.Token = {_ledger->Context(), state.Identity(), 1, 1, state.ControlEpoch(), state.SpatialEpoch()};
        task.Family = AbilityFamily::SelfLayOnHands;
        task.TargetGuid = _bot->GetGUID().GetRawValue();
        task.TargetSessionEpoch = _bot->GetSession()->GetSessionEpoch();
        task.CastWindow = {now, now + 1000};
        task.EffectWindow = {now, now + 5000};
        task.RequiredEvidence = EVIDENCE_CAST_EXECUTED | EVIDENCE_NATIVE_EFFECT;
        task.RecipientEvidence = EVIDENCE_NATIVE_EFFECT;
        task.Claims = {{{task.Token.Actor.Guid, ResourceKind::SpellCooldown, SupportResourceForSpell(HealSpell), 0},
                        {now, task.CastWindow.End + *cooldown}}};
        if (budget->CastOccupancy)
            task.Claims.push_back({{task.Token.Actor.Guid, ResourceKind::Channel, 1, 0},
                                   {now, task.CastWindow.End + budget->CastOccupancy}});
        if (budget->GlobalCooldown)
            task.Claims.push_back({{task.Token.Actor.Guid, ResourceKind::Channel, 2, 0},
                                   {now, task.CastWindow.End + budget->GlobalCooldown}});
        ASSERT_TRUE(_ledger->Reserve(task, now).Allowed);
        _token = task.Token;
        _nativeIntent = std::make_shared<ExecutionIntent>();
        _nativeIntent->Origin = ExecutionOrigin::AssignedTask;
        _nativeIntent->Actor = task.Token.Actor;
        _nativeIntent->ActorControlEpoch = task.Token.ActorControlEpoch;
        _nativeIntent->Token = task.Token;
    }

    std::unique_ptr<ScopedPlayerbotSpellObserver> _nativeObserver;
    std::shared_ptr<ExecutionIntent> _nativeIntent;
    SpellCastTimesEntry _preparedTiming{};
    std::vector<std::unique_ptr<PlayerbotAI>> _capacityActors;
    static constexpr uint32 PreparationCapacity = 4096;
};

TEST_F(PlayerbotNativeSupportGuardTest, AutomaticDefensesAndRebirthYieldToTheAttachedClient)
{
    ASSERT_TRUE(_ai->GetSupportState().Reservations());
    ASSERT_FALSE(_ai->GetSupportState().HasReservations());
    ASSERT_TRUE(SupportExecutionPolicy::AllowSpell(*_ai, HealSpell, _bot));
    _bot->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    for (uint32 spell : {33206u, 47788u, 6940u, 633u, 48788u, 20484u, 48477u})
        EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(*_ai, spell, _bot)) << spell;

    EXPECT_EQ(_bot->GetHealth(), 100u);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 100u);
    ASSERT_EQ(_bot->CastSpell(_bot, HealSpell, false), SPELL_CAST_OK);
    EXPECT_EQ(_bot->GetHealth(), 1000u);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 90u);
}

class PlayerbotEmergencyHealGuardTest : public PlayerbotNativeSupportGuardTest
{
protected:
    void SetUp() override
    {
        _criticalHealth = sPlayerbotAIConfig.CriticalHealth;
        ASSERT_NO_FATAL_FAILURE(PlayerbotNativeSupportGuardTest::SetUp());
        sPlayerbotAIConfig.CriticalHealth = 20;
        _bot->SetInCombatWith(CreateTestCreature(920105, 1, TEST_FACTION_HOSTILE_TO_ALL));
        ASSERT_TRUE(_bot->IsInCombat());
        ASSERT_FALSE(sSpellMgr->GetSpellInfo(DirectHeal));
        ASSERT_EQ(SupportResourceForSpell(DirectHeal), 0u);
        auto* info = SpellInfoBuilder()
                         .WithId(DirectHeal)
                         .WithEffect(0, SPELL_EFFECT_HEAL_MAX_HEALTH)
                         .WithEffectImplicitTargets(0, TARGET_UNIT_TARGET_ALLY)
                         .Build();
        info->ExplicitTargetMask = TARGET_FLAG_UNIT_ALLY;
        info->RangeEntry = &_range;
        info->ManaCost = 10;
        _preparedTiming.CastTime = 100;
        info->CastTimeEntry = &_preparedTiming;
        sSpellMgr->SetSpellInfoForTest(DirectHeal, info);
        _registeredDirect = true;
        ASSERT_TRUE(_bot->addSpell(DirectHeal, SPEC_MASK_ALL, true));
        ASSERT_NO_FATAL_FAILURE(ReserveNativeHeal());
    }

    void TearDown() override
    {
        PlayerbotNativeSupportGuardTest::TearDown();
        if (_registeredDirect)
            sSpellMgr->SetSpellInfoForTest(DirectHeal, nullptr);
        sPlayerbotAIConfig.CriticalHealth = _criticalHealth;
    }

    SharedExecutionIntent QueueEmergencyHeal()
    {
        struct EmergencyAction : public ::Action
        {
            explicit EmergencyAction(PlayerbotAI* ai) : ::Action(ai, "native emergency heal") {}
            uint32 GetSupportSpellId() override { return DirectHeal; }
            Unit* GetTarget() override { return botAI->GetBot(); }
        } action(_ai);
        return SupportExecutionPolicy::QueuedEmergency(*_ai, action, {});
    }

    void BeginEmergencyHeal()
    {
        auto intent = QueueEmergencyHeal();
        ASSERT_TRUE(intent);
        SupportExecutionScope scope(_ai->GetSupportState(), intent);
        ASSERT_EQ(_bot->CastSpell(_bot, DirectHeal, false), SPELL_CAST_OK);
        ASSERT_NE(_bot->GetCurrentSpell(CURRENT_GENERIC_SPELL), nullptr);
        ASSERT_EQ(_bot->GetHealth(), 100u);
        ASSERT_EQ(_bot->GetPower(POWER_MANA), 100u);
    }

    void FinishHeal()
    {
        _bot->m_Events.Update(200);
        ChannelEffectUnitAccess::UpdateSpells(*_bot, 200);
        _observer->Update(GetTestMap());
        EXPECT_EQ(_bot->GetCurrentSpell(CURRENT_GENERIC_SPELL), nullptr);
        ASSERT_TRUE(_ledger->FindObservation(_token));
        EXPECT_EQ(_ledger->FindObservation(_token)->CastIncarnation, 0u);
    }

    static constexpr uint32 DirectHeal = 920112;
    uint32 _criticalHealth = 0;
    bool _registeredDirect = false;
};

TEST_F(PlayerbotEmergencyHealGuardTest, PreparedDirectHealCompletesUnderBotControl)
{
    ASSERT_NO_FATAL_FAILURE(BeginEmergencyHeal());
    ASSERT_NO_FATAL_FAILURE(FinishHeal());
    EXPECT_EQ(_bot->GetHealth(), 1000u);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 90u);
}

TEST_F(PlayerbotEmergencyHealGuardTest, AttachedClientDoesNotInheritAnInFlightBotHeal)
{
    ASSERT_NO_FATAL_FAILURE(BeginEmergencyHeal());
    _bot->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    ASSERT_NO_FATAL_FAILURE(FinishHeal());
    EXPECT_EQ(_bot->GetHealth(), 100u);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 100u);
}

TEST_F(PlayerbotEmergencyHealGuardTest, ClientMayBeginItsOwnHealWithoutBotEmergencyAuthority)
{
    _bot->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    EXPECT_FALSE(QueueEmergencyHeal());
    ASSERT_EQ(_bot->CastSpell(_bot, DirectHeal, false), SPELL_CAST_OK);
    ASSERT_NO_FATAL_FAILURE(FinishHeal());
    EXPECT_EQ(_bot->GetHealth(), 1000u);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 90u);
}

TEST_F(PlayerbotNativeSupportGuardTest, AssignedHealUsesTheRegisteredPreparationCastAndEffectHooks)
{
    CastAssignedHeal(false, true);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 90u);
    EXPECT_EQ(_bot->GetHealth(), 1000u);
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_EQ(task->Outcome, TaskOutcome::Success);
}

TEST_F(PlayerbotNativeSupportGuardTest, ARevokedNativeAssignmentIsRefusedBeforeTheHealAndResourceSpend)
{
    CastAssignedHeal(true, true);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 100u);
    EXPECT_EQ(_bot->GetHealth(), 100u);
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_NE(task->Outcome, TaskOutcome::Success);
}

TEST_F(PlayerbotNativeSupportGuardTest, ANativeHumanCastHasPriorityOverAnOldBotReservation)
{
    ASSERT_NO_FATAL_FAILURE(ReserveNativeHeal());
    _bot->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    ASSERT_EQ(_bot->CastSpell(_bot, HealSpell, false), SPELL_CAST_OK);
    EXPECT_EQ(_bot->GetHealth(), 1000u);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 90u);
    EXPECT_GT(_bot->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(HealSpell)), 0u);
    auto const* task = _ledger->FindObservation(_token);
    ASSERT_TRUE(task);
    EXPECT_EQ(task->CastIncarnation, 0u);
    EXPECT_NE(task->Outcome, TaskOutcome::Success);
}

TEST_F(PlayerbotNativeSupportGuardTest, HumanClientOriginDoesNotAuthorizeAnExplicitBotAssignment)
{
    ASSERT_NO_FATAL_FAILURE(ReserveNativeHeal());
    _bot->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    SupportExecutionScope scope(_ai->GetSupportState(), _nativeIntent);
    EXPECT_EQ(_bot->CastSpell(_bot, HealSpell, false), SPELL_FAILED_NOT_READY);
    EXPECT_EQ(_bot->GetHealth(), 100u);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 100u);
    EXPECT_EQ(_ledger->FindObservation(_token)->CastIncarnation, 0u);
}

TEST_F(PlayerbotNativeSupportGuardTest, APreparedAssignmentCannotBecomeAHumanCastAfterUnbinding)
{
    _preparedTiming.CastTime = 100;
    auto* info = const_cast<SpellInfo*>(sSpellMgr->GetSpellInfo(HealSpell));
    info->CastTimeEntry = &_preparedTiming;
    ASSERT_NO_FATAL_FAILURE(ReserveNativeHeal());
    {
        SupportExecutionScope scope(_ai->GetSupportState(), _nativeIntent);
        ASSERT_EQ(_bot->CastSpell(_bot, HealSpell, false), SPELL_CAST_OK);
    }
    ASSERT_NE(_ledger->FindObservation(_token)->PreparedIncarnation, 0u);
    EXPECT_EQ(_ledger->FindObservation(_token)->CastIncarnation, 0u);
    _ai->GetSupportState().Unbind();
    _bot->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    _bot->m_Events.Update(200);
    ChannelEffectUnitAccess::UpdateSpells(*_bot, 200);
    _observer->Update(GetTestMap());
    EXPECT_EQ(_bot->GetHealth(), 100u);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 100u);
    EXPECT_EQ(_ledger->FindObservation(_token)->CastIncarnation, 0u);
}

TEST_F(PlayerbotNativeSupportGuardTest, PreparedRegistryCapacityRejectsAssignedStartAndRecoversAfterCancellation)
{
    ASSERT_NO_FATAL_FAILURE(FillNativePreparations());
    ASSERT_NO_FATAL_FAILURE(ReserveNativeHeal());
    {
        SupportExecutionScope scope(_ai->GetSupportState(), _nativeIntent);
        EXPECT_EQ(_bot->CastSpell(_bot, HealSpell, false), SPELL_FAILED_NOT_READY);
    }
    EXPECT_EQ(_bot->GetCurrentSpell(CURRENT_GENERIC_SPELL), nullptr);
    EXPECT_EQ(_bot->GetHealth(), 100u);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 100u);
    EXPECT_EQ(_bot->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(HealSpell)), 0u);
    EXPECT_EQ(_ledger->FindObservation(_token)->PreparedIncarnation, 0u);
    _bot->InterruptNonMeleeSpells(true);
    _bot->m_Events.KillAllEvents(true);
    _capacityActors.front()->GetBot()->InterruptNonMeleeSpells(true);
    _capacityActors.front()->GetBot()->m_Events.KillAllEvents(true);
    {
        SupportExecutionScope scope(_ai->GetSupportState(), _nativeIntent);
        ASSERT_EQ(_bot->CastSpell(_bot, HealSpell, false), SPELL_CAST_OK);
    }
    EXPECT_NE(_ledger->FindObservation(_token)->PreparedIncarnation, 0u);
    _bot->m_Events.Update(1100);
    ChannelEffectUnitAccess::UpdateSpells(*_bot, 1100);
    EXPECT_EQ(_bot->GetHealth(), 1000u);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 90u);
    EXPECT_GT(_bot->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(HealSpell)), 0u);
    EXPECT_NE(_ledger->FindObservation(_token)->CastIncarnation, 0u);
}

TEST_F(PlayerbotNativeSupportGuardTest, FinalAssignedAdmissionRequiresAnExactRegisteredNativeSource)
{
    ASSERT_NO_FATAL_FAILURE(ReserveNativeHeal());
    SupportExecutionScope scope(_ai->GetSupportState(), _nativeIntent);
    auto spell = std::make_unique<Spell>(_bot, sSpellMgr->GetSpellInfo(HealSpell), TRIGGERED_NONE);
    SpellCastTargets targets;
    targets.SetUnitTarget(_bot);
    spell->m_targets = targets;
    SupportEffectObserver unregistered;
    EXPECT_TRUE(unregistered.CheckCast(_bot, spell.get(), true));
    EXPECT_FALSE(unregistered.CheckCast(_bot, spell.get(), false));
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 100u);
    EXPECT_EQ(_ledger->FindObservation(_token)->CastIncarnation, 0u);
}

class PlayerbotGuardianCoverageTest : public PlayerbotSupportHealEffectTest
{
protected:
    void SetUp() override
    {
        PlayerbotSupportHealEffectTest::SetUp();
        AddRecipient(false);
        auto roster = GroupRosterStore::Instance().Snapshot(_group->GetGUID().GetRawValue(), MonotonicNow());
        ASSERT_TRUE(roster);
        _roster = *roster;
        ASSERT_EQ(_roster.Members.size(), 2u);
        _targets = {_bot->GetGUID().GetRawValue(), _recipient->GetGUID().GetRawValue()};
        _bot->SetUnitFlag(UNIT_FLAG_PLAYER_CONTROLLED);
        _recipient->SetUnitFlag(UNIT_FLAG_PLAYER_CONTROLLED);
        _bot->SetPhaseMask(1, false);
        _recipient->SetPhaseMask(1, false);
        _bot->Relocate(0.0f, 0.0f, 0.0f);
        _recipient->Relocate(5.0f, 0.0f, 0.0f);
        ASSERT_FALSE(sSpellMgr->GetSpellInfo(Guardian));
        auto* info = SpellInfoBuilder()
                         .WithId(Guardian)
                         .WithEffect(0, SPELL_EFFECT_APPLY_AREA_AURA_RAID, SPELL_AURA_MOD_DAMAGE_PERCENT_TAKEN)
                         .Build();
        _duration.Duration[0] = _duration.Duration[2] = 6000;
        _radius.RadiusMin = _radius.RadiusMax = 30.0f;
        info->DurationEntry = &_duration;
        info->Effects[0].RadiusEntry = &_radius;
        sSpellMgr->SetSpellInfoForTest(Guardian, info);
        _guardianRegistered = true;

        // Apply each observed recipient effect independently of the raid search grid.
        _applied = SpellInfoBuilder()
                       .WithId(Guardian)
                       .WithEffect(0, SPELL_EFFECT_APPLY_AURA, SPELL_AURA_MOD_DAMAGE_PERCENT_TAKEN)
                       .WithEffectBasePoints(0, -20)
                       .WithEffectMiscValue(0, SPELL_SCHOOL_MASK_ALL)
                       .BuildUnique();
        _applied->DurationEntry = &_duration;
    }

    void TearDown() override
    {
        if (_guardianRegistered)
        {
            _bot->RemoveAurasDueToSpell(Guardian);
            _recipient->RemoveAurasDueToSpell(Guardian);
            sSpellMgr->SetSpellInfoForTest(Guardian, nullptr);
        }
        PlayerbotSupportHealEffectTest::TearDown();
    }

    bool Needed() { return NeedsDivineGuardian(*_bot, _targets, _roster, 1000); }

    static constexpr uint32 Guardian = 70940;
    bool _guardianRegistered = false;
    SpellDurationEntry _duration{};
    SpellRadiusEntry _radius{};
    std::unique_ptr<SpellInfo> _applied;
    GroupRosterSnapshot _roster;
    std::vector<std::uint64_t> _targets;
};

TEST_F(PlayerbotGuardianCoverageTest, MixedRosterMovementAndSessionAreRecheckedBeforeImpact)
{
    ASSERT_TRUE(Needed());
    _recipient->Relocate(60.0f, 0.0f, 0.0f);
    EXPECT_FALSE(Needed());
    _recipient->Relocate(5.0f, 0.0f, 0.0f);
    EXPECT_TRUE(Needed());
    ++_roster.Members.back().SessionEpoch;
    EXPECT_FALSE(Needed());
}

TEST_F(PlayerbotGuardianCoverageTest, BotOnlyRosterCannotBorrowAnotherPhaseOrDepartedMember)
{
    _recipient->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
    _roster.Members.back().Kind = RosterMemberKind::Bot;
    ASSERT_TRUE(Needed());
    _recipient->SetPhaseMask(2, false);
    EXPECT_FALSE(Needed());
    _recipient->SetPhaseMask(_bot->GetPhaseMask(), false);
    EXPECT_TRUE(Needed());
    _recipient->SetGroup(nullptr);
    EXPECT_FALSE(Needed());
}

TEST_F(PlayerbotGuardianCoverageTest, AProtectedRemoteMemberDoesNotExcludeTheUnprotectedLocalTank)
{
    _recipient->Relocate(60.0f, 0.0f, 0.0f);
    ASSERT_FALSE(Needed());
    auto* effect = _recipient->AddAura(_applied.get(), 1, _recipient);
    ASSERT_TRUE(effect);
    ASSERT_TRUE(effect->GetEffect(0));
    effect->GetEffect(0)->ChangeAmount(-20);
    effect->SetDuration(1001);
    EXPECT_TRUE(Needed());
    effect->SetDuration(1000);
    EXPECT_FALSE(Needed());
    EXPECT_FALSE(_bot->HasAura(Guardian));
}

TEST_F(PlayerbotGuardianCoverageTest, ImmuneUncoveredRecipientCannotBePromised)
{
    ASSERT_TRUE(Needed());
    _recipient->ApplySpellImmune(Guardian, IMMUNITY_ID, Guardian, true);
    EXPECT_FALSE(Needed());
    _recipient->ApplySpellImmune(Guardian, IMMUNITY_ID, Guardian, false);
    EXPECT_TRUE(Needed());
}

TEST_F(PlayerbotGuardianCoverageTest, HumanGuardianMustCoverEveryRecipientBeyondImpact)
{
    ASSERT_TRUE(Needed());
    auto* first = _recipient->AddAura(_applied.get(), 1, _bot);
    ASSERT_TRUE(first);
    ASSERT_TRUE(first->GetEffect(0));
    first->GetEffect(0)->ChangeAmount(-20);
    EXPECT_TRUE(Needed());
    auto* second = _recipient->AddAura(_applied.get(), 1, _recipient);
    ASSERT_TRUE(second);
    ASSERT_TRUE(second->GetEffect(0));
    second->GetEffect(0)->ChangeAmount(-10);
    EXPECT_TRUE(Needed());
    second->GetEffect(0)->ChangeAmount(-20);
    second->SetDuration(1000);
    EXPECT_TRUE(Needed());
    second->SetDuration(1001);
    EXPECT_FALSE(Needed());
    EXPECT_EQ(second->GetDuration(), 1001);
    EXPECT_TRUE(_bot->HasAura(Guardian, _recipient->GetGUID()));
}

class PlayerbotNativeSupportAuraTest : public PlayerbotSupportHealEffectTest
{
protected:
    void SetUp() override
    {
        PlayerbotSupportHealEffectTest::SetUp();
        _nativeObserver = std::make_unique<ScopedPlayerbotSpellObserver>(true);
        ASSERT_TRUE(_nativeObserver->IsRegistered());
        ASSERT_FALSE(sSpellMgr->GetSpellInfo(Innervate));
        auto* info = SpellInfoBuilder()
                         .WithId(Innervate)
                         .WithEffect(0, SPELL_EFFECT_APPLY_AURA, SPELL_AURA_DUMMY)
                         .WithEffectImplicitTargets(0, TARGET_UNIT_TARGET_ALLY)
                         .Build();
        _duration.Duration[0] = _duration.Duration[2] = 5000;
        info->DurationEntry = &_duration;
        info->ExplicitTargetMask = TARGET_FLAG_UNIT_ALLY;
        info->RangeEntry = &_range;
        info->ManaCost = 10;
        info->RecoveryTime = 30000;
        sSpellMgr->SetSpellInfoForTest(Innervate, info);
        _auraRegistered = true;
        ASSERT_TRUE(_bot->addSpell(Innervate, SPEC_MASK_ALL, true));
        ASSERT_FALSE(sSpellMgr->GetSpellInfo(Barkskin));
        auto* defense = SpellInfoBuilder()
                            .WithId(Barkskin)
                            .WithEffect(0, SPELL_EFFECT_APPLY_AURA, SPELL_AURA_DUMMY)
                            .WithEffectImplicitTargets(0, TARGET_UNIT_TARGET_ALLY)
                            .Build();
        defense->DurationEntry = &_duration;
        defense->ExplicitTargetMask = TARGET_FLAG_UNIT_ALLY;
        defense->RangeEntry = &_range;
        defense->ManaCost = 10;
        defense->RecoveryTime = 30000;
        sSpellMgr->SetSpellInfoForTest(Barkskin, defense);
        _defenseRegistered = true;
        ASSERT_TRUE(_bot->addSpell(Barkskin, SPEC_MASK_ALL, true));
    }

    void TearDown() override
    {
        if (_bot)
        {
            _bot->InterruptNonMeleeSpells(true);
            _bot->m_Events.KillAllEvents(true);
            _bot->RemoveAurasDueToSpell(Innervate);
            _bot->RemoveAurasDueToSpell(Barkskin);
        }
        _nativeObserver.reset();
        if (_auraRegistered)
            sSpellMgr->SetSpellInfoForTest(Innervate, nullptr);
        if (_defenseRegistered)
            sSpellMgr->SetSpellInfoForTest(Barkskin, nullptr);
        PlayerbotSupportHealEffectTest::TearDown();
    }

    void CastInnervate(bool nativeObservation = true)
    {
        CastAssignedSupport(AbilityFamily::Innervate, Innervate, EVIDENCE_AURA, false, nullptr, 0, 0, 0,
                            nativeObservation);
    }

    void CastBarkskin()
    {
        CastAssignedSupport(AbilityFamily::Barkskin, Barkskin, EVIDENCE_AURA, false, nullptr, 0, 0, 0, true);
    }

    static constexpr uint32 Innervate = 29166;
    static constexpr uint32 Barkskin = 22812;
    bool _defenseRegistered = false;
    SpellDurationEntry _duration{};
    SpellCastTimesEntry _timing{};
    bool _auraRegistered = false;
    std::unique_ptr<ScopedPlayerbotSpellObserver> _nativeObserver;
};

TEST_F(PlayerbotNativeSupportAuraTest, NativeAfterHitAcknowledgesTheExactAssignedAura)
{
    CastInnervate();
    ASSERT_TRUE(_bot->HasAura(Innervate, _bot->GetGUID()));
    auto const* task = _ledger->FindObservation(_token);
    ASSERT_TRUE(task);
    EXPECT_EQ(task->Outcome, TaskOutcome::Success);
    EXPECT_NE(task->CastIncarnation, 0u);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 90u);
    EXPECT_GT(_bot->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(Innervate)), 0u);
}

TEST_F(PlayerbotNativeSupportAuraTest, AnExecutedRootCannotBorrowAPreexistingAura)
{
    // Isolate effect attribution from admission: a live cast is correctly refused by the overlap guard.
    _nativeObserver.reset();
    ASSERT_TRUE(_bot->AddAura(Innervate, _bot));
    auto* info = const_cast<SpellInfo*>(sSpellMgr->GetSpellInfo(Innervate));
    info->Effects[0].Effect = SPELL_EFFECT_DUMMY;
    CastInnervate(false);
    auto const* task = _ledger->FindObservation(_token);
    ASSERT_TRUE(task);
    EXPECT_NE(task->CastIncarnation, 0u);
    EXPECT_EQ(task->ObservedEvidence & EVIDENCE_AURA, 0u);
    EXPECT_NE(task->Outcome, TaskOutcome::Success);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 90u);
}

TEST_F(PlayerbotNativeSupportAuraTest, AnUnrelatedApplyDuringPreparationCannotCommitTheAssignment)
{
    _timing.CastTime = 1000;
    const_cast<SpellInfo*>(sSpellMgr->GetSpellInfo(Innervate))->CastTimeEntry = &_timing;
    CastInnervate();
    ASSERT_NE(_bot->GetCurrentSpell(CURRENT_GENERIC_SPELL), nullptr);
    ASSERT_TRUE(_bot->AddAura(Innervate, _bot));
    auto const* task = _ledger->FindObservation(_token);
    ASSERT_TRUE(task);
    EXPECT_EQ(task->CastIncarnation, 0u);
    EXPECT_EQ(task->ObservedEvidence & EVIDENCE_AURA, 0u);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 100u);
    _bot->m_Events.Update(1100);
    task = _ledger->FindObservation(_token);
    ASSERT_TRUE(task);
    EXPECT_EQ(task->CastIncarnation, 0u);
    EXPECT_EQ(task->ObservedEvidence & EVIDENCE_AURA, 0u);
    EXPECT_NE(task->Outcome, TaskOutcome::Success);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 100u);
    EXPECT_EQ(_bot->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(Innervate)), 0u);
}

// These are native spell-pipeline source boundaries with isolated SpellInfo, not DBC Barkskin gameplay.
TEST_F(PlayerbotNativeSupportAuraTest, ADirectDefensiveAuraAcknowledgesItsActualAssignedHit)
{
    CastBarkskin();
    ASSERT_TRUE(_bot->HasAura(Barkskin, _bot->GetGUID()));
    auto const* task = _ledger->FindObservation(_token);
    ASSERT_TRUE(task);
    EXPECT_EQ(task->Outcome, TaskOutcome::Success);
    EXPECT_NE(task->CastIncarnation, 0u);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 90u);
    EXPECT_GT(_bot->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(Barkskin)), 0u);
}

TEST_F(PlayerbotNativeSupportAuraTest, ADirectDefensiveRootCannotBorrowAPreexistingAura)
{
    ASSERT_TRUE(_bot->AddAura(Barkskin, _bot));
    // Keep an old aura while this fixture root executes a non-aura effect.
    const_cast<SpellInfo*>(sSpellMgr->GetSpellInfo(Barkskin))->Effects[0].Effect = SPELL_EFFECT_DUMMY;
    CastBarkskin();
    auto const* task = _ledger->FindObservation(_token);
    ASSERT_TRUE(task);
    EXPECT_NE(task->CastIncarnation, 0u);
    EXPECT_EQ(task->ObservedEvidence & EVIDENCE_AURA, 0u);
    EXPECT_NE(task->Outcome, TaskOutcome::Success);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 90u);
}

TEST_F(PlayerbotNativeSupportAuraTest, AnUnrelatedDefensiveAuraCannotCommitAPreparingRoot)
{
    _timing.CastTime = 1000;
    const_cast<SpellInfo*>(sSpellMgr->GetSpellInfo(Barkskin))->CastTimeEntry = &_timing;
    CastBarkskin();
    ASSERT_NE(_bot->GetCurrentSpell(CURRENT_GENERIC_SPELL), nullptr);
    ASSERT_TRUE(_bot->AddAura(Barkskin, _bot));
    auto const* task = _ledger->FindObservation(_token);
    ASSERT_TRUE(task);
    EXPECT_EQ(task->CastIncarnation, 0u);
    EXPECT_EQ(task->ObservedEvidence & EVIDENCE_AURA, 0u);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 100u);
    _bot->m_Events.Update(1100);
    _observer->Update(GetTestMap());
    task = _ledger->FindObservation(_token);
    ASSERT_TRUE(task);
    EXPECT_EQ(task->Outcome, TaskOutcome::Success);
    EXPECT_NE(task->CastIncarnation, 0u);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 90u);
}

class PlayerbotSupportManaEffectTest : public PlayerbotSupportHealEffectTest
{
protected:
    void SetUp() override
    {
        PlayerbotSupportHealEffectTest::SetUp();
        _bot->setPowerType(POWER_MANA);
        _bot->SetPower(POWER_MANA, 10);
        ASSERT_FALSE(sSpellMgr->GetSpellInfo(ManaSpell));
        auto* info = SpellInfoBuilder()
                         .WithId(ManaSpell)
                         .WithEffect(0, SPELL_EFFECT_ENERGIZE_PCT)
                         .WithEffectMiscValue(0, POWER_MANA)
                         .WithEffectBasePoints(0, 60)
                         .WithEffectDieSides(0, 0)
                         .WithEffectImplicitTargets(0, TARGET_UNIT_TARGET_ALLY)
                         .Build();
        info->ExplicitTargetMask = TARGET_FLAG_UNIT_ALLY;
        info->RangeEntry = &_range;
        info->RecoveryTime = 30000;
        sSpellMgr->SetSpellInfoForTest(ManaSpell, info);
        _manaRegistered = true;
        ASSERT_TRUE(_bot->addSpell(ManaSpell, SPEC_MASK_ALL, true));
    }

    void TearDown() override
    {
        if (_bot)
        {
            _bot->InterruptNonMeleeSpells(true);
            _bot->m_Events.KillAllEvents(true);
        }
        if (_manaRegistered)
            sSpellMgr->SetSpellInfoForTest(ManaSpell, nullptr);
        PlayerbotSupportHealEffectTest::TearDown();
    }

    void CastMana(bool revokeBeforeEffect = false)
    {
        CastAssignedSupport(AbilityFamily::ArcaneTorrent, ManaSpell, EVIDENCE_ELIGIBLE_COVERAGE, revokeBeforeEffect);
    }

    static constexpr uint32 ManaSpell = 28730;
    bool _manaRegistered = false;
};

class PlayerbotSupportChannelEffectTest : public PlayerbotSupportHealEffectTest
{
protected:
    void SetUp() override
    {
        PlayerbotSupportHealEffectTest::SetUp();
        if (!sMovementGeneratorRegistry->HasItem(IDLE_MOTION_TYPE))
            (new IdleMovementFactory())->RegisterSelf();
        ASSERT_TRUE(Loader());
        static bool installed = false;
        if (!installed)
        {
            new ChannelEffectHook();
            installed = true;
        }
        ChannelEffectHook::Actor = _bot->GetGUID().GetRawValue();
        ChannelEffectHook::DuplicatePreparation = false;
        ASSERT_FALSE(sSpellMgr->GetSpellInfo(Root));
        ASSERT_FALSE(sSpellMgr->GetSpellInfo(Child));
        auto* root = SpellInfoBuilder()
                         .WithId(Root)
                         .WithAttributesEx(SPELL_ATTR1_IS_CHANNELED)
                         .WithEffect(0, SPELL_EFFECT_APPLY_AURA, SPELL_AURA_PERIODIC_TRIGGER_SPELL)
                         .WithEffectTriggerSpell(0, Child)
                         .WithEffectImplicitTargets(0, TARGET_UNIT_CASTER)
                         .Build();
        _duration.Duration[0] = _duration.Duration[2] = 200;
        root->DurationEntry = &_duration;
        root->Effects[0].Amplitude = 50;
        root->ManaCost = 5;
        root->RecoveryTime = 30000;
        _rootInfo = root;
        sSpellMgr->SetSpellInfoForTest(Root, root);
        _rootRegistered = true;
        auto* child = SpellInfoBuilder()
                          .WithId(Child)
                          .WithEffect(0, SPELL_EFFECT_HEAL_MAX_HEALTH)
                          .WithEffectImplicitTargets(0, TARGET_UNIT_CASTER)
                          .Build();
        sSpellMgr->SetSpellInfoForTest(Child, child);
        _childRegistered = true;
        ASSERT_TRUE(_bot->addSpell(Root, SPEC_MASK_ALL, true));
    }

    void TearDown() override
    {
        ChannelEffectHook::Actor = 0;
        ChannelEffectHook::DuplicatePreparation = false;
        if (_bot)
        {
            _bot->InterruptNonMeleeSpells(true);
            _bot->m_Events.KillAllEvents(true);
        }
        if (_rootRegistered)
            sSpellMgr->SetSpellInfoForTest(Root, nullptr);
        if (_childRegistered)
            sSpellMgr->SetSpellInfoForTest(Child, nullptr);
        PlayerbotSupportHealEffectTest::TearDown();
    }

    void CastChannel()
    {
        CastAssignedSupport(AbilityFamily::DivineHymn, Root, EVIDENCE_NATIVE_EFFECT | EVIDENCE_RECIPIENTS, false,
                            nullptr, 0, EVIDENCE_CHANNEL | EVIDENCE_CHANNEL_FINISHED);
    }

    void Advance(uint32 steps = 5)
    {
        for (uint32 step = 0; step < steps; ++step)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(60));
            // Same native ordering as Unit::Update: events, then current spells and owned auras.
            _bot->m_Events.Update(50);
            ChannelEffectUnitAccess::UpdateSpells(*_bot, 50);
            auto* channel = _bot->GetCurrentSpell(CURRENT_CHANNELED_SPELL);
            auto* aura = _bot->GetAura(Root);
            _nativeTrace += " step=" + std::to_string(step) +
                            " channel=" + std::to_string(_bot->GetUInt32Value(UNIT_CHANNEL_SPELL)) +
                            " remaining=" + std::to_string(channel ? channel->GetCastTimeRemaining() : -1) +
                            " tick=" + std::to_string(aura ? aura->GetEffect(EFFECT_0)->GetTickNumber() : 0);
            _observer->Update(GetTestMap());
        }
    }

    static constexpr uint32 Root = 64843;
    static constexpr uint32 Child = 64844;
    SpellDurationEntry _duration{};
    SpellInfo* _rootInfo = nullptr;
    bool _rootRegistered = false;
    bool _childRegistered = false;
    std::string _nativeTrace;
};

class PlayerbotNativeChannelGuardTest : public PlayerbotSupportChannelEffectTest
{
protected:
    void SetUp() override
    {
        PlayerbotSupportChannelEffectTest::SetUp();
        _nativeObserver = std::make_unique<ScopedPlayerbotSpellObserver>();
        ASSERT_TRUE(_nativeObserver->IsRegistered());
        ChannelEffectHook::NativeObservation = true;
    }

    void TearDown() override
    {
        if (_recipient)
        {
            _recipient->InterruptNonMeleeSpells(true);
            _recipient->m_Events.KillAllEvents(true);
            _recipient->RemoveAllAuras();
        }
        if (_humanSpell)
            sSpellMgr->SetSpellInfoForTest(_humanSpell, nullptr);
        PlayerbotSupportChannelEffectTest::TearDown();
        _nativeObserver.reset();
        ChannelEffectHook::NativeObservation = false;
    }

    void CheckHumanChannel(uint32 spell, uint8 subgroup, AbilityFamily planned, bool shouldYield)
    {
        ASSERT_NO_FATAL_FAILURE(AddRecipient(false, subgroup));
        ASSERT_FALSE(sPlayerbotsMgr.GetLifecycleAI(_recipient));
        _recipient->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        _recipient->SetPhaseMask(1, false);
        _bot->SetPhaseMask(1, false);
        _recipient->SetLevel(80);
        _recipient->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
        if (planned == AbilityFamily::HymnOfHope)
            _bot->setPowerType(POWER_MANA);
        if (spell != Root)
        {
            // Only exercise the native channel lifetime. No simulated heal or mana delivery.
            ASSERT_FALSE(sSpellMgr->GetSpellInfo(spell));
            auto* info = SpellInfoBuilder()
                             .WithId(spell)
                             .WithAttributesEx(SPELL_ATTR1_IS_CHANNELED)
                             .WithEffect(0, SPELL_EFFECT_APPLY_AURA, SPELL_AURA_DUMMY)
                             .WithEffectImplicitTargets(0, TARGET_UNIT_CASTER)
                             .Build();
            info->DurationEntry = &_duration;
            sSpellMgr->SetSpellInfoForTest(spell, info);
            _humanSpell = spell;
        }
        ASSERT_TRUE(_recipient->addSpell(spell, SPEC_MASK_ALL, true));
        auto now = MonotonicNow();
        auto roster = GroupRosterStore::Instance().Snapshot(_ledger->Context().GroupGuid, now);
        ASSERT_TRUE(roster);
        ASSERT_EQ(_recipient->GetSubGroup(), subgroup);
        std::array<Player*, 2> members{_bot, _recipient};
        std::array<std::uint64_t, 1> targets{_bot->GetGUID().GetRawValue()};
        SupportTask task;
        task.Token = {_ledger->Context(),
                      _ai->GetSupportState().Identity(),
                      1,
                      1,
                      _ai->GetSupportState().ControlEpoch(),
                      _ai->GetSupportState().SpatialEpoch()};
        task.Family = planned;
        task.CastWindow = {now, now + 1000};
        task.EffectWindow = {now, now + 1200};
        auto claim = ChannelOrder(roster->GroupGuid, planned, _bot->GetSubGroup(), task.CastWindow, 200);
        ASSERT_TRUE(claim);
        ASSERT_TRUE(CanScheduleChannel(*_bot, *roster, *claim, targets, now));
        // A scheduled pulse cannot claim the healer's original recipients
        // after movement puts them beyond the spell's actual footprint.
        auto before = _recipient->GetPosition();
        std::array<std::uint64_t, 1> other{_recipient->GetGUID().GetRawValue()};
        _recipient->Relocate(_bot->GetPositionX() + (planned == AbilityFamily::Tranquility ? 31.0f : 41.0f),
                             _bot->GetPositionY(), _bot->GetPositionZ());
        EXPECT_FALSE(CanScheduleChannel(*_bot, *roster, *claim, other, now));
        _recipient->Relocate(before);
        if (planned == AbilityFamily::Tranquility && subgroup)
        {
            std::array<std::uint64_t, 1> foreign{_recipient->GetGUID().GetRawValue()};
            EXPECT_FALSE(CanScheduleChannel(*_bot, *roster, *claim, foreign, now));
        }
        task.Claims.push_back(*claim);
        ASSERT_TRUE(_ledger->Reserve(task, now).Allowed);
        ASSERT_EQ(_recipient->CastSpell(_recipient, spell, false), SPELL_CAST_OK);
        _recipient->m_Events.Update(1);
        auto* channel = _recipient->GetCurrentSpell(CURRENT_CHANNELED_SPELL);
        ASSERT_TRUE(channel);
        ASSERT_EQ(channel->getState(), SPELL_STATE_CASTING);
        ASSERT_EQ(channel->GetSpellInfo()->Id, spell);
        auto const initial = channel->GetCastTimeRemaining();
        ASSERT_GT(initial, 25);
        ASSERT_LE(initial, 200);
        _recipient->m_Events.Update(25);
        channel = _recipient->GetCurrentSpell(CURRENT_CHANNELED_SPELL);
        ASSERT_TRUE(channel);
        ASSERT_EQ(channel->getState(), SPELL_STATE_CASTING);
        ASSERT_EQ(channel->GetCastTimeRemaining(), initial - 25);

        auto const end = now + channel->GetCastTimeRemaining();
        auto boundary = *claim;
        boundary.Window = {end, end + 200};
        EXPECT_TRUE(CanScheduleChannel(*_bot, *roster, boundary, targets, now));
        --boundary.Window.Begin;
        EXPECT_EQ(CanScheduleChannel(*_bot, *roster, boundary, targets, now), !shouldYield);
        EXPECT_EQ(CanScheduleChannel(*_bot, *roster, *claim, targets, now), !shouldYield);
        ReconcileLiveChannels(members, *roster, *_ledger, now);
        auto const* held = _ledger->Find(task.Token);
        ASSERT_TRUE(held);
        EXPECT_EQ(held->AssignmentRevoked, shouldYield);
        EXPECT_EQ(held->State, shouldYield ? TaskState::Cancelled : TaskState::Reserved);
        EXPECT_EQ(_ledger->ChannelClaimConflicts(*claim), !shouldYield);
        ASSERT_EQ(_recipient->GetCurrentSpell(CURRENT_CHANNELED_SPELL), channel);
        EXPECT_EQ(channel->getState(), SPELL_STATE_CASTING);
        _recipient->InterruptNonMeleeSpells(true);
        EXPECT_TRUE(CanScheduleChannel(*_bot, *roster, *claim, targets, now));
    }

    uint32 _humanSpell = 0;
    std::unique_ptr<ScopedPlayerbotSpellObserver> _nativeObserver;
};

TEST_F(PlayerbotNativeChannelGuardTest, AHumanDivineHymnTakesOverHealingAcrossRaidSubgroups)
{
    CheckHumanChannel(Root, 1, AbilityFamily::Tranquility, true);
}

TEST_F(PlayerbotNativeChannelGuardTest, AHumanTranquilityTakesOverItsOwnParty)
{
    CheckHumanChannel(48447, 0, AbilityFamily::Tranquility, true);
}

TEST_F(PlayerbotNativeChannelGuardTest, AHumanTranquilityLeavesTheOtherPartyFree)
{
    CheckHumanChannel(48447, 1, AbilityFamily::Tranquility, false);
}

TEST_F(PlayerbotNativeChannelGuardTest, AHumanManaHymnTakesOverManaAcrossRaidSubgroups)
{
    CheckHumanChannel(64901, 1, AbilityFamily::HymnOfHope, true);
}

TEST_F(PlayerbotNativeChannelGuardTest, AHumanManaHymnLeavesRaidHealingFree)
{
    CheckHumanChannel(64901, 1, AbilityFamily::DivineHymn, false);
}

TEST_F(PlayerbotNativeChannelGuardTest, AssignedChannelUsesTheRegisteredRootSourceAndEffectiveHealHooks)
{
    ASSERT_NO_FATAL_FAILURE(CastAssignedSupport(AbilityFamily::DivineHymn, Root,
                                                EVIDENCE_NATIVE_EFFECT | EVIDENCE_RECIPIENTS, false, nullptr, 0,
                                                EVIDENCE_CHANNEL | EVIDENCE_CHANNEL_FINISHED, 0, true));
    Advance();
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_EQ(task->Outcome, TaskOutcome::Success) << _nativeTrace;
    EXPECT_TRUE(task->ObservedEvidence & EVIDENCE_CHANNEL_FINISHED) << _nativeTrace;
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 95u);
    EXPECT_EQ(_bot->GetHealth(), 1000u);
}

TEST_F(PlayerbotNativeChannelGuardTest, RevocationBeforeTheNativeChannelEventPreventsItsEffectAndPowerSpend)
{
    ASSERT_NO_FATAL_FAILURE(CastAssignedSupport(AbilityFamily::DivineHymn, Root,
                                                EVIDENCE_NATIVE_EFFECT | EVIDENCE_RECIPIENTS, false, nullptr, 0,
                                                EVIDENCE_CHANNEL | EVIDENCE_CHANNEL_FINISHED, 0, true));
    _ai->GetSupportState().Revoke(SupportReason::Cancelled);
    Advance();
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_NE(task->Outcome, TaskOutcome::Success);
    EXPECT_FALSE(task->ObservedEvidence & EVIDENCE_CAST_EXECUTED);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 100u);
    EXPECT_EQ(_bot->GetHealth(), 100u);
}

TEST_F(PlayerbotSupportChannelEffectTest, ACompleteNativeFourTickChannelNeedsNoGenericSixTickGuess)
{
    ASSERT_NO_FATAL_FAILURE(CastChannel());
    ASSERT_FALSE(_ledger->Find(_token)->ObservedEvidence & EVIDENCE_CAST_EXECUTED);
    Advance();
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_EQ(_bot->GetHealth(), 1000u);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 95u);
    EXPECT_EQ(task->Outcome, TaskOutcome::Success) << _nativeTrace;
    EXPECT_TRUE(task->ObservedEvidence & EVIDENCE_CHANNEL_FINISHED) << _nativeTrace;
    EXPECT_TRUE(task->ObservedEvidence & EVIDENCE_NATIVE_EFFECT);
}

TEST_F(PlayerbotSupportChannelEffectTest, AFullHealthChannelCanFinishWithoutInventingAnEffectiveHeal)
{
    _bot->SetFullHealth();
    ASSERT_NO_FATAL_FAILURE(CastChannel());
    Advance();
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_TRUE(task->ObservedEvidence & EVIDENCE_CHANNEL_FINISHED) << _nativeTrace;
    EXPECT_FALSE(task->ObservedEvidence & EVIDENCE_NATIVE_EFFECT);
    EXPECT_NE(task->Outcome, TaskOutcome::Success);
}

TEST_F(PlayerbotSupportChannelEffectTest, NativeExtraInitialPeriodUsesTheActualFiveTickAura)
{
    _rootInfo->AttributesEx5 |= SPELL_ATTR5_EXTRA_INITIAL_PERIOD;
    ASSERT_NO_FATAL_FAILURE(CastChannel());
    Advance();
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_EQ(task->Outcome, TaskOutcome::Success) << _nativeTrace;
    EXPECT_TRUE(task->ObservedEvidence & EVIDENCE_CHANNEL_FINISHED) << _nativeTrace;
}

TEST_F(PlayerbotSupportChannelEffectTest, AnInterruptedNativeChannelDoesNotAcquireNormalCompletion)
{
    ASSERT_NO_FATAL_FAILURE(CastChannel());
    Advance(1);
    _bot->InterruptNonMeleeSpells(true);
    Advance();
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_FALSE(task->ObservedEvidence & EVIDENCE_CHANNEL_FINISHED);
    EXPECT_NE(task->Outcome, TaskOutcome::Success);
}

TEST_F(PlayerbotSupportChannelEffectTest, AnUnrelatedIdenticalChildCannotBorrowTheChannelAssignment)
{
    ASSERT_NO_FATAL_FAILURE(CastChannel());
    auto* spell = new Spell(_bot, sSpellMgr->GetSpellInfo(Child), TRIGGERED_FULL_MASK);
    SpellCastTargets targets;
    targets.SetUnitTarget(_bot);
    ASSERT_EQ(spell->prepare(&targets), SPELL_CAST_OK);
    EXPECT_EQ(_bot->GetHealth(), 1000u);
    Advance();
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_FALSE(task->ObservedEvidence & EVIDENCE_NATIVE_EFFECT);
    EXPECT_NE(task->Outcome, TaskOutcome::Success);
}

TEST_F(PlayerbotSupportChannelEffectTest, RevocationDoesNotAcquireSuccessFromLaterNativeChannelHeals)
{
    ASSERT_NO_FATAL_FAILURE(CastChannel());
    _ai->GetSupportState().Revoke(SupportReason::Cancelled);
    Advance();
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_EQ(_bot->GetHealth(), 1000u);
    EXPECT_TRUE(task->AssignmentRevoked);
    EXPECT_NE(task->Outcome, TaskOutcome::Success);
}

TEST_F(PlayerbotSupportChannelEffectTest, AmbiguousSameKeyPreparationsCannotAcknowledgeAnotherRootTicket)
{
    ChannelEffectHook::DuplicatePreparation = true;
    ASSERT_NO_FATAL_FAILURE(CastChannel());
    Advance();
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_EQ(_bot->GetHealth(), 1000u);
    EXPECT_FALSE(task->ObservedEvidence & EVIDENCE_NATIVE_EFFECT);
    EXPECT_NE(task->Outcome, TaskOutcome::Success);
}

TEST_F(PlayerbotSupportManaEffectTest, NativeEnergizeKeepsMeasuredManaSeparateFromAttributionAndCoverage)
{
    CastMana();
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 70u);
    EXPECT_GT(_bot->GetSpellHistory()->GetRemainingCooldown(ManaSpell), 0u);
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_EQ(task->Outcome, TaskOutcome::Success);
    EXPECT_TRUE(task->ObservedEvidence & EVIDENCE_ELIGIBLE_COVERAGE);
    EXPECT_FALSE(task->ObservedEvidence & EVIDENCE_NATIVE_EFFECT);
    ASSERT_EQ(task->ManaObservations.size(), 1u);
    EXPECT_EQ(task->ManaObservations[0].ObservedResourceChange(), 60);
    EXPECT_FALSE(task->ManaObservations[0].AttributedGain.has_value());
}

TEST_F(PlayerbotSupportManaEffectTest, FullManaHasEligibleCoverageWithoutInventingAnyGain)
{
    _bot->SetPower(POWER_MANA, 100);
    CastMana();
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_EQ(task->Outcome, TaskOutcome::Success);
    ASSERT_EQ(task->ManaObservations.size(), 1u);
    EXPECT_EQ(task->ManaObservations[0].ObservedResourceChange(), 0);
    EXPECT_FALSE(task->ManaObservations[0].AttributedGain.has_value());
}

TEST_F(PlayerbotSupportManaEffectTest, NativeInactivePowerRejectionCannotBecomeSuccessfulManaCoverage)
{
    _bot->setPowerType(POWER_ENERGY);
    CastMana();
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 10u);
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_NE(task->Outcome, TaskOutcome::Success);
    EXPECT_FALSE(task->ObservedEvidence & EVIDENCE_ELIGIBLE_COVERAGE);
    ASSERT_EQ(task->ManaObservations.size(), 1u);
    EXPECT_EQ(task->ManaObservations[0].ObservedResourceChange(), 0);
    EXPECT_FALSE(task->ManaObservations[0].AttributedGain.has_value());
}

TEST_F(PlayerbotSupportManaEffectTest, AnInactiveManaPoolCanChangeWithoutAcknowledgingARejectedManaEffect)
{
    _bot->setPowerType(POWER_ENERGY);
    CastAssignedSupport(AbilityFamily::ArcaneTorrent, ManaSpell, EVIDENCE_ELIGIBLE_COVERAGE, false, nullptr, 15);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 25u);
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_NE(task->Outcome, TaskOutcome::Success);
    EXPECT_FALSE(task->ObservedEvidence & EVIDENCE_ELIGIBLE_COVERAGE);
    ASSERT_EQ(task->ManaObservations.size(), 1u);
    EXPECT_EQ(task->ManaObservations[0].ObservedResourceChange(), 15);
    EXPECT_FALSE(task->ManaObservations[0].AttributedGain.has_value());
}

TEST_F(PlayerbotSupportManaEffectTest, AStaleRosterSessionCannotAcknowledgeARealNativeManaCast)
{
    ASSERT_NO_FATAL_FAILURE(AddRecipient(true));
    CastAssignedSupport(AbilityFamily::ArcaneTorrent, ManaSpell, EVIDENCE_ELIGIBLE_COVERAGE, false, _recipient);
    EXPECT_EQ(_recipient->GetPower(POWER_MANA), 70u);
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_NE(task->Outcome, TaskOutcome::Success);
    EXPECT_FALSE(task->ObservedEvidence & EVIDENCE_ELIGIBLE_COVERAGE);
    EXPECT_EQ(std::find_if(task->ManaObservations.begin(), task->ManaObservations.end(),
                           [&](auto const& value) { return value.Before.Guid == task->TargetGuid; }),
              task->ManaObservations.end());
}

TEST_F(PlayerbotSupportManaEffectTest, ACurrentNonBotRecipientCanReceiveManaWithoutAcquiringBotControl)
{
    ASSERT_NO_FATAL_FAILURE(AddRecipient(false));
    ASSERT_FALSE(sPlayerbotsMgr.GetLifecycleAI(_recipient));
    CastAssignedSupport(AbilityFamily::ArcaneTorrent, ManaSpell, EVIDENCE_ELIGIBLE_COVERAGE, false, _recipient);
    EXPECT_EQ(_recipient->GetPower(POWER_MANA), 70u);
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_EQ(task->Outcome, TaskOutcome::Success);
    auto observation = std::find_if(task->ManaObservations.begin(), task->ManaObservations.end(),
                                    [&](auto const& value) { return value.Before.Guid == task->TargetGuid; });
    ASSERT_NE(observation, task->ManaObservations.end());
    EXPECT_EQ(observation->ObservedResourceChange(), 60);
    EXPECT_FALSE(observation->AttributedGain.has_value());
    EXPECT_FALSE(sPlayerbotsMgr.GetLifecycleAI(_recipient));
}

TEST_F(PlayerbotSupportManaEffectTest, AnotherNativePowerChangeCannotBeAttributedToTheObservedCooldown)
{
    CastAssignedSupport(AbilityFamily::ArcaneTorrent, ManaSpell, EVIDENCE_ELIGIBLE_COVERAGE, false, nullptr, 10);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 80u);
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    ASSERT_EQ(task->ManaObservations.size(), 1u);
    EXPECT_EQ(task->ManaObservations[0].ObservedResourceChange(), 70);
    EXPECT_FALSE(task->ManaObservations[0].AttributedGain.has_value());
    EXPECT_FALSE(task->ObservedEvidence & EVIDENCE_NATIVE_EFFECT);
}

TEST_F(PlayerbotSupportManaEffectTest, RevokedAssignmentCannotAcquireManaObservationsFromALaterEffect)
{
    CastMana(true);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 70u);
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_TRUE(task->AssignmentRevoked);
    EXPECT_NE(task->Outcome, TaskOutcome::Success);
    EXPECT_TRUE(task->ManaObservations.empty());
}

TEST_F(PlayerbotSupportHealEffectTest, PausedActivityRemainsVisibleAlongsideNativeRecoveryState)
{
    auto identity = CaptureIdentity(_bot, _ai);
    auto& store = BotActivityStore::Instance();
    ASSERT_TRUE(store.Register(identity));
    ASSERT_TRUE(_ai->GetSupportState().SetPaused(true));
    PublishActivity(_bot, _ai, 1);
    auto entries = store.Snapshot();
    auto entry =
        std::find_if(entries.begin(), entries.end(), [&](auto const& value) { return value.Identity == identity; });
    ASSERT_NE(entry, entries.end());
    ASSERT_TRUE(entry->Local);
    EXPECT_EQ(entry->Local->State, Activity::Paused);
    EXPECT_EQ(SummarizeActivity({*entry}, MonotonicNow()).Paused, 1u);
    if (!sMovementGeneratorRegistry->HasItem(IDLE_MOTION_TYPE))
        (new IdleMovementFactory())->RegisterSelf();
    _bot->Unit::setDeathState(DeathState::JustDied);
    PublishActivity(_bot, _ai, 2);
    entries = store.Snapshot();
    entry = std::find_if(entries.begin(), entries.end(), [&](auto const& value) { return value.Identity == identity; });
    ASSERT_NE(entry, entries.end());
    auto summary = SummarizeActivity({*entry}, MonotonicNow());
    EXPECT_EQ(summary.Paused, 1u);
    EXPECT_EQ(summary.Recovery, 1u);
}

TEST_F(PlayerbotSupportHealEffectTest, ActualNativeHealCompletesAssignmentAndPreservesPowerAndCooldownCosts)
{
    CastAssignedHeal();
    EXPECT_EQ(_bot->GetHealth(), 1000u);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 90u);
    EXPECT_GT(_bot->GetSpellHistory()->GetRemainingCooldown(HealSpell), 0u);
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_EQ(task->Outcome, TaskOutcome::Success);
    EXPECT_TRUE(task->ObservedEvidence & EVIDENCE_NATIVE_EFFECT);
}

TEST_F(PlayerbotSupportHealEffectTest, ACurrentNonBotRecipientCanReceiveAnAssignedNativeHeal)
{
    ASSERT_NO_FATAL_FAILURE(AddRecipient(false));
    ASSERT_FALSE(sPlayerbotsMgr.GetLifecycleAI(_recipient));
    CastAssignedSupport(AbilityFamily::LayOnHands, HealSpell, EVIDENCE_NATIVE_EFFECT, false, _recipient);
    EXPECT_EQ(_recipient->GetHealth(), 1000u);
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_EQ(task->Outcome, TaskOutcome::Success);
    EXPECT_TRUE(task->ObservedEvidence & EVIDENCE_NATIVE_EFFECT);
    EXPECT_FALSE(sPlayerbotsMgr.GetLifecycleAI(_recipient));
}

TEST_F(PlayerbotSupportHealEffectTest, AStaleRosterRecipientCannotAcknowledgeARealNativeHeal)
{
    ASSERT_NO_FATAL_FAILURE(AddRecipient(true));
    CastAssignedSupport(AbilityFamily::LayOnHands, HealSpell, EVIDENCE_NATIVE_EFFECT, false, _recipient);
    EXPECT_EQ(_recipient->GetHealth(), 1000u);
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_NE(task->Outcome, TaskOutcome::Success);
    EXPECT_FALSE(task->ObservedEvidence & EVIDENCE_NATIVE_EFFECT);
}

TEST_F(PlayerbotSupportHealEffectTest, AZeroEffectiveHealDoesNotBecomeAReportedSuccessfulHeal)
{
    _bot->SetFullHealth();
    CastAssignedHeal();
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_NE(task->Outcome, TaskOutcome::Success);
    EXPECT_FALSE(task->ObservedEvidence & EVIDENCE_NATIVE_EFFECT);
}

TEST_F(PlayerbotSupportHealEffectTest, RevokedAssignmentCannotAcquireSuccessFromALaterNativeHeal)
{
    CastAssignedHeal(true);
    EXPECT_EQ(_bot->GetHealth(), 1000u);
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_TRUE(task->AssignmentRevoked);
    EXPECT_NE(task->Outcome, TaskOutcome::Success);
}
class TidePulseDummyFixture : public SpellScript
{
    PrepareSpellScript(TidePulseDummyFixture);

public:
    static inline bool SuppressInner = false;
    static inline std::uint64_t ExtraRecipient = 0;

    void TriggerInner(SpellEffIndex)
    {
        if (SuppressInner || !GetCaster() || !GetHitUnit())
            return;
        if (ExtraRecipient)
            if (Unit* extra = ObjectAccessor::GetUnit(*GetCaster(), ObjectGuid(ExtraRecipient)))
                GetCaster()->CastSpell(extra, 39609, true);
        GetCaster()->CastSpell(GetHitUnit(), 39609, true);
    }

    void Register() override
    {
        OnEffectHitTarget += SpellEffectFn(TidePulseDummyFixture::TriggerInner, EFFECT_0, SPELL_EFFECT_DUMMY);
    }
};

class ManaPulseEffectHook : public AllSpellScript
{
public:
    ManaPulseEffectHook()
        : AllSpellScript("playerbots_mana_pulse_fixture",
                         {ALLSPELLHOOK_CAN_PREPARE, ALLSPELLHOOK_ON_CAST, ALLSPELLHOOK_ON_CAST_CANCEL})
    {
    }
    static inline std::uint64_t Actor = 0;
    static inline std::uint64_t Caster = 0;
    static inline bool DuplicatePreparation = false;
    static inline bool PreserveWaterSlot = false;

    bool CanPrepare(Spell* spell, SpellCastTargets const*, AuraEffect const* source) override
    {
        if (!Caster || !spell || !spell->GetCaster() || spell->GetCaster()->GetGUID().GetRawValue() != Caster ||
            (spell->GetSpellInfo()->Id != 64904 && spell->GetSpellInfo()->Id != 39610))
            return true;
        auto* caster = spell->GetCaster()->ToUnit();
        auto observer = GroupSupportMgr::Instance().Observer(caster->GetMap());
        if (!observer)
            return false;
        observer->PulsePreparing(caster, spell, source);
        if (DuplicatePreparation)
            observer->PulsePreparing(caster, spell, source);
        if (spell->GetSpellInfo()->Id == 39610)
        {
            // This short dummy-to-energize fixture does not replace the full native shaman script.
            spell->LoadScripts();
            auto script = std::make_unique<TidePulseDummyFixture>();
            static std::string const name = "playerbots_tide_dummy_fixture";
            script->_Init(&name, spell->GetSpellInfo()->Id);
            if (!script->_Validate(spell->GetSpellInfo()) || !script->_Load(spell))
                return false;
            script->_Register();
            HealEffectSpellAccess::Attach(*spell, script.release());
        }
        return true;
    }

    void OnSpellCast(Spell* spell, Unit* caster, SpellInfo const* info, bool) override
    {
        if (!Actor || !caster || !info)
            return;
        // Supply a new native slot value for the fake summon spell; no actual totem spawn is tested here.
        if (caster->GetGUID().GetRawValue() == Actor && info->Id == 16190 && !PreserveWaterSlot)
            caster->m_SummonSlot[SUMMON_SLOT_TOTEM_WATER] = ObjectGuid(Caster);
        bool const root = caster->GetGUID().GetRawValue() == Actor && info->Id == 64901;
        bool const pulse =
            caster->GetGUID().GetRawValue() == Caster && (info->Id == 64904 || info->Id == 39610 || info->Id == 39609);
        if (root || pulse)
            if (auto observer = GroupSupportMgr::Instance().Observer(caster->GetMap()))
                observer->Executed(caster, spell);
    }

    void OnSpellCastCancel(Spell* spell, Unit* caster, SpellInfo const*, bool) override
    {
        if (Actor && caster && caster->IsPlayer() && caster->GetGUID().GetRawValue() == Actor)
            if (auto observer = GroupSupportMgr::Instance().Observer(caster->GetMap()))
                observer->Cancelled(caster->ToPlayer(), spell);
    }
};

class PlayerbotSupportManaChannelTest : public PlayerbotSupportHealEffectTest
{
protected:
    void SetUp() override
    {
        PlayerbotSupportHealEffectTest::SetUp();
        if (!sMovementGeneratorRegistry->HasItem(IDLE_MOTION_TYPE))
            (new IdleMovementFactory())->RegisterSelf();
        static bool installed = false;
        if (!installed)
        {
            new ManaPulseEffectHook();
            installed = true;
        }
        ManaPulseEffectHook::Actor = ManaPulseEffectHook::Caster = _bot->GetGUID().GetRawValue();
        ManaPulseEffectHook::DuplicatePreparation = false;
        ManaPulseEffectHook::PreserveWaterSlot = false;
        TidePulseDummyFixture::SuppressInner = false;
        TidePulseDummyFixture::ExtraRecipient = 0;
        _bot->setPowerType(POWER_MANA);
        _bot->SetPower(POWER_MANA, 10);
        _duration.Duration[0] = _duration.Duration[1] = _duration.Duration[2] = 200;
        auto* root = SpellInfoBuilder()
                         .WithId(64901)
                         .WithAttributesEx(SPELL_ATTR1_IS_CHANNELED)
                         .WithEffect(0, SPELL_EFFECT_APPLY_AURA, SPELL_AURA_PERIODIC_TRIGGER_SPELL)
                         .WithEffectImplicitTargets(0, TARGET_UNIT_CASTER)
                         .Build();
        root->DurationEntry = &_duration;
        root->Effects[0].Amplitude = 50;
        root->Effects[0].TriggerSpell = 64904;
        Register(root);
        auto* pulse = SpellInfoBuilder()
                          .WithId(64904)
                          .WithEffect(0, SPELL_EFFECT_ENERGIZE_PCT)
                          .WithEffectBasePoints(0, 19)
                          .WithEffectDieSides(0, 1)
                          .WithEffectMiscValue(0, POWER_MANA)
                          .WithEffectImplicitTargets(0, TARGET_UNIT_TARGET_ALLY)
                          .Build();
        pulse->ExplicitTargetMask = TARGET_FLAG_UNIT_ALLY;
        pulse->RangeEntry = &_range;
        Register(pulse);
        ASSERT_TRUE(_bot->addSpell(64901, SPEC_MASK_ALL, true));
    }

    void Register(SpellInfo* info)
    {
        ASSERT_FALSE(sSpellMgr->GetSpellInfo(info->Id));
        sSpellMgr->SetSpellInfoForTest(info->Id, info);
        _registeredSpells.push_back(info->Id);
    }

    void TearDown() override
    {
        ManaPulseEffectHook::Actor = ManaPulseEffectHook::Caster = 0;
        if (_totem)
        {
            _totem->InterruptNonMeleeSpells(true);
            _totem->m_Events.KillAllEvents(true);
            _totem->RemoveAllAuras();
            GetTestMap()->GetObjectsStore().Remove<Creature>(_totem->GetGUID());
            _totem->SetInWorld(false);
            _bot->m_SummonSlot[SUMMON_SLOT_TOTEM_WATER] = ObjectGuid::Empty;
        }
        PlayerbotSupportHealEffectTest::TearDown();
        for (auto id : _registeredSpells)
            sSpellMgr->SetSpellInfoForTest(id, nullptr);
    }

    void CastManaChannel()
    {
        _source = _bot;
        CastAssignedSupport(AbilityFamily::HymnOfHope, 64901, EVIDENCE_ELIGIBLE_COVERAGE | EVIDENCE_RECIPIENTS, false,
                            nullptr, 0, EVIDENCE_CHANNEL | EVIDENCE_CHANNEL_FINISHED);
    }

    void Advance(uint32 steps = 5)
    {
        for (uint32 step = 0; step < steps; ++step)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(60));
            _source->m_Events.Update(50);
            ChannelEffectUnitAccess::UpdateSpells(*_source, 50);
            _observer->Update(GetTestMap());
        }
    }

    void CastUnrelated(Unit* caster, uint32 spellId, Player* recipient)
    {
        auto* spell = new Spell(caster, sSpellMgr->GetSpellInfo(spellId), TRIGGERED_FULL_MASK);
        SpellCastTargets targets;
        targets.SetUnitTarget(recipient);
        ASSERT_EQ(spell->prepare(&targets), SPELL_CAST_OK);
    }

    bool HasRecipient(std::uint64_t guid) const
    {
        auto const* task = _ledger->Find(_token);
        return task && std::find(task->ObservedRecipients.begin(), task->ObservedRecipients.end(), guid) !=
                           task->ObservedRecipients.end();
    }

    Unit* _source = nullptr;
    TestCreature* _totem = nullptr;
    SpellDurationEntry _duration{};
    std::vector<std::uint32_t> _registeredSpells;
};

TEST_F(PlayerbotSupportManaChannelTest, NamedHopeRecipientMustRemainEligibleAfterShapeshifting)
{
    ASSERT_NO_FATAL_FAILURE(AddRecipient(false, 1));
    _recipient->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    _recipient->SetPhaseMask(1, false);
    _bot->SetPhaseMask(1, false);
    _bot->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
    _recipient->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
    _bot->Relocate(0.0f, 0.0f, 0.0f);
    _recipient->Relocate(2.0f, 0.0f, 0.0f);
    ASSERT_TRUE(_bot->IsFriendlyTo(_recipient));
    ASSERT_TRUE(_bot->IsWithinLOSInMap(_recipient));
    ASSERT_TRUE(_recipient->IsInRaidWith(_bot));
    ASSERT_EQ(_recipient->getPowerType(), POWER_MANA);
    auto now = MonotonicNow();
    auto roster = GroupRosterStore::Instance().Snapshot(_ledger->Context().GroupGuid, now);
    ASSERT_TRUE(roster);
    auto order = ChannelOrder(roster->GroupGuid, AbilityFamily::HymnOfHope, _bot->GetSubGroup(), {now, now + 1}, 200);
    auto heal = ChannelOrder(roster->GroupGuid, AbilityFamily::DivineHymn, _bot->GetSubGroup(), {now, now + 1}, 200);
    ASSERT_TRUE(order);
    ASSERT_TRUE(heal);
    std::array<std::uint64_t, 1> targets{_recipient->GetGUID().GetRawValue()};
    ASSERT_TRUE(CanScheduleChannel(*_bot, *roster, *order, targets, now));
    _recipient->setPowerType(POWER_ENERGY);
    ASSERT_GT(_recipient->GetMaxPower(POWER_MANA), 0u);
    EXPECT_FALSE(CanScheduleChannel(*_bot, *roster, *order, targets, now));
    EXPECT_TRUE(CanScheduleChannel(*_bot, *roster, *heal, targets, now));
    _recipient->setPowerType(POWER_MANA);
    EXPECT_TRUE(CanScheduleChannel(*_bot, *roster, *order, targets, now));
    _recipient->SetMaxPower(POWER_MANA, 0);
    EXPECT_FALSE(CanScheduleChannel(*_bot, *roster, *order, targets, now));
}

TEST_F(PlayerbotSupportManaChannelTest, SpontaneousHopeRechecksRaidManaAfterTheOriginalTrigger)
{
    ASSERT_NO_FATAL_FAILURE(AddRecipient(false, 1));
    _recipient->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    _recipient->SetPhaseMask(1, false);
    _bot->SetPhaseMask(1, false);
    _bot->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
    _recipient->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
    _bot->Relocate(0.0f, 0.0f, 0.0f);
    _recipient->Relocate(2.0f, 0.0f, 0.0f);
    ASSERT_TRUE(_bot->IsFriendlyTo(_recipient));
    ASSERT_TRUE(_bot->IsWithinLOSInMap(_recipient));
    ASSERT_TRUE(_recipient->IsInRaidWith(_bot));
    ASSERT_EQ(_recipient->getPowerType(), POWER_MANA);
    _bot->SetFullHealth();
    _recipient->SetFullHealth();
    _bot->SetInCombatWith(CreateTestCreature(920106, 1, TEST_FACTION_HOSTILE_TO_ALL));
    ASSERT_TRUE(_bot->GetCombatManager().HasPvECombat());
    _bot->SetPower(POWER_MANA, 100);
    _recipient->SetPower(POWER_MANA, 100);
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(*_ai, 64901, _bot));
    _recipient->SetPower(POWER_MANA, 0);
    EXPECT_TRUE(SupportExecutionPolicy::AllowSpell(*_ai, 64901, _bot));
    _recipient->setPowerType(POWER_RAGE);
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(*_ai, 64901, _bot));
    _bot->SetPower(POWER_MANA, 0);
    EXPECT_TRUE(SupportExecutionPolicy::AllowSpell(*_ai, 64901, _bot));
}

TEST_F(PlayerbotSupportManaChannelTest, ActualNativeSourcePulsesCompleteTheManaChannelWithoutInventingGain)
{
    ASSERT_NO_FATAL_FAILURE(CastManaChannel());
    Advance();
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_GT(_bot->GetPower(POWER_MANA), 10u);
    EXPECT_EQ(task->Outcome, TaskOutcome::Success);
    EXPECT_TRUE(task->ObservedEvidence & EVIDENCE_CHANNEL_FINISHED);
    EXPECT_TRUE(task->ObservedEvidence & EVIDENCE_ELIGIBLE_COVERAGE);
    EXPECT_FALSE(task->ObservedEvidence & EVIDENCE_NATIVE_EFFECT);
}

TEST_F(PlayerbotSupportManaChannelTest, AnUnrelatedIdenticalNativeChildCannotBorrowAnEarlierPulseRecipient)
{
    ASSERT_NO_FATAL_FAILURE(AddRecipient(false));
    ASSERT_NO_FATAL_FAILURE(CastManaChannel());
    Advance(1);
    ASSERT_NO_FATAL_FAILURE(CastUnrelated(_bot, 64904, _recipient));
    EXPECT_GT(_recipient->GetPower(POWER_MANA), 10u);
    Advance();
    EXPECT_FALSE(HasRecipient(_recipient->GetGUID().GetRawValue()));
}

TEST_F(PlayerbotSupportManaChannelTest, AmbiguousNativePreparationsCannotAcknowledgeManaCoverage)
{
    ManaPulseEffectHook::DuplicatePreparation = true;
    ASSERT_NO_FATAL_FAILURE(CastManaChannel());
    Advance();
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_GT(_bot->GetPower(POWER_MANA), 10u);
    EXPECT_FALSE(task->ObservedEvidence & EVIDENCE_ELIGIBLE_COVERAGE);
    EXPECT_NE(task->Outcome, TaskOutcome::Success);
}

TEST_F(PlayerbotSupportManaChannelTest, RevocationDoesNotAcquireLaterNativeManaPulseSuccess)
{
    ASSERT_NO_FATAL_FAILURE(CastManaChannel());
    _ai->GetSupportState().Revoke(SupportReason::Cancelled);
    Advance();
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_TRUE(task->AssignmentRevoked);
    EXPECT_FALSE(task->ObservedEvidence & EVIDENCE_ELIGIBLE_COVERAGE);
}

TEST_F(PlayerbotSupportManaChannelTest, AnAuraWithoutAnExecutedRootCannotCommitThePendingAssignment)
{
    ASSERT_NO_FATAL_FAILURE(CastManaChannel());
    ASSERT_TRUE(_bot->AddAura(sSpellMgr->GetSpellInfo(64901), 1, _bot));
    // Advance only the independent aura. The root's native prepare event has not executed.
    ChannelEffectUnitAccess::UpdateSpells(*_bot, 50);
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_GT(_bot->GetPower(POWER_MANA), 10u);
    EXPECT_FALSE(task->ObservedEvidence & (EVIDENCE_CAST_EXECUTED | EVIDENCE_ELIGIBLE_COVERAGE));
    EXPECT_EQ(task->CastIncarnation, 0u);
}

class PlayerbotSupportTidePulseTest : public PlayerbotSupportManaChannelTest
{
protected:
    void SetUp() override
    {
        PlayerbotSupportManaChannelTest::SetUp();
        _totem = CreateTestCreature(920037, 920037, TEST_FACTION_HOSTILE_TO_MONSTERS);
        _totem->SetFriendlyFaction();
        _totem->SetOwnerGUID(_bot->GetGUID());
        _totem->SetUInt32Value(UNIT_CREATED_BY_SPELL, 16190);
        _totem->SetUInt32Value(UNIT_FIELD_DISPLAYID, Display);
        _totem->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, Display);
        GetTestMap()->GetObjectsStore().Insert<Creature>(_totem->GetGUID(), _totem);
        _source = _totem;
        ManaPulseEffectHook::Caster = _totem->GetGUID().GetRawValue();
        Register(SpellInfoBuilder()
                     .WithId(16190)
                     .WithEffect(0, SPELL_EFFECT_DUMMY)
                     .WithEffectImplicitTargets(0, TARGET_UNIT_CASTER)
                     .Build());
        auto* aura = SpellInfoBuilder()
                         .WithId(16191)
                         .WithEffect(0, SPELL_EFFECT_APPLY_AURA, SPELL_AURA_PERIODIC_TRIGGER_SPELL)
                         .WithEffectImplicitTargets(0, TARGET_UNIT_CASTER)
                         .Build();
        aura->DurationEntry = &_duration;
        aura->Effects[0].Amplitude = 50;
        aura->Effects[0].TriggerSpell = 39610;
        Register(aura);
        Register(SpellInfoBuilder()
                     .WithId(39610)
                     .WithEffect(0, SPELL_EFFECT_DUMMY)
                     .WithEffectImplicitTargets(0, TARGET_UNIT_MASTER)
                     .Build());
        auto* inner = SpellInfoBuilder()
                          .WithId(39609)
                          .WithEffect(0, SPELL_EFFECT_ENERGIZE)
                          .WithEffectBasePoints(0, 19)
                          .WithEffectDieSides(0, 1)
                          .WithEffectMiscValue(0, POWER_MANA)
                          .WithEffectImplicitTargets(0, TARGET_UNIT_TARGET_ALLY)
                          .Build();
        inner->ExplicitTargetMask = TARGET_FLAG_UNIT_ALLY;
        inner->RangeEntry = &_range;
        Register(inner);
        ASSERT_TRUE(_bot->addSpell(16190, SPEC_MASK_ALL, true));
    }

    void CastTide()
    {
        CastAssignedSupport(AbilityFamily::ManaTide, 16190, EVIDENCE_ELIGIBLE_COVERAGE | EVIDENCE_RECIPIENTS, false,
                            nullptr, 0, EVIDENCE_SUMMON, 4);
        _source->CastSpell(_source, 16191, true);
    }
};

TEST_F(PlayerbotSupportTidePulseTest, FourActualOuterInnerPairsProveEligibleCoverageWithoutInventingManaGain)
{
    ASSERT_NO_FATAL_FAILURE(CastTide());
    Advance();
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_GT(_bot->GetPower(POWER_MANA), 10u);
    EXPECT_EQ(task->Outcome, TaskOutcome::Success);
    EXPECT_TRUE(task->ObservedEvidence & EVIDENCE_SUMMON);
    ASSERT_EQ(task->Effects.size(), 1u);
    EXPECT_EQ(task->Effects.front().Pulses.size(), 4u);
    EXPECT_FALSE(task->ObservedEvidence & EVIDENCE_NATIVE_EFFECT);
    ASSERT_EQ(task->ManaObservations.size(), 1u);
    auto const& mana = task->ManaObservations.front();
    EXPECT_EQ(mana.Before.Current, 10u);
    EXPECT_EQ(mana.Latest.Current, _bot->GetPower(POWER_MANA));
    EXPECT_GT(mana.ObservedResourceChange(), 0);
    EXPECT_FALSE(mana.AttributedGain);
}

TEST_F(PlayerbotSupportTidePulseTest, SubgroupDriftAfterOnePulseStopsFurtherCoverageAndManaSampling)
{
    ASSERT_NO_FATAL_FAILURE(CastTide());
    Advance(1);
    auto first = _bot->GetPower(POWER_MANA);
    _bot->GetGroupRef().setSubGroup(1);
    Advance();
    _bot->GetGroupRef().setSubGroup(0);
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    ASSERT_EQ(task->Effects.size(), 1u);
    EXPECT_EQ(task->Effects.front().Pulses.size(), 1u);
    ASSERT_EQ(task->ManaObservations.size(), 1u);
    EXPECT_EQ(task->ManaObservations.front().Latest.Current, first);
    EXPECT_NE(task->Outcome, TaskOutcome::Success);
}

TEST_F(PlayerbotSupportTidePulseTest, NativeOuterTargetsWithoutInnerEnergizeDoNotBecomeCoverage)
{
    TidePulseDummyFixture::SuppressInner = true;
    ASSERT_NO_FATAL_FAILURE(CastTide());
    Advance();
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_TRUE(task->ManaObservations.empty());
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 10u);
    EXPECT_FALSE(task->ObservedEvidence & EVIDENCE_ELIGIBLE_COVERAGE);
    EXPECT_NE(task->Outcome, TaskOutcome::Success);
}

TEST_F(PlayerbotSupportTidePulseTest, AnUnrelatedInnerAfterTheOuterClosedCannotBorrowItsRecipientIdentity)
{
    ASSERT_NO_FATAL_FAILURE(AddRecipient(false));
    ASSERT_NO_FATAL_FAILURE(CastTide());
    Advance(1);
    ASSERT_NO_FATAL_FAILURE(CastUnrelated(_source, 39609, _recipient));
    EXPECT_GT(_recipient->GetPower(POWER_MANA), 10u);
    Advance();
    EXPECT_FALSE(HasRecipient(_recipient->GetGUID().GetRawValue()));
}

TEST_F(PlayerbotSupportTidePulseTest, AnInnerRecipientOutsideTheActualOuterTargetListDoesNotBecomeCoverage)
{
    ASSERT_NO_FATAL_FAILURE(AddRecipient(false));
    TidePulseDummyFixture::ExtraRecipient = _recipient->GetGUID().GetRawValue();
    ASSERT_NO_FATAL_FAILURE(CastTide());
    Advance();
    EXPECT_GT(_recipient->GetPower(POWER_MANA), 10u);
    EXPECT_FALSE(HasRecipient(_recipient->GetGUID().GetRawValue()));
    EXPECT_TRUE(HasRecipient(_bot->GetGUID().GetRawValue()));
}

TEST_F(PlayerbotSupportTidePulseTest, AmbiguousOuterPreparationsCannotAcknowledgeActualInnerMana)
{
    ManaPulseEffectHook::DuplicatePreparation = true;
    ASSERT_NO_FATAL_FAILURE(CastTide());
    Advance();
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_GT(_bot->GetPower(POWER_MANA), 10u);
    EXPECT_FALSE(task->ObservedEvidence & EVIDENCE_ELIGIBLE_COVERAGE);
}

TEST_F(PlayerbotSupportTidePulseTest, RevokedAssignmentDoesNotAcquireLaterNativeTideCoverage)
{
    ASSERT_NO_FATAL_FAILURE(CastTide());
    _ai->GetSupportState().Revoke(SupportReason::Cancelled);
    Advance();
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_TRUE(task->AssignmentRevoked);
    EXPECT_FALSE(task->ObservedEvidence & EVIDENCE_ELIGIBLE_COVERAGE);
}

TEST_F(PlayerbotSupportTidePulseTest, AReplacedWaterSlotCannotAcknowledgeTheRemainingThreePulses)
{
    ASSERT_NO_FATAL_FAILURE(CastTide());
    Advance(1);
    _bot->m_SummonSlot[SUMMON_SLOT_TOTEM_WATER] = ObjectGuid::Empty;
    Advance();
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_NE(task->Outcome, TaskOutcome::Success);
    ASSERT_EQ(task->Effects.size(), 1u);
    EXPECT_EQ(task->Effects.front().Pulses.size(), 1u);
}

TEST_F(PlayerbotSupportTidePulseTest, APreexistingTotemCannotBeReportedAsTheNewAssignedSummon)
{
    ManaPulseEffectHook::PreserveWaterSlot = true;
    _bot->m_SummonSlot[SUMMON_SLOT_TOTEM_WATER] = _totem->GetGUID();
    ASSERT_NO_FATAL_FAILURE(CastTide());
    Advance();
    auto const* task = _ledger->Find(_token);
    ASSERT_TRUE(task);
    EXPECT_GT(_bot->GetPower(POWER_MANA), 10u);
    EXPECT_FALSE(task->ObservedEvidence & EVIDENCE_SUMMON);
    EXPECT_FALSE(task->ObservedEvidence & EVIDENCE_ELIGIBLE_COVERAGE);
    EXPECT_NE(task->Outcome, TaskOutcome::Success);
}
}  // namespace
