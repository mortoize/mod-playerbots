/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <memory>
#include <typeinfo>

#include "AiObjectContext.h"
#include "AttackersValue.h"
#include "EncounterTargetPolicy.h"
#include "MovementGenerator.h"
#include "NexMultipliers.h"
#include "Pet.h"
#include "PetAI.h"
#include "PetsAction.h"
#include "PlayerbotAI.h"
#include "PlayerbotMgr.h"
#include "PlayerbotNativeSpellObserver.h"
#include "PveActorClaims.h"
#include "PveRunActionGuard.h"
#include "PvpValues.h"
#include "ScriptMgr.h"
#include "Spell.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SpellHistory.h"
#include "SpellInfoTestHelper.h"
#include "SpellMgr.h"
#include "SupportExecutionPolicy.h"

// The core fixture imports testing::Action and testing::Optional.
#include "PlayerbotOwnedFixture.h"

using namespace PlayerbotPve;

namespace
{
class EncounterNativeTargetAccess : public Spell
{
public:
    static bool CanReflect(Spell const& spell)
    {
        auto member = &EncounterNativeTargetAccess::m_canReflect;
        return spell.*member;
    }

    static void Add(Spell& spell, Unit* target)
    {
        auto add = &EncounterNativeTargetAccess::AddUnitTarget;
        (spell.*add)(target, 1, false, true);
    }

    static void Apply(Spell& spell)
    {
        auto targets = &EncounterNativeTargetAccess::m_UniqueTargetInfo;
        auto apply = static_cast<void (Spell::*)(TargetInfo*)>(&EncounterNativeTargetAccess::DoAllEffectOnTarget);
        for (auto& target : spell.*targets)
            (spell.*apply)(&target);
    }
};

class TargetPolicyPet : public Pet
{
public:
    TargetPolicyPet(Player* owner, Map* map, CreatureTemplate const* creatureTemplate) : Pet(owner, SUMMON_PET)
    {
        Object::_Create(930004, 930004, HighGuid::Pet);
        SetEntry(930004);
        m_creatureInfo = creatureTemplate;
        SetMap(map);
        SetOwnerGUID(owner->GetGUID());
        SetFaction(owner->GetFaction());
        SetLevel(80);
        SetMaxHealth(1000);
        SetHealth(1000);
        SetMaxPower(POWER_MANA, 100);
        SetPower(POWER_MANA, 100);
        Relocate(owner->GetPosition());
        AddToWorld();
    }

    void AddToWorld() override { Object::AddToWorld(); }
    void RemoveFromWorld() override { Object::RemoveFromWorld(); }
    void UpdateObjectVisibility(bool = true, bool = false) override {}
};

class CustomTargetPetAI : public PetAI
{
public:
    using PetAI::PetAI;
};

class PlayerbotEncounterTargetTest : public PlayerbotOwnedFixture
{
protected:
    virtual uint32 FixtureMapId() const { return 668; }
    void SetUp() override
    {
        PlayerbotOwnedFixture::SetUp();
        if (!sMovementGeneratorRegistry->HasItem(IDLE_MOTION_TYPE))
            (new IdleMovementFactory())->RegisterSelf();
        static bool registered = false;
        if (!registered)
        {
            AddEncounterTargetPolicyScripts();
            registered = true;
        }
        const_cast<MapEntry*>(GetTestMap()->GetEntry())->MapID = FixtureMapId();
        GetTestMap()->SetIsDungeon(true);
        _enabled = sPlayerbotAIConfig.Enabled;
        sPlayerbotAIConfig.Enabled = true;
        AiObjectContext::BuildAllSharedContexts();
        _bot = CreateTestPlayer(930001, "EncounterBot");
        _bot->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
        _bot->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
        _bot->SetMaxHealth(1000);
        _bot->SetHealth(1000);
        _bot->SetMaxPower(POWER_MANA, 100);
        _bot->SetPower(POWER_MANA, 100);
        _bot->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
        ObjectAccessor::AddObject<Player>(_bot);
        sPlayerbotsMgr.AddPlayerbotData(_bot, true);
        _ai = sPlayerbotsMgr.GetLifecycleAI(_bot);
        ASSERT_TRUE(_ai);
        _lichKing = CreateTestCreature(930002, 36954, TEST_FACTION_HOSTILE_TO_ALL);
        _add = CreateTestCreature(930003, 38177, TEST_FACTION_HOSTILE_TO_ALL);
        _lichKing->SetEntry(36954);
        _add->SetEntry(38177);
        for (auto* creature : {_lichKing, _add})
            GetTestMap()->GetObjectsStore().Insert<Creature>(creature->GetGUID(), creature);
        _pet = std::make_unique<TargetPolicyPet>(_bot, GetTestMap(), _lichKing->GetCreatureTemplate());
        GetTestMap()->GetObjectsStore().Insert<Creature>(_pet->GetGUID(), _pet.get());
        _bot->SetPetGUID(_pet->GetGUID());
        auto nativeAI = std::make_unique<PetAI>(_pet.get());
        ASSERT_TRUE(_pet->AIM_Initialize(nativeAI.get()));
        nativeAI.release();
        _pet->SetReactState(REACT_DEFENSIVE);
        ASSERT_FALSE(sCreatureModelDataStore.LookupEntry(Display));
        ASSERT_FALSE(sCreatureDisplayInfoStore.LookupEntry(Display));
        auto* model = new CreatureModelDataEntry{};
        model->Id = Display;
        model->Scale = model->CollisionWidth = model->CollisionHeight = 1.0f;
        sCreatureModelDataStore.SetEntry(Display, model);
        auto* display = new CreatureDisplayInfoEntry{};
        display->Displayid = display->ModelId = Display;
        display->scale = 1.0f;
        sCreatureDisplayInfoStore.SetEntry(Display, display);
        _displayRegistered = true;
        for (auto* unit : {static_cast<Unit*>(_bot), static_cast<Unit*>(_lichKing), static_cast<Unit*>(_add),
                           static_cast<Unit*>(_pet.get())})
            SetDisplay(unit);
        ASSERT_FALSE(sSpellMgr->GetSpellInfo(Ability));
        auto* info = SpellInfoBuilder()
                         .WithId(Ability)
                         .WithEffect(0, SPELL_EFFECT_DUMMY)
                         .WithEffectImplicitTargets(0, TARGET_UNIT_TARGET_ANY)
                         .Build();
        info->ExplicitTargetMask = TARGET_FLAG_UNIT;
        _range.RangeMax[0] = _range.RangeMax[1] = 40.0f;
        info->RangeEntry = &_range;
        info->PowerType = POWER_MANA;
        info->ManaCost = 10;
        info->RecoveryTime = 20000;
        sSpellMgr->SetSpellInfoForTest(Ability, info);
        _spellRegistered = true;
    }

    void TearDown() override
    {
        if (_bot)
            _bot->SetPetGUID(ObjectGuid::Empty);
        if (_pet)
        {
            _pet->CleanupsBeforeDelete();
            GetTestMap()->GetObjectsStore().Remove<Creature>(_pet->GetGUID());
            _pet->ResetMap();
            _pet.reset();
        }
        delete _ai;
        _ai = nullptr;
        for (auto* creature : {_lichKing, _add})
            if (creature)
                GetTestMap()->GetObjectsStore().Remove<Creature>(creature->GetGUID());
        for (auto* creature : {_lichKing, _add})
            if (creature)
                creature->RemoveAurasDueToSpell(Ability);
        if (_spellRegistered)
            sSpellMgr->SetSpellInfoForTest(Ability, nullptr);
        sPlayerbotAIConfig.Enabled = _enabled;
        PlayerbotOwnedFixture::TearDown();
        if (_displayRegistered)
        {
            sCreatureDisplayInfoStore.SetEntry(Display, nullptr);
            sCreatureModelDataStore.SetEntry(Display, nullptr);
        }
    }

    void CheckImplicitAuraTargets(Unit* caster, bool protectedBoss)
    {
        auto* info = SpellInfoBuilder()
                         .WithId(Ability)
                         .WithEffect(0, SPELL_EFFECT_APPLY_AURA, SPELL_AURA_DUMMY)
                         .WithEffectImplicitTargets(0, TARGET_UNIT_TARGET_ANY)
                         .Build();
        _duration.Duration[0] = _duration.Duration[2] = 5000;
        info->DurationEntry = &_duration;
        info->RangeEntry = &_range;
        sSpellMgr->SetSpellInfoForTest(Ability, info);
        Spell spell(caster, info, TRIGGERED_NONE);
        // Exercise the actual target insertion/merge and application used by native area selection.
        EncounterNativeTargetAccess::Add(spell, _lichKing);
        EncounterNativeTargetAccess::Add(spell, _add);
        EncounterNativeTargetAccess::Add(spell, _lichKing);
        auto const* targets = spell.GetUniqueTargetInfo();
        ASSERT_EQ(targets->size(), 2u);
        auto boss = std::find_if(targets->begin(), targets->end(),
                                 [&](auto const& target) { return target.targetGUID == _lichKing->GetGUID(); });
        ASSERT_NE(boss, targets->end());
        EXPECT_EQ(boss->effectMask == 0, protectedBoss);
        EXPECT_EQ(bool(boss->processed), protectedBoss);
        EncounterNativeTargetAccess::Apply(spell);
        EXPECT_EQ(_lichKing->HasAura(Ability, caster->GetGUID()), !protectedBoss);
        EXPECT_TRUE(_add->HasAura(Ability, caster->GetGUID()));
    }

    static constexpr uint32 Ability = 930005;
    static constexpr uint32 Display = 930007;
    static void SetDisplay(Unit* unit)
    {
        unit->SetUInt32Value(UNIT_FIELD_DISPLAYID, Display);
        unit->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, Display);
    }
    Player* _bot = nullptr;
    PlayerbotAI* _ai = nullptr;
    TestCreature* _lichKing = nullptr;
    TestCreature* _add = nullptr;
    std::unique_ptr<TargetPolicyPet> _pet;
    bool _enabled = false;
    bool _spellRegistered = false;
    bool _displayRegistered = false;
    SpellRangeEntry _range{};
    SpellDurationEntry _duration{};
};

class PlayerbotNativeCastGuardTest : public PlayerbotEncounterTargetTest
{
protected:
    void SetUp() override
    {
        PlayerbotEncounterTargetTest::SetUp();
        _nativeObserver = std::make_unique<ScopedPlayerbotSpellObserver>();
        ASSERT_TRUE(_nativeObserver->IsRegistered());
    }

    void TearDown() override
    {
        PlayerbotEncounterTargetTest::TearDown();
        _nativeObserver.reset();
    }

    SharedExecutionIntent StaleIntent()
    {
        auto intent = std::make_shared<ExecutionIntent>();
        intent->Origin = ExecutionOrigin::AssignedTask;
        intent->Actor = _ai->GetSupportState().Identity();
        intent->ActorControlEpoch = _ai->GetSupportState().ControlEpoch() + 1;
        return intent;
    }

    std::unique_ptr<ScopedPlayerbotSpellObserver> _nativeObserver;
    std::unique_ptr<SpellInfo> _sourceInfo;
    SpellDurationEntry _sourceDuration{};
};

TEST_F(PlayerbotNativeCastGuardTest, OrmorokReflectionHoldsOnlyNativeReflectableAttacksOnTheShieldOwner)
{
    _sourceInfo = SpellInfoBuilder()
                      .WithId(47981)
                      .WithEffect(0, SPELL_EFFECT_APPLY_AURA, SPELL_AURA_REFLECT_SPELLS)
                      .WithEffectBasePoints(0, 99)
                      .WithEffectDieSides(0, 1)
                      .WithEffectImplicitTargets(0, TARGET_UNIT_CASTER)
                      .WithProcCharges(4)
                      .BuildUnique();
    _sourceDuration.Duration[0] = _sourceDuration.Duration[2] = 10000;
    _sourceInfo->DurationEntry = &_sourceDuration;
    auto* info = const_cast<SpellInfo*>(sSpellMgr->GetSpellInfo(Ability));
    info->DmgClass = SPELL_DAMAGE_CLASS_MAGIC;
    info->AttributesCu = SPELL_ATTR0_CU_NEGATIVE_EFF0;
    EXPECT_FALSE(OrmorokMultiplier::Reflects(*_add, _add, info));
    auto* shield = _add->AddAura(_sourceInfo.get(), 1, _add);
    ASSERT_TRUE(shield);
    ASSERT_EQ(_add->GetTotalAuraModifier(SPELL_AURA_REFLECT_SPELLS), 100);
    auto check = [&](bool expected)
    {
        Spell spell(_bot, info, TRIGGERED_NONE);
        EXPECT_EQ(EncounterNativeTargetAccess::CanReflect(spell), expected);
        EXPECT_EQ(OrmorokMultiplier::Reflects(*_add, _add, info), expected);
        EXPECT_FALSE(OrmorokMultiplier::Reflects(*_add, _bot, info));
        EXPECT_FALSE(OrmorokMultiplier::Reflects(*_add, _lichKing, info));
    };
    check(true);
    auto channel = SpellInfoBuilder()
                       .WithId(930008)
                       .WithAttributesEx(SPELL_ATTR1_IS_CHANNELED)
                       .WithEffect(0, SPELL_EFFECT_APPLY_AURA, SPELL_AURA_PERIODIC_TRIGGER_SPELL)
                       .WithEffectTriggerSpell(0, Ability)
                       .BuildUnique();
    EXPECT_TRUE(OrmorokMultiplier::Reflects(*_add, _add, channel.get()));
    info->AttributesEx = SPELL_ATTR1_NO_REFLECTION;
    check(false);
    EXPECT_FALSE(OrmorokMultiplier::Reflects(*_add, _add, channel.get()));
    info->AttributesEx = 0;
    for (auto flag : {SPELL_ATTR0_IS_ABILITY, SPELL_ATTR0_NO_IMMUNITIES, SPELL_ATTR0_PASSIVE})
    {
        info->Attributes = flag;
        check(false);
    }
    info->Attributes = 0;
    info->DmgClass = SPELL_DAMAGE_CLASS_MELEE;
    check(false);
    info->DmgClass = SPELL_DAMAGE_CLASS_MAGIC;
    info->AttributesCu = 0;
    check(false);
    info->Effects[0].Effect = SPELL_EFFECT_DISPEL;
    check(true);
    shield->Remove();
    EXPECT_FALSE(OrmorokMultiplier::Reflects(*_add, _add, info));
}

TEST_F(PlayerbotNativeCastGuardTest, TheRegisteredGuardRetainsAnOrdinaryNativeCast)
{
    EXPECT_EQ(_bot->CastSpell(_add, Ability, TRIGGERED_NONE), SPELL_CAST_OK);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 90u);
}

TEST_F(PlayerbotNativeCastGuardTest, AStaleScopeRejectsANativeRootWithoutLeakingOrSpendingPower)
{
    SupportExecutionScope scope(_ai->GetSupportState(), StaleIntent());
    EXPECT_EQ(_bot->CastSpell(_add, Ability, TRIGGERED_NONE), SPELL_FAILED_NOT_READY);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 100u);
    EXPECT_EQ(_bot->GetSpellHistory()->GetRemainingCooldown(Ability), 0u);
}

TEST_F(PlayerbotNativeCastGuardTest, ATriggeredTotemRootStillRequiresCurrentAuthority)
{
    auto* info = const_cast<SpellInfo*>(sSpellMgr->GetSpellInfo(Ability));
    info->Effects[0].Effect = SPELL_EFFECT_DESTROY_ALL_TOTEMS;
    SupportExecutionScope scope(_ai->GetSupportState(), StaleIntent());
    EXPECT_EQ(_bot->CastSpell(_add, Ability, TRIGGERED_FULL_MASK), SPELL_FAILED_NOT_READY);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 100u);
}

TEST_F(PlayerbotNativeCastGuardTest, AnActualAuraChildDoesNotSpendASecondAssignedAction)
{
    _sourceInfo = SpellInfoBuilder()
                      .WithId(930008)
                      .WithEffect(0, SPELL_EFFECT_APPLY_AURA, SPELL_AURA_PERIODIC_TRIGGER_SPELL)
                      .WithEffectTriggerSpell(0, Ability)
                      .WithEffectImplicitTargets(0, TARGET_UNIT_CASTER)
                      .BuildUnique();
    _sourceDuration.Duration[0] = _sourceDuration.Duration[2] = 10000;
    _sourceInfo->DurationEntry = &_sourceDuration;
    _sourceInfo->Effects[0].Amplitude = 1000;
    auto* aura = _bot->AddAura(_sourceInfo.get(), 1, _bot);
    ASSERT_TRUE(aura);
    SupportExecutionScope scope(_ai->GetSupportState(), StaleIntent());
    EXPECT_EQ(_bot->CastSpell(_add, Ability, TRIGGERED_FULL_MASK, nullptr, aura->GetEffect(EFFECT_0)), SPELL_CAST_OK);
}

TEST_F(PlayerbotEncounterTargetTest, OnlyTheChaseLichKingInHisOwnInstanceIsProtected)
{
    EXPECT_TRUE(IsEncounterProtectedTarget(_bot, _lichKing));
    EXPECT_FALSE(IsEncounterProtectedTarget(_bot, _add));
    EXPECT_FALSE(IsEncounterProtectedTarget(_bot, nullptr));
    EXPECT_FALSE(IsEncounterProtectedTarget(nullptr, _lichKing));
    const_cast<MapEntry*>(GetTestMap()->GetEntry())->MapID = 631;
    _bot->RemoveFromWorld();
    _bot->ResetMap();
    _bot->SetMap(GetTestMap());
    _bot->AddToWorld();
    EXPECT_FALSE(IsEncounterProtectedTarget(_bot, _lichKing));
}

TEST_F(PlayerbotEncounterTargetTest, CommonTargetSelectorsRejectTheChaseBossBeforeThreatCanAdmitIt)
{
    EXPECT_TRUE(IsUnavailableCombatTarget(_bot, _lichKing));
    EXPECT_FALSE(AttackersValue::IsPossibleTarget(_lichKing, _bot));
    EXPECT_FALSE(IsUnavailableCombatTarget(_bot, _add));
}

TEST_F(PlayerbotEncounterTargetTest, RawBotCastIsRejectedBeforeNativePowerOrCooldownChanges)
{
    EXPECT_EQ(_bot->CastSpell(_lichKing, Ability, TRIGGERED_NONE), SPELL_FAILED_BAD_TARGETS);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 100u);
    EXPECT_EQ(_bot->GetSpellHistory()->GetRemainingCooldown(Ability), 0u);
}

TEST_F(PlayerbotEncounterTargetTest, TriggeredRawCastCannotBypassTheEncounterTargetPolicy)
{
    EXPECT_EQ(_bot->CastSpell(_lichKing, Ability, TRIGGERED_FULL_MASK), SPELL_FAILED_BAD_TARGETS);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 100u);
}

TEST_F(PlayerbotEncounterTargetTest, NativePreviewAlsoRejectsTheProtectedExplicitTarget)
{
    Spell preview(_bot, sSpellMgr->GetSpellInfo(Ability), TRIGGERED_NONE);
    preview.m_targets.SetUnitTarget(_lichKing);
    EXPECT_EQ(preview.CheckCast(true), SPELL_FAILED_BAD_TARGETS);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 100u);
}

TEST_F(PlayerbotEncounterTargetTest, OrdinaryWallAddsKeepTheNativeCastPath)
{
    EXPECT_EQ(_bot->CastSpell(_add, Ability, TRIGGERED_NONE), SPELL_CAST_OK);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 90u);
    EXPECT_GT(_bot->GetSpellHistory()->GetRemainingCooldown(Ability), 0u);
}

TEST_F(PlayerbotEncounterTargetTest, AHumanWithoutBotAIKeepsControlOfTheirOwnCast)
{
    auto* human = CreateTestPlayer(930006, "EncounterHuman");
    ObjectAccessor::AddObject<Player>(human);
    human->SetMaxPower(POWER_MANA, 100);
    human->SetPower(POWER_MANA, 100);
    SetDisplay(human);
    EXPECT_FALSE(IsBotEncounterProtectedTarget(human, _lichKing));
    EXPECT_EQ(human->CastSpell(_lichKing, Ability, TRIGGERED_NONE), SPELL_CAST_OK);
    EXPECT_EQ(human->GetPower(POWER_MANA), 90u);
}

TEST_F(PlayerbotEncounterTargetTest, ClientTakeoverReleasesChaseRestrictionsBeforeLifecycleCleanup)
{
    ASSERT_TRUE(EnsureEncounterPetPolicy(_pet.get()));
    ASSERT_TRUE(IsBotEncounterProtectedTarget(_bot, _lichKing));
    ASSERT_TRUE(IsBotEncounterProtectedTarget(_pet.get(), _lichKing));
    auto* session = _bot->GetSession();
    auto const epoch = session->GetSessionEpoch();
    session->SetSessionOrigin(SessionOrigin::HumanClient);
    ASSERT_EQ(session->GetSessionEpoch(), epoch);
    ASSERT_EQ(sPlayerbotsMgr.GetLifecycleAI(_bot), _ai);
    EXPECT_FALSE(IsBotEncounterProtectedTarget(_bot, _lichKing));
    EXPECT_FALSE(IsBotEncounterProtectedTarget(_pet.get(), _lichKing));
    EXPECT_FALSE(EnsureEncounterPetPolicy(_pet.get()));
    EXPECT_EQ(_bot->CastSpell(_lichKing, Ability, TRIGGERED_NONE), SPELL_CAST_OK);
    EXPECT_EQ(_bot->GetPower(POWER_MANA), 90u);
    session->SetSessionOrigin(SessionOrigin::Headless);
    EXPECT_TRUE(IsBotEncounterProtectedTarget(_pet.get(), _lichKing));
}

class PlayerbotOwnedGuardianTest : public PlayerbotEncounterTargetTest
{
protected:
    uint32 FixtureMapId() const override { return 574; }
};

TEST_F(PlayerbotOwnedGuardianTest, OwnedGuardianCannotStartUnrelatedCombatAndReleasesWithTheOwner)
{
    ASSERT_EQ(_pet->GetMapId(), 574u);
    _ai->SetMaster(nullptr);
    SupportExecutionPolicy::Refresh(*_ai);
    auto guid = _bot->GetGUID().GetRawValue();
    EXPECT_FALSE(EnsureEncounterPetPolicy(_pet.get()));
    PveControlFence fence{42, {}, {}, 1, 1};
    fence.Run.Bytes.back() = 71;
    fence.Boot.Bytes.back() = 99;
    ASSERT_TRUE(SharedPveActorClaims()->Acquire(fence, {guid}));
    struct Release
    {
        PveControlFence Owner;
        ~Release() { SharedPveActorClaims()->Release(Owner); }
    } release{fence};
    ASSERT_TRUE(HasPveAutomaticRunHold(*_ai));
    ASSERT_TRUE(EnsureEncounterPetPolicy(_pet.get()));
    EXPECT_FALSE(_pet->AI()->CanAIAttack(_add));
    _pet->GetCharmInfo()->SetIsCommandAttack(true);
    _pet->AI()->AttackStart(_add);
    EXPECT_FALSE(_pet->GetVictim());
    EXPECT_FALSE(AllowPveGuardianAttack(*_ai, _add));
    EXPECT_EQ(SharedPveActorClaims()->Release(fence), 1u);
    EXPECT_TRUE(_pet->AI()->CanAIAttack(_add));
    EXPECT_TRUE(AllowPveGuardianAttack(*_ai, _add));
}

TEST_F(PlayerbotEncounterTargetTest, ARealPetCannotCastAtTheChaseBossOnBehalfOfItsBotOwner)
{
    ASSERT_TRUE(IsBotEncounterProtectedTarget(_pet.get(), _lichKing));
    EXPECT_EQ(_pet->CastSpell(_lichKing, Ability, TRIGGERED_NONE), SPELL_FAILED_BAD_TARGETS);
    EXPECT_EQ(_pet->GetPower(POWER_MANA), 100u);
}

TEST_F(PlayerbotEncounterTargetTest, NativePetHookInstallsOnePolicyAndKeepsTheOriginalStance)
{
    auto* original = _pet->AI();
    sScriptMgr->OnPetAddToWorld(_pet.get());
    auto* installed = _pet->AI();
    EXPECT_NE(installed, original);
    EXPECT_EQ(_pet->GetReactState(), REACT_DEFENSIVE);
    EXPECT_TRUE(EnsureEncounterPetPolicy(_pet.get()));
    EXPECT_EQ(_pet->AI(), installed);
    EXPECT_FALSE(installed->CanAIAttack(_lichKing));
    EXPECT_TRUE(installed->CanAIAttack(_add));
}

TEST_F(PlayerbotEncounterTargetTest, PetRetaliationCannotStartAnAttackOnTheChaseBoss)
{
    ASSERT_TRUE(EnsureEncounterPetPolicy(_pet.get()));
    _pet->GetCharmInfo()->SetIsCommandAttack(true);
    _pet->AI()->AttackStart(_lichKing);
    _pet->AI()->OwnerAttackedBy(_lichKing);
    EXPECT_EQ(_pet->GetVictim(), nullptr);
}

TEST_F(PlayerbotEncounterTargetTest, TheNormalBotPetAttackActionRefusesTheProtectedTarget)
{
    _ai->GetAiObjectContext()->GetValue<Unit*>("current target")->Set(_lichKing);
    PetAttackAction attack(_ai);
    EXPECT_FALSE(attack.Execute(Event()));
    EXPECT_EQ(_pet->GetVictim(), nullptr);
    EXPECT_FALSE(_pet->GetCharmInfo()->IsCommandAttack());
}

TEST_F(PlayerbotEncounterTargetTest, NativeImplicitTargetsExcludeTheChaseBossAndKeepWallAdds)
{
    CheckImplicitAuraTargets(_bot, true);
}

TEST_F(PlayerbotEncounterTargetTest, NativeImplicitPetTargetsKeepTheBotOwnersProtection)
{
    CheckImplicitAuraTargets(_pet.get(), true);
}

TEST_F(PlayerbotEncounterTargetTest, HumanImplicitTargetsRetainTheirNativeApplication)
{
    auto* human = CreateTestPlayer(930006, "ImplicitHuman");
    ObjectAccessor::AddObject<Player>(human);
    SetDisplay(human);
    CheckImplicitAuraTargets(human, false);
}

TEST_F(PlayerbotEncounterTargetTest, AnotherInstanceKeepsTheSameCreatureEntryInNativeImplicitTargets)
{
    const_cast<MapEntry*>(GetTestMap()->GetEntry())->MapID = 631;
    _bot->RemoveFromWorld();
    _bot->ResetMap();
    _bot->SetMap(GetTestMap());
    _bot->AddToWorld();
    CheckImplicitAuraTargets(_bot, false);
}

TEST_F(PlayerbotEncounterTargetTest, ACustomPetAIIsPreserved)
{
    auto custom = std::make_unique<CustomTargetPetAI>(_pet.get());
    ASSERT_TRUE(_pet->AIM_Initialize(custom.get()));
    auto* original = custom.release();
    EXPECT_FALSE(EnsureEncounterPetPolicy(_pet.get()));
    EXPECT_EQ(_pet->AI(), original);
}

TEST_F(PlayerbotEncounterTargetTest, LosingBotControlDoesNotKeepARestrictionOnTheNewController)
{
    ASSERT_TRUE(EnsureEncounterPetPolicy(_pet.get()));
    delete _ai;
    _ai = nullptr;
    EXPECT_FALSE(IsBotEncounterProtectedTarget(_pet.get(), _lichKing));
    EXPECT_TRUE(_pet->AI()->CanAIAttack(_lichKing));
}
}  // namespace
