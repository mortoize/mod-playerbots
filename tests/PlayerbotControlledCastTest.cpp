/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <memory>

#include "AiObjectContext.h"
#include "ControlledSpellCast.h"
#include "EoEActions.h"
#include "MovementGenerator.h"
#include "ObjectAccessor.h"
#include "PlayerbotAI.h"
#include "PlayerbotMgr.h"
#include "ScriptDefines/MovementHandlerScript.h"
#include "ScriptMgr.h"
#include "SpellAuras.h"
#include "SpellHistory.h"
#include "SpellInfoTestHelper.h"
#include "SpellMgr.h"
#include "Vehicle.h"

// The fixture imports testing::Action/Optional; parse module declarations first.
#include "PlayerbotOwnedFixture.h"

using namespace PlayerbotPve;

namespace
{
class PlayerbotControlledCastTest : public PlayerbotOwnedFixture
{
protected:
    void SetUp() override
    {
        PlayerbotOwnedFixture::SetUp();
        if (!sMovementGeneratorRegistry->HasItem(IDLE_MOTION_TYPE))
            (new IdleMovementFactory())->RegisterSelf();
        _enabled = sPlayerbotAIConfig.Enabled;
        sPlayerbotAIConfig.Enabled = true;
        AiObjectContext::BuildAllSharedContexts();
        _bot = CreateTestPlayer(920050, "ControlledCast");
        _bot->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
        ObjectAccessor::AddObject(_bot);
        sPlayerbotsMgr.AddPlayerbotData(_bot, true);
        _ai = sPlayerbotsMgr.GetLifecycleAI(_bot);
        ASSERT_TRUE(_ai);
        _charm = CreateTestCreature(920051, 920051, TEST_FACTION_HOSTILE_TO_MONSTERS);
        GetTestMap()->GetObjectsStore().Insert<Creature>(_charm->GetGUID(), _charm);
        _charm->InitCharmInfo();
        _bot->SetCharm(_charm, true);
        _charm->setPowerType(POWER_ENERGY);
        _charm->SetMaxPower(POWER_ENERGY, 100);
        _charm->SetPower(POWER_ENERGY, 50);
        _charm->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
        _charm->SetHealth(100);
        _charm->m_spells[0] = Ability;
        ASSERT_FALSE(sSpellMgr->GetSpellInfo(Ability));
        auto* info = SpellInfoBuilder()
                         .WithId(Ability)
                         .WithEffect(0, SPELL_EFFECT_HEAL_MAX_HEALTH)
                         .WithEffectImplicitTargets(0, TARGET_UNIT_TARGET_ALLY)
                         .Build();
        info->ExplicitTargetMask = TARGET_FLAG_UNIT_ALLY;
        info->PowerType = POWER_ENERGY;
        info->ManaCost = 30;
        info->RecoveryTime = 20000;
        _abilityInfo = info;
        sSpellMgr->SetSpellInfoForTest(Ability, info);
        _registered = true;
    }

    void TearDown() override
    {
        if (_charm)
        {
            _charm->InterruptNonMeleeSpells(true);
            _charm->m_Events.KillAllEvents(true);
            if (_bot && _bot->GetCharmGUID() == _charm->GetGUID())
                _bot->SetCharm(_charm, false);
            GetTestMap()->GetObjectsStore().Remove<Creature>(_charm->GetGUID());
            _charm->SetInWorld(false);
        }
        delete _ai;
        _ai = nullptr;
        if (_bot)
            ObjectAccessor::RemoveObject(_bot);
        if (_registered)
            sSpellMgr->SetSpellInfoForTest(Ability, nullptr);
        sPlayerbotAIConfig.Enabled = _enabled;
        PlayerbotOwnedFixture::TearDown();
    }

    static constexpr uint32 Ability = 920052;
    Player* _bot = nullptr;
    TestCreature* _charm = nullptr;
    PlayerbotAI* _ai = nullptr;
    bool _enabled = false;
    bool _registered = false;
    SpellInfo* _abilityInfo = nullptr;
};

class PlayerbotVehicleCostTest : public PlayerbotControlledCastTest
{
protected:
    void SetUp() override
    {
        PlayerbotControlledCastTest::SetUp();
        ScriptRegistry<MovementHandlerScript>::InitEnabledHooksIfNeeded(MOVEMENTHOOK_END);
        if (!sMovementGeneratorRegistry->HasItem(IDLE_MOTION_TYPE))
            (new IdleMovementFactory())->RegisterSelf();
        ASSERT_FALSE(sCreatureModelDataStore.LookupEntry(Display));
        ASSERT_FALSE(sCreatureDisplayInfoStore.LookupEntry(Display));
        ASSERT_FALSE(sVehicleStore.LookupEntry(VehicleId));
        ASSERT_FALSE(sVehicleSeatStore.LookupEntry(SeatId));
        auto* model = new CreatureModelDataEntry{};
        model->Id = Display;
        model->Scale = model->CollisionWidth = model->CollisionHeight = 1.0f;
        sCreatureModelDataStore.SetEntry(Display, model);
        auto* display = new CreatureDisplayInfoEntry{};
        display->Displayid = display->ModelId = Display;
        display->scale = 1.0f;
        sCreatureDisplayInfoStore.SetEntry(Display, display);
        _seat = new VehicleSeatEntry{};
        _seat->m_ID = SeatId;
        _seat->m_flags = VEHICLE_SEAT_FLAG_CAN_CAST | VEHICLE_SEAT_FLAG_CAN_ENTER_OR_EXIT;
        sVehicleSeatStore.SetEntry(SeatId, _seat);
        auto* vehicle = new VehicleEntry{};
        vehicle->m_ID = VehicleId;
        vehicle->m_seatID[0] = SeatId;
        sVehicleStore.SetEntry(VehicleId, vehicle);
        _dbc = true;
        _bot->SetCharm(_charm, false);
        for (Unit* unit : {static_cast<Unit*>(_bot), static_cast<Unit*>(_charm)})
        {
            unit->SetUInt32Value(UNIT_FIELD_DISPLAYID, Display);
            unit->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, Display);
            unit->Relocate(10.0f, 20.0f, 30.0f, 0.0f);
        }
        _bot->SetMaxHealth(1000);
        _bot->SetHealth(1000);
        _abilityInfo->ExplicitTargetMask = 0;
        _abilityInfo->Effects[0].TargetA = SpellImplicitTargetInfo(TARGET_UNIT_CASTER);
        ASSERT_TRUE(_charm->CreateVehicleKit(VehicleId, _charm->GetEntry()));
        _ride = SpellInfoBuilder()
                    .WithId(46598)
                    .WithEffect(0, SPELL_EFFECT_APPLY_AURA, SPELL_AURA_CONTROL_VEHICLE)
                    .WithEffectBasePoints(0, 0)
                    .WithEffectDieSides(0, 1)
                    .BuildUnique();
        _duration.Duration[0] = _duration.Duration[1] = _duration.Duration[2] = -1;
        _ride->DurationEntry = &_duration;
        ASSERT_TRUE(_bot->AddAura(_ride.get(), 1, _charm));
        ASSERT_EQ(_bot->GetVehicleBase(), _charm);
    }

    void TearDown() override
    {
        if (_bot && _bot->GetVehicle())
            _bot->_ExitVehicle();
        if (_charm && _charm->GetVehicleKit())
            _charm->RemoveVehicleKit();
        PlayerbotControlledCastTest::TearDown();
        if (_dbc)
        {
            sVehicleStore.SetEntry(VehicleId, nullptr);
            sVehicleSeatStore.SetEntry(SeatId, nullptr);
            sCreatureDisplayInfoStore.SetEntry(Display, nullptr);
            sCreatureModelDataStore.SetEntry(Display, nullptr);
        }
    }

    static constexpr uint32 Display = 920053;
    static constexpr uint32 VehicleId = 920054;
    static constexpr uint32 SeatId = 920055;
    VehicleSeatEntry* _seat = nullptr;
    std::unique_ptr<SpellInfo> _ride;
    SpellDurationEntry _duration{};
    bool _dbc = false;
};

class DrakeCastFixture : public EoEDrakeAttackAction
{
public:
    explicit DrakeCastFixture(PlayerbotAI* ai) : EoEDrakeAttackAction(ai) {}
    using EoEDrakeAttackAction::CastDrakeSpellAction;
};

TEST_F(PlayerbotVehicleCostTest, ARequiredExplicitAllyCanTargetItsOwnVehicleDuringTheNativePreview)
{
    _abilityInfo->ExplicitTargetMask = TARGET_FLAG_UNIT_ALLY;
    _abilityInfo->Effects[0].TargetA = SpellImplicitTargetInfo(TARGET_UNIT_TARGET_ALLY);
    ASSERT_TRUE(_ai->CanCastVehicleSpell(Ability, _charm));
    EXPECT_EQ(_charm->GetPower(POWER_ENERGY), 50u);
    EXPECT_EQ(_charm->GetHealth(), 100u);
    EXPECT_EQ(_charm->GetSpellHistory()->GetRemainingCooldown(Ability), 0u);
    ASSERT_TRUE(_ai->CastVehicleSpell(Ability, _charm));
    EXPECT_EQ(_charm->GetPower(POWER_ENERGY), 20u);
    EXPECT_EQ(_charm->GetHealth(), _charm->GetMaxHealth());
}

TEST_F(PlayerbotVehicleCostTest, TheDrakeHelperRetainsTheActualNativeCooldownInsteadOfOverwritingItWithZero)
{
    DrakeCastFixture action(_ai);
    ASSERT_TRUE(action.CastDrakeSpellAction(_charm, Ability));
    EXPECT_GT(_charm->GetSpellHistory()->GetRemainingCooldown(Ability), 0u);
    _charm->SetPower(POWER_ENERGY, 100);
    EXPECT_FALSE(action.CastDrakeSpellAction(_charm, Ability));
    EXPECT_EQ(_charm->GetPower(POWER_ENERGY), 100u);
}

TEST_F(PlayerbotVehicleCostTest, TheNativeGlobalCooldownAlsoRejectsTheVehiclePreview)
{
    _abilityInfo->StartRecoveryCategory = 77;
    _charm->GetSpellHistory()->AddGlobalCooldown(_abilityInfo, 1500);
    EXPECT_FALSE(_ai->CanCastVehicleSpell(Ability, _charm));
    EXPECT_FALSE(_ai->CastVehicleSpell(Ability, _charm));
    EXPECT_EQ(_charm->GetPower(POWER_ENERGY), 50u);
    EXPECT_EQ(_charm->GetHealth(), 100u);
}

TEST_F(PlayerbotVehicleCostTest, TheNormalVehiclePathSpendsEnergyAndKeepsItsNativeCooldown)
{
    ASSERT_TRUE(_ai->CanCastVehicleSpell(Ability, _charm));
    ASSERT_TRUE(_ai->CastVehicleSpell(Ability, _charm));
    EXPECT_EQ(_charm->GetPower(POWER_ENERGY), 20u);
    EXPECT_EQ(_charm->GetHealth(), _charm->GetMaxHealth());
    EXPECT_GT(_charm->GetSpellHistory()->GetRemainingCooldown(Ability), 0u);
    _charm->SetPower(POWER_ENERGY, 100);
    EXPECT_FALSE(_ai->CastVehicleSpell(Ability, _charm));
    EXPECT_EQ(_charm->GetPower(POWER_ENERGY), 100u);
}

TEST_F(PlayerbotVehicleCostTest, InsufficientVehicleEnergyCannotBecomeAFreeSuccessfulCast)
{
    _charm->SetPower(POWER_ENERGY, 20);
    EXPECT_FALSE(_ai->CastVehicleSpell(Ability, _charm));
    EXPECT_EQ(_charm->GetPower(POWER_ENERGY), 20u);
    EXPECT_EQ(_charm->GetHealth(), 100u);
    EXPECT_EQ(_charm->GetSpellHistory()->GetRemainingCooldown(Ability), 0u);
}

TEST_F(PlayerbotVehicleCostTest, ASeatWithoutNativeCastPermissionCannotSpendTheVehicleAbility)
{
    _seat->m_flags &= ~VEHICLE_SEAT_FLAG_CAN_CAST;
    EXPECT_FALSE(_ai->CanCastVehicleSpell(Ability, _charm));
    EXPECT_FALSE(_ai->CastVehicleSpell(Ability, _charm));
    EXPECT_EQ(_charm->GetPower(POWER_ENERGY), 50u);
    EXPECT_EQ(_charm->GetSpellHistory()->GetRemainingCooldown(Ability), 0u);
}

TEST_F(PlayerbotVehicleCostTest, AnUnknownVehicleAbilityCannotBeInventedByTheController)
{
    _charm->m_spells[0] = 0;
    EXPECT_FALSE(_ai->CanCastVehicleSpell(Ability, _charm));
    EXPECT_FALSE(_ai->CastVehicleSpell(Ability, _charm));
    EXPECT_EQ(_charm->GetPower(POWER_ENERGY), 50u);
    EXPECT_EQ(_charm->GetSpellHistory()->GetRemainingCooldown(Ability), 0u);
}

TEST_F(PlayerbotControlledCastTest, NativeControlledCastSpendsEnergyAndCreatesItsOwnCooldown)
{
    ASSERT_TRUE(CastCharmedSpell(*_ai, *_charm, Ability, *_charm));
    EXPECT_EQ(_charm->GetHealth(), _charm->GetMaxHealth());
    EXPECT_EQ(_charm->GetPower(POWER_ENERGY), 20u);
    EXPECT_GT(_charm->GetSpellHistory()->GetRemainingCooldown(Ability), 0u);
    _charm->SetPower(POWER_ENERGY, 100);
    EXPECT_FALSE(CastCharmedSpell(*_ai, *_charm, Ability, *_charm));
    EXPECT_EQ(_charm->GetPower(POWER_ENERGY), 100u);
}

TEST_F(PlayerbotControlledCastTest, InsufficientEnergyDoesNotExecuteOrCreateAnArtificialCooldown)
{
    _charm->SetPower(POWER_ENERGY, 20);
    EXPECT_FALSE(CastCharmedSpell(*_ai, *_charm, Ability, *_charm));
    EXPECT_EQ(_charm->GetPower(POWER_ENERGY), 20u);
    EXPECT_EQ(_charm->GetHealth(), 100u);
    EXPECT_EQ(_charm->GetSpellHistory()->GetRemainingCooldown(Ability), 0u);
}

TEST_F(PlayerbotControlledCastTest, LostNativeControlCannotUseTheOldControlledCreature)
{
    _bot->SetCharm(_charm, false);
    EXPECT_FALSE(CastCharmedSpell(*_ai, *_charm, Ability, *_charm));
    EXPECT_EQ(_charm->GetPower(POWER_ENERGY), 50u);
    EXPECT_EQ(_charm->GetSpellHistory()->GetRemainingCooldown(Ability), 0u);
}

TEST_F(PlayerbotControlledCastTest, AnUnknownCreatureAbilityCannotBeInventedByTheController)
{
    _charm->m_spells[0] = 0;
    EXPECT_FALSE(CastCharmedSpell(*_ai, *_charm, Ability, *_charm));
    EXPECT_EQ(_charm->GetPower(POWER_ENERGY), 50u);
    EXPECT_EQ(_charm->GetSpellHistory()->GetRemainingCooldown(Ability), 0u);
}

TEST_F(PlayerbotControlledCastTest, MissingNativeCharmInfoCannotBypassControlledCreatureCooldownHandling)
{
    _charm->DeleteCharmInfo();
    EXPECT_FALSE(CastCharmedSpell(*_ai, *_charm, Ability, *_charm));
    EXPECT_EQ(_charm->GetPower(POWER_ENERGY), 50u);
    EXPECT_EQ(_charm->GetSpellHistory()->GetRemainingCooldown(Ability), 0u);
}
}  // namespace
